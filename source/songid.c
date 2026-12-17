/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 *
 * La consulta al servicio sigue a SongRec (GPL-3), de Marin M.: https://github.com/marin-m/SongRec
 */
#include "songid.h"
#include "cJSON.h"
#include "dl.h"
#include "fsx.h"
#include "img.h"
#include "songsig.h"
#include "util.h"

#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIC_SZ 0x60000          // 12 segundos a 16 364 Hz (16 bits)
#define MIC_HZ 16364.479f
#define LIST_FILE APP_DIR "/reconocidas.txt"
#define COVER_DIR APP_DIR "/reconocidas"

static struct {
	LightLock lock;
	bool init, busy, loaded, save, unsaved;
	volatile bool stop;
	Thread thr;
	int st;
	float level, prog;
	u32 rev;
	SidSong last;
	u8 *rgba;
	int w, h;
	SidSong list[SID_MAX];
	int n;
} S;

static void lock(void)
{
	if (!S.init)
		LightLock_Init(&S.lock), S.init = true;
	LightLock_Lock(&S.lock);
}
static void unlock(void)
{
	LightLock_Unlock(&S.lock);
}

static void set_state(int st)
{
	lock();
	S.st = st;
	S.rev++;
	unlock();
}

// ------------------------------------------------------------ la lista (un archivo de texto, una por línea)

static void field(char *dst, size_t n, const char *src)
{
	size_t k = 0;
	for (; *src && k + 1 < n; src++)
		dst[k++] = *src == '\t' || *src == '\n' || *src == '\r' ? ' ' : *src;
	dst[k] = 0;
}

static void list_load(void)
{
	if (S.loaded)
		return;
	S.loaded = true;
	FILE *f = fopen(LIST_FILE, "r");
	if (!f)
		return;
	char ln[512];
	while (S.n < SID_MAX && fgets(ln, sizeof ln, f)) {
		ln[strcspn(ln, "\r\n")] = 0;
		char *p[6] = {ln};
		int k = 1;
		for (char *c = ln; *c && k < 6; c++)
			if (*c == '\t')
				*c = 0, p[k++] = c + 1;
		if (k < 6)
			continue;
		SidSong *s = &S.list[S.n++];
		s->at = strtoull(p[0], NULL, 10);
		field(s->title, sizeof s->title, p[1]);
		field(s->artist, sizeof s->artist, p[2]);
		field(s->album, sizeof s->album, p[3]);
		field(s->year, sizeof s->year, p[4]);
		field(s->cover, sizeof s->cover, p[5]);
	}
	fclose(f);
}

static void list_save(void)
{
	fsx_mkdirs(APP_DIR);
	FILE *f = fopen(LIST_FILE ".tmp", "w");
	if (!f)
		return;
	for (int i = 0; i < S.n; i++) {
		const SidSong *s = &S.list[i];
		fprintf(f, "%llu\t%s\t%s\t%s\t%s\t%s\n", (unsigned long long)s->at, s->title, s->artist, s->album, s->year, s->cover);
	}
	fclose(f);
	remove(LIST_FILE);
	rename(LIST_FILE ".tmp", LIST_FILE);
}

static void cover_path(char *out, size_t n, const char *name)
{
	snprintf(out, n, COVER_DIR "/%s", name);
}

// ------------------------------------------------------------ la consulta

typedef struct {
	char *p;
	size_t n, cap, max;
} Buf;

static size_t wr(char *d, size_t sz, size_t nm, void *u)
{
	Buf *b = u;
	size_t k = sz * nm;
	if (b->n + k + 1 > b->max)
		return 0;
	if (b->n + k + 1 > b->cap) {
		size_t c = b->cap ? b->cap * 2 : 16 * 1024;
		while (c < b->n + k + 1)
			c *= 2;
		char *q = realloc(b->p, c);
		if (!q)
			return 0;
		b->p = q, b->cap = c;
	}
	memcpy(b->p + b->n, d, k);
	b->n += k;
	b->p[b->n] = 0;
	return k;
}

static void uuid(char *out, bool upper)
{
	static const char *H[2] = {"0123456789abcdef", "0123456789ABCDEF"};
	u8 r[16];
	if (R_FAILED(sslcGenerateRandomData(r, sizeof r)))
		for (int i = 0; i < 16; i++)
			r[i] = (u8)rand();
	r[6] = (r[6] & 0x0F) | 0x40, r[8] = (r[8] & 0x3F) | 0x80;
	char *o = out;
	for (int i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10)
			*o++ = '-';
		*o++ = H[upper][r[i] >> 4], *o++ = H[upper][r[i] & 15];
	}
	*o = 0;
}

static const char *str(const cJSON *o, const char *k)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, k) : NULL;
	return cJSON_IsString(v) ? v->valuestring : NULL;
}

// 1: reconocida (en *out y *cover_url); 0: no; -1: sin respuesta
static int ask(const char *uri, u32 samples, SidSong *out, char *cover_url, size_t cn)
{
	char u1[40], u2[40], url[320];
	uuid(u1, true), uuid(u2, false);
	snprintf(url, sizeof url,
	         "https://amp.shazam.com/discovery/v5/en/US/android/-/tag/%s/%s"
	         "?sync=true&webv3=true&sampling=true&connected=&shazamapiversion=v3&sharehub=true&video=v3",
	         u1, u2);
	unsigned long long ts = util_unix_now() * 1000ull;
	size_t bl = strlen(uri) + 400;
	char *body = malloc(bl);
	if (!body)
		return -1;
	snprintf(body, bl,
	         "{\"geolocation\":{\"altitude\":300,\"latitude\":45,\"longitude\":2},"
	         "\"signature\":{\"samplems\":%u,\"timestamp\":%llu,\"uri\":\"%s\"},"
	         "\"timestamp\":%llu,\"timezone\":\"Europe/Paris\"}",
	         (unsigned)(samples / 16), ts, uri, ts);
	static const char *const hd[] = {"Content-Type: application/json", "Content-Language: en_US", NULL};
	Buf b = {.max = 512 * 1024};
	long code = 0;
	dl_set_thread_ua("Dalvik/2.1.0 (Linux; U; Android 6.0.1; SM-G920F Build/MMB29K)");
	int r = dl_request(HTTPC_METHOD_POST, url, hd, body, strlen(body), wr, &b, &code);
	dl_set_thread_ua(NULL);
	free(body);
	if (r != DLF_OK || code >= 300 || !b.p) {
		free(b.p);
		return -1;
	}
	cJSON *j = cJSON_Parse(b.p);
	free(b.p);
	if (!j)
		return -1;
	const cJSON *tr = cJSON_GetObjectItemCaseSensitive(j, "track");
	int res = 0;
	if (cJSON_IsObject(tr) && str(tr, "title")) {
		res = 1;
		memset(out, 0, sizeof *out);
		field(out->title, sizeof out->title, str(tr, "title"));
		field(out->artist, sizeof out->artist, str(tr, "subtitle") ? str(tr, "subtitle") : "");
		const cJSON *im = cJSON_GetObjectItemCaseSensitive(tr, "images");
		const char *cu = str(im, "coverart") ? str(im, "coverart") : str(im, "coverarthq");
		util_strlcpy(cover_url, cu ? cu : "", cn);
		const cJSON *secs = cJSON_GetObjectItemCaseSensitive(tr, "sections"), *sec;
		cJSON_ArrayForEach(sec, secs)
		{
			const cJSON *md = cJSON_GetObjectItemCaseSensitive(sec, "metadata"), *m;
			cJSON_ArrayForEach(m, md)
			{
				const char *t = str(m, "title"), *x = str(m, "text");
				if (!t || !x)
					continue;
				if (!strcmp(t, "Album") && !out->album[0])
					field(out->album, sizeof out->album, x);
				else if (!strcmp(t, "Released") && !out->year[0])
					field(out->year, sizeof out->year, x);
			}
		}
	}
	cJSON_Delete(j);
	return res;
}

// la carátula: a la SD (para la lista) y, reducida, a memoria (para enseñarla ya)
static void fetch_cover(const char *url, SidSong *s)
{
	if (!url[0] || strncmp(url, "https://", 8))
		return;
	Buf b = {.max = 2 * 1024 * 1024};
	long code = 0;
	dl_set_thread_noverify(true);
	int r = dl_fetch(url, "image/*", wr, NULL, &b, &code);
	dl_set_thread_noverify(false);
	if (r != DLF_OK || code >= 300 || !b.n) {
		free(b.p);
		return;
	}
	u8 *rgba = NULL;
	int w = 0, h = 0;
	if (img_mem_fit((const u8 *)b.p, b.n, 256, 256, &rgba, &w, &h) == IMG_OK) {
		char name[16], path[96];
		snprintf(name, sizeof name, "%08lx.jpg", (unsigned long)(s->at & 0xFFFFFFFF));
		cover_path(path, sizeof path, name);
		fsx_mkdirs(COVER_DIR);
		FILE *f = fopen(path, "wb");
		if (f) {
			bool ok = fwrite(b.p, 1, b.n, f) == b.n;
			fclose(f);
			if (ok)
				util_strlcpy(s->cover, name, sizeof s->cover);
			else
				remove(path);
		}
		lock();
		free(S.rgba);
		S.rgba = rgba, S.w = w, S.h = h;
		unlock();
	}
	free(b.p);
}

// ------------------------------------------------------------ el hilo: escuchar y probar

static void thread_main(void *arg)
{
	(void)arg;
	u8 *mb = memalign(0x1000, MIC_SZ);
	SongSig *sig = songsig_new();
	int16_t *pcm = malloc(12 * 16000 * sizeof *pcm + 64);
	int res = SID_NONE;
	if (!mb || !sig || !pcm || R_FAILED(micInit(mb, MIC_SZ))) {
		free(mb), songsig_free(sig), free(pcm);
		set_state(SID_NOMIC);
		return;
	}
	MICU_SetPower(true);
	MICU_SetGain(0x40);
	u32 dsz = micGetSampleDataSize();
	if (R_FAILED(MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_16360, 0, dsz, false))) {
		micExit();
		free(mb), songsig_free(sig), free(pcm);
		set_state(SID_NOMIC);
		return;
	}
	const float step = MIC_HZ / 16000.0f;
	const int16_t *src = (const int16_t *)mb;
	const u32 total = dsz / 2;
	u32 nout = 0;      // muestras a 16 kHz ya pasadas a la huella
	float pos = 0;     // por dónde va, en muestras del micrófono
	static const float TRY[3] = {4.5f, 8.0f, 11.8f};
	int tried = 0;
	SidSong got;
	char cover_url[512] = "";
	while (!S.stop) {
		u32 have = micGetLastSampleOffset() / 2;
		if (have > total)
			have = total;
		// lo nuevo, a 16 kHz
		u32 n0 = nout;
		while (nout < 12 * 16000) {
			int i = (int)pos;
			if ((u32)i + 1 >= have)
				break;
			float f = pos - i;
			pcm[nout++] = (int16_t)(src[i] + (src[i + 1] - src[i]) * f);
			pos += step;
		}
		if (nout > n0) {
			songsig_feed(sig, pcm + n0, nout - n0);
			// el volumen: lo más alto de lo último
			int pk = 0;
			for (u32 k = nout > 800 ? nout - 800 : 0; k < nout; k++)
				pk = abs(pcm[k]) > pk ? abs(pcm[k]) : pk;
			lock();
			S.level = fminf(1, sqrtf(pk / 32768.0f) * 1.4f);
			S.prog = fminf(1, nout / (12.0f * 16000));
			unlock();
		}
		float secs = nout / 16000.0f;
		bool end = have >= total || nout >= 12 * 16000;
		if (tried < 3 && (secs >= TRY[tried] || end)) {
			tried++;
			char *uri = songsig_peaks(sig) ? songsig_uri(sig) : NULL;
			int r = uri ? ask(uri, nout, &got, cover_url, sizeof cover_url) : 0;
			free(uri);
			if (r > 0) {
				res = SID_DONE;
				break;
			}
			if (r < 0 && tried == 1 && !util_ip()) {
				res = SID_NONET;
				break;
			}
			if (r < 0)
				res = SID_NONET; // (si una de las siguientes sale, se queda con esa)
			else
				res = SID_NONE;
		}
		if (end && tried >= 3)
			break;
		svcSleepThread(30 * 1000000LL);
	}
	MICU_StopSampling();
	micExit();
	free(mb), songsig_free(sig), free(pcm);
	if (S.stop) {
		set_state(SID_IDLE);
		return;
	}
	if (res == SID_DONE) {
		got.at = util_unix_now();
		fetch_cover(cover_url, &got);
		lock();
		S.last = got;
		S.unsaved = true;
		unlock();
		if (S.save)
			sid_save_last();
	}
	lock();
	S.level = 0;
	unlock();
	set_state(res);
}

static void add(const SidSong *got)
{
	list_load();
	if (S.n == SID_MAX && S.list[SID_MAX - 1].cover[0]) { // (la que se cae de la lista, sin su carátula)
		char p[96];
		cover_path(p, sizeof p, S.list[SID_MAX - 1].cover);
		remove(p);
	}
	memmove(S.list + 1, S.list, sizeof S.list[0] * (S.n < SID_MAX ? S.n : SID_MAX - 1));
	S.list[0] = *got;
	if (S.n < SID_MAX)
		S.n++;
	list_save();
	S.rev++;
}

bool sid_save_last(void)
{
	lock();
	bool ok = S.unsaved && S.last.title[0];
	if (ok)
		add(&S.last), S.unsaved = false;
	unlock();
	return ok;
}

bool sid_saved(void)
{
	return !S.unsaved;
}

// una reconocida que no se guardó: fuera su carátula
static void drop_unsaved(void)
{
	lock();
	if (S.unsaved && S.last.cover[0]) {
		char p[96];
		cover_path(p, sizeof p, S.last.cover);
		remove(p);
	}
	S.unsaved = false;
	unlock();
}

static void reap(void)
{
	if (S.busy && S.st != SID_LISTEN) {
		threadJoin(S.thr, U64_MAX);
		threadFree(S.thr);
		S.busy = false;
	}
}

void sid_start(bool save)
{
	lock();
	list_load();
	unlock();
	reap();
	if (S.busy)
		return;
	lock();
	free(S.rgba);
	S.rgba = NULL;
	S.level = S.prog = 0;
	unlock();
	drop_unsaved();
	S.stop = false;
	S.save = save;
	set_state(SID_LISTEN);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	S.thr = threadCreate(thread_main, NULL, 64 * 1024, prio + 1, -2, false);
	S.busy = S.thr != NULL;
	if (!S.busy)
		set_state(SID_NOMIC);
}

void sid_cancel(void)
{
	if (S.st == SID_LISTEN)
		S.stop = true;
}

int sid_state(void)
{
	reap();
	return S.st;
}

void sid_ack(void)
{
	reap();
	if (S.st != SID_LISTEN && S.st != SID_IDLE) {
		drop_unsaved();
		set_state(SID_IDLE);
	}
}

float sid_level(void)
{
	return S.level;
}

float sid_progress(void)
{
	return S.prog;
}

u32 sid_rev(void)
{
	return S.rev;
}

bool sid_last(SidSong *out, const u8 **rgba, int *w, int *h)
{
	lock();
	bool ok = S.last.title[0] != 0;
	if (out)
		*out = S.last;
	if (rgba)
		*rgba = S.rgba, *w = S.w, *h = S.h;
	unlock();
	return ok;
}

int sid_count(void)
{
	lock();
	list_load();
	int n = S.n;
	unlock();
	return n;
}

bool sid_get(int i, SidSong *out)
{
	lock();
	list_load();
	bool ok = i >= 0 && i < S.n;
	if (ok)
		*out = S.list[i];
	unlock();
	return ok;
}

void sid_remove(int i)
{
	lock();
	list_load();
	if (i >= 0 && i < S.n) {
		if (S.list[i].cover[0]) {
			char p[96];
			cover_path(p, sizeof p, S.list[i].cover);
			remove(p);
		}
		memmove(S.list + i, S.list + i + 1, sizeof S.list[0] * (S.n - i - 1));
		S.n--;
		list_save();
		S.rev++;
	}
	unlock();
}

void sid_exit(void)
{
	drop_unsaved();
	if (S.busy) {
		S.stop = true;
		threadJoin(S.thr, U64_MAX);
		threadFree(S.thr);
		S.busy = false;
	}
	free(S.rgba);
	S.rgba = NULL;
}
