/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
/* La tienda. La lista vive en GitHub (STORE_URL), así se cambia sin sacar versión:
 *
 *   { "apps": [ { "repo": "venomshine/RadioNeon", "seccion": "mias", "nombre": "RadioNeon",
 *                 "descripcion": "…", "autor": "VENOMSHiNE", "idiomas": "ES · EN · JA",
 *                 "color": "#ff2d55", "color2": "#1c1c1e", "title_id": "000400000XXXXX00",
 *                 "icono": "https://…/icono.png", "capturas": ["https://…/1.png"] } ] }
 *
 * «descripcion» puede ser un texto o uno por idioma: {"es": "…", "en": "…", "ja": "…"}.
 * Solo «repo» hace falta. De cada app se lee su última release (versión, fecha, notas y el
 * primer .cia). La lista, los iconos, las capturas y las releases van dentro de la app
 * (romfs/tienda, de tools/bundle_store.py): la tienda sale al momento, sin red. Por la red solo
 * se renueva por detrás (versiones nuevas), y lo leído se guarda en la SD. */
#include "store.h"
#include "cJSON.h"
#include "dl.h"
#include "fsx.h"
#include "i18n.h"
#include "titles.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <sys/stat.h>

#ifndef STORE_URL
#define STORE_URL "https://raw.githubusercontent.com/venomshine/i3DS/main/tienda.json"
#endif
#define ST_DIR    APP_DIR "/tienda"
#define ST_CACHE  ST_DIR "/tienda.json"
#define ST_IMGDIR ST_DIR "/img"
#define ST_BUNDLE "romfs:/tienda/tienda.json" /* la que va dentro de la app */
#define ST_BIMG   "romfs:/tienda/img"
#define MAX_JSON  (512 * 1024)
#define MAX_IMG   (2 * 1024 * 1024)
#define FRESH_S   (30 * 60)

enum { CMD_NONE, CMD_LOAD, CMD_FORCE, CMD_TIDS, CMD_CACHE, CMD_QUIT };

static struct {
	LightLock lock;
	Thread thr;
	LightEvent ev;
	volatile int cmd;
	StInfo i;
	StApp a[ST_MAX];
	u64 when;   /* cuándo se leyó de la red (unix) */
	bool tried; /* ya se leyó la copia de la SD */
} S;

static StApp W[ST_MAX]; /* la que se está armando (en el hilo) */
static StApp B[ST_MAX]; /* la que va dentro de la app */
static int nb;
static u64 b_when;

/* ---------- red ---------- */

typedef struct {
	u8 *p;
	size_t n, cap, max;
} Mem;

static size_t write_cb(char *d, size_t sz, size_t nm, void *u)
{
	Mem *m = u;
	size_t n = sz * nm;
	if (m->n + n + 1 > m->max)
		return 0;
	if (m->n + n + 1 > m->cap) {
		size_t nc = m->cap ? m->cap * 2 : 16 * 1024;
		while (nc < m->n + n + 1)
			nc *= 2;
		u8 *np = realloc(m->p, nc);
		if (!np)
			return 0;
		m->p = np;
		m->cap = nc;
	}
	memcpy(m->p + m->n, d, n);
	m->n += n;
	m->p[m->n] = 0;
	return n;
}

static const char *http_get(const char *url, Mem *m, bool gh)
{
	long code = 0;
	const char *acc = gh ? "application/vnd.github+json" : NULL;
	int r = dl_fetch(url, acc, write_cb, NULL, m, &code);
	if (r == DLF_NOCONN) {
		m->n = 0;
		r = dl_fetch_curl(url, acc, write_cb, m, &code);
	}
	util_log("tienda: GET %s -> %d, HTTP %ld, %u bytes", url, r, code, (unsigned)m->n);
	if (r != DLF_OK)
		return m->n + 1 >= m->max ? "too_big" : util_ip() ? "net" : "offline";
	if (code == 404)
		return "not_found";
	if (code == 403 || code == 429)
		return "rate";
	if (code != 200)
		return "http";
	return NULL;
}

/* ---------- lectura ---------- */

static const char *js(const cJSON *o, const char *k)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
}

/* «descripcion»: un texto, o uno por idioma ({"es": "…", "en": "…", "ja": "…"}) */
static void read_desc_field(const cJSON *o, StApp *a)
{
	static const char *K[3] = {"es", "en", "ja"};
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, "descripcion");
	for (int l = 0; l < 3; l++)
		util_strlcpy(a->desc[l], cJSON_IsString(v) ? v->valuestring : js(v, K[l]), sizeof a->desc[l]);
}

static u32 hexcol(const char *s, u32 def)
{
	if (*s == '#')
		s++;
	if (strlen(s) != 6)
		return def;
	char *e;
	unsigned long v = strtoul(s, &e, 16);
	return *e ? def : (u32)v;
}

/* el color de una app sin color propio: uno de la paleta, según su nombre */
static u32 auto_col(const char *s)
{
	static const u32 P[] = {0x007AFF, 0xFF2D55, 0x34C759, 0xFF9500, 0x5856D6, 0xAF52DE, 0x0E7C86, 0xFF3B30};
	u32 h = 2166136261u;
	while (*s)
		h = (h ^ (u8)*s++) * 16777619u;
	return P[h % (sizeof P / sizeof *P)];
}

/* lo oscurece un poco: el otro extremo del degradado */
static u32 darker(u32 c)
{
	u32 r = (c >> 16 & 0xFF) * 55 / 100, g = (c >> 8 & 0xFF) * 55 / 100, b = (c & 0xFF) * 55 / 100;
	return r << 16 | g << 8 | b;
}

static void img_path(const char *url, char *out, size_t n)
{
	u64 h = 1469598103934665603ull;
	for (const char *p = url; *p; p++)
		h = (h ^ (u8)*p) * 1099511628211ull;
	snprintf(out, n, ST_IMGDIR "/%016llx", (unsigned long long)h);
}

static bool exists(const char *p)
{
	struct stat st;
	return !stat(p, &st) && st.st_size > 0;
}

/* baja una imagen a la SD (si no estaba) y deja su ruta en out; vacía si no se pudo */
static void fetch_img(const char *url, char *out, size_t n)
{
	out[0] = 0;
	if (strncmp(url, "https://", 8))
		return;
	char p[256];
	img_path(url, p, sizeof p);
	char b[64];
	snprintf(b, sizeof b, ST_BIMG "%s.png", strrchr(p, '/')); // (la que va dentro de la app, con el mismo nombre)
	if (exists(b)) {
		util_strlcpy(out, b, n);
		return;
	}
	if (!exists(p)) {
		Mem m = {.max = MAX_IMG};
		if (http_get(url, &m, false) || !m.n) {
			free(m.p);
			return;
		}
		char tmp[264];
		snprintf(tmp, sizeof tmp, "%s.part", p);
		FILE *f = fopen(tmp, "wb");
		bool ok = f && fwrite(m.p, 1, m.n, f) == m.n;
		if (f)
			fclose(f);
		free(m.p);
		if (!ok || rename(tmp, p)) {
			remove(tmp);
			return;
		}
	}
	util_strlcpy(out, p, n);
}

/* la última release de una app: versión, fecha, notas y su .cia */
static void read_release(StApp *a)
{
	char url[160];
	snprintf(url, sizeof url, "https://api.github.com/repos/%s/releases/latest", a->repo);
	Mem m = {.max = MAX_JSON};
	if (http_get(url, &m, true)) {
		free(m.p);
		return;
	}
	cJSON *r = cJSON_Parse((const char *)m.p);
	free(m.p);
	if (!r)
		return;
	const char *tag = js(r, "tag_name");
	util_strlcpy(a->ver, tag[0] == 'v' || tag[0] == 'V' ? tag + 1 : tag, sizeof a->ver);
	snprintf(a->date, sizeof a->date, "%.10s", js(r, "published_at"));
	util_strlcpy(a->notes, js(r, "body"), sizeof a->notes);
	const cJSON *x, *as = cJSON_GetObjectItemCaseSensitive(r, "assets");
	cJSON_ArrayForEach(x, as)
	{
		const char *nm = js(x, "name"), *u = js(x, "browser_download_url");
		size_t l = strlen(nm);
		if (l > 4 && !strcasecmp(nm + l - 4, ".cia") && u[0]) {
			util_strlcpy(a->cia, u, sizeof a->cia);
			const cJSON *sz = cJSON_GetObjectItemCaseSensitive(x, "size");
			a->size = cJSON_IsNumber(sz) ? (u64)sz->valuedouble : 0;
			break;
		}
	}
	a->rel = true;
	cJSON_Delete(r);
}

/* la descripción de GitHub, para una app que no trae la suya en la lista */
static void read_desc(StApp *a)
{
	char url[160];
	snprintf(url, sizeof url, "https://api.github.com/repos/%s", a->repo);
	Mem m = {.max = MAX_JSON};
	if (!http_get(url, &m, true)) {
		cJSON *r = cJSON_Parse((const char *)m.p);
		util_strlcpy(a->desc[0], js(r, "description"), sizeof a->desc[0]);
		cJSON_Delete(r);
	}
	free(m.p);
}

/* una entrada de la lista (o de la copia de la SD, que usa los mismos nombres) */
static bool parse_app(const cJSON *o, StApp *a, bool cache)
{
	memset(a, 0, sizeof *a);
	const char *repo = js(o, "repo");
	const char *sl = strchr(repo, '/');
	if (!sl || sl == repo || !sl[1] || strlen(repo) >= sizeof a->repo)
		return false;
	util_strlcpy(a->repo, repo, sizeof a->repo);
	util_strlcpy(a->name, js(o, "nombre")[0] ? js(o, "nombre") : sl + 1, sizeof a->name);
	if (js(o, "autor")[0])
		util_strlcpy(a->author, js(o, "autor"), sizeof a->author);
	else
		snprintf(a->author, sizeof a->author, "%.*s", (int)(sl - repo), repo);
	read_desc_field(o, a);
	util_strlcpy(a->lang, js(o, "idiomas"), sizeof a->lang);
	const char *sec = js(o, "seccion");
	a->mine = !strncasecmp(sec, "mia", 3) || !strcasecmp(sec, "originales") || !strcasecmp(sec, "original");
	a->c0 = hexcol(js(o, "color"), auto_col(a->repo));
	a->c1 = hexcol(js(o, "color2"), darker(a->c0));
	const char *t = js(o, "title_id");
	a->tid = t[0] ? strtoull(t, NULL, 16) : 0;
	a->tid_given = a->tid != 0;
	if (cache) {
		if (!a->tid && js(o, "_tid")[0]) // (la encontrada por su nombre la otra vez)
			a->tid = strtoull(js(o, "_tid"), NULL, 16);
		util_strlcpy(a->icon, js(o, "_icono"), sizeof a->icon);
		const cJSON *x, *sh = cJSON_GetObjectItemCaseSensitive(o, "_capturas");
		int k = 0;
		cJSON_ArrayForEach(x, sh)
		if (k < ST_SHOTS && cJSON_IsString(x))
			util_strlcpy(a->shot[k++], x->valuestring, sizeof a->shot[0]);
		a->rel = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "_rel"));
		util_strlcpy(a->ver, js(o, "_ver"), sizeof a->ver);
		util_strlcpy(a->date, js(o, "_fecha"), sizeof a->date);
		util_strlcpy(a->notes, js(o, "_notas"), sizeof a->notes);
		util_strlcpy(a->cia, js(o, "_cia"), sizeof a->cia);
		const cJSON *sz = cJSON_GetObjectItemCaseSensitive(o, "_tam");
		a->size = cJSON_IsNumber(sz) ? (u64)sz->valuedouble : 0;
		if (a->icon[0] && !exists(a->icon))
			a->icon[0] = 0;
		for (int i = 0; i < ST_SHOTS; i++)
			if (a->shot[i][0] && !exists(a->shot[i]))
				a->shot[i][0] = 0;
	}
	return true;
}

/* el nombre sin espacios, signos ni mayúsculas («Radio Neon» y «radioneon» son lo mismo) */
static void norm_name(const char *in, char *out, size_t sz)
{
	size_t k = 0;
	for (; *in && k + 1 < sz; in++)
		if (isalnum((unsigned char)*in))
			out[k++] = (char)tolower((unsigned char)*in);
	out[k] = 0;
}

static bool same_name(const char *a, const char *b)
{
	char x[64], y[64];
	norm_name(a, x, sizeof x);
	norm_name(b, y, sizeof y);
	return x[0] && !strcmp(x, y);
}

/* las que no traen «title_id»: se buscan entre lo instalado por su nombre (el de la consola o el del repo) */
static void match_tids(StApp *a, int n)
{
	bool need = false;
	for (int i = 0; i < n; i++)
		need |= !a[i].tid;
	if (!need)
		return;
	TitleInfo *t = NULL;
	int nt = titles_list(&t);
	for (int i = 0; i < n; i++) {
		const char *rn = strchr(a[i].repo, '/');
		rn = rn ? rn + 1 : a[i].repo;
		for (int k = 0; !a[i].tid && k < nt; k++)
			if (same_name(t[k].title, a[i].name) || same_name(t[k].short_en, a[i].name) || same_name(t[k].short_en, rn) ||
			    same_name(t[k].title, rn))
				a[i].tid = t[k].tid;
	}
	free(t);
}

static void do_tids(void)
{
	LightLock_Lock(&S.lock);
	int n = S.i.n;
	memcpy(W, S.a, sizeof(StApp) * n);
	LightLock_Unlock(&S.lock);
	match_tids(W, n);
	LightLock_Lock(&S.lock);
	for (int i = 0; i < n && i < S.i.n; i++)
		if (!strcmp(S.a[i].repo, W[i].repo))
			S.a[i].tid = W[i].tid;
	S.i.rev++;
	LightLock_Unlock(&S.lock);
}

static void publish(int n, bool cached, u64 when)
{
	LightLock_Lock(&S.lock);
	memcpy(S.a, W, sizeof(StApp) * n);
	S.i.n = n;
	S.i.cached = cached;
	if (when)
		S.when = when;
	S.i.rev++;
	LightLock_Unlock(&S.lock);
}

static void set_state(int st, const char *err)
{
	LightLock_Lock(&S.lock);
	S.i.st = st;
	util_strlcpy(S.i.err, err ? err : "", sizeof S.i.err);
	S.i.rev++;
	LightLock_Unlock(&S.lock);
}

/* lo que va dentro de la app, para la que no lo traiga: sus imágenes y, sin release leída, la de dentro */
static void apply_bundle(StApp *a, int n)
{
	for (int i = 0; i < n; i++)
		for (int k = 0; k < nb; k++) {
			if (strcasecmp(a[i].repo, B[k].repo))
				continue;
			if (!a[i].icon[0])
				util_strlcpy(a[i].icon, B[k].icon, sizeof a[i].icon);
			if (!a[i].shot[0][0])
				memcpy(a[i].shot, B[k].shot, sizeof a[i].shot);
			if (!a[i].rel && B[k].rel) {
				util_strlcpy(a[i].ver, B[k].ver, sizeof a[i].ver);
				util_strlcpy(a[i].date, B[k].date, sizeof a[i].date);
				util_strlcpy(a[i].notes, B[k].notes, sizeof a[i].notes);
				util_strlcpy(a[i].cia, B[k].cia, sizeof a[i].cia);
				a[i].size = B[k].size, a[i].rel = true;
			}
			break;
		}
}

/* una lista con el formato de la copia de la SD (la de la SD o la de dentro de la app); 0 si no está */
static int list_load(const char *path, StApp *out, u64 *when, u64 *bundle)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return 0;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *b = sz > 0 && sz < MAX_JSON ? malloc(sz + 1) : NULL;
	bool ok = b && fread(b, 1, sz, f) == (size_t)sz;
	fclose(f);
	if (!ok) {
		free(b);
		return 0;
	}
	b[sz] = 0;
	cJSON *r = cJSON_Parse(b);
	free(b);
	const cJSON *t = cJSON_GetObjectItemCaseSensitive(r, "t"), *x, *apps = cJSON_GetObjectItemCaseSensitive(r, "apps");
	int n = 0;
	cJSON_ArrayForEach(x, apps)
	if (n < ST_MAX && parse_app(x, &out[n], true))
		n++;
	*when = cJSON_IsNumber(t) ? (u64)t->valuedouble : 1;
	if (bundle) {
		const cJSON *bt = cJSON_GetObjectItemCaseSensitive(r, "b");
		*bundle = cJSON_IsNumber(bt) ? (u64)bt->valuedouble : 0;
	}
	cJSON_Delete(r);
	return n;
}

/* al arrancar: la de dentro de la app y, si se guardó con esta misma versión, la de la SD (lo que se leyó de la red
 * después). Se compara con lo que apuntó la de la SD al guardarse, no por la hora: la de la consola va con la hora
 * local y la de dentro de la app, con la de GitHub */
static void cache_load(void)
{
	nb = list_load(ST_BUNDLE, B, &b_when, NULL);
	u64 when = 0, made = 0;
	int n = list_load(ST_CACHE, W, &when, &made);
	if (!n || made != b_when) {
		memcpy(W, B, sizeof(StApp) * nb);
		n = nb, when = 0; // (la de dentro no cuenta como leída de la red: se renueva por detrás al abrir la tienda)
	} else
		apply_bundle(W, n);
	if (!n)
		return;
	// (sin buscar por nombre aquí: lee todos los títulos y tarda; la de la SD ya lo lleva, y se repite al abrir la tienda)
	publish(n, true, when ? when : 1);
	set_state(STS_OK, NULL);
}

static void cache_save(int n, u64 when)
{
	cJSON *r = cJSON_CreateObject(), *apps = cJSON_AddArrayToObject(r, "apps");
	cJSON_AddNumberToObject(r, "t", (double)when);
	cJSON_AddNumberToObject(r, "b", (double)b_when); // (con qué versión de la de dentro de la app se guardó)
	for (int i = 0; i < n; i++) {
		const StApp *a = &W[i];
		cJSON *o = cJSON_CreateObject();
		char col[8], tid[20] = "";
		cJSON_AddStringToObject(o, "repo", a->repo);
		cJSON_AddStringToObject(o, "nombre", a->name);
		cJSON_AddStringToObject(o, "autor", a->author);
		cJSON *d = cJSON_AddObjectToObject(o, "descripcion");
		cJSON_AddStringToObject(d, "es", a->desc[0]);
		cJSON_AddStringToObject(d, "en", a->desc[1]);
		cJSON_AddStringToObject(d, "ja", a->desc[2]);
		cJSON_AddStringToObject(o, "idiomas", a->lang);
		cJSON_AddStringToObject(o, "seccion", a->mine ? "mias" : "recomendadas");
		snprintf(col, sizeof col, "#%06lx", (unsigned long)a->c0);
		cJSON_AddStringToObject(o, "color", col);
		snprintf(col, sizeof col, "#%06lx", (unsigned long)a->c1);
		cJSON_AddStringToObject(o, "color2", col);
		if (a->tid && a->tid_given)
			snprintf(tid, sizeof tid, "%016llX", (unsigned long long)a->tid);
		cJSON_AddStringToObject(o, "title_id", tid);
		if (a->tid && !a->tid_given) {
			snprintf(tid, sizeof tid, "%016llX", (unsigned long long)a->tid);
			cJSON_AddStringToObject(o, "_tid", tid);
		}
		cJSON_AddStringToObject(o, "_icono", a->icon);
		cJSON *sh = cJSON_AddArrayToObject(o, "_capturas");
		for (int k = 0; k < ST_SHOTS; k++)
			if (a->shot[k][0])
				cJSON_AddItemToArray(sh, cJSON_CreateString(a->shot[k]));
		cJSON_AddBoolToObject(o, "_rel", a->rel);
		cJSON_AddStringToObject(o, "_ver", a->ver);
		cJSON_AddStringToObject(o, "_fecha", a->date);
		cJSON_AddStringToObject(o, "_notas", a->notes);
		cJSON_AddStringToObject(o, "_cia", a->cia);
		cJSON_AddNumberToObject(o, "_tam", (double)a->size);
		cJSON_AddItemToArray(apps, o);
	}
	char *s = cJSON_PrintUnformatted(r);
	cJSON_Delete(r);
	if (!s)
		return;
	FILE *f = fopen(ST_CACHE ".part", "wb");
	bool ok = f && fputs(s, f) >= 0;
	if (f)
		fclose(f);
	free(s);
	if (ok) {
		remove(ST_CACHE);
		rename(ST_CACHE ".part", ST_CACHE);
	} else
		remove(ST_CACHE ".part");
}

static void do_load(bool force)
{
	fsx_mkdirs(ST_IMGDIR);
	if (!S.tried) {
		S.tried = true;
		cache_load();
	}
	u64 now = util_unix_now();
	if (!force && S.when > 1 && now >= S.when && now - S.when < FRESH_S) {
		do_tids(); // (lo instalado desde la última vez)
		return;
	}
	if (!S.i.n) // (con la de dentro de la app ya enseñándose, se renueva por detrás sin «Cargando»)
		set_state(STS_LOADING, NULL);
	else
		do_tids(); // (lo instalado se reconoce ya, sin esperar a la red ni depender de ella)
	for (int i = 0; i < 40 && !util_ip() && S.cmd != CMD_QUIT; i++) /* al abrir, la red puede tardar */
		svcSleepThread(500 * 1000000ll);
	if (!util_ip()) {
		set_state(S.i.n ? STS_OK : STS_ERROR, "offline");
		return;
	}
	Mem m = {.max = MAX_JSON};
	const char *e = http_get(STORE_URL, &m, false);
	if (e && strcmp(e, "not_found")) {
		free(m.p);
		set_state(S.i.n ? STS_OK : STS_ERROR, e);
		return;
	}
	int n = 0;
	if (!e) { /* (sin la lista en GitHub: la tienda, vacía) */
		cJSON *r = cJSON_Parse((const char *)m.p);
		if (!r) {
			free(m.p);
			set_state(S.i.n ? STS_OK : STS_ERROR, "bad_json");
			return;
		}
		const cJSON *x, *apps = cJSON_GetObjectItemCaseSensitive(r, "apps");
		cJSON_ArrayForEach(x, apps)
		{
			if (n >= ST_MAX || S.cmd == CMD_QUIT)
				break;
			StApp *a = &W[n];
			if (!parse_app(x, a, false))
				continue;
			if (!a->desc[0][0] && !a->desc[1][0] && !a->desc[2][0] && strcasecmp(a->repo, "venomshine/i3DS") && strcasecmp(a->repo, "venomshine/Cloud3DS")) // (i3DS: sin la de GitHub)
				read_desc(a);
			read_release(a);
			fetch_img(js(x, "icono"), a->icon, sizeof a->icon);
			const cJSON *u, *sh = cJSON_GetObjectItemCaseSensitive(x, "capturas");
			int k = 0;
			cJSON_ArrayForEach(u, sh)
			if (k < ST_SHOTS && cJSON_IsString(u)) {
				fetch_img(u->valuestring, a->shot[k], sizeof a->shot[0]);
				if (a->shot[k][0])
					k++;
			}
			n++;
		}
		cJSON_Delete(r);
	}
	free(m.p);
	if (S.cmd == CMD_QUIT)
		return;
	apply_bundle(W, n);
	match_tids(W, n); // (antes de guardarla: la próxima vez ya lo lleva)
	cache_save(n, now);
	publish(n, false, now ? now : 1);
	set_state(STS_OK, NULL);
}

/* ---------- hilo ---------- */

static void st_thread(void *arg)
{
	(void)arg;
	for (;;) {
		LightEvent_Wait(&S.ev);
		int c = S.cmd;
		if (c == CMD_QUIT)
			break;
		S.cmd = CMD_NONE;
		if (c == CMD_CACHE) { // al arrancar la app: la tienda ya está lista cuando se abre
			if (!S.tried)
				S.tried = true, cache_load();
		} else if (c == CMD_TIDS)
			do_tids();
		else
			do_load(c == CMD_FORCE);
	}
}

void st_init(void)
{
	LightLock_Init(&S.lock);
	LightEvent_Init(&S.ev, RESET_ONESHOT);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	S.thr = threadCreate(st_thread, NULL, 40 * 1024, prio + 2, -2, false);
	if (S.thr) {
		S.cmd = CMD_CACHE;
		LightEvent_Signal(&S.ev);
	}
}

void st_refresh(bool force)
{
	if (!S.thr || S.cmd == CMD_QUIT || S.i.st == STS_LOADING)
		return;
	S.cmd = force ? CMD_FORCE : CMD_LOAD;
	LightEvent_Signal(&S.ev);
}

void st_rematch(void)
{
	if (!S.thr || S.cmd != CMD_NONE || S.i.st == STS_LOADING)
		return;
	S.cmd = CMD_TIDS;
	LightEvent_Signal(&S.ev);
}

void st_get(StInfo *out)
{
	LightLock_Lock(&S.lock);
	*out = S.i;
	LightLock_Unlock(&S.lock);
}

int st_apps(StApp *out, int max)
{
	LightLock_Lock(&S.lock);
	int n = S.i.n < max ? S.i.n : max;
	memcpy(out, S.a, sizeof(StApp) * n);
	LightLock_Unlock(&S.lock);
	return n;
}

const char *st_desc(const StApp *a)
{
	int l = g_lang >= 0 && g_lang < 3 ? g_lang : 0;
	if (a->desc[l][0])
		return a->desc[l];
	for (int k = 0; k < 3; k++) /* (la del idioma que falte: en español, si no en inglés…) */
		if (a->desc[k][0])
			return a->desc[k];
	return "";
}

void st_exit(void)
{
	if (!S.thr)
		return;
	S.cmd = CMD_QUIT;
	LightEvent_Signal(&S.ev);
	threadJoin(S.thr, 5000000000ull);
	threadFree(S.thr);
	S.thr = NULL;
}
