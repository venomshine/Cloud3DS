/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
/* OneDrive con Microsoft Graph.
 *  - Conectar: inicio de sesión por código (RFC 8628). La consola pide un código a
 *    login.microsoftonline.com, lo enseña con un QR y espera a que se acepte en el móvil.
 *    No hace falta ningún secreto: la app es un «cliente público».
 *  - El refresh token se guarda en APP_DIR/onedrive.json (solo en la SD) y se renueva solo.
 *  - Listar, descargar (por la cola de descargas), subir (a trozos si es grande) y borrar. */
#include "cloud.h"
#include "netfile.h"
#include "cJSON.h"
#include "dl.h"
#include "fsx.h"
#include "state.h"
#include "titles.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* el ID de la app registrada en Microsoft Entra (no es secreto). Vacío: la nube no está configurada */
#ifndef OD_CLIENT_ID
#define OD_CLIENT_ID "5ec2cd40-16af-46b5-a564-8eeedc770d6a"
#endif
#ifndef OD_LOGIN
#define OD_LOGIN "https://login.microsoftonline.com/common/oauth2/v2.0"
#endif
#ifndef OD_GRAPH
#define OD_GRAPH "https://graph.microsoft.com/v1.0"
#endif
#define OD_SCOPE  "Files.ReadWrite User.Read offline_access"
#define OD_FILE   APP_DIR "/onedrive.json"
#define OD_FOLDER "Cloud3DS"
#define MAX_ITEMS 400
#define CHUNK     (1600 * 1024) /* múltiplo de 320 KiB, como pide OneDrive (menos peticiones: sube más rápido) */
#define CHUNK_TRIES 4         /* un trozo que falla (la Wi-Fi de la 3DS se corta a ratos) se repite antes de rendirse */
#define DEPTH     16

enum { J_NONE, J_CONNECT, J_LIST, J_DOWNLOAD, J_UPLOAD, J_DELETE, J_ME, J_CAPS, J_MKDIR, J_RENAME, J_MOVE, J_COPY, J_DLTO, J_OPEN, J_STREAM };
#define SHOTS "/luma/screenshots"
typedef struct {
	int type;
	char a[700];   /* ruta de la SD, id… */
	char b[160];   /* id del padre, nombre… */
	char c[512];   /* carpeta de la SD (descargar en) */
	bool dir;
} Job;

static struct {
	LightLock lock;
	LightEvent ev;
	Thread thr;
	volatile bool quit;
	CloudInfo info;
	char access[4096], refresh[4096];
	u64 access_until;
	char device_code[4096]; /* el de Microsoft mide ~1050 caracteres */
	int interval;
	u64 next_poll;
	volatile bool watch;   // la Nube a la vista: su carpeta se vuelve a mirar cada poco (lo que cambie en OneDrive, al momento)
	u64 next_watch;
	Job q[64];
	int nq;
	/* carpeta que se ve */
	struct {
		char id[64], name[160];
	} path[DEPTH];
	int depth;
	CloudItem *items;
	int nitems;
	bool loading;
	char folder_id[64]; /* la carpeta Cloud3DS, cuando ya se sabe (por su id: aunque se le cambie el nombre) */
	char caps_id[64];   /* y su carpeta Capturas */
	bool folder_ok, caps_ok; /* comprobado en esta sesión que siguen ahí */
	volatile bool open_cancel;
	cJSON *shots;       /* capturas ya subidas */
	u64 next_caps;      /* ms: próxima mirada a las capturas */
} C;

static void lock(void) { LightLock_Lock(&C.lock); }
static void unlock(void) { LightLock_Unlock(&C.lock); }

static void bump(void)
{
	C.info.rev++;
}

static void set_err(const char *e)
{
	lock();
	util_strlcpy(C.info.err, e, sizeof C.info.err);
	bump();
	unlock();
}

/* ------------------------------------------------------------ HTTP */
typedef struct {
	char *p;
	size_t n, max;
} Mem;

static size_t mem_cb(char *d, size_t s, size_t m, void *u)
{
	Mem *b = u;
	size_t k = s * m;
	if (b->n + k + 1 > b->max)
		return 0;
	char *np = realloc(b->p, b->n + k + 1);
	if (!np)
		return 0;
	memcpy(np + b->n, d, k);
	b->p = np, b->n += k, b->p[b->n] = 0;
	return k;
}

static void url_enc(const char *in, char *out, size_t n, bool keep_slash)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t o = 0;
	for (; *in && o + 4 < n; in++) {
		unsigned char c = *in;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~", c) || (keep_slash && c == '/'))
			out[o++] = c;
		else
			out[o++] = '%', out[o++] = hex[c >> 4], out[o++] = hex[c & 15];
	}
	out[o] = 0;
}

/* POST de formulario a login.microsoftonline.com; devuelve el JSON (o NULL) y el código HTTP */
static cJSON *form_post(const char *path, const char *body, long *code)
{
	char url[256];
	snprintf(url, sizeof url, "%s/%s", OD_LOGIN, path);
	static const char *const H[] = {"Content-Type: application/x-www-form-urlencoded", "Accept: application/json", NULL};
	Mem m = {NULL, 0, 64 * 1024};
	*code = 0;
	int r = dl_request(HTTPC_METHOD_POST, url, H, body, strlen(body), mem_cb, &m, code);
	cJSON *j = r == DLF_OK && m.p ? cJSON_Parse(m.p) : NULL;
	if (r != DLF_OK)
		util_log("nube: %s -> sin conexión (%d)", path, r);
	free(m.p);
	return j;
}

static void save_tokens(void)
{
	cJSON *j = cJSON_CreateObject();
	cJSON_AddStringToObject(j, "refresh", C.refresh);
	cJSON_AddStringToObject(j, "name", C.info.name);
	cJSON_AddStringToObject(j, "email", C.info.email);
	cJSON_AddBoolToObject(j, "caps", C.info.caps);
	cJSON_AddStringToObject(j, "folder_id", C.folder_id);
	cJSON_AddStringToObject(j, "caps_id", C.caps_id);
	if (C.shots)
		cJSON_AddItemToObject(j, "shots", cJSON_Duplicate(C.shots, true));
	char *s = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	if (!s)
		return;
	FILE *f = fopen(OD_FILE ".tmp", "wb");
	if (f) {
		bool ok = fwrite(s, 1, strlen(s), f) == strlen(s);
		ok = fclose(f) == 0 && ok;
		if (ok) {
			remove(OD_FILE);
			rename(OD_FILE ".tmp", OD_FILE);
		}
	}
	free(s);
}

static void forget(void)
{
	remove(OD_FILE);
	lock();
	C.refresh[0] = C.access[0] = 0;
	C.access_until = 0;
	C.info.name[0] = C.info.email[0] = 0;
	C.info.used = C.info.total = 0;
	C.info.st = CLS_OFF;
	C.nitems = 0;
	C.depth = 0;
	C.folder_id[0] = C.caps_id[0] = 0;
	C.folder_ok = C.caps_ok = false;
	bump();
	unlock();
}

static bool take_tokens(cJSON *j)
{
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(j, "access_token"), *rt = cJSON_GetObjectItemCaseSensitive(j, "refresh_token"),
	            *ex = cJSON_GetObjectItemCaseSensitive(j, "expires_in");
	if (!cJSON_IsString(at))
		return false;
	lock();
	util_strlcpy(C.access, at->valuestring, sizeof C.access);
	if (cJSON_IsString(rt))
		util_strlcpy(C.refresh, rt->valuestring, sizeof C.refresh);
	C.access_until = util_ms() + (u64)(cJSON_IsNumber(ex) ? ex->valueint : 3600) * 1000;
	unlock();
	return true;
}

/* un access token válido; lo renueva con el refresh token si hace falta */
static bool token(bool force)
{
	if (!force && C.access[0] && util_ms() + 60000 < C.access_until)
		return true;
	if (!C.refresh[0])
		return false;
	char rt[4200], body[4600];
	url_enc(C.refresh, rt, sizeof rt, false);
	snprintf(body, sizeof body, "client_id=%s&grant_type=refresh_token&refresh_token=%s&scope=Files.ReadWrite%%20User.Read%%20offline_access", OD_CLIENT_ID, rt);
	long code;
	cJSON *j = form_post("token", body, &code);
	bool ok = j && code == 200 && take_tokens(j);
	if (!ok && j) {
		const cJSON *e = cJSON_GetObjectItemCaseSensitive(j, "error");
		if (cJSON_IsString(e) && !strcmp(e->valuestring, "invalid_grant")) { // retirado desde la cuenta: hay que volver a conectar
			util_log("nube: el permiso ya no vale (invalid_grant)");
			cJSON_Delete(j);
			forget();
			set_err("revoked");
			return false;
		}
	}
	cJSON_Delete(j);
	if (ok)
		save_tokens();
	return ok;
}

/* petición a Graph con el token; si responde 401, se renueva y se repite una vez */
static int graph(int method, const char *path_or_url, const char *ctype, const void *body, size_t blen, Mem *out, long *code)
{
	char url[2048];
	if (!strncmp(path_or_url, "http", 4))
		util_strlcpy(url, path_or_url, sizeof url);
	else
		snprintf(url, sizeof url, "%s%s", OD_GRAPH, path_or_url);
	for (int t = 0; t < 2; t++) {
		if (!token(t > 0))
			return DLF_FAIL;
		char auth[4200], ct[96];
		snprintf(auth, sizeof auth, "Authorization: Bearer %s", C.access);
		snprintf(ct, sizeof ct, "Content-Type: %s", ctype ? ctype : "application/json");
		const char *H[] = {auth, "Accept: application/json", ctype || body ? ct : NULL, NULL};
		if (out)
			free(out->p), out->p = NULL, out->n = 0;
		int r = dl_request(method, url, H, body, blen, out ? mem_cb : NULL, out, code);
		// OneDrive ocupado o limitando (429, 5xx): se espera un poco y se repite, hasta dos veces
		for (int b = 0; r == DLF_OK && (*code == 429 || *code == 502 || *code == 503 || *code == 504) && b < 2 && !C.quit; b++) {
			util_log("nube: %s -> HTTP %ld, se repite", path_or_url, *code);
			svcSleepThread((b ? 5 : 2) * 1000000000ll);
			if (out)
				free(out->p), out->p = NULL, out->n = 0;
			r = dl_request(method, url, H, body, blen, out ? mem_cb : NULL, out, code);
		}
		if (r != DLF_OK || *code != 401)
			return r;
	}
	return DLF_OK;
}

static cJSON *graph_json(const char *path, long *code)
{
	Mem m = {NULL, 0, 2 * 1024 * 1024};
	int r = graph(HTTPC_METHOD_GET, path, NULL, NULL, 0, &m, code);
	cJSON *j = r == DLF_OK && m.p ? cJSON_Parse(m.p) : NULL;
	free(m.p);
	return j;
}

/* ------------------------------------------------------------ trabajos */
static bool app_folder_ex(char *id, size_t n, bool create);
static void do_me(void)
{
	long code;
	cJSON *me = graph_json("/me?$select=displayName,userPrincipalName,mail", &code);
	cJSON *dr = graph_json("/me/drive?$select=quota", &code);
	lock();
	if (me) {
		const cJSON *n = cJSON_GetObjectItemCaseSensitive(me, "displayName"), *m = cJSON_GetObjectItemCaseSensitive(me, "mail"),
		            *u = cJSON_GetObjectItemCaseSensitive(me, "userPrincipalName");
		if (cJSON_IsString(n))
			util_strlcpy(C.info.name, n->valuestring, sizeof C.info.name);
		util_strlcpy(C.info.email, cJSON_IsString(m) ? m->valuestring : cJSON_IsString(u) ? u->valuestring : "", sizeof C.info.email);
	}
	const cJSON *q = cJSON_GetObjectItemCaseSensitive(dr, "quota");
	if (q) {
		const cJSON *t = cJSON_GetObjectItemCaseSensitive(q, "total"), *us = cJSON_GetObjectItemCaseSensitive(q, "used");
		if (cJSON_IsNumber(t))
			C.info.total = (u64)t->valuedouble;
		if (cJSON_IsNumber(us))
			C.info.used = (u64)us->valuedouble;
	}
	bump();
	unlock();
	cJSON_Delete(me);
	cJSON_Delete(dr);
	if (me)
		save_tokens();
	// la carpeta Cloud3DS, para reconocerla por su id (sin crearla: solo si ya existe)
	static bool looked;
	if (me && !C.folder_id[0] && !looked) {
		looked = true;
		char id[64];
		app_folder_ex(id, sizeof id, false);
	}
}

static void do_connect(void)
{
	char body[256];
	snprintf(body, sizeof body, "client_id=%s&scope=Files.ReadWrite%%20User.Read%%20offline_access", OD_CLIENT_ID);
	long code;
	cJSON *j = form_post("devicecode", body, &code);
	const cJSON *dc = cJSON_GetObjectItemCaseSensitive(j, "device_code"), *uc = cJSON_GetObjectItemCaseSensitive(j, "user_code"),
	            *vu = cJSON_GetObjectItemCaseSensitive(j, "verification_uri"), *ex = cJSON_GetObjectItemCaseSensitive(j, "expires_in"),
	            *iv = cJSON_GetObjectItemCaseSensitive(j, "interval");
	if (!cJSON_IsString(dc) || !cJSON_IsString(uc) || !cJSON_IsString(vu)) {
		util_log("nube: devicecode -> HTTP %ld", code);
		cJSON_Delete(j);
		lock();
		C.info.st = CLS_OFF;
		C.info.busy = false;
		util_strlcpy(C.info.err, code ? "server" : "offline", sizeof C.info.err);
		bump();
		unlock();
		return;
	}
	lock();
	util_strlcpy(C.device_code, dc->valuestring, sizeof C.device_code);
	util_strlcpy(C.info.user_code, uc->valuestring, sizeof C.info.user_code);
	util_strlcpy(C.info.verify, vu->valuestring, sizeof C.info.verify);
	C.info.code_until = util_ms() + (u64)(cJSON_IsNumber(ex) ? ex->valueint : 900) * 1000;
	C.interval = cJSON_IsNumber(iv) && iv->valueint > 0 ? iv->valueint : 5;
	C.next_poll = util_ms() + C.interval * 1000;
	C.info.st = CLS_CODE;
	C.info.busy = false;
	C.info.err[0] = 0;
	bump();
	unlock();
	cJSON_Delete(j);
}

/* ¿ya aceptó en el móvil? */
static void poll_code(void)
{
	if (util_ms() < C.next_poll)
		return;
	if (util_ms() > C.info.code_until) {
		lock();
		C.info.st = CLS_OFF;
		util_strlcpy(C.info.err, "expired", sizeof C.info.err);
		bump();
		unlock();
		return;
	}
	static char dc[4200], body[4400]; // solo el hilo de la nube los usa
	url_enc(C.device_code, dc, sizeof dc, false);
	snprintf(body, sizeof body, "grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code&client_id=%s&device_code=%s", OD_CLIENT_ID, dc);
	long code;
	cJSON *j = form_post("token", body, &code);
	C.next_poll = util_ms() + C.interval * 1000;
	if (j && code == 200 && take_tokens(j)) {
		cJSON_Delete(j);
		lock();
		C.info.st = CLS_ON;
		C.info.err[0] = 0;
		C.info.caps = true;
		bump();
		unlock();
		util_log("nube: conectada");
		do_me();
		save_tokens();
		cloud_list("", "OneDrive");
		return;
	}
	const cJSON *e = cJSON_GetObjectItemCaseSensitive(j, "error");
	const char *es = cJSON_IsString(e) ? e->valuestring : "";
	if (!strcmp(es, "slow_down"))
		C.interval += 5;
	else if (strcmp(es, "authorization_pending") && j) { // rechazado, caducado o mal
		util_log("nube: token -> %s", es);
		lock();
		C.info.st = CLS_OFF;
		util_strlcpy(C.info.err, !strcmp(es, "authorization_declined") ? "declined" : !strcmp(es, "expired_token") ? "expired" : "server", sizeof C.info.err);
		bump();
		unlock();
	}
	cJSON_Delete(j);
}

static void parse_items(cJSON *arr, CloudItem *it, int *n)
{
	const cJSON *e;
	cJSON_ArrayForEach(e, arr)
	{
		if (*n >= MAX_ITEMS)
			return;
		const cJSON *id = cJSON_GetObjectItemCaseSensitive(e, "id"), *nm = cJSON_GetObjectItemCaseSensitive(e, "name"),
		            *sz = cJSON_GetObjectItemCaseSensitive(e, "size"), *fo = cJSON_GetObjectItemCaseSensitive(e, "folder"),
		            *mt = cJSON_GetObjectItemCaseSensitive(e, "lastModifiedDateTime");
		if (!cJSON_IsString(id) || !cJSON_IsString(nm))
			continue;
		CloudItem *c = &it[(*n)++];
		memset(c, 0, sizeof *c);
		util_strlcpy(c->id, id->valuestring, sizeof c->id);
		util_strlcpy(c->name, nm->valuestring, sizeof c->name);
		c->size = cJSON_IsNumber(sz) ? (u64)sz->valuedouble : 0;
		c->dir = fo != NULL;
		const cJSON *cc = fo ? cJSON_GetObjectItemCaseSensitive(fo, "childCount") : NULL;
		c->children = cJSON_IsNumber(cc) ? cc->valueint : 0;
		if (cJSON_IsString(mt))
			util_strlcpy(c->mtime, mt->valuestring, sizeof c->mtime);
	}
}

static int item_cmp(const void *a, const void *b)
{
	const CloudItem *x = a, *y = b;
	if (x->dir != y->dir)
		return x->dir ? -1 : 1;
	bool xa = x->dir && (C.folder_id[0] ? !strcmp(x->id, C.folder_id) : !strcmp(x->name, OD_FOLDER)); // la de la app, la primera
	bool ya = y->dir && (C.folder_id[0] ? !strcmp(y->id, C.folder_id) : !strcmp(y->name, OD_FOLDER));
	if (xa != ya)
		return xa ? -1 : 1;
	return strcasecmp(x->name, y->name);
}

static void do_list(const char *id)
{
	CloudItem *it = malloc(sizeof(CloudItem) * MAX_ITEMS);
	if (!it)
		return;
	int n = 0;
	char path[300];
	if (id[0])
		snprintf(path, sizeof path, "/me/drive/items/%s/children?$top=200&$select=id,name,size,folder,file,lastModifiedDateTime", id);
	else
		snprintf(path, sizeof path, "/me/drive/root/children?$top=200&$select=id,name,size,folder,file,lastModifiedDateTime");
	char next[2048];
	util_strlcpy(next, path, sizeof next);
	long code = 0;
	for (int page = 0; page < 5 && next[0]; page++) {
		cJSON *j = graph_json(next, &code);
		next[0] = 0;
		if (!j)
			break;
		parse_items(cJSON_GetObjectItemCaseSensitive(j, "value"), it, &n);
		const cJSON *nl = cJSON_GetObjectItemCaseSensitive(j, "@odata.nextLink");
		if (cJSON_IsString(nl))
			util_strlcpy(next, nl->valuestring, sizeof next);
		cJSON_Delete(j);
	}
	qsort(it, n, sizeof *it, item_cmp);
	lock();
	// solo si sigue siendo la carpeta que se ve
	if (!strcmp(C.depth ? C.path[C.depth - 1].id : "", id)) {
		bool same = !C.loading && C.items && C.nitems == n && (!code || code >= 400 || !memcmp(C.items, it, sizeof *it * n));
		if (code && code < 400 && !same) {
			free(C.items);
			C.items = it, C.nitems = n, it = NULL;
		} else if (C.loading) { // (la primera vez, aunque falle: que se vea por qué)
			free(C.items);
			C.items = it, C.nitems = n, it = NULL;
		}
		C.loading = false;
		if (!code || code >= 400)
			util_strlcpy(C.info.err, code ? "server" : "offline", sizeof C.info.err);
		else
			C.info.err[0] = 0;
		if (!same)
			bump();
	}
	unlock();
	free(it);
}

static bool item_alive(const char *id)
{
	char path[200];
	snprintf(path, sizeof path, "/me/drive/items/%s?$select=id", id);
	long code = 0;
	cJSON *j = graph_json(path, &code);
	cJSON_Delete(j);
	return code == 200;
}

/* la carpeta Cloud3DS de OneDrive: la que se conoce por su id (aunque se le haya cambiado el nombre); si ya no
 * está, la que se llame así; si tampoco, se crea (con create) */
static bool app_folder_ex(char *id, size_t n, bool create)
{
	if (C.folder_id[0]) {
		if (C.folder_ok || item_alive(C.folder_id)) {
			C.folder_ok = true;
			util_strlcpy(id, C.folder_id, n);
			return true;
		}
		C.folder_id[0] = C.caps_id[0] = 0; // se borró: se busca o se crea otra
		C.caps_ok = false;
	}
	long code;
	for (int t = 0; t < 2; t++) {
		cJSON *j = graph_json("/me/drive/root:/" OD_FOLDER "?$select=id", &code);
		const cJSON *i = cJSON_GetObjectItemCaseSensitive(j, "id");
		if (cJSON_IsString(i)) {
			util_strlcpy(C.folder_id, i->valuestring, sizeof C.folder_id);
			util_strlcpy(id, i->valuestring, n);
			C.folder_ok = true;
			cJSON_Delete(j);
			save_tokens();
			return true;
		}
		cJSON_Delete(j);
		if (code != 404 || t || !create)
			return false;
		static const char body[] = "{\"name\":\"" OD_FOLDER "\",\"folder\":{},\"@microsoft.graph.conflictBehavior\":\"fail\"}";
		Mem m = {NULL, 0, 64 * 1024};
		graph(HTTPC_METHOD_POST, "/me/drive/root/children", "application/json", body, sizeof body - 1, &m, &code);
		free(m.p);
	}
	return false;
}

static bool app_folder(char *id, size_t n)
{
	return app_folder_ex(id, n, true);
}

/* sube un archivo de la SD a la carpeta parent de OneDrive; xid >= 0: suma su progreso a esa
 * transferencia a partir de base. Devuelve si salió bien */
static bool upload_file_ex(const char *sd, const char *parent, int xid, u64 base, bool replace)
{
	const char *nm = strrchr(sd, '/');
	nm = nm ? nm + 1 : sd;
	char sp[720];
	snprintf(sp, sizeof sp, "sdmc:%s", sd);
	FILE *f = fopen(sp, "rb");
	if (!f)
		return false;
	bool isdir = false;
	u64 size = 0;
	fsx_stat(sd, &isdir, &size); // (64 bits: ftell se queda en 2 GB)
	char enc[500], path[700];
	url_enc(nm, enc, sizeof enc, false);
	u8 *buf = malloc(size < CHUNK ? (size ? size : 1) : CHUNK);
	bool ok = buf != NULL;
	long code = 0;
	Mem m = {NULL, 0, 256 * 1024};
	if (ok && size <= CHUNK) { // pequeño: de una vez
		size_t got = size ? fread(buf, 1, size, f) : 0;
		snprintf(path, sizeof path, "/me/drive/items/%s:/%s:/content?@microsoft.graph.conflictBehavior=%s", parent, enc, replace ? "replace" : "rename");
		ok = got == size && graph(HTTPC_METHOD_PUT, path, "application/octet-stream", buf, size, &m, &code) == DLF_OK && code < 300;
	} else if (ok) { // grande: una sesión y trozos
		snprintf(path, sizeof path, "/me/drive/items/%s:/%s:/createUploadSession", parent, enc);
		const char *body = replace ? "{\"item\":{\"@microsoft.graph.conflictBehavior\":\"replace\"}}" : "{\"item\":{\"@microsoft.graph.conflictBehavior\":\"rename\"}}";
		ok = graph(HTTPC_METHOD_POST, path, "application/json", body, strlen(body), &m, &code) == DLF_OK && code < 300;
		cJSON *j = ok && m.p ? cJSON_Parse(m.p) : NULL;
		const cJSON *uu = cJSON_GetObjectItemCaseSensitive(j, "uploadUrl");
		char upurl[2048] = "";
		if (cJSON_IsString(uu))
			util_strlcpy(upurl, uu->valuestring, sizeof upurl);
		cJSON_Delete(j);
		ok = ok && upurl[0];
		for (u64 off = 0; ok && off < size && !C.quit;) {
			size_t want = size - off > CHUNK ? CHUNK : (size_t)(size - off), got = fread(buf, 1, want, f);
			if (got != want) {
				ok = false;
				break;
			}
			char cr[96];
			snprintf(cr, sizeof cr, "Content-Range: bytes %llu-%llu/%llu", (unsigned long long)off, (unsigned long long)(off + got - 1),
			         (unsigned long long)size);
			const char *H[] = {cr, "Content-Type: application/octet-stream", NULL}; // la sesión ya autoriza: sin token
			for (int t = 0; t < CHUNK_TRIES && !C.quit; t++) {
				if (t) { // un corte o OneDrive ocupado: se espera un poco y se manda el mismo trozo otra vez
					static const int WAIT[] = {0, 2, 5, 12};
					util_log("nube: subir %s: el trozo %llu falló (HTTP %ld), reintento %d", sd, (unsigned long long)off, code, t);
					svcSleepThread((s64)WAIT[t] * 1000000000ll);
				}
				free(m.p), m.p = NULL, m.n = 0;
				int r = dl_request(HTTPC_METHOD_PUT, upurl, H, buf, got, mem_cb, &m, &code);
				ok = r == DLF_OK && (code == 200 || code == 201 || code == 202);
				if (ok || (r == DLF_OK && code >= 400 && code < 500 && code != 408 && code != 429))
					break; // (bien, o un error que no se arregla repitiendo)
			}
			off += got;
			if (xid >= 0) {
				state_lock();
				xfer_progress(xid, base + off);
				state_unlock();
			}
		}
	}
	free(m.p);
	free(buf);
	fclose(f);
	if (xid >= 0) {
		state_lock();
		xfer_progress(xid, base + size);
		state_unlock();
	}
	util_log("nube: subir %s -> %s (HTTP %ld)", sd, ok ? "bien" : "mal", code);
	return ok;
}

static bool upload_file(const char *sd, const char *parent, int xid, u64 base)
{
	return upload_file_ex(sd, parent, xid, base, false);
}

static u64 dir_bytes(const char *dir, int depth);
static bool mkdir_in(const char *parent, const char *name, char *out, size_t n);
static bool upload_dir(const char *dir, const char *parent, int xid, u64 *done, int depth);

static void refresh_current(void)
{
	lock();
	char cur[64];
	util_strlcpy(cur, C.depth ? C.path[C.depth - 1].id : "", sizeof cur);
	unlock();
	do_list(cur);
}

static void do_upload(const char *sd, const char *parent0, bool replace)
{
	char parent[64];
	if (parent0[0])
		util_strlcpy(parent, parent0, sizeof parent);
	else if (!app_folder(parent, sizeof parent)) {
		set_err("upload");
		return;
	}
	const char *nm = strrchr(sd, '/');
	nm = nm ? nm + 1 : sd;
	bool d = false;
	u64 size = 0;
	fsx_stat(sd, &d, &size);
	if (d)
		size = dir_bytes(sd, 0);
	state_lock();
	int xid = xfer_begin(XF_DOWNLOAD, nm, "OneDrive", size); // la consola envía
	state_unlock();
	bool ok;
	if (d) { // una carpeta: se crea en la nube y se sube su contenido
		char id[64];
		u64 done = 0;
		ok = mkdir_in(parent, nm, id, sizeof id) && upload_dir(sd, id, xid, &done, 0);
	} else
		ok = upload_file_ex(sd, parent, xid, 0, replace);
	state_lock();
	xfer_end(xid, ok ? XS_DONE : XS_FAILED);
	state_unlock();
	if (!ok)
		set_err("upload");
	refresh_current();
	do_me();
}

/* lo que hay en una carpeta de la SD, sin límite fijo */
typedef struct {
	char (*name)[256];
	bool *dir;
	u64 *size;
	int n, cap;
} DirList;

static bool dirlist_cb(const FsxEntry *e, void *u)
{
	DirList *l = u;
	if (l->n == l->cap) {
		int nc = l->cap ? l->cap * 2 : 32;
		char(*nn)[256] = realloc(l->name, nc * sizeof *nn);
		if (nn)
			l->name = nn;
		bool *nd = realloc(l->dir, nc * sizeof *nd);
		if (nd)
			l->dir = nd;
		u64 *ns = realloc(l->size, nc * sizeof *ns);
		if (ns)
			l->size = ns;
		if (!nn || !nd || !ns)
			return false;
		l->cap = nc;
	}
	util_strlcpy(l->name[l->n], e->name, sizeof l->name[0]);
	l->dir[l->n] = e->dir;
	l->size[l->n] = e->size;
	l->n++;
	return true;
}

static void dirlist_free(DirList *l)
{
	free(l->name), free(l->dir), free(l->size);
	memset(l, 0, sizeof *l);
}

static u64 dir_bytes(const char *dir, int depth)
{
	DirList l = {0};
	fsx_list(dir, false, dirlist_cb, &l);
	u64 b = 0;
	for (int i = 0; i < l.n; i++) {
		if (!l.dir[i])
			b += l.size[i];
		else if (depth < 16) {
			char p[700];
			snprintf(p, sizeof p, "%s/%s", dir, l.name[i]);
			b += dir_bytes(p, depth + 1);
		}
	}
	dirlist_free(&l);
	return b;
}

static void items_path(const char *id, const char *suffix, char *out, size_t n)
{
	if (id[0] && strcmp(id, "root"))
		snprintf(out, n, "/me/drive/items/%s%s", id, suffix);
	else
		snprintf(out, n, "/me/drive/root%s", suffix);
}

/* crea la carpeta name dentro de parent ("" o "root": la raíz); su id en out. Si ya existe, con otro nombre */
static bool mkdir_in(const char *parent, const char *name, char *out, size_t n)
{
	cJSON *b = cJSON_CreateObject();
	cJSON_AddStringToObject(b, "name", name);
	cJSON_AddItemToObject(b, "folder", cJSON_CreateObject());
	cJSON_AddStringToObject(b, "@microsoft.graph.conflictBehavior", "rename");
	char *body = cJSON_PrintUnformatted(b);
	cJSON_Delete(b);
	char path[200];
	items_path(parent, "/children", path, sizeof path);
	Mem m = {NULL, 0, 64 * 1024};
	long code = 0;
	int r = graph(HTTPC_METHOD_POST, path, "application/json", body, body ? strlen(body) : 0, &m, &code);
	free(body);
	bool ok = false;
	if (r == DLF_OK && code < 300 && m.p) {
		cJSON *j = cJSON_ParseWithLength(m.p, m.n);
		const cJSON *i = cJSON_GetObjectItemCaseSensitive(j, "id");
		if (cJSON_IsString(i)) {
			if (out)
				util_strlcpy(out, i->valuestring, n);
			ok = true;
		}
		cJSON_Delete(j);
	}
	free(m.p);
	util_log("nube: crear carpeta «%s» (HTTP %ld)", name, code);
	return ok;
}

/* sube el contenido de una carpeta de la SD dentro de la carpeta parent de OneDrive (con sus subcarpetas) */
static bool upload_dir(const char *dir, const char *parent, int xid, u64 *done, int depth)
{
	DirList l = {0};
	if (fsx_list(dir, false, dirlist_cb, &l) < 0)
		return false;
	bool ok = true;
	for (int i = 0; i < l.n && ok && !C.quit; i++) {
		char p[700];
		snprintf(p, sizeof p, "%s/%s", dir, l.name[i]);
		if (!l.dir[i]) {
			ok = upload_file(p, parent, xid, *done);
			*done += l.size[i];
		} else if (depth < 16) {
			char id[64];
			ok = mkdir_in(parent, l.name[i], id, sizeof id) && upload_dir(p, id, xid, done, depth + 1);
		}
	}
	dirlist_free(&l);
	return ok;
}

/* la carpeta Capturas, dentro de Cloud3DS: por su id; si ya no está, la que se llame así; si no, se crea */
static bool caps_folder(char *id, size_t n)
{
	if (C.caps_id[0] && (C.caps_ok || item_alive(C.caps_id))) {
		C.caps_ok = true;
		util_strlcpy(id, C.caps_id, n);
		return true;
	}
	char app[64], path[200];
	if (!app_folder(app, sizeof app))
		return false;
	snprintf(path, sizeof path, "/me/drive/items/%s:/Capturas?$select=id", app);
	long code = 0;
	cJSON *j = graph_json(path, &code);
	const cJSON *i = cJSON_GetObjectItemCaseSensitive(j, "id");
	bool ok = cJSON_IsString(i);
	if (ok)
		util_strlcpy(C.caps_id, i->valuestring, sizeof C.caps_id);
	cJSON_Delete(j);
	if (!ok && code == 404)
		ok = mkdir_in(app, "Capturas", C.caps_id, sizeof C.caps_id);
	if (ok) {
		C.caps_ok = true;
		util_strlcpy(id, C.caps_id, n);
		save_tokens();
	}
	return ok;
}

static bool shot_cb(const FsxEntry *e, void *u)
{
	size_t l = strlen(e->name);
	if (!e->dir && l > 4 && !strcasecmp(e->name + l - 4, ".bmp"))
		return dirlist_cb(e, u);
	return true;
}

static bool shot_done(const char *name)
{
	const cJSON *e;
	cJSON_ArrayForEach(e, C.shots)
	if (cJSON_IsString(e) && !strcmp(e->valuestring, name))
		return true;
	return false;
}

/* las capturas nuevas de Rosalina, a /Cloud3DS/Capturas */
static void do_caps(void)
{
	DirList t = {0};
	fsx_list(SHOTS, false, shot_cb, &t);
	if (!C.shots)
		C.shots = cJSON_CreateArray();
	char id[64] = "";
	int up = 0, todo = 0;
	for (int i = 0; i < t.n; i++)
		todo += !shot_done(t.name[i]);
	lock();
	C.info.caps_queue = todo;
	bump();
	unlock();
	for (int i = 0; i < t.n && !C.quit; i++) {
		if (shot_done(t.name[i]))
			continue;
		if (!id[0] && !caps_folder(id, sizeof id))
			break;
		char p[400];
		snprintf(p, sizeof p, SHOTS "/%s", t.name[i]);
		if (!upload_file(p, id, -1, 0))
			break;
		cJSON_AddItemToArray(C.shots, cJSON_CreateString(t.name[i]));
		up++;
		lock();
		C.info.caps_queue = todo - up;
		bump();
		unlock();
	}
	// se olvidan solo las que ya no están en la SD (antes se olvidaban las más antiguas pasadas 1000, y con más de
	// 1000 capturas en la SD esas se volvían a subir, duplicadas, una y otra vez)
	if (t.n && cJSON_GetArraySize(C.shots) > t.n) {
		for (int k = cJSON_GetArraySize(C.shots) - 1; k >= 0; k--) {
			const cJSON *e = cJSON_GetArrayItem(C.shots, k);
			bool here = false;
			for (int i = 0; i < t.n && !here; i++)
				here = cJSON_IsString(e) && !strcmp(e->valuestring, t.name[i]);
			if (!here)
				cJSON_DeleteItemFromArray(C.shots, k), up += !up; // (que se guarde la lista)
		}
	}
	dirlist_free(&t);
	lock();
	C.info.caps_queue = 0;
	bump();
	unlock();
	if (up) {
		util_log("nube: %d capturas subidas", up);
		save_tokens();
	}
}

// el enlace de descarga (ya autorizado, para el gestor de descargas) de un archivo; si no viene, se apunta por qué
static const cJSON *item_dl_url(const cJSON *j, const char *id)
{
	const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "@microsoft.graph.downloadUrl");
	if (!cJSON_IsString(u))
		u = cJSON_GetObjectItemCaseSensitive(j, "@content.downloadUrl");
	if (!cJSON_IsString(u)) {
		const cJSON *e = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "error"), "code");
		util_log("nube: %s sin enlace de descarga (%s)", id, cJSON_IsString(e) ? e->valuestring : j ? "sin el campo" : "sin respuesta");
		return NULL;
	}
	return u;
}

static void do_download(const char *id, const char *name)
{
	char path[300];
	snprintf(path, sizeof path, "/me/drive/items/%s", id); // (con $select, OneDrive personal no da el enlace de descarga)
	long code;
	cJSON *j = graph_json(path, &code);
	const cJSON *u = item_dl_url(j, id);
	if (!cJSON_IsString(u)) {
		cJSON_Delete(j);
		set_err("download");
		return;
	}
	size_t l = strlen(name);
	bool cia = l > 4 && !strcasecmp(name + l - 4, ".cia");
	u32 did = 0;
	// pedido desde la propia consola: un .cia se instala mientras baja
	if (dl_add(u->valuestring, DL_DIR, "", cia ? DLA_INSTALL | DLA_STREAM : DLA_NONE, "OneDrive", &did) == 0)
		dl_set_name(did, name);
	else
		set_err("download");
	cJSON_Delete(j);
}

static void do_delete(const char *id)
{
	char path[200];
	snprintf(path, sizeof path, "/me/drive/items/%s", id);
	long code;
	int r = graph(HTTPC_METHOD_DELETE, path, NULL, NULL, 0, NULL, &code);
	if (r != DLF_OK || code >= 300)
		set_err("delete");
	lock();
	char cur[64];
	util_strlcpy(cur, C.depth ? C.path[C.depth - 1].id : "", sizeof cur);
	unlock();
	do_list(cur);
	do_me();
}

/* ---------------------------------------------------------------- gestionar: carpeta nueva, nombre, mover, copiar, bajar a la SD */

static void do_mkdir(const char *parent, const char *name)
{
	if (!mkdir_in(parent, name, NULL, 0))
		set_err("manage");
	refresh_current();
}

static bool root_id(char *out, size_t n)
{
	static char rid[64];
	if (!rid[0]) {
		long code;
		cJSON *j = graph_json("/me/drive/root?$select=id", &code);
		const cJSON *i = cJSON_GetObjectItemCaseSensitive(j, "id");
		if (cJSON_IsString(i))
			util_strlcpy(rid, i->valuestring, sizeof rid);
		cJSON_Delete(j);
	}
	util_strlcpy(out, rid, n);
	return rid[0] != 0;
}

/* el id de una carpeta de destino ("" o "root": la raíz, que en parentReference va con su id de verdad) */
static bool parent_ref(const char *parent, char *out, size_t n)
{
	if (parent[0] && strcmp(parent, "root")) {
		util_strlcpy(out, parent, n);
		return true;
	}
	return root_id(out, n);
}

static bool patch_item(const char *id, cJSON *body)
{
	char *b = cJSON_PrintUnformatted(body);
	cJSON_Delete(body);
	if (!b)
		return false;
	char path[200];
	snprintf(path, sizeof path, "/me/drive/items/%s?@microsoft.graph.conflictBehavior=rename", id);
	long code = 0;
	int r = graph(DL_METHOD_PATCH, path, "application/json", b, strlen(b), NULL, &code);
	free(b);
	util_log("nube: PATCH %s (HTTP %ld)", id, code);
	return r == DLF_OK && code < 300;
}

static void do_rename(const char *id, const char *name)
{
	cJSON *b = cJSON_CreateObject();
	cJSON_AddStringToObject(b, "name", name);
	if (!patch_item(id, b))
		set_err("manage");
	refresh_current();
}

static void do_move(const char *id, const char *parent)
{
	char pid[64];
	bool ok = parent_ref(parent, pid, sizeof pid);
	if (ok) {
		cJSON *b = cJSON_CreateObject(), *pr = cJSON_CreateObject();
		cJSON_AddStringToObject(pr, "id", pid);
		cJSON_AddItemToObject(b, "parentReference", pr);
		ok = patch_item(id, b);
	}
	if (!ok)
		set_err("manage");
	refresh_current();
}

static int child_count(const char *parent)
{
	char path[200];
	items_path(parent, "?$select=id,folder", path, sizeof path);
	long code = 0;
	cJSON *j = graph_json(path, &code);
	const cJSON *f = cJSON_GetObjectItemCaseSensitive(j, "folder"), *c = f ? cJSON_GetObjectItemCaseSensitive(f, "childCount") : NULL;
	int n = cJSON_IsNumber(c) ? c->valueint : -1;
	cJSON_Delete(j);
	return n;
}

static void do_copy(const char *id, const char *parent)
{
	char pid[64];
	bool ok = parent_ref(parent, pid, sizeof pid);
	long code = 0;
	int n0 = ok ? child_count(pid) : -1;
	if (ok) {
		cJSON *b = cJSON_CreateObject(), *pr = cJSON_CreateObject();
		cJSON_AddStringToObject(pr, "id", pid);
		cJSON_AddItemToObject(b, "parentReference", pr);
		char *body = cJSON_PrintUnformatted(b);
		cJSON_Delete(b);
		char path[200];
		snprintf(path, sizeof path, "/me/drive/items/%s/copy?@microsoft.graph.conflictBehavior=rename", id);
		int r = graph(HTTPC_METHOD_POST, path, "application/json", body, body ? strlen(body) : 0, NULL, &code);
		free(body);
		ok = r == DLF_OK && code < 300; // 202: OneDrive lo copia por su cuenta
	}
	util_log("nube: copiar %s (HTTP %ld)", id, code);
	if (!ok)
		set_err("manage");
	// la copia la hace OneDrive por su cuenta: se espera (hasta un minuto) a que la carpeta tenga un elemento más
	for (int k = 0; ok && n0 >= 0 && k < 30 && !C.quit; k++) {
		svcSleepThread(2000000000ll);
		if (child_count(pid) > n0)
			break;
	}
	refresh_current();
	do_me();
}

/* baja un archivo de OneDrive a la carpeta dir de la SD (tal cual: sin instalar ni descomprimir) */
static bool dl_file_to(const char *id, const char *name, const char *dir)
{
	char path[300];
	snprintf(path, sizeof path, "/me/drive/items/%s", id); // (con $select, OneDrive personal no da el enlace de descarga)
	long code;
	cJSON *j = graph_json(path, &code);
	const cJSON *u = item_dl_url(j, id);
	u32 did = 0;
	bool ok = cJSON_IsString(u) && dl_add(u->valuestring, dir, "", DLA_NONE, "OneDrive", &did) == 0;
	if (ok)
		dl_set_name(did, name);
	cJSON_Delete(j);
	return ok;
}

/* una carpeta de OneDrive entera dentro de dir (que se crea) */
static bool dl_tree(const char *id, const char *dir, int depth)
{
	if (fsx_mkdirs(dir) < 0)
		return false;
	char next[2048];
	snprintf(next, sizeof next, "/me/drive/items/%s/children?$top=200&$select=id,name,folder", id);
	bool ok = true;
	for (int page = 0; page < 20 && next[0] && ok; page++) {
		long code = 0;
		cJSON *j = graph_json(next, &code);
		next[0] = 0;
		if (!j) {
			ok = false;
			break;
		}
		const cJSON *e;
		cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "value"))
		{
			const cJSON *ci = cJSON_GetObjectItemCaseSensitive(e, "id"), *cn = cJSON_GetObjectItemCaseSensitive(e, "name");
			if (!cJSON_IsString(ci) || !cJSON_IsString(cn) || !ok)
				continue;
			if (cJSON_GetObjectItemCaseSensitive(e, "folder")) {
				if (depth < 16) {
					char sub[700];
					snprintf(sub, sizeof sub, "%s/%s", dir, cn->valuestring);
					ok = dl_tree(ci->valuestring, sub, depth + 1);
				}
			} else
				ok = dl_file_to(ci->valuestring, cn->valuestring, dir);
		}
		const cJSON *nl = cJSON_GetObjectItemCaseSensitive(j, "@odata.nextLink");
		if (cJSON_IsString(nl))
			util_strlcpy(next, nl->valuestring, sizeof next);
		cJSON_Delete(j);
	}
	return ok;
}

static void do_download_to(const char *id, const char *name, const char *dir, bool is_dir)
{
	bool ok;
	if (is_dir) {
		char sub[700];
		snprintf(sub, sizeof sub, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", name);
		ok = dl_tree(id, sub, 0);
	} else
		ok = dl_file_to(id, name, dir);
	if (!ok)
		set_err("download");
}

/* abrir un archivo de la nube: se baja entero a la carpeta dir de la SD con el gestor de descargas (el mismo de
 * «Descargar a la SD», que ya sabe seguir redirecciones, reintentar y elegir entre httpc y libcurl), se espera
 * aquí a que acabe y la consola lo abre. Termina sin dejar rastro en la lista de descargas */
static void do_open(const char *id, const char *name, const char *dir)
{
	char path[300];
	snprintf(path, sizeof path, "/me/drive/items/%s", id); // (con $select, OneDrive personal no da el enlace de descarga)
	long code = 0;
	cJSON *j = graph_json(path, &code);
	const cJSON *u = item_dl_url(j, id);
	u32 did = 0;
	char old[720];
	snprintf(old, sizeof old, "sdmc:%s/%s", dir, name);
	if (!strcmp(dir, CLOUD_CACHE)) // (en la caché, la copia de la vez anterior sobra)
		remove(old);
	bool ok = cJSON_IsString(u) && fsx_mkdirs(dir) >= 0 && dl_add(u->valuestring, dir, "", DLA_NONE, "OneDrive", &did) == 0;
	cJSON_Delete(j);
	char got_path[700] = "";
	if (ok) {
		dl_set_name(did, name);
		DlItem *l = malloc(sizeof(DlItem) * DL_MAX);
		ok = l != NULL;
		for (bool fin = false; ok && !fin;) {
			if (C.open_cancel || C.quit) {
				dl_op(did, DL_CANCEL);
				ok = false;
				break;
			}
			int n = dl_list(l, DL_MAX), k = 0;
			while (k < n && l[k].id != did)
				k++;
			if (k == n) { // (ya no está: se quitó)
				ok = false;
				break;
			}
			C.info.open_got = l[k].done;
			if (l[k].total)
				C.info.open_size = l[k].total;
			if (l[k].st == DL_DONE)
				fin = true, util_strlcpy(got_path, l[k].path, sizeof got_path);
			else if (l[k].st == DL_FAIL || l[k].st == DL_CANCELED) {
				util_log("nube: abrir %s: la descarga falló (%s)", name, l[k].err);
				ok = false;
			} else
				svcSleepThread(100000000ll);
		}
		free(l);
		dl_op(did, DL_REMOVE); // (lo abierto no se queda en la lista de descargas)
	}
	ok = ok && got_path[0];
	util_log("nube: abrir %s -> %s (%s)", name, ok ? "bien" : "mal", got_path);
	lock();
	C.info.opening = false;
	C.info.open_ok = ok && !C.open_cancel;
	util_strlcpy(C.info.open_path, ok ? got_path : "", sizeof C.info.open_path);
	C.info.open_rev++;
	bump();
	unlock();
}

/* abrir sin bajarlo a la SD: su enlace de descarga y, en memoria, el disco «nube:» (netfile). Con wait (fotos), se
 * espera a que llegue entero; si no (música y documentos), se abre ya y lo que falta va llegando. Si no cabe en
 * memoria, se baja a la caché como antes */
static void do_stream(const char *id, const char *name, bool wait)
{
	char path[300];
	snprintf(path, sizeof path, "/me/drive/items/%s", id);
	long code = 0;
	cJSON *j = graph_json(path, &code);
	const cJSON *u = item_dl_url(j, id), *sz = cJSON_GetObjectItemCaseSensitive(j, "size");
	char np[300] = "";
	bool ok = cJSON_IsString(u) && cJSON_IsNumber(sz) && nf_open_url(u->valuestring, (u64)sz->valuedouble, name, np, sizeof np);
	cJSON_Delete(j);
	if (!ok && cJSON_IsString(u)) { // (no cabe en memoria: a la caché, como antes)
		do_open(id, name, CLOUD_CACHE);
		return;
	}
	if (ok) {
		C.info.open_size = (u64)(cJSON_IsNumber(sz) ? sz->valuedouble : 0);
		for (u64 got, tot; wait;) { // (las fotos: enteras, desde la memoria)
			bool done, failed;
			if (C.open_cancel || C.quit || !nf_progress(np, &got, &tot, &done, &failed) || failed) {
				ok = false;
				break;
			}
			C.info.open_got = got;
			if (done)
				break;
			svcSleepThread(100000000ll);
		}
	}
	util_log("nube: abrir sin bajar %s -> %s (%s)", name, ok ? "bien" : "mal", np);
	lock();
	C.info.opening = false;
	C.info.open_ok = ok && !C.open_cancel;
	util_strlcpy(C.info.open_path, ok ? np : "", sizeof C.info.open_path);
	C.info.open_rev++;
	bump();
	unlock();
}

static bool push_full(int type, const char *a, const char *b, const char *c, bool dir)
{
	lock();
	bool ok = C.nq < (int)(sizeof C.q / sizeof C.q[0]);
	if (ok) {
		Job *j = &C.q[C.nq++];
		j->type = type;
		util_strlcpy(j->a, a ? a : "", sizeof j->a);
		util_strlcpy(j->b, b ? b : "", sizeof j->b);
		util_strlcpy(j->c, c ? c : "", sizeof j->c);
		j->dir = dir;
	}
	unlock();
	LightEvent_Signal(&C.ev);
	return ok;
}

static void push(int type, const char *a, const char *b)
{
	push_full(type, a, b, NULL, false);
}

static void thread_main(void *arg)
{
	(void)arg;
	while (!C.quit) {
		LightEvent_WaitTimeout(&C.ev, 500 * 1000000ll);
		if (C.quit)
			break;
		if (!util_ip())
			continue;
		if (C.info.st == CLS_CODE)
			poll_code();
		if (C.info.st == CLS_ON && util_ms() > C.next_caps) {
			C.next_caps = util_ms() + 60000;
			bool queued = false;
			lock();
			for (int k = 0; k < C.nq; k++)
				queued |= C.q[k].type == J_CAPS;
			unlock();
			if (!queued && C.info.caps)
				push(J_CAPS, NULL, NULL);
		}
		if (C.info.st == CLS_ON && C.watch && !C.nq && !C.info.opening && util_ms() > C.next_watch) {
			C.next_watch = util_ms() + 4000; // (lo subido o borrado desde el móvil o el PC aparece en unos segundos)
			lock();
			bool loading = C.loading;
			unlock();
			if (!loading)
				refresh_current();
		}
		Job j;
		lock();
		bool have = C.nq > 0;
		if (have) {
			j = C.q[0];
			memmove(C.q, C.q + 1, sizeof C.q[0] * --C.nq);
			C.info.busy = true;
		}
		unlock();
		if (!have)
			continue;
		switch (j.type) {
		case J_CONNECT: do_connect(); break;
		case J_ME: do_me(); break;
		case J_LIST: do_list(j.a); break;
		case J_DOWNLOAD: do_download(j.a, j.b); break;
		case J_UPLOAD: do_upload(j.a, j.b, j.dir); break;
		case J_DELETE: do_delete(j.a); break;
		case J_CAPS: do_caps(); break;
		case J_MKDIR: do_mkdir(j.a, j.b); break;
		case J_RENAME: do_rename(j.a, j.b); break;
		case J_MOVE: do_move(j.a, j.b); break;
		case J_COPY: do_copy(j.a, j.b); break;
		case J_DLTO: do_download_to(j.a, j.b, j.c, j.dir); break;
		case J_OPEN: do_open(j.a, j.b, j.c); break;
		case J_STREAM: do_stream(j.a, j.b, j.dir); break;
		}
		lock();
		C.info.busy = C.nq > 0;
		bump();
		unlock();
	}
}

/* ------------------------------------------------------------ uso */
void cloud_init(void)
{
	nf_init();
	fsx_rmrf(CLOUD_CACHE); // lo abierto la vez anterior
	LightLock_Init(&C.lock);
	LightEvent_Init(&C.ev, RESET_ONESHOT);
	C.info.st = OD_CLIENT_ID[0] ? CLS_OFF : CLS_NOCFG;
	FILE *f = fopen(OD_FILE, "rb");
	if (f && C.info.st == CLS_OFF) {
		// entero: con la lista de capturas ya subidas puede pasar de decenas de KB
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fseek(f, 0, SEEK_SET);
		char *buf = sz > 0 && sz < 4 * 1024 * 1024 ? malloc(sz + 1) : NULL;
		size_t n = buf ? fread(buf, 1, sz, f) : 0;
		if (buf)
			buf[n] = 0;
		cJSON *j = buf ? cJSON_Parse(buf) : NULL;
		free(buf);
		const cJSON *r = cJSON_GetObjectItemCaseSensitive(j, "refresh"), *nm = cJSON_GetObjectItemCaseSensitive(j, "name"),
		            *em = cJSON_GetObjectItemCaseSensitive(j, "email");
		const cJSON *cp = cJSON_GetObjectItemCaseSensitive(j, "caps"), *fi = cJSON_GetObjectItemCaseSensitive(j, "folder_id"),
		            *ki = cJSON_GetObjectItemCaseSensitive(j, "caps_id");
		C.info.caps = cJSON_IsBool(cp) ? cJSON_IsTrue(cp) : true;
		if (cJSON_IsString(fi))
			util_strlcpy(C.folder_id, fi->valuestring, sizeof C.folder_id);
		if (cJSON_IsString(ki))
			util_strlcpy(C.caps_id, ki->valuestring, sizeof C.caps_id);
		cJSON *sh = cJSON_DetachItemFromObjectCaseSensitive(j, "shots");
		if (sh)
			C.shots = sh;
		if (cJSON_IsString(r) && r->valuestring[0]) {
			util_strlcpy(C.refresh, r->valuestring, sizeof C.refresh);
			if (cJSON_IsString(nm))
				util_strlcpy(C.info.name, nm->valuestring, sizeof C.info.name);
			if (cJSON_IsString(em))
				util_strlcpy(C.info.email, em->valuestring, sizeof C.info.email);
			C.info.st = CLS_ON;
		}
		cJSON_Delete(j);
	}
	if (f)
		fclose(f);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	C.thr = threadCreate(thread_main, NULL, 64 * 1024, prio + 1, -2, false);
	if (C.info.st == CLS_ON) {
		push(J_ME, NULL, NULL);
	}
	C.next_caps = util_ms() + 20000;
}

void cloud_exit(void)
{
	C.quit = true;
	LightEvent_Signal(&C.ev);
	if (C.thr) {
		threadJoin(C.thr, 5000000000ull);
		threadFree(C.thr);
		C.thr = NULL;
	}
	free(C.items);
	C.items = NULL;
}

void cloud_get(CloudInfo *out)
{
	lock();
	*out = C.info;
	unlock();
}

bool cl_connected(void)
{
	return C.info.st == CLS_ON;
}

void cloud_connect(void)
{
	if (C.info.st != CLS_OFF)
		return;
	lock();
	C.info.busy = true;
	C.info.err[0] = 0;
	bump();
	unlock();
	push(J_CONNECT, NULL, NULL);
}

void cloud_cancel(void)
{
	lock();
	if (C.info.st == CLS_CODE)
		C.info.st = CLS_OFF;
	bump();
	unlock();
}

void cloud_disconnect(void)
{
	forget();
}

void cloud_list(const char *id, const char *name)
{
	lock();
	if (!id[0])
		C.depth = 0;
	if (C.depth < DEPTH) {
		util_strlcpy(C.path[C.depth].id, id, sizeof C.path[0].id);
		util_strlcpy(C.path[C.depth].name, name, sizeof C.path[0].name);
		C.depth++;
	}
	C.loading = true;
	C.nitems = 0;
	bump();
	unlock();
	push(J_LIST, id, NULL);
}

void cloud_up(void)
{
	lock();
	if (C.depth > 1) {
		C.depth--;
		C.loading = true;
		C.nitems = 0;
		char id[64];
		util_strlcpy(id, C.path[C.depth - 1].id, sizeof id);
		bump();
		unlock();
		push(J_LIST, id, NULL);
		return;
	}
	unlock();
}

int cloud_depth(void)
{
	return C.depth;
}

const char *cloud_folder_name(void)
{
	return C.depth ? C.path[C.depth - 1].name : "OneDrive";
}

const char *cloud_folder_id(void)
{
	return C.depth ? C.path[C.depth - 1].id : "";
}

int cloud_items(CloudItem *out, int max, bool *loading)
{
	lock();
	int n = C.nitems < max ? C.nitems : max;
	if (n && C.items)
		memcpy(out, C.items, n * sizeof *out);
	*loading = C.loading;
	unlock();
	return n;
}

void cloud_download(const CloudItem *it)
{
	if (!it->dir)
		push(J_DOWNLOAD, it->id, it->name);
}

bool cloud_upload(const char *sd_path, const char *parent_id)
{
	return push_full(J_UPLOAD, sd_path, parent_id, NULL, false);
}

void cloud_delete(const CloudItem *it)
{
	push(J_DELETE, it->id, NULL);
}

void cloud_set_caps(bool on)
{
	lock();
	C.info.caps = on;
	bump();
	unlock();
	save_tokens();
}

void cloud_backup_now(void)
{
	push(J_CAPS, NULL, NULL);
}

void cloud_mkdir(const char *parent_id, const char *name)
{
	push(J_MKDIR, parent_id, name);
}

void cloud_rename(const CloudItem *it, const char *name)
{
	push(J_RENAME, it->id, name);
}

void cloud_move(const CloudItem *it, const char *parent_id)
{
	push(J_MOVE, it->id, parent_id);
}

void cloud_copy(const CloudItem *it, const char *parent_id)
{
	push(J_COPY, it->id, parent_id);
}

void cloud_download_to(const CloudItem *it, const char *sd_dir)
{
	push_full(J_DLTO, it->id, it->name, sd_dir, it->dir);
}

void cloud_upload_replace(const char *sd_path, const char *parent_id)
{
	push_full(J_UPLOAD, sd_path, parent_id, NULL, true);
}

void cloud_watch(bool on)
{
	if (on && !C.watch)
		C.next_watch = util_ms() + 4000;
	C.watch = on;
	if (on)
		LightEvent_Signal(&C.ev);
}

bool cloud_open_stream(const CloudItem *it, bool wait_full)
{
	lock();
	bool busy = C.info.opening;
	if (!busy) {
		C.info.opening = true;
		C.open_cancel = false;
		C.info.open_got = 0;
		C.info.open_size = it->size;
		util_strlcpy(C.info.open_name, it->name, sizeof C.info.open_name);
		bump();
	}
	unlock();
	return !busy && push_full(J_STREAM, it->id, it->name, NULL, wait_full);
}

bool cloud_open(const CloudItem *it, const char *sd_dir)
{
	lock();
	bool busy = C.info.opening;
	if (!busy) {
		C.info.opening = true;
		C.open_cancel = false;
		C.info.open_got = 0;
		C.info.open_size = it->size;
		util_strlcpy(C.info.open_name, it->name, sizeof C.info.open_name);
		bump();
	}
	unlock();
	return !busy && push_full(J_OPEN, it->id, it->name, sd_dir, false);
}

void cloud_open_cancel(void)
{
	C.open_cancel = true;
}

const char *cloud_app_folder_id(void)
{
	return C.folder_id;
}
