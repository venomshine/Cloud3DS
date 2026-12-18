/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "state.h"
#include "remote.h"
#include "util.h"

#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

AppState G;
static LightLock lock;
static int next_id = 1;

void state_init(void)
{
	LightLock_Init(&lock);
	memset(&G, 0, sizeof G);
	G.protect_sys = true;
	G.mdns = G.fbi_remote = G.shots_live = true;
	util_strlcpy(G.net_name, "i3ds", sizeof G.net_name);
	G.wifi = -1;
	G.upd_auto = true;
	G.mu_lid = true;
	G.nw_home = G.upd_6h = true;
	G.nw_mask = 1 | 2 | 8; /* versión nueva, descargas y solicitudes (NW_UPD | NW_DL | NW_REQ) */
	G.f_sysapart = G.f_pin = true;
	pin_regen();
}

void state_lock(void)
{
	LightLock_Lock(&lock);
}

bool state_trylock(void)
{
	return LightLock_TryLock(&lock) == 0;
}

void state_unlock(void)
{
	LightLock_Unlock(&lock);
}

void pin_regen(void)
{
	u8 b[4];
	util_rand_bytes(b, 4);
	u32 v = (b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24) % 10000;
	char pin[5];
	snprintf(pin, sizeof pin, "%04u", (unsigned)v);
	pin_set(pin);
}

/* el PIN se guarda en la SD: es el mismo en cada arranque hasta que se cambie */
bool pin_set(const char *pin)
{
	if (strlen(pin) != 4 || strspn(pin, "0123456789") != 4)
		return false;
	util_strlcpy(G.pin, pin, sizeof G.pin);
	util_rand_hex(G.qr_key, 8); /* el QR anterior deja de servir */
	G.pin_fails = 0;
	G.dirty_cfg = true;
	G.rev++;
	return true;
}

static bool under(const char *p, const char *root)
{
	size_t l = strlen(root);
	return strncasecmp(p, root, l) == 0 && (p[l] == 0 || p[l] == '/');
}

int mark_get(const char *path)
{
	for (int i = 0; i < G.marks_n; i++)
		if (strcasecmp(G.marks[i].path, path) == 0)
			return G.marks[i].color;
	return 0;
}

static void mark_remove(int i)
{
	G.marks[i] = G.marks[--G.marks_n];
}

void mark_set(const char *path, int color)
{
	if (strlen(path) >= sizeof G.marks[0].path)
		return;
	for (int i = 0; i < G.marks_n; i++)
		if (strcasecmp(G.marks[i].path, path) == 0) {
			if (color)
				G.marks[i].color = (u8)color;
			else
				mark_remove(i);
			G.dirty_cfg = true;
			G.fsrev++;
			return;
		}
	if (!color)
		return;
	if (G.marks_n == MAX_MARKS)
		mark_remove(0); /* lleno: se olvida la más antigua */
	util_strlcpy(G.marks[G.marks_n].path, path, sizeof G.marks[0].path);
	G.marks[G.marks_n++].color = (u8)color;
	G.dirty_cfg = true;
	G.fsrev++;
}

void mark_moved(const char *from, const char *to)
{
	size_t l = strlen(from);
	for (int i = 0; i < G.marks_n; i++)
		if (under(G.marks[i].path, from)) {
			char np[400];
			snprintf(np, sizeof np, "%s%s", to, G.marks[i].path + l);
			if (strlen(np) < sizeof G.marks[0].path)
				util_strlcpy(G.marks[i].path, np, sizeof G.marks[0].path);
			G.dirty_cfg = true;
		}
}

void mark_deleted(const char *path)
{
	for (int i = 0; i < G.marks_n;)
		if (under(G.marks[i].path, path)) {
			mark_remove(i);
			G.dirty_cfg = true;
		} else {
			i++;
		}
}

void device_rename(int i, const char *name)
{
	Device *d = &G.dev[i];
	if (name[0]) {
		util_strlcpy(d->name, name, sizeof d->name);
		d->named = NAME_CUSTOM;
	} else {
		util_strlcpy(d->name, d->model, sizeof d->name);
		d->named = NAME_AUTO;
		d->tried_ip[0] = 0; /* se vuelve a buscar en la red */
	}
	G.dirty_cfg = true;
	G.rev++;
}

void device_revoke(int i)
{
	Device *d = &G.dev[i];
	if (!d->used)
		return;
	util_strlcpy(G.revoked[G.revoked_next], d->token, sizeof G.revoked[0]);
	G.revoked_next = (G.revoked_next + 1) % MAX_REVOKED;
	event_add(EV_REVOKED, "", d->name, 0);
	d->used = false;
	G.dirty_cfg = true;
	G.rev++;
}

int xfer_begin(XferKind k, const char *name, const char *device, u64 total)
{
	/* reutiliza el hueco libre o el terminado más antiguo */
	int best = -1;
	u64 best_t = ~0ull;
	for (int i = 0; i < MAX_XFERS; i++) {
		Xfer *x = &G.xfers[i];
		if (x->st == XS_FREE) {
			best = i;
			break;
		}
		if (x->st != XS_RUNNING && x->t_end < best_t) {
			best = i;
			best_t = x->t_end;
		}
	}
	if (best < 0)
		return 0;
	Xfer *x = &G.xfers[best];
	memset(x, 0, sizeof *x);
	x->st = XS_RUNNING;
	x->kind = k;
	x->id = next_id++;
	util_strlcpy(x->name, name, sizeof x->name);
	util_strlcpy(x->device, device, sizeof x->device);
	x->total = total;
	x->t_start = x->spd_t = util_ms();
	G.rev++;
	return x->id;
}

Xfer *xfer_get(int id)
{
	if (id <= 0)
		return NULL;
	for (int i = 0; i < MAX_XFERS; i++)
		if (G.xfers[i].st != XS_FREE && G.xfers[i].id == id)
			return &G.xfers[i];
	return NULL;
}

void xfer_progress(int id, u64 done)
{
	Xfer *x = xfer_get(id);
	if (!x)
		return;
	x->done = done;
	u64 now = util_ms();
	u64 dt = now - x->spd_t;
	if (dt >= 500) {
		u64 inst = (done - x->spd_done) * 1000 / dt;
		x->speed = x->speed ? (x->speed * 6 + inst * 4) / 10 : inst;
		x->spd_t = now;
		x->spd_done = done;
	}
}

void xfer_end(int id, XferState st)
{
	Xfer *x = xfer_get(id);
	if (!x)
		return;
	x->st = st;
	x->t_end = util_ms();
	if (st == XS_DONE)
		x->done = x->total;
	G.rev++;
}

int xfer_active(void)
{
	int n = 0;
	for (int i = 0; i < MAX_XFERS; i++)
		if (G.xfers[i].st == XS_RUNNING)
			n++;
	return n;
}

void event_add(EventKind k, const char *name, const char *device, u64 size)
{
	G.hist_head = (G.hist_head + 1) % MAX_HISTORY;
	Event *e = &G.hist[G.hist_head];
	memset(e, 0, sizeof *e);
	e->kind = k;
	e->when = util_unix_now();
	e->size = size;
	util_strlcpy(e->name, name ? name : "", sizeof e->name);
	util_strlcpy(e->device, device ? device : "", sizeof e->device);
	if (G.hist_n < MAX_HISTORY)
		G.hist_n++;
	if (k != EV_PAIRED && k != EV_REVOKED && k != EV_PIN_LOCK)
		G.fsrev++;
	G.rev++;
	G.dirty_cfg = true;
}

void event_set_path(const char *path)
{
	if (!G.hist_n || !path)
		return;
	if (!strncmp(path, "sdmc:", 5))
		path += 5;
	util_strlcpy(G.hist[G.hist_head].path, path, sizeof G.hist[G.hist_head].path);
	G.rev++; // (que la pantalla lo vea aunque ya copiara el aviso sin su ruta)
	G.dirty_cfg = true;
}

const Event *event_at(int i)
{
	if (i < 0 || i >= G.hist_n)
		return NULL;
	return &G.hist[(G.hist_head - i + MAX_HISTORY) % MAX_HISTORY];
}

/* ---- config.json ---- */

static char *read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (n <= 0 || n > 512 * 1024) {
		fclose(f);
		return NULL;
	}
	char *b = malloc(n + 1);
	if (b && fread(b, 1, n, f) != (size_t)n) {
		free(b);
		b = NULL;
	}
	if (b)
		b[n] = 0;
	fclose(f);
	return b;
}

static const char *jstr(cJSON *o, const char *k)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsString(v) ? v->valuestring : "";
}

static double jnum(cJSON *o, const char *k, double def)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsNumber(v) ? v->valuedouble : def;
}

static bool jbool(cJSON *o, const char *k, bool def)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsBool(v) ? cJSON_IsTrue(v) : def;
}

/* la carpeta de datos se llamaba i3DS: la primera vez, lo que tenga pasa a i3DS. Primero de una vez (cambiarle
 * el nombre); si no se puede, cosa a cosa. Nunca se pisa lo que ya haya en la nueva (si existen las dos, eso se
 * queda en la vieja, intacto) ni se mueve un .3dsx (puede ser la propia app, abierta desde ahí). Lo que no se pudo
 * mover se queda donde estaba, sin perderse, y se vuelve a intentar la próxima vez */
static bool keep_in_old(const char *n)
{
	size_t l = strlen(n);
	return l > 5 && (!strcasecmp(n + l - 5, ".3dsx") || !strcasecmp(n + l - 5, ".smdh"));
}

static void data_migrate(void)
{
	struct stat st;
	if (stat(APP_DIR_OLD, &st) != 0 || !S_ISDIR(st.st_mode))
		return;
	DIR *d = opendir(APP_DIR_OLD);
	if (!d)
		return;
	char (*names)[256] = NULL;
	int n = 0, cap = 0;
	bool self = false;
	for (struct dirent *e; (e = readdir(d));) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		if (keep_in_old(e->d_name)) {
			self = true;
			continue;
		}
		if (n == cap) {
			int nc = cap ? cap * 2 : 32;
			char(*nn)[256] = realloc(names, nc * sizeof *nn);
			if (!nn)
				break;
			names = nn, cap = nc;
		}
		util_strlcpy(names[n++], e->d_name, sizeof names[0]);
	}
	closedir(d); // (se mueve después: cambiar cosas mientras se lee la carpeta no es seguro)
	bool whole = !self && stat(APP_DIR, &st) != 0 && rename(APP_DIR_OLD, APP_DIR) == 0;
	int moved = 0, kept = 0;
	if (!whole) {
		mkdir(APP_DIR, 0777);
		for (int i = 0; i < n; i++) {
			char a[300], b[300];
			snprintf(a, sizeof a, APP_DIR_OLD "/%s", names[i]);
			snprintf(b, sizeof b, APP_DIR "/%s", names[i]);
			if (stat(b, &st) != 0 && rename(a, b) == 0)
				moved++;
			else
				kept++;
		}
		if (!kept && !self)
			rmdir(APP_DIR_OLD); // (vacía: ya no hace falta)
	}
	free(names);
	if (whole)
		util_log("datos: " APP_DIR_OLD " ahora es " APP_DIR);
	else if (moved || kept)
		util_log("datos: %d cosas pasadas a " APP_DIR ", %d se quedan en " APP_DIR_OLD "%s", moved, kept, self ? " (con el .3dsx)" : "");
}

void config_load(void)
{
	mkdir("sdmc:/3ds", 0777);
	data_migrate();
	mkdir(APP_DIR, 0777);
	char *txt = read_file(CONFIG_PATH);
	if (!txt)
		return;
	cJSON *r = cJSON_Parse(txt);
	free(txt);
	if (!r)
		return;
	G.lang = (int)jnum(r, "lang", 0);
	G.light = jbool(r, "light", false);
	G.icon_style = (int)jnum(r, "icon_style", 0);
	if (G.icon_style < 0 || G.icon_style > 3)
		G.icon_style = 0;
	G.a11y_text = (int)jnum(r, "a11y_text", 0);
	if (G.a11y_text < 0 || G.a11y_text > 2)
		G.a11y_text = 0;
	G.a11y_bold = jbool(r, "a11y_bold", false);
	G.a11y_contrast = jbool(r, "a11y_contrast", false);
	G.a11y_motion = jbool(r, "a11y_motion", false);
	G.a11y_shapes = jbool(r, "a11y_shapes", false);
	G.a11y_sounds = jbool(r, "a11y_sounds", true);
	G.readonly = jbool(r, "readonly", false);
	G.protect_sys = jbool(r, "protect_sys", true);
	G.mdns = jbool(r, "mdns", true);
	G.fbi_remote = jbool(r, "fbi_remote", true);
	G.shots_live = jbool(r, "shots_live", true);
	if (jstr(r, "net_name")[0] && remote_name_ok(jstr(r, "net_name")) && strcmp(jstr(r, "net_name"), "cloud3ds")) // (el de antes, sin cambiar: el nuevo)
		util_strlcpy(G.net_name, jstr(r, "net_name"), sizeof G.net_name);
	G.qr_min = jbool(r, "qr_min", false);
	G.srv_off = jbool(r, "srv_off", false);
	G.upd_auto = jbool(r, "upd_auto", true);
	G.mu_lid = jbool(r, "mu_lid", true);
	G.cc_hide = (u16)jnum(r, "cc_hide", 0);
	G.nw_home = jbool(r, "nw_home", true);
	G.nw_mask = (u8)jnum(r, "nw_mask", 1 | 2 | 8);
	G.upd_6h = jbool(r, "upd_6h", true);
	util_strlcpy(G.nw_ver, jstr(r, "nw_ver"), sizeof G.nw_ver);
	G.f_sort = (u8)jnum(r, "f_sort", 0) % 4;
	G.f_desc = jbool(r, "f_desc", false);
	G.f_group = (u8)jnum(r, "f_group", 0) % 5;
	G.f_sysapart = jbool(r, "f_sysapart", true);
	G.ins_del = jbool(r, "ins_del", false);
	G.f_pin = jbool(r, "f_pin", true);
	G.f_grid = jbool(r, "f_grid", false);
	const char *pin = jstr(r, "pin"), *key = jstr(r, "qr_key");
	bool keep = strlen(pin) == 4 && strspn(pin, "0123456789") == 4 && strlen(key) == 8 && strspn(key, "0123456789abcdef") == 8;
	if (keep) {
		util_strlcpy(G.pin, pin, sizeof G.pin);
		util_strlcpy(G.qr_key, key, sizeof G.qr_key);
	}

	cJSON *devs = cJSON_GetObjectItemCaseSensitive(r, "devices"), *d;
	int i = 0;
	cJSON_ArrayForEach(d, devs)
	{
		if (i >= MAX_DEVICES)
			break;
		const char *tok = jstr(d, "token");
		if (strlen(tok) != 32)
			continue;
		Device *v = &G.dev[i++];
		v->used = true;
		util_strlcpy(v->token, tok, sizeof v->token);
		util_strlcpy(v->name, jstr(d, "name"), sizeof v->name);
		util_strlcpy(v->model, jstr(d, "model"), sizeof v->model);
		if (!v->model[0]) /* config de la 1.0.0: el nombre era el modelo */
			util_strlcpy(v->model, v->name, sizeof v->model);
		v->named = (u8)jnum(d, "named", NAME_AUTO);
		util_strlcpy(v->ip, jstr(d, "ip"), sizeof v->ip);
		v->kind = (int)jnum(d, "kind", 0);
		v->created = (u64)jnum(d, "created", 0);
		v->last_seen = (u64)jnum(d, "seen", 0);
	}

	/* historial: del más antiguo al más reciente */
	cJSON *marks = cJSON_GetObjectItemCaseSensitive(r, "marks"), *mk;
	cJSON_ArrayForEach(mk, marks)
	{
		int col = (int)jnum(mk, "c", 0);
		if (col >= 1 && col <= 6)
			mark_set(jstr(mk, "p"), col);
	}

	cJSON *hist = cJSON_GetObjectItemCaseSensitive(r, "history"), *e;
	cJSON_ArrayForEach(e, hist)
	{
		event_add((EventKind)jnum(e, "k", 0), jstr(e, "n"), jstr(e, "d"), (u64)jnum(e, "s", 0));
		G.hist[G.hist_head].when = (u64)jnum(e, "t", 0);
		util_strlcpy(G.hist[G.hist_head].path, jstr(e, "p"), sizeof G.hist[G.hist_head].path);
	}
	G.dirty_cfg = !keep; /* config antigua sin PIN: se guarda el de ahora */
	cJSON_Delete(r);
}

void config_save(void)
{
	cJSON *r = cJSON_CreateObject();
	cJSON_AddNumberToObject(r, "version", 1);
	cJSON_AddNumberToObject(r, "lang", G.lang);
	cJSON_AddBoolToObject(r, "light", G.light);
	cJSON_AddNumberToObject(r, "icon_style", G.icon_style);
	cJSON_AddNumberToObject(r, "a11y_text", G.a11y_text);
	cJSON_AddBoolToObject(r, "a11y_bold", G.a11y_bold);
	cJSON_AddBoolToObject(r, "a11y_contrast", G.a11y_contrast);
	cJSON_AddBoolToObject(r, "a11y_motion", G.a11y_motion);
	cJSON_AddBoolToObject(r, "a11y_shapes", G.a11y_shapes);
	cJSON_AddBoolToObject(r, "a11y_sounds", G.a11y_sounds);
	cJSON_AddBoolToObject(r, "readonly", G.readonly);
	cJSON_AddBoolToObject(r, "protect_sys", G.protect_sys);
	cJSON_AddBoolToObject(r, "mdns", G.mdns);
	cJSON_AddBoolToObject(r, "fbi_remote", G.fbi_remote);
	cJSON_AddBoolToObject(r, "shots_live", G.shots_live);
	cJSON_AddStringToObject(r, "net_name", G.net_name);
	cJSON_AddBoolToObject(r, "qr_min", G.qr_min);
	cJSON_AddBoolToObject(r, "srv_off", G.srv_off);
	cJSON_AddBoolToObject(r, "upd_auto", G.upd_auto);
	cJSON_AddBoolToObject(r, "mu_lid", G.mu_lid);
	cJSON_AddNumberToObject(r, "cc_hide", G.cc_hide);
	cJSON_AddBoolToObject(r, "nw_home", G.nw_home);
	cJSON_AddNumberToObject(r, "nw_mask", G.nw_mask);
	cJSON_AddBoolToObject(r, "upd_6h", G.upd_6h);
	cJSON_AddStringToObject(r, "nw_ver", G.nw_ver);
	cJSON_AddNumberToObject(r, "f_sort", G.f_sort);
	cJSON_AddBoolToObject(r, "f_desc", G.f_desc);
	cJSON_AddNumberToObject(r, "f_group", G.f_group);
	cJSON_AddBoolToObject(r, "f_sysapart", G.f_sysapart);
	cJSON_AddBoolToObject(r, "ins_del", G.ins_del);
	cJSON_AddBoolToObject(r, "f_pin", G.f_pin);
	cJSON_AddBoolToObject(r, "f_grid", G.f_grid);
	cJSON_AddStringToObject(r, "pin", G.pin);
	cJSON_AddStringToObject(r, "qr_key", G.qr_key);
	cJSON *devs = cJSON_AddArrayToObject(r, "devices");
	for (int i = 0; i < MAX_DEVICES; i++) {
		Device *v = &G.dev[i];
		if (!v->used)
			continue;
		cJSON *d = cJSON_CreateObject();
		cJSON_AddStringToObject(d, "token", v->token);
		cJSON_AddStringToObject(d, "name", v->name);
		cJSON_AddStringToObject(d, "model", v->model);
		cJSON_AddNumberToObject(d, "named", v->named);
		cJSON_AddStringToObject(d, "ip", v->ip);
		cJSON_AddNumberToObject(d, "kind", v->kind);
		cJSON_AddNumberToObject(d, "created", (double)v->created);
		cJSON_AddNumberToObject(d, "seen", (double)v->last_seen);
		cJSON_AddItemToArray(devs, d);
	}
	cJSON *marks = cJSON_AddArrayToObject(r, "marks");
	for (int i = 0; i < G.marks_n; i++) {
		cJSON *o = cJSON_CreateObject();
		cJSON_AddStringToObject(o, "p", G.marks[i].path);
		cJSON_AddNumberToObject(o, "c", G.marks[i].color);
		cJSON_AddItemToArray(marks, o);
	}
	cJSON *hist = cJSON_AddArrayToObject(r, "history");
	for (int i = G.hist_n - 1; i >= 0; i--) {
		const Event *e = event_at(i);
		cJSON *o = cJSON_CreateObject();
		cJSON_AddNumberToObject(o, "k", e->kind);
		cJSON_AddNumberToObject(o, "t", (double)e->when);
		cJSON_AddNumberToObject(o, "s", (double)e->size);
		cJSON_AddStringToObject(o, "n", e->name);
		cJSON_AddStringToObject(o, "d", e->device);
		if (e->path[0])
			cJSON_AddStringToObject(o, "p", e->path);
		cJSON_AddItemToArray(hist, o);
	}
	char *txt = cJSON_PrintUnformatted(r);
	cJSON_Delete(r);
	if (!txt)
		return;
	/* escritura atómica: archivo temporal y renombrar */
	const char *tmp = CONFIG_PATH ".tmp";
	FILE *f = fopen(tmp, "wb");
	if (f) {
		size_t n = strlen(txt);
		bool ok = fwrite(txt, 1, n, f) == n;
		ok = fclose(f) == 0 && ok;
		if (ok) {
			remove(CONFIG_PATH);
			rename(tmp, CONFIG_PATH);
		}
	}
	free(txt);
	G.dirty_cfg = false;
}
