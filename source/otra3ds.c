/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "otra3ds.h"
#include "cJSON.h"
#include "fsx.h"
#include "share.h"
#include "state.h"
#include "util.h"

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define OT_FILE   APP_DIR "/otras3ds.txt" /* las sesiones guardadas: «id token», una por línea */
#define OT_SESS   16
#define OT_LS     1000                    /* lo que se lista de una carpeta suya */
#define OT_FILES  3000                    /* lo que se trae o se envía de una vez (con lo de dentro de las carpetas) */
#define OT_PING   10000                   /* cada cuánto se le recuerda que se sigue aquí (ms) */

typedef struct {
	char rpath[300]; /* (trayendo) su ruta; (enviando) la de aquí */
	char rel[300];   /* dónde va, desde la carpeta de destino */
	u64  size;
	bool dir;        /* una carpeta (vacía o no): se crea */
} OtFile;

static struct {
	LightLock lock;
	bool ok;
	volatile bool quit;
	/* la consola */
	u32 ip;
	int port;
	char id[17], name[48], tok[33], ua[128];
	char pin[8], key[40];
	int st;
	u64 free_b, total_b;
	bool has_space;
	u64 last_ok;
	/* el hilo de la red (entrar, listar, seguir conectada) */
	Thread thr;
	LightEvent ev;
	bool want_login, want_list, want_ping, pinging;
	char want_path[256];
	/* lo listado */
	FsxEntry *ls;
	int nls;
	char path[256];
	bool loading, lfail;
	u32 rev;
	/* lo que se trae o se envía */
	Thread xthr;
	volatile bool cancel;
	bool busy;
	OtXfer x;
	OtFile *jf;
	int jn;
	char jdir[256];
	char (*jtop)[2][128];
	/* las sesiones guardadas */
	char sid[OT_SESS][17], stok[OT_SESS][33], sname[OT_SESS][48];
	u64 swhen[OT_SESS]; /* la última vez que se entró (unix) */
	int ns;
} O;

static void lock(void) { LightLock_Lock(&O.lock); }
static void unlock(void) { LightLock_Unlock(&O.lock); }

/* ---------------------------------------------------------------- sesiones guardadas */

static void sess_load(void)
{
	O.ns = 0;
	FILE *f = fopen(OT_FILE, "r");
	if (!f)
		return;
	char l[160];
	while (O.ns < OT_SESS && fgets(l, sizeof l, f)) {
		char a[24], b[40], nm[48] = "";
		unsigned long long w = 0;
		int n = sscanf(l, "%23s %39s %llu %47[^\n]", a, b, &w, nm); // (las de antes: solo «id token»)
		if (n >= 2 && strlen(a) < sizeof O.sid[0] && strlen(b) == 32) {
			util_strlcpy(O.sid[O.ns], a, sizeof O.sid[0]);
			util_strlcpy(O.stok[O.ns], b, sizeof O.stok[0]);
			util_strlcpy(O.sname[O.ns], nm[0] ? nm : "3DS", sizeof O.sname[0]);
			O.swhen[O.ns] = n >= 3 ? (u64)w : 0;
			O.ns++;
		}
	}
	fclose(f);
}

static void sess_save(void)
{
	FILE *f = fopen(OT_FILE, "w");
	if (!f)
		return;
	for (int i = 0; i < O.ns; i++)
		fprintf(f, "%s %s %llu %s\n", O.sid[i], O.stok[i], (unsigned long long)O.swhen[i], O.sname[i]);
	fclose(f);
}

static int sess_find(const char *id)
{
	for (int i = 0; id && id[0] && i < O.ns; i++)
		if (!strcmp(O.sid[i], id))
			return i;
	return -1;
}

static void sess_drop(int i) /* (con el cerrojo) */
{
	for (int j = i; j < O.ns - 1; j++) {
		memcpy(O.sid[j], O.sid[j + 1], sizeof O.sid[0]), memcpy(O.stok[j], O.stok[j + 1], sizeof O.stok[0]);
		memcpy(O.sname[j], O.sname[j + 1], sizeof O.sname[0]), O.swhen[j] = O.swhen[j + 1];
	}
	O.ns--;
}

static void sess_set(const char *id, const char *tok) /* (con el cerrojo) tok vacío: se olvida */
{
	if (!id[0])
		return;
	int i = sess_find(id);
	if (!tok[0]) {
		if (i < 0)
			return;
		sess_drop(i);
	} else {
		if (i < 0) {
			if (O.ns == OT_SESS) // la más vieja se va
				sess_drop(0);
			i = O.ns++;
			util_strlcpy(O.sid[i], id, sizeof O.sid[0]);
		}
		util_strlcpy(O.stok[i], tok, sizeof O.stok[0]);
		util_strlcpy(O.sname[i], O.name[0] ? O.name : "3DS", sizeof O.sname[0]);
		O.swhen[i] = (u64)time(NULL);
	}
	sess_save();
}

int ot_sessions(OtSess *out, int max)
{
	if (!O.ok)
		return 0;
	lock();
	int n = 0;
	for (int i = O.ns - 1; i >= 0 && n < max; i--, n++) { // la más reciente, primero
		util_strlcpy(out[n].id, O.sid[i], sizeof out[n].id);
		util_strlcpy(out[n].name, O.sname[i], sizeof out[n].name);
		out[n].when = O.swhen[i];
	}
	unlock();
	return n;
}

void ot_forget(const char *id)
{
	if (!O.ok)
		return;
	lock();
	sess_set(id, "");
	if (!strcmp(O.id, id) && O.st != OTC_OK)
		O.tok[0] = 0;
	unlock();
}

bool ot_has_session(const char *id)
{
	if (!O.ok)
		return false;
	lock();
	bool r = sess_find(id) >= 0;
	unlock();
	return r;
}

/* ---------------------------------------------------------------- HTTP (con libcurl, como un navegador más) */

typedef struct {
	char *p;
	size_t n, max;
} OMem;

static size_t mem_cb(char *d, size_t s, size_t m, void *u)
{
	OMem *b = u;
	size_t k = s * m;
	if (b->n + k + 1 > b->max)
		return 0;
	char *np = realloc(b->p, b->n + k + 1);
	if (!np)
		return 0;
	b->p = np;
	memcpy(b->p + b->n, d, k);
	b->n += k;
	b->p[b->n] = 0;
	return k;
}

static int stop_cb(void *u, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un)
{
	(void)dt, (void)dn, (void)ut, (void)un;
	return (u && *(volatile bool *)u) || O.quit;
}

/* la cookie de la sesión, de la respuesta de entrar */
static size_t hdr_cb(char *d, size_t s, size_t m, void *u)
{
	size_t k = s * m;
	char *tok = u;
	if (k > 12 && !strncasecmp(d, "Set-Cookie:", 11)) {
		const char *c = strstr(d, "c3d=");
		if (c && c < d + k) {
			c += 4;
			size_t l = 0;
			while (c + l < d + k && l < 32 && c[l] != ';' && c[l] != '\r' && c[l] != '\n')
				l++;
			if (l == 32)
				memcpy(tok, c, 32), tok[32] = 0;
		}
	}
	return k;
}

static void pct(const char *in, char *out, size_t n)
{
	size_t o = 0;
	for (const u8 *s = (const u8 *)in; *s && o + 4 < n; s++) {
		if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr("-_.~/", *s))
			out[o++] = (char)*s;
		else
			o += snprintf(out + o, n - o, "%%%02X", *s);
	}
	out[o] = 0;
}

typedef struct {
	u32 ip;
	int port;
	char tok[33], ua[128];
} Who;

static void who_now(Who *w)
{
	lock();
	w->ip = O.ip, w->port = O.port;
	util_strlcpy(w->tok, O.tok, sizeof w->tok);
	util_strlcpy(w->ua, O.ua, sizeof w->ua);
	unlock();
}

static CURL *ot_curl(const Who *w, const char *what, const char *query, volatile bool *stop)
{
	CURL *c = curl_easy_init();
	if (!c)
		return NULL;
	char url[1400], ck[48];
	struct in_addr ia = {w->ip};
	snprintf(url, sizeof url, "http://%s:%d/api/%s%s%s", inet_ntoa(ia), w->port ? w->port : 80, what, query && query[0] ? "?" : "", query ? query : "");
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_USERAGENT, w->ua);
	if (w->tok[0]) {
		snprintf(ck, sizeof ck, "c3d=%s", w->tok);
		curl_easy_setopt(c, CURLOPT_COOKIE, ck);
	}
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 6L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L); // sin recibir nada en 20 s: ya no responde
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, stop_cb);
	curl_easy_setopt(c, CURLOPT_XFERINFODATA, (void *)stop);
	curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 64L * 1024);
	return c;
}

/* una petición corta con respuesta JSON: el estado HTTP (-1: no responde) y el JSON (o NULL) */
static long ot_json(const Who *w, const char *what, const char *query, const char *post, cJSON **out, char *tok_out)
{
	*out = NULL;
	CURL *c = ot_curl(w, what, query, NULL);
	if (!c)
		return -1;
	OMem m = {NULL, 0, 2 * 1024 * 1024};
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mem_cb);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
	if (post) {
		curl_easy_setopt(c, CURLOPT_POSTFIELDS, post);
		curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)strlen(post));
	}
	if (tok_out) {
		tok_out[0] = 0;
		curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, hdr_cb);
		curl_easy_setopt(c, CURLOPT_HEADERDATA, tok_out);
	}
	long code = -1;
	if (curl_easy_perform(c) == CURLE_OK)
		curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	curl_easy_cleanup(c);
	if (code > 0 && m.p)
		*out = cJSON_Parse(m.p);
	free(m.p);
	return code;
}

static const char *j_err(const cJSON *j)
{
	const cJSON *e = cJSON_GetObjectItemCaseSensitive(j, "error");
	return cJSON_IsString(e) ? e->valuestring : "";
}

/* ---------------------------------------------------------------- el hilo de la red */

static void set_state(int st)
{
	lock();
	if (O.st != st)
		O.st = st, O.rev++;
	unlock();
}

static void got_info(const cJSON *j)
{
	const cJSON *f = cJSON_GetObjectItemCaseSensitive(j, "free"), *t = cJSON_GetObjectItemCaseSensitive(j, "total");
	if (cJSON_IsNumber(f) && cJSON_IsNumber(t)) {
		lock();
		O.free_b = (u64)f->valuedouble, O.total_b = (u64)t->valuedouble, O.has_space = true, O.rev++;
		unlock();
	}
}

static void do_login(void)
{
	Who w;
	who_now(&w);
	char pin[8], key[40], id[17];
	lock();
	util_strlcpy(pin, O.pin, sizeof pin);
	util_strlcpy(key, O.key, sizeof key);
	util_strlcpy(id, O.id, sizeof id);
	O.pin[0] = O.key[0] = 0;
	unlock();
	cJSON *j = NULL;
	long hc;
	if (!pin[0] && !key[0]) { // con la sesión de otra vez
		if (!w.tok[0]) {
			set_state(OTC_NEEDPIN);
			return;
		}
		hc = ot_json(&w, "info", NULL, NULL, &j, NULL);
		if (hc == 200) {
			got_info(j);
			cJSON_Delete(j);
			lock();
			int si = sess_find(id);
			if (si >= 0)
				sess_set(id, O.stok[si]); // (la última vez, ahora)
			O.last_ok = util_ms();
			unlock();
			set_state(OTC_OK);
			return;
		}
		cJSON_Delete(j);
		if (hc < 0) {
			set_state(OTC_FAIL);
			return;
		}
		lock(); // la otra la quitó de sus dispositivos: otra vez con el PIN
		sess_set(id, "");
		O.tok[0] = 0;
		unlock();
		set_state(OTC_NEEDPIN);
		return;
	}
	char body[64], tok[33] = "";
	if (key[0])
		snprintf(body, sizeof body, "k=%s", key);
	else
		snprintf(body, sizeof body, "pin=%s", pin);
	w.tok[0] = 0;
	hc = ot_json(&w, "login", NULL, body, &j, tok);
	int st = OTC_FAIL;
	if (hc == 200 && strlen(tok) == 32) {
		lock();
		util_strlcpy(O.tok, tok, sizeof O.tok);
		sess_set(id, tok);
		O.last_ok = util_ms();
		unlock();
		st = OTC_OK;
	} else if (hc == 403)
		st = OTC_BADPIN;
	else if (hc == 429)
		st = OTC_LOCKED;
	cJSON_Delete(j);
	if (st == OTC_OK) { // cuánto le queda libre
		who_now(&w);
		if (ot_json(&w, "info", NULL, NULL, &j, NULL) == 200)
			got_info(j);
		cJSON_Delete(j);
	}
	set_state(st);
}

static int ls_cmp(const void *a, const void *b)
{
	const FsxEntry *x = a, *y = b;
	if (x->dir != y->dir)
		return x->dir ? -1 : 1;
	return strcasecmp(x->name, y->name);
}

/* una carpeta suya: las entradas (o -1 si no responde, -2 si no existe) */
static int list_dir(const Who *w, const char *path, FsxEntry *out, int max)
{
	char q[700], ep[600];
	pct(path, ep, sizeof ep);
	snprintf(q, sizeof q, "p=%s&fast=1", ep);
	cJSON *j = NULL;
	long hc = ot_json(w, "list", q, NULL, &j, NULL);
	if (hc < 0) {
		cJSON_Delete(j);
		return -1;
	}
	if (hc != 200 || !j) {
		cJSON_Delete(j);
		return -2;
	}
	int n = 0;
	const cJSON *it = cJSON_GetObjectItemCaseSensitive(j, "items"), *e;
	cJSON_ArrayForEach(e, it)
	{
		if (n >= max)
			break;
		const cJSON *nm = cJSON_GetObjectItemCaseSensitive(e, "n"), *d = cJSON_GetObjectItemCaseSensitive(e, "d"),
		            *s = cJSON_GetObjectItemCaseSensitive(e, "s");
		if (!cJSON_IsString(nm) || strlen(nm->valuestring) >= sizeof out[0].name || strchr(nm->valuestring, '/'))
			continue;
		util_strlcpy(out[n].name, nm->valuestring, sizeof out[n].name);
		out[n].dir = cJSON_IsNumber(d) && d->valueint;
		out[n].size = cJSON_IsNumber(s) ? (u64)s->valuedouble : 0;
		out[n].mtime = 0;
		n++;
	}
	cJSON_Delete(j);
	return n;
}

static void do_list(const char *path)
{
	Who w;
	who_now(&w);
	FsxEntry *buf = malloc(sizeof(FsxEntry) * OT_LS);
	if (!buf)
		return;
	int n = list_dir(&w, path, buf, OT_LS);
	if (n > 0)
		qsort(buf, n, sizeof *buf, ls_cmp);
	lock();
	bool cur = !strcmp(O.want_path, path) || !O.want_list; // (si mientras tanto se pidió otra, esta ya no vale)
	if (cur) {
		free(O.ls);
		O.ls = n >= 0 ? buf : NULL;
		O.nls = n > 0 ? n : 0;
		util_strlcpy(O.path, path, sizeof O.path);
		O.loading = false;
		O.lfail = n < 0 && n != -1;
		O.rev++;
		buf = NULL;
		if (n >= 0)
			O.last_ok = util_ms();
	}
	unlock();
	free(buf);
	if (n == -1)
		set_state(OTC_LOST);
}

static void do_ping(void)
{
	Who w;
	who_now(&w);
	cJSON *j = NULL;
	long hc = ot_json(&w, "info", NULL, NULL, &j, NULL);
	if (hc == 200)
		got_info(j);
	cJSON_Delete(j);
	lock();
	O.pinging = false;
	if (hc > 0)
		O.last_ok = util_ms();
	unlock();
	if (hc < 0)
		set_state(OTC_LOST);
	else if (hc == 401)
		set_state(OTC_NEEDPIN);
}

static void net_thread(void *arg)
{
	(void)arg;
	while (!O.quit) {
		LightEvent_Wait(&O.ev);
		while (!O.quit) {
			lock();
			bool lg = O.want_login, ls = O.want_list && !lg, pg = O.want_ping && !lg && !ls;
			char p[256];
			util_strlcpy(p, O.want_path, sizeof p);
			if (lg)
				O.want_login = false;
			else if (ls)
				O.want_list = false;
			else if (pg)
				O.want_ping = false;
			unlock();
			if (lg)
				do_login();
			else if (ls)
				do_list(p);
			else if (pg)
				do_ping();
			else
				break;
		}
	}
}

void ot_init(void)
{
	if (O.ok)
		return;
	LightLock_Init(&O.lock);
	LightEvent_Init(&O.ev, RESET_ONESHOT);
	sess_load();
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	O.thr = threadCreate(net_thread, NULL, 32 * 1024, prio + 1, -2, false);
	O.ok = O.thr != NULL;
	strcpy(O.path, "/");
}

void ot_exit(void)
{
	if (!O.ok)
		return;
	O.quit = true;
	O.cancel = true;
	LightEvent_Signal(&O.ev);
	threadJoin(O.thr, 5000000000ull);
	threadFree(O.thr);
	if (O.xthr) {
		threadJoin(O.xthr, 5000000000ull);
		threadFree(O.xthr);
	}
	free(O.ls);
	free(O.jf);
	free(O.jtop);
	O.ok = false;
}

void ot_connect(u32 ip, int port, const char *id, const char *name, const char *pin, const char *key)
{
	if (!O.ok)
		return;
	lock();
	u32 prev_ip = O.ip;
	O.ip = ip, O.port = port;
	util_strlcpy(O.id, id ? id : "", sizeof O.id);
	util_strlcpy(O.name, name && name[0] ? name : "3DS", sizeof O.name);
	util_strlcpy(O.pin, pin ? pin : "", sizeof O.pin);
	util_strlcpy(O.key, key ? key : "", sizeof O.key);
	int s = sess_find(O.id);
	if (s >= 0)
		util_strlcpy(O.tok, O.stok[s], sizeof O.tok);
	else if (!(ip == prev_ip && O.tok[0])) // (por QR, sin su id: la de esta vez sirve para reintentar)
		O.tok[0] = 0;
	// así la ve la otra en sus dispositivos: una 3DS, con su nombre
	snprintf(O.ua, sizeof O.ua, "i3DS-Console/" APP_VERSION " (console=%s)", share_my_name());
	O.st = OTC_JOIN;
	O.has_space = false;
	free(O.ls);
	O.ls = NULL, O.nls = 0, O.loading = true, O.lfail = false;
	strcpy(O.path, "/");
	strcpy(O.want_path, "/");
	O.want_login = true, O.want_list = false, O.want_ping = false, O.pinging = false;
	O.rev++;
	unlock();
	LightEvent_Signal(&O.ev);
}

void ot_disconnect(void)
{
	if (!O.ok)
		return;
	lock();
	O.st = OTC_NONE;
	O.want_login = O.want_list = O.want_ping = false;
	O.cancel = O.busy; // (lo que esté en marcha, se para)
	O.rev++;
	unlock();
}

int ot_state(void)
{
	if (!O.ok)
		return OTC_NONE;
	lock();
	int s = O.st;
	unlock();
	return s;
}

const char *ot_name(void) { return O.name; }
u32 ot_ip(void) { return O.ip; }

bool ot_space(u64 *free_b, u64 *total_b)
{
	lock();
	bool r = O.has_space;
	*free_b = O.free_b, *total_b = O.total_b;
	unlock();
	return r;
}

void ot_tick(void)
{
	if (!O.ok)
		return;
	lock();
	bool go = O.st == OTC_OK && !O.pinging && util_ms() - O.last_ok > OT_PING;
	if (go)
		O.want_ping = O.pinging = true;
	unlock();
	if (go)
		LightEvent_Signal(&O.ev);
}

void ot_list(const char *path)
{
	if (!O.ok)
		return;
	lock();
	util_strlcpy(O.want_path, path, sizeof O.want_path);
	O.want_list = true;
	O.loading = true;
	if (O.st == OTC_LOST)
		O.st = OTC_OK; // (reintentar)
	O.rev++;
	unlock();
	LightEvent_Signal(&O.ev);
}

int ot_listing(FsxEntry *out, int max, char *path, size_t pn, bool *loading, bool *failed)
{
	if (!O.ok)
		return 0;
	lock();
	int n = O.nls < max ? O.nls : max;
	if (n && O.ls)
		memcpy(out, O.ls, n * sizeof *out);
	util_strlcpy(path, O.path, pn);
	*loading = O.loading;
	*failed = O.lfail;
	unlock();
	return n;
}

u32 ot_rev(void)
{
	if (!O.ok)
		return 0;
	lock();
	u32 r = O.rev;
	unlock();
	return r;
}

/* ---------------------------------------------------------------- traer y enviar */

static void x_set(int st)
{
	lock();
	O.x.st = st;
	O.rev++;
	unlock();
}

/* (trayendo) lo de dentro de una carpeta suya, recorrido entero */
static bool walk_remote(const Who *w, const char *dir, const char *rel, FsxEntry *buf, int *n)
{
	if (*n >= OT_FILES || O.cancel)
		return *n < OT_FILES;
	OtFile *f = &O.jf[(*n)++]; // la carpeta misma (para crearla aunque esté vacía)
	util_strlcpy(f->rpath, dir, sizeof f->rpath);
	util_strlcpy(f->rel, rel, sizeof f->rel);
	f->size = 0, f->dir = true;
	int k = list_dir(w, dir, buf, OT_LS);
	if (k < 0)
		return false;
	FsxEntry *mine = malloc(sizeof(FsxEntry) * (k ? k : 1));
	if (!mine)
		return false;
	memcpy(mine, buf, sizeof(FsxEntry) * k);
	bool ok = true;
	for (int i = 0; i < k && ok; i++) {
		char p[300], r[300];
		if (snprintf(p, sizeof p, "%s/%s", dir, mine[i].name) >= (int)sizeof p || snprintf(r, sizeof r, "%s/%s", rel, mine[i].name) >= (int)sizeof r)
			continue; // (demasiado larga)
		if (mine[i].dir)
			ok = walk_remote(w, p, r, buf, n);
		else if (*n < OT_FILES) {
			OtFile *g = &O.jf[(*n)++];
			util_strlcpy(g->rpath, p, sizeof g->rpath);
			util_strlcpy(g->rel, r, sizeof g->rel);
			g->size = mine[i].size, g->dir = false;
		} else
			ok = false;
	}
	free(mine);
	return ok;
}

/* (enviando) lo de dentro de una carpeta de aquí */
typedef struct {
	const char *dir, *rel;
	FsxEntry *e;
	int n, max;
} LWalk;
static bool lw_cb(const FsxEntry *e, void *u)
{
	LWalk *w = u;
	if (w->n >= w->max)
		return false;
	w->e[w->n++] = *e;
	return true;
}

static bool walk_local(const char *dir, const char *rel, int *n)
{
	if (*n >= OT_FILES || O.cancel)
		return *n < OT_FILES;
	OtFile *f = &O.jf[(*n)++];
	util_strlcpy(f->rpath, dir, sizeof f->rpath);
	util_strlcpy(f->rel, rel, sizeof f->rel);
	f->size = 0, f->dir = true;
	LWalk w = {dir, rel, malloc(sizeof(FsxEntry) * 400), 0, 400};
	if (!w.e)
		return false;
	if (fsx_list(dir, false, lw_cb, &w) < 0) {
		free(w.e);
		return false;
	}
	bool ok = true;
	for (int i = 0; i < w.n && ok; i++) {
		char p[300], r[300];
		if (snprintf(p, sizeof p, "%s/%s", dir, w.e[i].name) >= (int)sizeof p || snprintf(r, sizeof r, "%s/%s", rel, w.e[i].name) >= (int)sizeof r)
			continue;
		if (!w.e[i].dir && !strncmp(w.e[i].name, ".c3d_", 5)) // (temporales de algo a medias)
			continue;
		if (w.e[i].dir)
			ok = walk_local(p, r, n);
		else if (*n < OT_FILES) {
			OtFile *g = &O.jf[(*n)++];
			util_strlcpy(g->rpath, p, sizeof g->rpath);
			util_strlcpy(g->rel, r, sizeof g->rel);
			g->size = w.e[i].size, g->dir = false;
		} else
			ok = false;
	}
	free(w.e);
	return ok;
}

/* el nombre de lo de arriba en el destino: si ya hay uno igual, «nombre (2)» */
static void uniq_top(const char *top, bool dir, char *out, size_t n, const FsxEntry *there, int nthere, bool local)
{
	const char *dot = dir ? NULL : strrchr(top, '.');
	int base = dot && dot != top ? (int)(dot - top) : (int)strlen(top);
	for (int k = 1; k < 1000; k++) {
		if (k == 1)
			util_strlcpy(out, top, n);
		else
			snprintf(out, n, "%.*s (%d)%s", base, top, k, top + base);
		bool used = false;
		if (local) {
			char p[300];
			bool d;
			u64 sz;
			snprintf(p, sizeof p, OT_RECV_DIR "/%s", out);
			used = fsx_stat(p, &d, &sz) == 0;
		} else
			for (int i = 0; i < nthere && !used; i++)
				used = !strcasecmp(there[i].name, out);
		if (!used)
			return;
	}
}

/* lo que va pasando, también en Actividad (como lo que llega del móvil o el PC): en curso con su barra y, al acabar,
 * en el historial. Antes solo se veía en esta pantalla */
static int act_xid;
static u64 act_t;
static void act_sync(bool force)
{
	if (!act_xid)
		return;
	u64 now = util_ms();
	if (!force && now - act_t < 300)
		return;
	act_t = now;
	lock();
	u64 done = O.x.done, total = O.x.total;
	unlock();
	state_lock();
	Xfer *x = xfer_get(act_xid);
	if (x)
		x->total = total;
	xfer_progress(act_xid, done);
	state_unlock();
}

typedef struct {
	FILE *fp;
	u64 got;
} WCtx;
static size_t wr_cb(char *d, size_t s, size_t m, void *u)
{
	WCtx *w = u;
	size_t k = s * m;
	if (fwrite(d, 1, k, w->fp) != k)
		return 0;
	w->got += k;
	lock();
	O.x.done += k;
	unlock();
	act_sync(false);
	return k;
}

static size_t rd_cb(char *d, size_t s, size_t m, void *u)
{
	FILE *fp = u;
	size_t k = fread(d, 1, s * m, fp);
	lock();
	O.x.done += k;
	unlock();
	act_sync(false);
	return k;
}

static const char *base_of(const char *p)
{
	const char *b = strrchr(p, '/');
	return b ? b + 1 : p;
}

static void pull_run(void)
{
	Who w;
	who_now(&w);
	int n = O.jn, st = OTX_FAIL, ntop = 0;
	// lo de dentro de las carpetas
	FsxEntry *buf = malloc(sizeof(FsxEntry) * OT_LS);
	OtFile *top = malloc(sizeof(OtFile) * (n ? n : 1));
	bool good = buf && top;
	if (good)
		memcpy(top, O.jf, sizeof(OtFile) * n);
	int k = 0;
	for (int i = 0; good && i < n && !O.cancel; i++) {
		if (top[i].dir)
			good = walk_remote(&w, top[i].rpath, top[i].rel, buf, &k);
		else if (k < OT_FILES)
			O.jf[k++] = top[i];
	}
	free(buf);
	free(top);
	if (!good && !O.cancel) { // (si no se pudo listar algo: ¿sigue ahí?)
		Who w2;
		who_now(&w2);
		cJSON *j = NULL;
		long hc = ot_json(&w2, "ping", NULL, NULL, &j, NULL);
		cJSON_Delete(j);
		st = hc < 0 ? OTX_LOST : OTX_FAIL;
	}
	u64 need = 0;
	int nf = 0;
	for (int i = 0; i < k; i++)
		need += O.jf[i].size, nf += !O.jf[i].dir;
	u64 fr = 0, tot = 0;
	if (good && fsx_space(&fr, &tot) && need + 1024 * 1024 > fr)
		st = OTX_NOSPACE, good = false;
	lock();
	O.x.files = nf, O.x.total = need, O.x.st = good ? OTX_RUN : O.x.st, O.rev++;
	unlock();
	fsx_mkdirs(OT_RECV_DIR);
	int done = 0;
	for (int i = 0; good && i < k && !O.cancel; i++) {
		OtFile *f = &O.jf[i];
		// lo de arriba, con otro nombre si ya hay uno igual
		size_t tl = strcspn(f->rel, "/");
		char tp[128], ut[128];
		snprintf(tp, sizeof tp, "%.*s", (int)(tl < sizeof tp ? tl : sizeof tp - 1), f->rel);
		int t = 0;
		while (t < ntop && strcmp(O.jtop[t][0], tp))
			t++;
		if (t == ntop) {
			uniq_top(tp, f->dir && !f->rel[tl], ut, sizeof ut, NULL, 0, true);
			util_strlcpy(O.jtop[t][0], tp, sizeof O.jtop[t][0]);
			util_strlcpy(O.jtop[t][1], ut, sizeof O.jtop[t][1]);
			ntop++;
		}
		char dst[420];
		snprintf(dst, sizeof dst, OT_RECV_DIR "/%s%s", O.jtop[t][1], f->rel + tl);
		if (f->dir) {
			fsx_mkdirs(dst);
			continue;
		}
		char dir[420];
		util_strlcpy(dir, dst, sizeof dir);
		char *sl = strrchr(dir, '/');
		if (sl)
			*sl = 0;
		fsx_mkdirs(dir);
		lock();
		O.x.cur = done;
		util_strlcpy(O.x.name, base_of(f->rel), sizeof O.x.name);
		O.rev++;
		unlock();
		char sp[440], q[700], ep[600];
		snprintf(sp, sizeof sp, "sdmc:%s", dst);
		WCtx wc = {fopen(sp, "wb"), 0};
		if (!wc.fp) {
			good = false;
			break;
		}
		pct(f->rpath, ep, sizeof ep);
		snprintf(q, sizeof q, "p=%s", ep);
		CURL *c = ot_curl(&w, "file", q, &O.cancel);
		long hc = -1;
		CURLcode r = CURLE_FAILED_INIT;
		if (c) {
			curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, wr_cb);
			curl_easy_setopt(c, CURLOPT_WRITEDATA, &wc);
			r = curl_easy_perform(c);
			if (r == CURLE_OK)
				curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &hc);
			curl_easy_cleanup(c);
		}
		bool fok = fclose(wc.fp) == 0;
		if (r != CURLE_OK || hc != 200 || !fok || wc.got != f->size) {
			remove(sp); // (a medias no sirve)
			lock();
			O.x.done -= wc.got;
			unlock();
			if (!O.cancel)
				st = r == CURLE_OK || r == CURLE_WRITE_ERROR ? OTX_FAIL : OTX_LOST;
			good = false;
			break;
		}
		done++;
	}
	if (good && !O.cancel)
		st = OTX_DONE;
	else if (O.cancel)
		st = OTX_CANCELED;
	lock();
	if (ntop == 1)
		snprintf(O.x.where, sizeof O.x.where, OT_RECV_DIR "/%s", O.jtop[0][1]);
	else
		util_strlcpy(O.x.where, OT_RECV_DIR, sizeof O.x.where);
	O.x.cur = done;
	O.last_ok = util_ms();
	unlock();
	x_set(st);
	if (st == OTX_LOST)
		set_state(OTC_LOST);
}

static void push_run(void)
{
	Who w;
	who_now(&w);
	int n = O.jn, st = OTX_FAIL, ntop = 0;
	OtFile *top = malloc(sizeof(OtFile) * (n ? n : 1));
	bool good = top != NULL;
	if (good)
		memcpy(top, O.jf, sizeof(OtFile) * n);
	int k = 0;
	for (int i = 0; good && i < n && !O.cancel; i++) {
		if (top[i].dir)
			good = walk_local(top[i].rpath, top[i].rel, &k);
		else if (k < OT_FILES)
			O.jf[k++] = top[i];
	}
	free(top);
	// lo que ya hay en su carpeta (para no pisar nada)
	FsxEntry *there = malloc(sizeof(FsxEntry) * OT_LS);
	int nthere = there ? list_dir(&w, O.jdir, there, OT_LS) : -2;
	if (nthere == -1)
		st = OTX_LOST, good = false;
	else if (nthere < 0)
		nthere = 0;
	u64 need = 0;
	int nf = 0;
	for (int i = 0; i < k; i++)
		need += O.jf[i].size, nf += !O.jf[i].dir;
	lock();
	bool has = O.has_space;
	u64 fr = O.free_b;
	unlock();
	if (good && has && need + 1024 * 1024 > fr)
		st = OTX_NOSPACE, good = false;
	lock();
	O.x.files = nf, O.x.total = need, O.x.st = good ? OTX_RUN : O.x.st, O.rev++;
	unlock();
	int done = 0;
	for (int i = 0; good && i < k && !O.cancel; i++) {
		OtFile *f = &O.jf[i];
		size_t tl = strcspn(f->rel, "/");
		char tp[128], ut[128];
		snprintf(tp, sizeof tp, "%.*s", (int)(tl < sizeof tp ? tl : sizeof tp - 1), f->rel);
		int t = 0;
		while (t < ntop && strcmp(O.jtop[t][0], tp))
			t++;
		if (t == ntop) {
			uniq_top(tp, f->dir && !f->rel[tl], ut, sizeof ut, there, nthere, false);
			util_strlcpy(O.jtop[t][0], tp, sizeof O.jtop[t][0]);
			util_strlcpy(O.jtop[t][1], ut, sizeof O.jtop[t][1]);
			ntop++;
		}
		char dst[700], q[1300], ep[1200];
		snprintf(dst, sizeof dst, "%s%s%s%s", O.jdir, strcmp(O.jdir, "/") ? "/" : "", O.jtop[t][1], f->rel + tl);
		pct(dst, ep, sizeof ep);
		long hc = -1;
		CURLcode r = CURLE_FAILED_INIT;
		cJSON *j = NULL;
		if (f->dir) { // una carpeta: se crea (si ya está, vale)
			snprintf(q, sizeof q, "p=%s", ep);
			hc = ot_json(&w, "mkdir", q, "x=1", &j, NULL);
			r = hc < 0 ? CURLE_COULDNT_CONNECT : CURLE_OK;
			if (hc == 409)
				hc = 200;
		} else {
			lock();
			O.x.cur = done;
			util_strlcpy(O.x.name, base_of(f->rel), sizeof O.x.name);
			O.rev++;
			unlock();
			char sp[320];
			snprintf(sp, sizeof sp, "sdmc:%s", f->rpath);
			FILE *fp = fopen(sp, "rb");
			if (!fp) {
				good = false;
				break;
			}
			snprintf(q, sizeof q, "p=%s&mk=1", ep);
			CURL *c = ot_curl(&w, "upload", q, &O.cancel);
			OMem m = {NULL, 0, 64 * 1024};
			u64 before = O.x.done;
			if (c) {
				curl_easy_setopt(c, CURLOPT_UPLOAD, 1L);
				curl_easy_setopt(c, CURLOPT_READFUNCTION, rd_cb);
				curl_easy_setopt(c, CURLOPT_READDATA, fp);
				curl_easy_setopt(c, CURLOPT_INFILESIZE_LARGE, (curl_off_t)f->size);
				curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mem_cb);
				curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
				r = curl_easy_perform(c);
				if (r == CURLE_OK)
					curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &hc);
				curl_easy_cleanup(c);
			}
			fclose(fp);
			if (m.p)
				j = cJSON_Parse(m.p);
			free(m.p);
			if (hc != 200) {
				lock();
				O.x.done = before;
				unlock();
			}
		}
		if (r != CURLE_OK || hc != 200) {
			const char *e = j_err(j);
			if (O.cancel)
				st = OTX_CANCELED;
			else if (r != CURLE_OK)
				st = OTX_LOST;
			else if (hc == 507)
				st = OTX_NOSPACE;
			else if (hc == 403 && (!strcmp(e, "readonly") || !strcmp(e, "protected") || !strcmp(e, "system")))
				st = OTX_DENIED;
			cJSON_Delete(j);
			good = false;
			break;
		}
		cJSON_Delete(j);
		if (!f->dir)
			done++;
	}
	free(there);
	if (good && !O.cancel)
		st = OTX_DONE;
	else if (O.cancel)
		st = OTX_CANCELED;
	lock();
	if (ntop == 1)
		snprintf(O.x.where, sizeof O.x.where, "%s%s%s", O.jdir, strcmp(O.jdir, "/") ? "/" : "", O.jtop[0][1]);
	else
		util_strlcpy(O.x.where, O.jdir, sizeof O.x.where);
	O.x.cur = done;
	O.last_ok = util_ms();
	// la carpeta que se ve, otra vez (con lo nuevo) y lo que le queda libre
	if (!strcmp(O.path, O.jdir)) {
		util_strlcpy(O.want_path, O.jdir, sizeof O.want_path);
		O.want_list = true;
	}
	O.want_ping = true;
	unlock();
	LightEvent_Signal(&O.ev);
	x_set(st);
	if (st == OTX_LOST)
		set_state(OTC_LOST);
}

static void xfer_thread(void *arg)
{
	bool push = arg != NULL;
	char what[96], who[48];
	lock();
	if (O.x.count > 1)
		snprintf(what, sizeof what, "%s +%d", O.x.first, O.x.count - 1);
	else
		util_strlcpy(what, O.x.first, sizeof what);
	util_strlcpy(who, O.name, sizeof who);
	unlock();
	// (enviar desde aquí es, para esta consola, como cuando el móvil se lleva algo; traer, como cuando le sube algo)
	state_lock();
	act_xid = xfer_begin(push ? XF_DOWNLOAD : XF_UPLOAD, what, who, 0);
	state_unlock();
	act_t = 0;
	if (push)
		push_run();
	else
		pull_run();
	act_sync(true);
	lock();
	int st = O.x.st;
	u64 total = O.x.total;
	char where[sizeof O.x.where];
	util_strlcpy(where, O.x.where, sizeof where);
	unlock();
	state_lock();
	xfer_end(act_xid, st == OTX_DONE ? XS_DONE : st == OTX_CANCELED ? XS_CANCELED : XS_FAILED);
	if (st == OTX_DONE) {
		event_add(push ? EV_DOWNLOAD : EV_UPLOAD, what, who, total);
		if (!push)
			event_set_path(where);
	}
	else if (st != OTX_CANCELED)
		event_add(EV_UPLOAD_FAIL, what, who, total);
	state_unlock();
	act_xid = 0;
	lock();
	O.busy = false;
	O.cancel = false;
	unlock();
}

static bool start(const char *const *paths, const bool *dirs, const u64 *sizes, int n, bool push, const char *rdir)
{
	if (!O.ok || n <= 0)
		return false;
	lock();
	bool busy = O.busy, conn = O.st == OTC_OK;
	unlock();
	if (busy || !conn)
		return false;
	if (O.xthr) {
		threadJoin(O.xthr, 5000000000ull);
		threadFree(O.xthr);
		O.xthr = NULL;
	}
	if (!O.jf && !(O.jf = malloc(sizeof(OtFile) * OT_FILES)))
		return false;
	if (!O.jtop && !(O.jtop = malloc(sizeof(*O.jtop) * OT_FILES)))
		return false;
	int k = 0;
	for (int i = 0; i < n && k < OT_FILES; i++) {
		OtFile *f = &O.jf[k];
		if (strlen(paths[i]) >= sizeof f->rpath)
			continue;
		util_strlcpy(f->rpath, paths[i], sizeof f->rpath);
		util_strlcpy(f->rel, base_of(paths[i]), sizeof f->rel);
		f->dir = dirs[i];
		f->size = 0;
		if (!f->dir) {
			if (push) {
				bool d;
				fsx_stat(paths[i], &d, &f->size);
			} else
				f->size = sizes ? sizes[i] : 0; // (lo que dijo su lista)
		}
		k++;
	}
	if (!k)
		return false;
	O.jn = k;
	util_strlcpy(O.jdir, rdir ? rdir : "/", sizeof O.jdir);
	lock();
	u32 rev = O.x.rev + 1;
	memset(&O.x, 0, sizeof O.x);
	O.x.rev = rev, O.x.st = OTX_PREP, O.x.push = push, O.x.count = k;
	util_strlcpy(O.x.first, base_of(paths[0]), sizeof O.x.first);
	O.busy = true, O.cancel = false;
	O.rev++;
	unlock();
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	O.xthr = threadCreate(xfer_thread, push ? (void *)1 : NULL, 32 * 1024, prio + 2, -2, false);
	if (!O.xthr) {
		lock();
		O.busy = false, O.x.st = OTX_FAIL, O.rev++;
		unlock();
		return false;
	}
	return true;
}

bool ot_pull(const char *const *paths, const bool *dirs, const u64 *sizes, int n)
{
	return start(paths, dirs, sizes, n, false, NULL);
}

bool ot_push(const char *const *paths, const bool *dirs, int n, const char *rdir)
{
	return start(paths, dirs, NULL, n, true, rdir);
}

void ot_xfer(OtXfer *out)
{
	if (!O.ok) {
		memset(out, 0, sizeof *out);
		return;
	}
	lock();
	*out = O.x;
	unlock();
}

void ot_cancel(void)
{
	lock();
	if (O.busy)
		O.cancel = true;
	unlock();
}

void ot_clear(void)
{
	lock();
	if (!O.busy && O.x.st != OTX_NONE)
		O.x.st = OTX_NONE, O.rev++;
	unlock();
}
