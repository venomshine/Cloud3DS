/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "titles.h"
#include "digest.h"
#include "fsx.h"
#include "i18n.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define HI_APP 0x00040000u
#define HI_UPD 0x0004000Eu
#define HI_DLC 0x0004008Cu

/* SMDH de un título instalado (su «icon» en ExeFS), como hace FBI */
static bool read_smdh(u64 tid, u8 *smdh)
{
	static const u32 fpath[5] = {0x0, 0x0, 0x2, 0x6E6F6369 /* "icon" */, 0x0};
	u32 apath[4] = {(u32)tid, (u32)(tid >> 32), MEDIATYPE_SD, 0};
	FS_Path ap = {PATH_BINARY, sizeof apath, apath}, fp = {PATH_BINARY, sizeof fpath, fpath};
	Handle h;
	if (R_FAILED(FSUSER_OpenFileDirectly(&h, ARCHIVE_SAVEDATA_AND_CONTENT, ap, fp, FS_OPEN_READ, 0)))
		return false;
	u32 rd = 0;
	Result r = FSFILE_Read(h, &rd, 0, smdh, 0x36C0);
	FSFILE_Close(h);
	return R_SUCCEEDED(r) && rd == 0x36C0 && !memcmp(smdh, "SMDH", 4);
}

static void smdh_text(const u8 *smdh, int lang, int off, char *out, size_t n)
{
	const u8 *t = smdh + 8 + lang * 0x200 + off;
	if (!t[0] && !t[1]) // sin ese idioma: el inglés
		t = smdh + 8 + 0x200 + off;
	u16 tmp[0x81] = {0};
	int max = off == 0 ? 0x40 : 0x40;
	for (int i = 0; i < max; i++)
		tmp[i] = t[i * 2] | t[i * 2 + 1] << 8;
	util_utf16_to_utf8(out, n, tmp, max);
}

static bool has_text(const char *s, const char *w)
{
	size_t n = strlen(w);
	for (; *s; s++)
		if (!strncasecmp(s, w, n))
			return true;
	return false;
}

/* ¿juego o app? Las apps oficiales que no son juegos (vídeo, Pokémon Bank…) van por su nombre; de lo demás,
 * lo que tiene clasificación por edades es un juego y lo que no (casi todo el homebrew), una app */
static u8 guess_cat(const TitleInfo *t, const u8 *smdh)
{
	static const char *const APPS[] = {"Netflix", "YouTube", "Hulu", "Pokémon Bank", "Poke Transporter", "Poké Transporter", "Pokemon Bank",
	                                   "Nintendo Video", "Anime Channel", "Crunchyroll", "Amazon", "Flipnote", "Miiverse", "Swapnote",
	                                   "Nintendo eShop", "Nintendo Network", "Nintendo 3DS Guide", "Nintendo Zone", "Netflix", "Theme Shop",
	                                   "Nintendo Show", "Nintendo Direct", "SpotPass", "Photos with Mario", "Mii Maker"};
	for (size_t i = 0; i < sizeof APPS / sizeof *APPS; i++)
		if (has_text(t->short_en, APPS[i]) || has_text(t->title, APPS[i]))
			return 1;
	if (!smdh)
		return 1;
	for (int i = 0; i < 16; i++)
		if (smdh[0x2008 + i] & 0x80) // una clasificación por edades activa
			return 0;
	return 1;
}

static int cmp_title(const void *a, const void *b)
{
	return strcasecmp(((const TitleInfo *)a)->title, ((const TitleInfo *)b)->title);
}

int titles_list(TitleInfo **out)
{
	*out = NULL;
	if (R_FAILED(amInit()))
		return -1;
	u32 n = 0;
	u64 *ids = NULL;
	AM_TitleEntry *info = NULL;
	int cnt = 0;
	if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n && (ids = malloc(n * sizeof *ids)) && (info = malloc(n * sizeof *info)) &&
	    R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, ids)) && R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, n, ids, info))) {
		TitleInfo *t = calloc(n, sizeof *t);
		u8 *smdh = malloc(0x36C0);
		if (t && smdh) {
			for (u32 i = 0; i < n; i++) // primero los juegos y apps (nada del sistema)
				if ((u32)(ids[i] >> 32) == HI_APP) {
					TitleInfo *x = &t[cnt++];
					x->tid = ids[i], x->version = info[i].version, x->size = info[i].size;
					int lang = g_lang == LANG_JA ? 0 : g_lang == LANG_ES ? 5 : 1;
					if ((x->smdh = read_smdh(x->tid, smdh))) {
						smdh_text(smdh, lang, 0x80, x->title, sizeof x->title); // el nombre largo
						if (!x->title[0])
							smdh_text(smdh, lang, 0, x->title, sizeof x->title);
						smdh_text(smdh, 1, 0, x->short_en, sizeof x->short_en);
						smdh_text(smdh, lang, 0x180, x->pub, sizeof x->pub);
					}
					if (!x->title[0])
						snprintf(x->title, sizeof x->title, "%016llX", (unsigned long long)x->tid);
					x->cat = guess_cat(x, x->smdh ? smdh : NULL);
				}
			for (u32 i = 0; i < n; i++) { // y a cada uno, su actualización y sus DLC
				u32 hi = (u32)(ids[i] >> 32), lo = (u32)ids[i];
				if (hi != HI_UPD && hi != HI_DLC)
					continue;
				for (int k = 0; k < cnt; k++)
					if ((u32)t[k].tid == lo) {
						if (hi == HI_UPD)
							t[k].has_upd = true, t[k].upd_version = info[i].version, t[k].upd_size = info[i].size;
						else
							t[k].dlc++, t[k].dlc_size += info[i].size;
					}
			}
			qsort(t, cnt, sizeof *t, cmp_title);
			*out = t;
		} else
			free(t);
		free(smdh);
	}
	free(ids);
	free(info);
	amExit();
	return cnt;
}

bool title_smdh(u64 tid, u8 *smdh) { return read_smdh(tid, smdh); }

/* ---------------------------------------------------------------- tiempo jugado
 * La consola apunta cada vez que se abre, se cierra, se suspende o se vuelve a un juego, y cuándo se cierra la tapa
 * (el registro del que sale el Registro de actividad). Se suman los ratos entre abrir y cerrar; con la tapa cerrada
 * o en el menú HOME no cuenta. Guarda los últimos ~73 000 sucesos: en una consola muy usada, lo más viejo ya no está. */
typedef struct {
	u64 tid;
	int idx;
} TidIdx;

static int cmp_tidx(const void *a, const void *b)
{
	u64 x = ((const TidIdx *)a)->tid, y = ((const TidIdx *)b)->tid;
	return x < y ? -1 : x > y;
}

typedef struct {
	TitleInfo *t;
	TidIdx *map;
	int n;
	u32 week0; // el lunes de esta semana, en minutos desde 2000
} PlayCtx;

static TitleInfo *play_find(PlayCtx *c, u64 tid)
{
	TidIdx k = {tid, 0};
	TidIdx *f = bsearch(&k, c->map, c->n, sizeof k, cmp_tidx);
	return f ? &c->t[f->idx] : NULL;
}

static void play_add(PlayCtx *c, u64 tid, u32 from, u32 to)
{
	TitleInfo *t = tid ? play_find(c, tid) : NULL;
	if (!t || to <= from || to - from > 24 * 60) // (más de un día seguido: el reloj cambió o falta un suceso)
		return;
	t->play_min += to - from;
	for (u32 m = from > c->week0 ? from : c->week0; m < to;) { // lo de esta semana, repartido por días
		u32 d = (m - c->week0) / 1440;
		if (d >= 7)
			break;
		u32 end = c->week0 + (d + 1) * 1440;
		if (end > to)
			end = to;
		u32 v = t->week[d] + (end - m);
		t->week[d] = v > 0xFFFF ? 0xFFFF : v;
		m = end;
	}
}

bool titles_playtime(TitleInfo *t, int n)
{
	if (n <= 0 || R_FAILED(ptmPlaysInit()))
		return false;
	bool ok = false;
	PlayCtx c = {t, malloc(n * sizeof(TidIdx)), n, 0};
	enum { CH = 1024 };
	PtmPlayEvent *ev = malloc(CH * sizeof *ev);
	s32 start = 0, size = 0;
	if (c.map && ev && R_SUCCEEDED(PTMPLAYS_GetPlayHistoryStart(&start)) && R_SUCCEEDED(PTMPLAYS_GetPlayHistorySize(&size)) && size > 0) {
		for (int i = 0; i < n; i++)
			c.map[i] = (TidIdx){t[i].tid, i};
		qsort(c.map, n, sizeof *c.map, cmp_tidx);
		time_t now = time(NULL); // (la hora de la consola ya es la local)
		struct tm tm;
		gmtime_r(&now, &tm);
		u32 nowm = now > 946684800 ? (u32)((now - 946684800) / 60) : 0, today = nowm / 1440;
		int wd = (tm.tm_wday + 6) % 7; // 0 = lunes
		c.week0 = (today - (u32)wd) * 1440;
		u64 cur = 0;     // lo que está abierto
		s64 from = -1;   // desde cuándo cuenta (-1: suspendido, en HOME o con la tapa cerrada)
		bool lid = false; // se cerró la tapa con un juego en marcha
		bool clk = false; // se cambió la hora con un juego en marcha
		s32 at = start, left = size;
		ok = true;
		while (left > 0) {
			s32 k = left < CH ? left : CH, end = 0;
			if (R_FAILED(PTMPLAYS_GetPlayHistory(&end, ev, at, k)))
				break;
			for (s32 i = 0; i < k; i++) {
				const PtmPlayEvent *e = &ev[i];
				u64 tid = ptmGetPlayEventTitleId(*e);
				u32 m = e->minutesSince2000;
				bool app = tid != PTM_INVALID_TITLE_ID && (u32)(tid >> 32) == 0x00040000u;
				switch (e->type) {
				case PTMPLAYEVENT_APPLICATION_LAUNCH:
				case PTMPLAYEVENT_JUMP_TO_APPLICATION:
					if (cur && from >= 0)
						play_add(&c, cur, (u32)from, m);
					cur = app ? tid : 0, from = cur ? m : -1;
					if (cur) {
						TitleInfo *x = play_find(&c, cur);
						if (x && m > (x->play_last ? (x->play_last - 946684800u) / 60 : 0))
							x->play_last = 946684800u + m * 60;
					}
					break;
				case PTMPLAYEVENT_LEAVE_APPLICATION: // al menú HOME: deja de contar, pero sigue abierto
					if (cur && from >= 0)
						play_add(&c, cur, (u32)from, m);
					from = -1;
					break;
				case PTMPLAYEVENT_APPLICATION_EXIT:
				case PTMPLAYEVENT_SYSTEM_SHUTDOWN:
					if (cur && from >= 0)
						play_add(&c, cur, (u32)from, m);
					cur = 0, from = -1, lid = clk = false;
					break;
				case PTMPLAYEVENT_SHELL_CLOSE:
					lid = cur && from >= 0;
					if (lid)
						play_add(&c, cur, (u32)from, m), from = -1;
					break;
				case PTMPLAYEVENT_SHELL_OPEN:
					if (lid && cur)
						from = m;
					lid = false;
					break;
				case PTMPLAYEVENT_USER_TIME_CHANGE_OLD_TIME:
					clk = cur && from >= 0;
					if (clk)
						play_add(&c, cur, (u32)from, m), from = -1;
					break;
				case PTMPLAYEVENT_USER_TIME_CHANGE_NEW_TIME:
					if (clk && cur)
						from = m;
					clk = false;
					break;
				default: break;
				}
			}
			at = (at + k) % (s32)PTM_MAX_PLAY_EVENTS;
			left -= k;
		}
		if (cur && from >= 0 && nowm > (u32)from) // lo que sigue abierto (suspendido detrás de i3DS no: está en HOME)
			play_add(&c, cur, (u32)from, nowm);
	}
	free(ev);
	free(c.map);
	ptmPlaysExit();
	return ok;
}

bool title_icon(u64 tid, u16 *px)
{
	u8 *smdh = malloc(0x36C0);
	bool ok = smdh && read_smdh(tid, smdh);
	if (ok) {
		const u16 *ic = (const u16 *)(smdh + 0x24C0);
		static const u8 tbl[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
		for (int y = 0; y < 48; y++)
			for (int x = 0; x < 48; x++)
				px[y * 48 + x] = ic[((y >> 3) * 6 + (x >> 3)) * 64 + (tbl[x & 7] | tbl[y & 7] << 1)];
	}
	free(smdh);
	return ok;
}

bool title_is_self(u64 tid)
{
	u64 me = 0;
	return R_SUCCEEDED(APT_GetProgramID(&me)) && me == tid;
}

int title_uninstall(u64 tid, void (*step)(int part))
{
	if ((u32)(tid >> 32) != HI_APP || title_is_self(tid))
		return -1;
	if (R_FAILED(amInit()))
		return -2;
	u32 lo = (u32)tid, n = 0;
	u64 *ids = NULL;
	if (step)
		step(0);
	Result r = AM_DeleteTitle(MEDIATYPE_SD, tid);
	// su actualización y sus DLC, que sin el juego no sirven
	if (R_SUCCEEDED(r) && R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n && (ids = malloc(n * sizeof *ids)) &&
	    R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, ids))) {
		for (int pass = 1; pass <= 2; pass++) // primero la actualización, luego los DLC
			for (u32 i = 0; i < n; i++)
				if ((u32)ids[i] == lo && (u32)(ids[i] >> 32) == (pass == 1 ? HI_UPD : HI_DLC)) {
					if (step)
						step(pass);
					AM_DeleteTitle(MEDIATYPE_SD, ids[i]);
				}
	}
	free(ids);
	amExit();
	util_log("desinstalar %016llX: %08lX", (unsigned long long)tid, (unsigned long)r);
	return R_SUCCEEDED(r) ? 0 : -2;
}

/* ---------------------------------------------------------------- copias de partidas */

/* la carpeta de Checkpoint para ese juego: «0xXXXXX Nombre»; si ya hay una con ese número, esa */
typedef struct {
	char prefix[16];
	char found[256];
} FindCtx;

static bool find_cb(const FsxEntry *e, void *u)
{
	FindCtx *c = u;
	if (e->dir && !strncasecmp(e->name, c->prefix, strlen(c->prefix))) {
		util_strlcpy(c->found, e->name, sizeof c->found);
		return false;
	}
	return true;
}

void save_dir(const TitleInfo *t, char *out, size_t n)
{
	FindCtx c = {0};
	snprintf(c.prefix, sizeof c.prefix, "0x%05lX ", (unsigned long)(((u32)t->tid >> 8) & 0xFFFFF));
	fsx_list(CHECKPOINT_DIR, false, find_cb, &c);
	if (c.found[0]) {
		snprintf(out, n, CHECKPOINT_DIR "/%s", c.found);
		return;
	}
	// como Checkpoint: el nombre corto en inglés, sin los caracteres que no deja
	char nm[64];
	util_strlcpy(nm, t->short_en[0] ? t->short_en : t->title, sizeof nm);
	for (char *p = nm; *p; p++)
		if (strchr(".,!\\/:?*\"<>|", *p) || (unsigned char)*p < 32)
			*p = ' ';
	snprintf(out, n, CHECKPOINT_DIR "/%s%s", c.prefix, nm);
}

typedef struct {
	FS_Archive a;
	int files;
	bool err;
} CopyCtx;

static void copy_dir(CopyCtx *c, const u16 *src, int srclen, const char *dst)
{
	if (fsx_mkdirs(dst) < 0) {
		c->err = true;
		return;
	}
	u16 path[512];
	memcpy(path, src, srclen * 2);
	path[srclen] = 0;
	Handle d;
	if (R_FAILED(FSUSER_OpenDirectory(&d, c->a, (FS_Path){PATH_UTF16, (srclen + 1) * 2, path}))) {
		c->err = true;
		return;
	}
	FS_DirectoryEntry *e = malloc(sizeof *e);
	u32 got;
	while (e && !c->err && R_SUCCEEDED(FSDIR_Read(d, &got, 1, e)) && got) {
		int nl = 0;
		while (nl < 0x105 && e->name[nl])
			nl++;
		if (srclen + 1 + nl >= 500)
			continue;
		u16 child[512];
		memcpy(child, path, srclen * 2);
		int cl = srclen;
		if (cl == 0 || child[cl - 1] != '/')
			child[cl++] = '/';
		memcpy(child + cl, e->name, nl * 2);
		cl += nl;
		child[cl] = 0;
		char nm[300], out[800];
		util_utf16_to_utf8(nm, sizeof nm, e->name, nl);
		snprintf(out, sizeof out, "%s/%s", dst, nm);
		if (e->attributes & FS_ATTRIBUTE_DIRECTORY) {
			copy_dir(c, child, cl, out);
			continue;
		}
		Handle f;
		u64 sz = 0;
		if (R_FAILED(FSUSER_OpenFile(&f, c->a, (FS_Path){PATH_UTF16, (cl + 1) * 2, child}, FS_OPEN_READ, 0)) ||
		    R_FAILED(FSFILE_GetSize(f, &sz))) {
			c->err = true;
			break;
		}
		char sp[820];
		snprintf(sp, sizeof sp, "sdmc:%s", out);
		FILE *o = fopen(sp, "wb");
		u8 *buf = malloc(64 * 1024);
		u64 off = 0;
		while (o && buf && off < sz) {
			u32 rd = 0, want = sz - off > 64 * 1024 ? 64 * 1024 : (u32)(sz - off);
			if (R_FAILED(FSFILE_Read(f, &rd, off, buf, want)) || !rd || fwrite(buf, 1, rd, o) != rd)
				break;
			off += rd;
		}
		if (!o || !buf || off != sz)
			c->err = true;
		if (o && fclose(o) != 0)
			c->err = true;
		free(buf);
		FSFILE_Close(f);
		c->files++;
	}
	free(e);
	FSDIR_Close(d);
}

int save_backup(const TitleInfo *t, char *out, size_t n)
{
	u32 path[3] = {MEDIATYPE_SD, (u32)t->tid, (u32)(t->tid >> 32)};
	CopyCtx c = {0};
	if (R_FAILED(FSUSER_OpenArchive(&c.a, ARCHIVE_USER_SAVEDATA, (FS_Path){PATH_BINARY, sizeof path, path})))
		return -1; // el juego aún no tiene partida (o no se puede abrir)
	char gd[512];
	save_dir(t, gd, sizeof gd);
	time_t now = time(NULL);
	struct tm tm;
	gmtime_r(&now, &tm); // la hora de la consola ya es la local
	snprintf(out, n, "%s/%04d%02d%02d-%02d%02d%02d", gd, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	static const u16 root[1] = {'/'};
	copy_dir(&c, root, 1, out);
	FSUSER_CloseArchive(c.a);
	util_log("copia de la partida %016llX en %s: %d archivos%s", (unsigned long long)t->tid, out, c.files, c.err ? " (error)" : "");
	if (c.err) {
		fsx_rmrf(out); // a medias no sirve
		return -2;
	}
	return 0;
}

/* huella de la partida (MD5 de los nombres y el contenido de todos sus archivos), sin copiarla:
 * para saber si cambió desde la última copia en la nube */
static void hash_dir(FS_Archive a, const u16 *src, int srclen, Md5 *m, u8 *buf, bool *err)
{
	u16 path[512];
	memcpy(path, src, srclen * 2);
	path[srclen] = 0;
	Handle d;
	if (R_FAILED(FSUSER_OpenDirectory(&d, a, (FS_Path){PATH_UTF16, (srclen + 1) * 2, path}))) {
		*err = true;
		return;
	}
	FS_DirectoryEntry *e = malloc(sizeof *e);
	u32 got;
	while (e && !*err && R_SUCCEEDED(FSDIR_Read(d, &got, 1, e)) && got) {
		int nl = 0;
		while (nl < 0x105 && e->name[nl])
			nl++;
		if (srclen + 1 + nl >= 500)
			continue;
		u16 child[512];
		memcpy(child, path, srclen * 2);
		int cl = srclen;
		if (cl == 0 || child[cl - 1] != '/')
			child[cl++] = '/';
		memcpy(child + cl, e->name, nl * 2);
		cl += nl;
		child[cl] = 0;
		md5_update(m, (const u8 *)child, cl * 2);
		if (e->attributes & FS_ATTRIBUTE_DIRECTORY) {
			hash_dir(a, child, cl, m, buf, err);
			continue;
		}
		Handle f;
		u64 sz = 0, off = 0;
		if (R_FAILED(FSUSER_OpenFile(&f, a, (FS_Path){PATH_UTF16, (cl + 1) * 2, child}, FS_OPEN_READ, 0)) || R_FAILED(FSFILE_GetSize(f, &sz))) {
			*err = true;
			break;
		}
		while (off < sz) {
			u32 rd = 0, want = sz - off > 64 * 1024 ? 64 * 1024 : (u32)(sz - off);
			if (R_FAILED(FSFILE_Read(f, &rd, off, buf, want)) || !rd) {
				*err = true;
				break;
			}
			md5_update(m, buf, rd);
			off += rd;
		}
		FSFILE_Close(f);
	}
	free(e);
	FSDIR_Close(d);
}

int save_fingerprint(const TitleInfo *t, char *hex)
{
	u32 path[3] = {MEDIATYPE_SD, (u32)t->tid, (u32)(t->tid >> 32)};
	FS_Archive a;
	if (R_FAILED(FSUSER_OpenArchive(&a, ARCHIVE_USER_SAVEDATA, (FS_Path){PATH_BINARY, sizeof path, path})))
		return -1;
	u8 *buf = malloc(64 * 1024);
	bool err = !buf;
	Md5 m;
	md5_init(&m);
	static const u16 root[1] = {'/'};
	if (!err)
		hash_dir(a, root, 1, &m, buf, &err);
	free(buf);
	FSUSER_CloseArchive(a);
	if (err)
		return -2;
	u8 d[16];
	md5_final(&m, d);
	digest_hex(d, 16, hex);
	return 0;
}

typedef struct {
	int n;
	u64 last;
	const char *dir;
} CountCtx;

static bool count_cb(const FsxEntry *e, void *u)
{
	CountCtx *c = u;
	if (e->dir) {
		c->n++;
		// la fecha va en el nombre (AAAAMMDD-HHMMSS, como Checkpoint): la SD no la guarda en las carpetas
		struct tm tm = {0};
		if (sscanf(e->name, "%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) == 6) {
			tm.tm_year -= 1900, tm.tm_mon -= 1;
			u64 t = (u64)mktime(&tm); // en la consola no hay zona horaria: es como timegm
			if (t > c->last)
				c->last = t;
		}
	}
	return true;
}

int save_backups_count(const TitleInfo *t, u64 *last)
{
	char gd[512];
	save_dir(t, gd, sizeof gd);
	CountCtx c = {0, 0, gd};
	fsx_list(gd, false, count_cb, &c);
	if (last)
		*last = c.last;
	return c.n;
}


/* ---------------------------------------------------------------- restaurar una copia (como Checkpoint) */

static int u8to16(u16 *out, int max, const char *s)
{
	int o = 0;
	const u8 *p = (const u8 *)s;
	while (*p && o < max - 2) {
		u32 c;
		if (*p < 0x80)
			c = *p++;
		else if ((*p & 0xE0) == 0xC0 && p[1]) {
			c = (*p & 0x1F) << 6 | (p[1] & 0x3F);
			p += 2;
		} else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) {
			c = (*p & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
			p += 3;
		} else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
			c = (*p & 0x07) << 18 | (p[1] & 0x3F) << 12 | (p[2] & 0x3F) << 6 | (p[3] & 0x3F);
			p += 4;
		} else
			return -1;
		if (c >= 0x10000) {
			c -= 0x10000;
			out[o++] = 0xD800 | (c >> 10);
			out[o++] = 0xDC00 | (c & 0x3FF);
		} else
			out[o++] = c;
	}
	out[o] = 0;
	return o;
}

typedef struct {
	FsxEntry *e;
	int n, cap;
} EntList;

/* lo que deja macOS (._algo, .DS_Store) no es de la partida: Checkpoint también lo salta */
static bool junk_name(const char *nm)
{
	return !strncmp(nm, "._", 2) || !strcmp(nm, ".DS_Store") || !strcmp(nm, ".") || !strcmp(nm, "..");
}

static bool ent_cb(const FsxEntry *e, void *u)
{
	EntList *l = u;
	if (junk_name(e->name))
		return true;
	if (l->n == l->cap) {
		int nc = l->cap ? l->cap * 2 : 16;
		FsxEntry *ne = realloc(l->e, nc * sizeof *ne);
		if (!ne)
			return false;
		l->e = ne, l->cap = nc;
	}
	l->e[l->n++] = *e;
	return true;
}

/* primero se mira la copia entera, sin tocar la partida: cuántos archivos tiene y si caben sus rutas */
static bool vet_dir(const char *sd, const char *rel, int depth, int *files)
{
	if (depth > 16)
		return false;
	EntList l = {0};
	if (fsx_list(sd, false, ent_cb, &l) < 0) {
		free(l.e);
		return false;
	}
	bool ok = true;
	for (int i = 0; ok && i < l.n; i++) {
		char s2[800], r2[600];
		if (snprintf(r2, sizeof r2, "%s/%s", rel, l.e[i].name) >= 250) // la partida no admite rutas tan largas
			ok = false;
		else if (l.e[i].dir) {
			snprintf(s2, sizeof s2, "%s/%s", sd, l.e[i].name);
			ok = vet_dir(s2, r2, depth + 1, files);
		} else
			(*files)++;
	}
	free(l.e);
	return ok;
}

static bool put_dir(FS_Archive a, const char *sd, const char *rel, u8 *buf)
{
	EntList l = {0};
	if (fsx_list(sd, false, ent_cb, &l) < 0) {
		free(l.e);
		return false;
	}
	bool ok = true;
	for (int i = 0; ok && i < l.n; i++) {
		char s2[800], r2[600];
		u16 p16[300];
		snprintf(s2, sizeof s2, "%s/%s", sd, l.e[i].name);
		snprintf(r2, sizeof r2, "%s/%s", rel, l.e[i].name);
		int pl = u8to16(p16, 300, r2);
		if (pl < 0) {
			ok = false;
			break;
		}
		FS_Path fp = {PATH_UTF16, (pl + 1) * 2, p16};
		if (l.e[i].dir) {
			ok = R_SUCCEEDED(FSUSER_CreateDirectory(a, fp, 0)) && put_dir(a, s2, r2, buf);
			continue;
		}
		char sp[820];
		snprintf(sp, sizeof sp, "sdmc:%s", s2);
		FILE *in = fopen(sp, "rb");
		Handle f;
		u64 sz = l.e[i].size, off = 0;
		if (!in || R_FAILED(FSUSER_CreateFile(a, fp, 0, sz)) || R_FAILED(FSUSER_OpenFile(&f, a, fp, FS_OPEN_WRITE, 0))) {
			if (in)
				fclose(in);
			ok = false;
			break;
		}
		while (off < sz) {
			size_t rd = fread(buf, 1, sz - off > 64 * 1024 ? 64 * 1024 : (size_t)(sz - off), in);
			u32 wr = 0;
			if (!rd || R_FAILED(FSFILE_Write(f, &wr, off, buf, rd, 0)) || wr != rd)
				break;
			off += rd;
		}
		if (off != sz)
			ok = false;
		FSFILE_Close(f);
		fclose(in);
	}
	free(l.e);
	return ok;
}

int save_restore(const TitleInfo *t, const char *src)
{
	int files = 0;
	if (!vet_dir(src, "", 0, &files))
		return -3; // la copia no se puede leer o tiene rutas que no caben
	if (!files)
		return -4; // vacía: Checkpoint tampoco la pone (borraría la partida y no dejaría nada)
	u32 path[3] = {MEDIATYPE_SD, (u32)t->tid, (u32)(t->tid >> 32)};
	FS_Archive a;
	if (R_FAILED(FSUSER_OpenArchive(&a, ARCHIVE_USER_SAVEDATA, (FS_Path){PATH_BINARY, sizeof path, path})))
		return -1; // el juego aún no tiene partida: hay que abrirlo una vez
	u8 *buf = malloc(64 * 1024);
	bool ok = buf && R_SUCCEEDED(FSUSER_DeleteDirectoryRecursively(a, fsMakePath(PATH_ASCII, "/")));
	if (ok)
		ok = put_dir(a, src, "", buf);
	free(buf);
	if (ok)
		ok = R_SUCCEEDED(FSUSER_ControlArchive(a, ARCHIVE_ACTION_COMMIT_SAVE_DATA, NULL, 0, NULL, 0));
	FSUSER_CloseArchive(a);
	if (ok) {
		// como Checkpoint: se borra el «valor seguro» para que el juego acepte la partida de antes
		u64 sv = ((u64)SECUREVALUE_SLOT_SD << 32) | ((((u32)t->tid >> 8) & 0xFFFFF) << 8);
		u8 existed = 0;
		FSUSER_ControlSecureSave(SECURESAVE_ACTION_DELETE, &sv, sizeof sv, &existed, 1);
	}
	util_log("restaurar la partida %016llX desde %s: %d archivos%s", (unsigned long long)t->tid, src, files, ok ? "" : " (error)");
	return ok ? 0 : -2;
}

/* ---------------------------------------------------------------- liberar espacio: por partes y datos extra */

int title_uninstall_part(u64 tid, int part)
{
	if ((part != 1 && part != 2) || (u32)(tid >> 32) != HI_APP || title_is_self(tid))
		return -1;
	if (R_FAILED(amInit()))
		return -2;
	u32 lo = (u32)tid, n = 0, hi = part == 1 ? HI_UPD : HI_DLC;
	u64 *ids = NULL;
	int done = 0;
	Result r = 0;
	if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n && (ids = malloc(n * sizeof *ids)) && R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, ids)))
		for (u32 i = 0; i < n; i++)
			if ((u32)ids[i] == lo && (u32)(ids[i] >> 32) == hi) {
				Result rr = AM_DeleteTitle(MEDIATYPE_SD, ids[i]);
				if (R_FAILED(rr))
					r = rr;
				else
					done++;
			}
	free(ids);
	amExit();
	util_log("desinstalar parte %d de %016llX: %d, %08lX", part, (unsigned long long)tid, done, (unsigned long)r);
	return done && R_SUCCEEDED(r) ? 0 : -2;
}

// el ID de los datos extra de un juego: el que declara el propio juego (AM lo lee de su cabecera); si no se puede
// leer, el de Checkpoint (los 32 bits bajos del título sin el último byte)
static u32 ext_id_am(u64 tid)
{
	u64 id = 0;
	if (R_SUCCEEDED(AM_GetTitleExtDataId(&id, MEDIATYPE_SD, tid)) && (u32)id)
		return (u32)id;
	return ((u32)tid) >> 8;
}
static u32 ext_id(u64 tid)
{
	if (R_FAILED(amInit()))
		return ((u32)tid) >> 8;
	u32 id = ext_id_am(tid);
	amExit();
	return id;
}
static bool ext_open(const TitleInfo *t, FS_Archive *a)
{
	u32 path[3] = {MEDIATYPE_SD, ext_id(t->tid), 0};
	return R_SUCCEEDED(FSUSER_OpenArchive(a, ARCHIVE_EXTDATA, (FS_Path){PATH_BINARY, sizeof path, path}));
}
static u64 ext_dir_size(FS_Archive a, const u16 *src, int srclen, int depth)
{
	u16 path[512];
	memcpy(path, src, srclen * 2);
	path[srclen] = 0;
	Handle d;
	u64 tot = 0;
	if (depth > 8 || R_FAILED(FSUSER_OpenDirectory(&d, a, (FS_Path){PATH_UTF16, (srclen + 1) * 2, path})))
		return 0;
	FS_DirectoryEntry *e = malloc(sizeof *e);
	u32 got;
	while (e && R_SUCCEEDED(FSDIR_Read(d, &got, 1, e)) && got) {
		if (!(e->attributes & FS_ATTRIBUTE_DIRECTORY)) {
			tot += e->fileSize;
			continue;
		}
		int nl = 0;
		while (nl < 0x105 && e->name[nl])
			nl++;
		if (srclen + 1 + nl >= 500)
			continue;
		u16 child[512];
		memcpy(child, path, srclen * 2);
		int cl = srclen;
		if (cl == 0 || child[cl - 1] != '/')
			child[cl++] = '/';
		memcpy(child + cl, e->name, nl * 2);
		cl += nl;
		tot += ext_dir_size(a, child, cl, depth + 1);
	}
	free(e);
	FSDIR_Close(d);
	return tot;
}
s64 extdata_size(const TitleInfo *t)
{
	FS_Archive a;
	if (!t || title_is_self(t->tid) || !ext_open(t, &a))
		return -1;
	static const u16 root[1] = {'/'};
	u64 s = ext_dir_size(a, root, 1, 0);
	FSUSER_CloseArchive(a);
	return (s64)s;
}
int extdata_backup(const TitleInfo *t, char *out, size_t n)
{
	CopyCtx c = {0};
	if (!ext_open(t, &c.a))
		return -1;
	char gd[512], *p;
	save_dir(t, gd, sizeof gd); // la misma carpeta de juego que Checkpoint, en «extdata» en vez de «saves»
	if ((p = strstr(gd, "/saves/")))
		memmove(p + 9, p + 7, strlen(p + 7) + 1), memcpy(p, "/extdata/", 9);
	time_t now = time(NULL);
	struct tm tm;
	gmtime_r(&now, &tm);
	snprintf(out, n, "%s/%04d%02d%02d-%02d%02d%02d", gd, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	static const u16 root[1] = {'/'};
	copy_dir(&c, root, 1, out);
	FSUSER_CloseArchive(c.a);
	util_log("copia de los datos extra %016llX en %s: %d archivos%s", (unsigned long long)t->tid, out, c.files, c.err ? " (error)" : "");
	if (c.err) {
		fsx_rmrf(out);
		return -2;
	}
	return 0;
}
int extdata_delete(const TitleInfo *t)
{
	if (!t || title_is_self(t->tid))
		return -1;
	if (R_FAILED(amInit()))
		return -2;
	// si otro juego instalado usa los mismos datos extra (algunas series los comparten), no se borran
	u32 id = ext_id_am(t->tid), n = 0;
	u64 *ids = NULL;
	bool shared = false, listed = false;
	if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n && (ids = malloc(n * sizeof *ids)) && R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, ids))) {
		listed = true;
		for (u32 i = 0; i < n && !shared; i++)
			shared = ids[i] != t->tid && (u32)(ids[i] >> 32) == HI_APP && ext_id_am(ids[i]) == id;
	}
	free(ids);
	amExit();
	if (!listed)
		return -2;
	if (shared) {
		util_log("borrar datos extra %016llX: compartidos (%08lX), no se borran", (unsigned long long)t->tid, (unsigned long)id);
		return -4;
	}
	FS_ExtSaveDataInfo info = {0};
	info.mediaType = MEDIATYPE_SD;
	info.saveId = id;
	Result r = FSUSER_DeleteExtSaveData(info);
	util_log("borrar datos extra %016llX (%08lX): %08lX", (unsigned long long)t->tid, (unsigned long)id, (unsigned long)r);
	return R_SUCCEEDED(r) ? 0 : -2;
}

// título, autor e icono (48×48 RGB565) del SMDH de un .3dsx; vale desde cualquier hilo
bool smdh_3dsx(const char *path, char *title, size_t tn, char *pub, size_t pn, u16 *px)
{
	char sd[720];
	snprintf(sd, sizeof sd, "sdmc:%s", path);
	FILE *f = fopen(sd, "rb");
	if (!f)
		return false;
	u8 h[0x28];
	bool ok = fread(h, 1, sizeof h, f) == sizeof h && !memcmp(h, "3DSX", 4) && (h[4] | h[5] << 8) > 32;
	u8 *smdh = NULL;
	if (ok) {
		u32 off = h[32] | h[33] << 8 | h[34] << 16 | (u32)h[35] << 24, sz = h[36] | h[37] << 8 | h[38] << 16 | (u32)h[39] << 24;
		ok = sz >= 0x36C0 && (smdh = malloc(0x36C0)) && !fseek(f, off, SEEK_SET) && fread(smdh, 1, 0x36C0, f) == 0x36C0 &&
		     !memcmp(smdh, "SMDH", 4);
	}
	fclose(f);
	if (ok) {
		int l = g_lang == LANG_JA ? 0 : g_lang == LANG_ES ? 5 : 1;
		const u8 *ti = smdh + 8 + l * 0x200;
		if (!ti[0] && !ti[1])
			ti = smdh + 8 + 0x200;
		u16 tmp[0x81] = {0};
		for (int i = 0; i < 0x40; i++)
			tmp[i] = ti[i * 2] | ti[i * 2 + 1] << 8;
		util_utf16_to_utf8(title, tn, tmp, 0x40);
		for (int i = 0; i < 0x40; i++)
			tmp[i] = ti[0x180 + i * 2] | ti[0x180 + i * 2 + 1] << 8;
		util_utf16_to_utf8(pub, pn, tmp, 0x40);
		const u16 *ic = (const u16 *)(smdh + 0x24C0);
		static const u8 tbl[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
		for (int y = 0; y < 48; y++)
			for (int x = 0; x < 48; x++)
				px[y * 48 + x] = ic[((y >> 3) * 6 + (x >> 3)) * 64 + (tbl[x & 7] | tbl[y & 7] << 1)];
	}
	free(smdh);
	return ok;
}
