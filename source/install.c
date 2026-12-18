/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
/* Instalar CIA, siguiendo a FBI (source/fbi/action/installcias.c) con dos
 * diferencias a propósito, por seguridad:
 *  - Nunca se borra el título instalado antes (FBI hace AM_DeleteTitle y
 *    AM_DeleteTicket): así no se pueden perder partidas. AM acepta la misma
 *    versión o una más nueva encima; si ya hay una más nueva, se explica.
 *  - Solo títulos que van a la SD. Los del sistema, DSiWare y firmware (NAND)
 *    se rechazan siempre. */
#include "install.h"
#include "fsx.h"
#include "state.h"
#include "util.h"
#include "zcia.h"

#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "titles.h"

#define SELF_TID 0x000400000C13D500ull
#define CHUNK    (256 * 1024)

static struct {
	LightLock lock;
	LightEvent ev;
	Thread thr;
	volatile bool quit;
	InsReq q[MAX_INS];
	int next_id;
	volatile bool streaming; /* se está instalando un CIA mientras se descarga (ins_stream_*) */
	volatile bool fetching;  /* se descarga a la SD, en varias conexiones, un CIA que se instalará al acabar (dl) */
	InsReq sinfo;            /* (su nombre e icono, en cuanto se saben: ins_stream_info) */
	int sgen;
} I;

/* ---------- leer el CIA ---------- */

static u32 rd32le(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u64 rd64le(const u8 *p) { return rd32le(p) | (u64)rd32le(p + 4) << 32; }
static u64 rd64be(const u8 *p)
{
	u64 v = 0;
	for (int i = 0; i < 8; i++)
		v = v << 8 | p[i];
	return v;
}
static u64 al64(u64 x) { return (x + 63) & ~63ull; }

static u32 morton(u32 x, u32 y)
{
	static const u8 tbl[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
	return tbl[x & 7] | (tbl[y & 7] << 1);
}

static void utf16_field(char *out, size_t n, const u8 *p, int chars)
{
	u16 tmp[0x81] = {0};
	for (int i = 0; i < chars && i < 0x80; i++)
		tmp[i] = p[i * 2] | p[i * 2 + 1] << 8;
	util_utf16_to_utf8(out, n, tmp, chars);
}

/* idioma del SMDH según la consola: 0 ja, 1 en, 2 fr, 3 de, 4 it, 5 es… */
static int smdh_lang(void)
{
	u8 l = 1;
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetSystemLanguage(&l);
		cfguExit();
	}
	return l < 16 ? l : 1;
}

/* cabecera del CIA → título, versión y, si hay meta, el SMDH (nombre e icono) */
/* título, editor e icono del SMDH */
static void smdh_fill(const u8 *smdh, InsReq *r)
{
	int l = smdh_lang();
	const u8 *ti = smdh + 8 + l * 0x200;
	if (!ti[0] && !ti[1])
		ti = smdh + 8 + 1 * 0x200; /* sin ese idioma: inglés */
	utf16_field(r->title, sizeof r->title, ti, 0x40);
	utf16_field(r->publisher, sizeof r->publisher, ti + 0x180, 0x40);
	const u16 *ic = (const u16 *)(smdh + 0x24C0);
	for (int y = 0; y < 48; y++)
		for (int x = 0; x < 48; x++)
			r->icon[y * 48 + x] = ic[((y >> 3) * 6 + (x >> 3)) * 64 + morton(x, y)];
	r->has_icon = true;
}

/* ID y versión del TMD: t son los primeros 0x300 bytes del TMD */
static bool tmd_fill(const u8 *t, InsReq *r)
{
	u32 st = (u32)t[0] << 24 | t[1] << 16 | t[2] << 8 | t[3];
	int sig = st == 0x10003 ? 0x23C : st == 0x10004 ? 0x13C : st == 0x10005 ? 0x7C : -1;
	if (sig < 0 || 4 + sig + 0x9E > 0x300)
		return false;
	const u8 *hd = t + 4 + sig;
	r->tid = rd64be(hd + 0x4C);
	r->ver = (u16)(hd[0x9C] << 8 | hd[0x9D]);
	return true;
}

/* .zcia: lo mismo que cia_info, pero de lo que sale al descomprimir el principio (y el SMDH de los metadatos) */
static bool zcia_info(const char *path, InsReq *r)
{
	Handle in;
	if (R_FAILED(fsx_open(path, FS_OPEN_READ, &in)))
		return false;
	ZciaHdr z;
	bool ok = false;
	if (zcia_header(in, &z)) {
		r->size = z.usize;
		r->zcia = true;
		u8 *smdh = malloc(0x36C0);
		if (smdh && zcia_smdh(in, &z, smdh, 0x36C0))
			smdh_fill(smdh, r);
		free(smdh);
		const u32 HEAD = 48 * 1024; /* la cabecera, los certificados, el ticket y el TMD caben de sobra */
		u8 *h = malloc(HEAD);
		const char *e = NULL;
		ZciaRd *rd = h ? zcia_begin(in, &z, &e) : NULL;
		long n = rd ? zcia_read(rd, h, HEAD, &e) : -1;
		zcia_end(rd);
		if (n >= 0x2020) {
			u32 hs = rd32le(h), cs = rd32le(h + 8), tk = rd32le(h + 0xC), tmd = rd32le(h + 0x10);
			u64 to = al64(hs) + al64(cs) + al64(tk);
			ok = hs == 0x2020 && tmd >= 0x200 && to + 0x300 <= (u64)n && tmd_fill(h + to, r);
		} else if (e && !strcmp(e, "no_zstd")) {
			ok = true; /* sin zstd no se sabe el ID; install_one lo dirá */
		}
		free(h);
	}
	FSFILE_Close(in);
	return ok;
}

/* el SMDH «icon» del ExeFS del primer contenido (en co), si va sin cifrar */
static void exefs_icon(FILE *f, u64 co, InsReq *r)
{
	u8 *b = malloc(0x36C0);
	if (!b)
		return;
	fseeko(f, (off_t)co, SEEK_SET);
	if (fread(b, 1, 0x200, f) == 0x200 && !memcmp(b + 0x100, "NCCH", 4) && (b[0x18F] & 0x04) && rd32le(b + 0x1A0)) {
		u64 eo = co + (u64)rd32le(b + 0x1A0) * 0x200;
		fseeko(f, (off_t)eo, SEEK_SET);
		if (fread(b, 1, 0x200, f) == 0x200)
			for (int i = 0; i < 10; i++) {
				const u8 *e = b + i * 16;
				if (!memcmp(e, "icon", 5) && rd32le(e + 12) >= 0x36C0) {
					fseeko(f, (off_t)(eo + 0x200 + rd32le(e + 8)), SEEK_SET);
					if (fread(b, 1, 0x36C0, f) == 0x36C0 && !memcmp(b, "SMDH", 4))
						smdh_fill(b, r);
					break;
				}
			}
	}
	free(b);
}

static bool cia_info(const char *path, InsReq *r)
{
	if (zcia_is_name(path))
		return zcia_info(path, r);
	char full[300];
	snprintf(full, sizeof full, "sdmc:%s", path);
	FILE *f = fopen(full, "rb");
	if (!f)
		return false;
	u8 h[0x20];
	bool ok = fread(h, 1, sizeof h, f) == sizeof h;
	u32 hs = rd32le(h), cs = rd32le(h + 8), tk = rd32le(h + 0xC), tmd = rd32le(h + 0x10), meta = rd32le(h + 0x14);
	u64 content = rd64le(h + 0x18);
	fseeko(f, 0, SEEK_END);
	r->size = (u64)ftello(f);
	if (ok && hs == 0x2020 && tmd >= 0x200) {
		u64 to = al64(hs) + al64(cs) + al64(tk);
		u8 t[0x300];
		fseeko(f, (off_t)to, SEEK_SET);
		if (fread(t, 1, sizeof t, f) == sizeof t && !tmd_fill(t, r))
			ok = false;
		if (ok && meta >= 0x400 + 0x36C0) {
			u64 mo = to + al64(tmd) + al64(content);
			u8 *smdh = malloc(0x36C0);
			if (smdh) {
				fseeko(f, (off_t)(mo + 0x400), SEEK_SET);
				if (fread(smdh, 1, 0x36C0, f) == 0x36C0 && !memcmp(smdh, "SMDH", 4))
					smdh_fill(smdh, r);
				free(smdh);
			}
		}
		if (ok && !r->has_icon) // sin metadatos: el «icon» del ExeFS (si el contenido no va cifrado)
			exefs_icon(f, to + al64(tmd), r);
		if (ok && !r->has_icon) { // o el del título, si ya está instalado
			u8 *sm = malloc(0x36C0);
			if (sm && title_smdh(r->tid, sm))
				smdh_fill(sm, r);
			free(sm);
		}
	} else {
		ok = false;
	}
	fclose(f);
	return ok;
}

/* destino según el ID, igual que fs_get_title_destination() de FBI */
static bool goes_to_nand(u64 tid)
{
	u16 platform = (u16)(tid >> 48), category = (u16)(tid >> 32);
	u8 variation = (u8)tid;
	return platform == 0x0003 || (platform == 0x0004 && ((category & 0x8011) != 0 || (category == 0x0000 && variation == 0x02)));
}

static int installed_version(u64 tid)
{
	int v = -1;
	if (R_SUCCEEDED(amInit())) {
		AM_TitleEntry e;
		if (R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &tid, &e)))
			v = e.version;
		amExit();
	}
	return v;
}

/* datos de un CIA para enseñarlos (explorador de la consola), sin pedir instalarlo */
bool ins_icon(const char *path, u16 *px)
{
	InsReq *r = malloc(sizeof *r); /* solo se lee la cabecera: vale desde cualquier hilo */
	if (!r)
		return false;
	memset(r, 0, sizeof *r);
	bool ok = cia_info(path, r) && r->has_icon;
	if (ok)
		memcpy(px, r->icon, sizeof r->icon);
	free(r);
	return ok;
}

bool ins_peek(const char *path, InsReq *out)
{
	memset(out, 0, sizeof *out);
	util_strlcpy(out->path, path, sizeof out->path);
	if (!cia_info(path, out))
		return false;
	out->inst_ver = installed_version(out->tid);
	out->self = out->tid == SELF_TID;
	out->n3ds_only = ((out->tid >> 28) & 0xF) == 2;
	return true;
}

/* ---------- cola ---------- */

static InsReq *find(int id)
{
	for (int i = 0; i < MAX_INS; i++)
		if (I.q[i].st != INS_FREE && I.q[i].id == id)
			return &I.q[i];
	return NULL;
}

int ins_request(const char *path, const char *device, bool uploaded, char *err, size_t errn)
{
	const char *dot = strrchr(path, '.');
	if (!dot || (strcasecmp(dot, ".cia") && strcasecmp(dot, ".zcia"))) {
		util_strlcpy(err, "not_cia", errn);
		return -1;
	}
	InsReq *r = malloc(sizeof *r);
	if (!r) {
		util_strlcpy(err, "memory", errn);
		return -1;
	}
	memset(r, 0, sizeof *r);
	util_strlcpy(r->path, path, sizeof r->path);
	const char *b = strrchr(path, '/');
	util_strlcpy(r->file, b ? b + 1 : path, sizeof r->file);
	util_strlcpy(r->device, device, sizeof r->device);
	r->uploaded = uploaded;
	bool parsed = cia_info(path, r);
	/* la consola lee el CIA por su cuenta (como FBI): si AM no lo entiende, no se instala.
	 * Un .zcia AM no lo puede leer comprimido: vale lo que se sacó al descomprimir el principio */
	Handle fh;
	bool am_ok = r->zcia && parsed;
	if (am_ok)
		r->need = r->size; /* (aproximado: lo que mide el CIA) */
	else if (!r->zcia && R_SUCCEEDED(fsx_open(path, FS_OPEN_READ, &fh))) {
		if (R_SUCCEEDED(amInit())) {
			AM_TitleEntry e;
			if (R_SUCCEEDED(AM_GetCiaFileInfo(MEDIATYPE_SD, &e, fh))) {
				r->tid = e.titleID;
				r->ver = e.version;
				am_ok = true;
			}
			u64 need = 0;
			if (am_ok && R_SUCCEEDED(AM_GetCiaRequiredSpace(&need, MEDIATYPE_SD, fh)))
				r->need = need;
			amExit();
		}
		FSFILE_Close(fh);
	}
	if (!am_ok) {
		util_log("instalar: AM no reconoce %s (cabecera %s)", path, parsed ? "bien" : "mal");
		free(r);
		util_strlcpy(err, "bad_cia", errn);
		return -1;
	}
	if (r->tid && goes_to_nand(r->tid)) {
		util_log("instalar: %s es un título del sistema o DSiWare (%016llX): rechazado", path, (unsigned long long)r->tid);
		free(r);
		util_strlcpy(err, "system_title", errn);
		return -1;
	}
	r->n3ds_only = ((r->tid >> 28) & 0xF) == 2;
	if (!r->title[0]) {
		util_strlcpy(r->title, r->file, sizeof r->title);
		char *d = strrchr(r->title, '.');
		if (d)
			*d = 0;
	}
	r->self = r->tid == SELF_TID;
	r->inst_ver = installed_version(r->tid);
	util_log("instalar: %s (%016llX v%u, instalada %d) pedido por %s", path, (unsigned long long)r->tid, r->ver, r->inst_ver,
	         device);
	LightLock_Lock(&I.lock);
	int slot = -1;
	for (int i = 0; i < MAX_INS && slot < 0; i++)
		if (I.q[i].st == INS_FREE)
			slot = i;
	/* lleno: se reutiliza el terminado más antiguo */
	for (int i = 0; i < MAX_INS && slot < 0; i++)
		if (I.q[i].st >= INS_DONE)
			slot = i;
	for (int i = 0; i < MAX_INS; i++) /* el mismo archivo ya está pendiente */
		if (I.q[i].st == INS_PENDING && !strcasecmp(I.q[i].path, path))
			slot = -2;
	int id = -1;
	if (slot >= 0) {
		r->id = ++I.next_id;
		r->st = INS_PENDING;
		I.q[slot] = *r;
		id = r->id;
	}
	LightLock_Unlock(&I.lock);
	free(r);
	if (id < 0)
		util_strlcpy(err, slot == -2 ? "already" : "full", errn);
	return id;
}

void ins_decide(int id, int what)
{
	char del[MAX_INS][256], name[MAX_INS][128];
	int nd = 0;
	LightLock_Lock(&I.lock);
	for (int i = 0; i < MAX_INS; i++) {
		InsReq *r = &I.q[i];
		if (r->st != INS_PENDING || (id >= 0 && r->id != id))
			continue;
		/* ni i3DS (se actualiza desde Ajustes) ni bajar de versión: se quedan guardados */
		if ((what == INS_ACCEPT || what == INS_ACCEPT_DEL) && !r->self && !(r->inst_ver >= 0 && r->inst_ver > r->ver))
			r->st = INS_QUEUED, r->del_after = what == INS_ACCEPT_DEL && r->uploaded;
		else
			r->st = what == INS_REJECT ? INS_REJECTED : INS_KEPT, r->t_end = util_ms();
		/* rechazar lo que se acaba de subir para instalar es cancelar la copia: se borra */
		if (what == INS_REJECT && r->uploaded) {
			util_strlcpy(del[nd], r->path, sizeof del[0]);
			util_strlcpy(name[nd], r->file, sizeof name[0]);
			r->deleted = true;
			nd++;
		}
	}
	LightLock_Unlock(&I.lock);
	LightEvent_Signal(&I.ev);
	for (int i = 0; i < nd; i++) {
		if (fsx_rmrf(del[i]) != 0)
			continue;
		state_lock();
		mark_deleted(del[i]);
		event_add(EV_DELETE, name[i], G.console, 0);
		state_unlock();
	}
}

void ins_mark_fetched(int id)
{
	LightLock_Lock(&I.lock);
	for (int i = 0; i < MAX_INS; i++)
		if (I.q[i].id == id)
			I.q[i].fetched = true;
	LightLock_Unlock(&I.lock);
}

void ins_mark_web(int id)
{
	LightLock_Lock(&I.lock);
	for (int i = 0; i < MAX_INS; i++)
		if (I.q[i].id == id)
			I.q[i].web_ok = true;
	LightLock_Unlock(&I.lock);
}

int ins_pending(void)
{
	int n = 0;
	LightLock_Lock(&I.lock);
	for (int i = 0; i < MAX_INS; i++)
		n += I.q[i].st == INS_PENDING;
	LightLock_Unlock(&I.lock);
	return n;
}

bool ins_busy(void)
{
	bool b = false;
	LightLock_Lock(&I.lock);
	for (int i = 0; i < MAX_INS; i++)
		b |= I.q[i].st == INS_QUEUED || I.q[i].st == INS_RUNNING;
	LightLock_Unlock(&I.lock);
	return b;
}

int ins_snapshot(InsReq *out, int max)
{
	int n = 0;
	LightLock_Lock(&I.lock);
	/* por orden de llegada */
	for (int id = 0; id <= I.next_id && n < max; id++)
		for (int i = 0; i < MAX_INS; i++)
			if (I.q[i].st != INS_FREE && I.q[i].id == id && n < max)
				out[n++] = I.q[i];
	LightLock_Unlock(&I.lock);
	return n;
}

const char *ins_ver_text(u16 v, char *buf, size_t n)
{
	snprintf(buf, n, "%u.%u.%u", v >> 10, (v >> 4) & 0x3F, v & 0xF);
	return buf;
}

/* ---------- instalar ---------- */

static void set_progress(int id, u64 done)
{
	LightLock_Lock(&I.lock);
	InsReq *r = find(id);
	if (r)
		r->done = done;
	LightLock_Unlock(&I.lock);
}

/* seed de los juegos que la usan (de 2015 en adelante): sin ella no arrancan.
 * Como FBI: primero un archivo en la SD, si no, el servidor de Nintendo. */
static Result add_seed(u64 tid, const u8 *seed)
{
	u32 *cmd = getThreadCommandBuffer();
	cmd[0] = 0x087A0180;
	cmd[1] = (u32)tid;
	cmd[2] = (u32)(tid >> 32);
	memcpy(&cmd[3], seed, 16);
	Result r = svcSendSyncRequest(*fsGetSessionHandle());
	return R_FAILED(r) ? r : (Result)cmd[1];
}

static size_t seed_cb(char *d, size_t sz, size_t nm, void *u)
{
	u8 *b = u;
	size_t n = sz * nm;
	if (b[16] + n > 16)
		return 0;
	memcpy(b + b[16], d, n);
	b[16] += (u8)n;
	return n;
}

static void install_seed(u64 tid)
{
	u8 seed[17] = {0};
	char p[64];
	bool have = false;
	static const char *const DIRS[] = {"sdmc:/3ds/i3DS/seeds", "sdmc:/3ds/Cloud3DS/seeds", "sdmc:/fbi/seed"}; // (la de antes, por si algo no se pudo mover)
	for (int i = 0; i < 3 && !have; i++) {
		snprintf(p, sizeof p, "%s/%016llX.dat", DIRS[i], (unsigned long long)tid);
		FILE *f = fopen(p, "rb");
		if (f) {
			have = fread(seed, 1, 16, f) == 16;
			fclose(f);
		}
	}
	const char *from = have ? "SD" : "Nintendo";
	if (!have) {
		u8 region = CFG_REGION_USA;
		if (R_SUCCEEDED(cfguInit())) {
			CFGU_SecureInfoGetRegion(&region);
			cfguExit();
		}
		static const char *const RG[] = {"JP", "US", "GB", "GB", "HK", "KR", "TW"};
		if (region > CFG_REGION_TWN)
			return;
		char url[128];
		snprintf(url, sizeof url, "https://kagiya-ctr.cdn.nintendo.net/title/0x%016llX/ext_key?country=%s", (unsigned long long)tid,
		         RG[region]);
		CURL *c = curl_easy_init();
		if (!c)
			return;
		long code = 0;
		curl_easy_setopt(c, CURLOPT_URL, url);
		curl_easy_setopt(c, CURLOPT_USERAGENT, "i3DS/" APP_VERSION " (Nintendo 3DS; libcurl)");
		curl_easy_setopt(c, CURLOPT_CAINFO, "romfs:/certs/cacert.pem");
		curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
		curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
		curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, seed_cb);
		curl_easy_setopt(c, CURLOPT_WRITEDATA, (void *)seed);
		CURLcode cr = curl_easy_perform(c);
		curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
		curl_easy_cleanup(c);
		have = cr == CURLE_OK && code == 200 && seed[16] == 16;
		if (!have) { /* la mayoría de juegos no tienen seed: es lo normal */
			util_log("instalar: sin seed para %016llX (curl %d, HTTP %ld)", (unsigned long long)tid, (int)cr, code);
			return;
		}
	}
	Result r = add_seed(tid, seed);
	util_log("instalar: seed de %016llX desde %s: 0x%08lX", (unsigned long long)tid, from, (unsigned long)r);
}

/* errores de AM en palabras (descripciones como las que documenta 3dsDL) */
static const char *am_error(Result r)
{
	int d = R_DESCRIPTION(r);
	if (d == 39)
		return "newer";
	if (d == 1020) // (0xC8E083FC) esa misma versión ya está instalada
		return "same";
	if (d == 37)
		return "damaged";
	if (d == 4)
		return "am_busy";
	return "am";
}

static const char *install_one(const InsReq *r, int xid)
{
	u64 fr = 0, tot = 0;
	if (r->need && fsx_space(&fr, &tot) && fr < r->need) {
		util_log("instalar: hacen falta %llu bytes y quedan %llu", (unsigned long long)r->need, (unsigned long long)fr);
		return "no_space";
	}
	Handle in;
	if (R_FAILED(fsx_open(r->path, FS_OPEN_READ, &in)))
		return "not_found";
	ZciaRd *zr = NULL; /* .zcia: lo que se escribe en AM sale de descomprimir */
	if (r->zcia) {
		ZciaHdr z;
		const char *ze = "bad_zcia";
		if (!zcia_header(in, &z) || !(zr = zcia_begin(in, &z, &ze))) {
			FSFILE_Close(in);
			return ze;
		}
	}
	u8 *buf = malloc(CHUNK);
	if (!buf || R_FAILED(amInit())) {
		free(buf);
		zcia_end(zr);
		FSFILE_Close(in);
		return "am";
	}
	/* una SD sin ningún título instalado aún no tiene base de datos: se crea, como FBI */
	bool avail = true;
	if (R_SUCCEEDED(AM_QueryAvailableExternalTitleDatabase(&avail)) && !avail)
		AM_InitializeExternalTitleDatabase(false);
	Handle h = 0;
	Result res = AM_StartCiaInstall(MEDIATYPE_SD, &h);
	const char *e = NULL;
	if (R_FAILED(res)) {
		util_log("instalar: AM_StartCiaInstall 0x%08lX", (unsigned long)res);
		e = am_error(res);
		h = 0;
	}
	u64 off = 0;
	while (!e && off < r->size) {
		u32 got = 0, w = 0;
		u32 want = r->size - off > CHUNK ? CHUNK : (u32)(r->size - off);
		if (zr) {
			long n = zcia_read(zr, buf, want, &e);
			if (n <= 0) {
				if (!e)
					e = "bad_zcia"; /* terminó antes de lo que dice su cabecera */
				break;
			}
			got = (u32)n;
		} else {
			res = FSFILE_Read(in, &got, off, buf, want);
			if (R_FAILED(res) || !got) {
				e = "io";
				break;
			}
		}
		res = FSFILE_Write(h, &w, off, buf, got, 0);
		if (R_FAILED(res) || w != got) {
			util_log("instalar: escribir 0x%08lX en %llu", (unsigned long)res, (unsigned long long)off);
			e = am_error(res);
			break;
		}
		off += got;
		set_progress(r->id, off);
		state_lock();
		xfer_progress(xid, off);
		state_unlock();
		if (I.quit)
			e = "canceled";
	}
	zcia_end(zr);
	FSFILE_Close(in);
	free(buf);
	if (e) {
		if (h)
			AM_CancelCIAInstall(h);
	} else if (R_FAILED(res = AM_FinishCiaInstall(h))) {
		util_log("instalar: AM_FinishCiaInstall 0x%08lX", (unsigned long)res);
		e = am_error(res);
	}
	amExit();
	if (!e)
		install_seed(r->tid);
	return e;
}

/* ---------- instalar mientras se descarga ----------
 * Como FBI: los bytes van a AM según llegan, sin guardar el .cia en la SD. Antes de empezar se
 * leen la cabecera y el TMD (los primeros KB) para hacer las mismas comprobaciones que al
 * instalar desde la SD: solo títulos que van a la SD, y i3DS no se instala así. */
struct InsStream {
	Handle h;
	u64 tid, off;
	u16 ver;
	u8 *buf; // lo que llega se junta aquí y se escribe en bloques de STREAM_BLK
	size_t nbuf;
	u64 pos;     // bytes recibidos
	CiaPeek *pk; // el icono, al vuelo
};
#define STREAM_BLK (64 * 1024)


static void sinfo_set(const u8 *smdh, u64 tid)
{
	InsReq *r = malloc(sizeof *r);
	if (!r)
		return;
	memset(r, 0, sizeof *r);
	smdh_fill(smdh, r);
	r->tid = tid;
	LightLock_Lock(&I.lock);
	I.sinfo = *r;
	I.sgen++;
	LightLock_Unlock(&I.lock);
	free(r);
}

bool ins_stream_info(InsReq *out, int *gen)
{
	LightLock_Lock(&I.lock);
	bool ok = I.sinfo.has_icon;
	if (ok)
		*out = I.sinfo;
	*gen = I.sgen;
	LightLock_Unlock(&I.lock);
	return ok;
}

/* el icono, al vuelo: la cabecera del CIA, la NCCH del contenido, la de su ExeFS y el SMDH «icon» (solo si va sin
 * cifrar). Lo que llega puede venir desordenado (varias conexiones): lo que no toca, se pasa por alto */
struct CiaPeek {
	u64 co;      // dónde empieza el contenido
	u64 exo;     // dónde empieza el ExeFS
	u64 meta;    // dónde está el SMDH de la sección «meta» del CIA, al final (0: no tiene)
	u64 tid;
	int stage;   // -1 cabecera del CIA, 0 cabecera NCCH, 1 cabecera ExeFS, 2 SMDH, 3 hecho (o no se puede)
	u64 want;    // dónde empieza lo que se busca
	u32 wlen, got;
	u8 cap[0x36C0];
};

void ins_info_reset(void)
{
	LightLock_Lock(&I.lock);
	memset(&I.sinfo, 0, sizeof I.sinfo);
	I.sgen++;
	LightLock_Unlock(&I.lock);
}

CiaPeek *ins_peek_new(void)
{
	CiaPeek *k = calloc(1, sizeof *k);
	if (k)
		k->stage = -1, k->want = 0, k->wlen = 0x20;
	return k;
}

void ins_peek_free(CiaPeek *k)
{
	free(k);
}

static void peek_found_tid(CiaPeek *k, u64 tid)
{
	if (k->tid || !tid)
		return;
	k->tid = tid;
	u8 *sm = malloc(0x36C0); // ya instalado (una actualización o reinstalarlo): el del sistema, ya
	if (sm && title_smdh(tid, sm))
		sinfo_set(sm, tid);
	free(sm);
}

// lo que llega [at, at + n)
void ins_peek_feed(CiaPeek *k, u64 at, const void *dv, size_t n)
{
	const u8 *d = dv;
	while (k && k->stage < 3 && n) {
		u64 a = k->want + k->got, e = k->want + k->wlen, p0 = at, p1 = at + n;
		if (p1 <= a || p0 > a)
			return; // no es lo que toca (aún no llega, o es de más adelante)
		u64 b = p1 < e ? p1 : e;
		memcpy(k->cap + k->got, d + (a - p0), (size_t)(b - a));
		k->got += (u32)(b - a);
		if (k->got < k->wlen)
			return;
		const u8 *c = k->cap;
		if (k->stage == -1) { // cabecera del CIA: dónde empieza el contenido
			if (rd32le(c) != 0x2020) {
				k->stage = 3;
				return;
			}
			k->co = al64(rd32le(c)) + al64(rd32le(c + 8)) + al64(rd32le(c + 0xC)) + al64(rd32le(c + 0x10));
			if (rd32le(c + 0x14) >= 0x400 + 0x36C0) // (la «meta» lleva el mismo icono, sin cifrar nunca)
				k->meta = k->co + al64(rd64le(c + 0x18)) + 0x400;
			k->stage = 0, k->want = k->co, k->wlen = 0x200, k->got = 0;
		} else if (k->stage == 0) { // cabecera NCCH: el título y el ExeFS, si el contenido no va cifrado
			u32 eo = rd32le(c + 0x1A0);
			if (memcmp(c + 0x100, "NCCH", 4)) {
				k->stage = 3;
				return;
			}
			peek_found_tid(k, (u64)rd32le(c + 0x118) | (u64)rd32le(c + 0x11C) << 32);
			if (!(c[0x18F] & 0x04) || !eo) { // cifrado: el de la «meta», si la tiene
				k->stage = k->meta ? 2 : 3, k->want = k->meta, k->wlen = 0x36C0, k->got = 0;
				continue;
			}
			k->exo = k->co + (u64)eo * 0x200;
			k->stage = 1, k->want = k->exo, k->wlen = 0x200, k->got = 0;
		} else if (k->stage == 1) { // cabecera ExeFS: dónde está «icon»
			k->stage = k->meta ? 2 : 3, k->want = k->meta, k->wlen = 0x36C0, k->got = 0;
			for (int i = 0; i < 10; i++) {
				const u8 *f = c + i * 16;
				if (!memcmp(f, "icon", 5) && rd32le(f + 12) >= 0x36C0) {
					k->stage = 2, k->want = k->exo + 0x200 + rd32le(f + 8), k->wlen = 0x36C0, k->got = 0;
					break;
				}
			}
		} else { // el SMDH
			if (!memcmp(c, "SMDH", 4))
				sinfo_set(c, k->tid);
			k->stage = 3;
		}
	}
}

/* lo siguiente que hace falta para el icono (para pedirlo aparte, al empezar); false: ya está o no se puede */
bool ins_peek_want(const CiaPeek *k, u64 *at, u32 *len)
{
	if (!k || k->stage >= 3)
		return false;
	*at = k->want + k->got, *len = k->wlen - k->got;
	return true;
}

void ins_fetch_set(bool on)
{
	I.fetching = on;
}

int ins_stream_need(const u8 *h, size_t n)
{
	if (n < 0x20)
		return 0x20;
	u32 hs = rd32le(h), cs = rd32le(h + 8), tk = rd32le(h + 0xC), tmd = rd32le(h + 0x10);
	if (hs != 0x2020 || tmd < 0x200 || cs > 0x10000 || tk > 0x10000)
		return -1;
	return (int)(al64(hs) + al64(cs) + al64(tk) + 0x300);
}

InsStream *ins_stream_begin(const u8 *h, size_t n, char *err, size_t en)
{
	int need = ins_stream_need(h, n);
	if (need < 0 || (size_t)need > n) {
		util_strlcpy(err, "bad_cia", en);
		return NULL;
	}
	u64 to = al64(rd32le(h)) + al64(rd32le(h + 8)) + al64(rd32le(h + 0xC));
	const u8 *t = h + to;
	u32 st = (u32)t[0] << 24 | t[1] << 16 | t[2] << 8 | t[3];
	int sig = st == 0x10003 ? 0x23C : st == 0x10004 ? 0x13C : st == 0x10005 ? 0x7C : -1;
	if (sig < 0) {
		util_strlcpy(err, "bad_cia", en);
		return NULL;
	}
	const u8 *hd = t + 4 + sig;
	u64 tid = rd64be(hd + 0x4C);
	if (goes_to_nand(tid)) {
		util_log("instalar (descarga): %016llX es del sistema o DSiWare: rechazado", (unsigned long long)tid);
		util_strlcpy(err, "system_title", en);
		return NULL;
	}
	if (tid == SELF_TID) { // i3DS se actualiza desde Ajustes, no así
		util_strlcpy(err, "self", en);
		return NULL;
	}
	LightLock_Lock(&I.lock);
	bool busy = I.streaming;
	for (int i = 0; i < MAX_INS; i++)
		busy |= I.q[i].st == INS_RUNNING;
	if (!busy)
		I.streaming = true;
	LightLock_Unlock(&I.lock);
	if (busy) {
		util_strlcpy(err, "am_busy", en);
		return NULL;
	}
	InsStream *s = calloc(1, sizeof *s);
	if (s && !(s->buf = malloc(STREAM_BLK)))
		free(s), s = NULL;
	if (!s || R_FAILED(amInit())) {
		if (s)
			free(s->buf);
		free(s);
		I.streaming = false;
		util_strlcpy(err, "am", en);
		return NULL;
	}
	bool avail = true;
	if (R_SUCCEEDED(AM_QueryAvailableExternalTitleDatabase(&avail)) && !avail)
		AM_InitializeExternalTitleDatabase(false);
	Result r = AM_StartCiaInstall(MEDIATYPE_SD, &s->h);
	if (R_FAILED(r)) {
		util_log("instalar (descarga): AM_StartCiaInstall 0x%08lX", (unsigned long)r);
		util_strlcpy(err, am_error(r), en);
		amExit();
		free(s->buf);
		free(s);
		I.streaming = false;
		return NULL;
	}
	s->tid = tid;
	s->ver = (u16)(hd[0x9C] << 8 | hd[0x9D]);
	util_log("instalar (descarga): %016llX v%u", (unsigned long long)tid, s->ver);
	// el nombre y el icono: si ya está instalado (una actualización o reinstalarlo), del sistema; si no, del ExeFS al pasar
	ins_info_reset();
	s->pk = ins_peek_new();
	if (s->pk)
		peek_found_tid(s->pk, tid);
	return s;
}

static bool stream_flush(InsStream *s, char *err, size_t en)
{
	if (!s->nbuf)
		return true;
	u32 w = 0;
	Result r = FSFILE_Write(s->h, &w, s->off, s->buf, (u32)s->nbuf, 0);
	if (R_FAILED(r) || w != s->nbuf) {
		util_log("instalar (descarga): escribir 0x%08lX en %llu (%u bytes)", (unsigned long)r, (unsigned long long)s->off, (unsigned)s->nbuf);
		if (err)
			util_strlcpy(err, am_error(r), en);
		return false;
	}
	s->off += s->nbuf, s->nbuf = 0;
	return true;
}

// a AM en bloques de 64 KB (el último, lo que quede), como FBI: con el tamaño de cada trozo que llega de la red, AM
// rechazaba a veces la escritura con 0xE0E083F2 (tamaño no alineado) y la instalación se cortaba
bool ins_stream_write(InsStream *s, const void *d, size_t n, char *err, size_t en)
{
	const u8 *p = d;
	ins_peek_feed(s->pk, s->pos, p, n);
	s->pos += n;
	while (n) {
		size_t k = STREAM_BLK - s->nbuf;
		if (k > n)
			k = n;
		memcpy(s->buf + s->nbuf, p, k);
		s->nbuf += k, p += k, n -= k;
		if (s->nbuf == STREAM_BLK && !stream_flush(s, err, en))
			return false;
	}
	return true;
}

const char *ins_stream_end(InsStream *s, bool ok)
{
	const char *e = NULL;
	static char fe[32];
	if (ok && !stream_flush(s, fe, sizeof fe)) // (lo que quedaba)
		ok = false, e = fe;
	if (!ok)
		AM_CancelCIAInstall(s->h);
	else {
		Result r = AM_FinishCiaInstall(s->h);
		if (R_FAILED(r)) {
			util_log("instalar (descarga): AM_FinishCiaInstall 0x%08lX", (unsigned long)r);
			e = am_error(r);
		}
	}
	amExit();
	if (ok && !e) {
		install_seed(s->tid);
		// ya instalado: si al pasar no se pudo leer (contenido cifrado), el icono y el nombre, del sistema
		InsReq tmp;
		int g;
		u8 *sm = ins_stream_info(&tmp, &g) ? NULL : malloc(0x36C0);
		if (sm && title_smdh(s->tid, sm))
			sinfo_set(sm, s->tid);
		free(sm);
	}
	ins_peek_free(s->pk);
	free(s->buf);
	free(s);
	I.streaming = false;
	return ok ? e : e ? e : "canceled";
}

static void ins_thread(void *arg)
{
	(void)arg;
	while (!I.quit) {
		LightEvent_Wait(&I.ev);
		for (;;) {
			InsReq r;
			bool got = false;
			LightLock_Lock(&I.lock);
			for (int i = 0; i < MAX_INS && !got; i++)
				if (I.q[i].st == INS_QUEUED) {
					I.q[i].st = INS_RUNNING;
					r = I.q[i];
					got = true;
				}
			LightLock_Unlock(&I.lock);
			if (!got || I.quit)
				break;
			while (I.streaming && !I.quit) // AM, de uno en uno
				svcSleepThread(200 * 1000000ll);
			state_lock();
			int xid = xfer_begin(XF_INSTALL, r.title, r.device, r.size);
			state_unlock();
			const char *e = install_one(&r, xid);
			util_log("instalar %s: %s", r.path, e ? e : "ok");
			state_lock();
			xfer_end(xid, e ? XS_FAILED : XS_DONE);
			if (!e)
				event_add(EV_INSTALL, r.title, r.device, r.size);
			state_unlock();
			LightLock_Lock(&I.lock);
			InsReq *q = find(r.id);
			if (q) {
				q->st = e ? INS_FAILED : INS_DONE;
				util_strlcpy(q->err, e ? e : "", sizeof q->err);
				q->t_end = util_ms();
				if (!e)
					q->inst_ver = q->ver;
			}
			LightLock_Unlock(&I.lock);
			// instalado bien y con «borrar el .cia después»: fuera de la SD (solo lo recibido o subido)
			if (!e && r.del_after && fsx_rmrf(r.path) == 0) {
				state_lock();
				mark_deleted(r.path);
				G.fsrev++;
				state_unlock();
				LightLock_Lock(&I.lock);
				if ((q = find(r.id)))
					q->deleted = true;
				LightLock_Unlock(&I.lock);
				util_log("instalar %s: .cia borrado tras instalarlo", r.path);
			}
		}
	}
}

void ins_init(void)
{
	LightLock_Init(&I.lock);
	LightEvent_Init(&I.ev, RESET_ONESHOT);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	I.thr = threadCreate(ins_thread, NULL, 32 * 1024, prio + 1, -2, false);
}

void ins_exit(void)
{
	I.quit = true;
	if (I.thr) {
		LightEvent_Signal(&I.ev);
		threadJoin(I.thr, 5000000000ull);
		threadFree(I.thr);
		I.thr = NULL;
	}
}

bool ins_streaming(void)
{
	return I.streaming || I.fetching;
}
