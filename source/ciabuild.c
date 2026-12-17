/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "ciabuild.h"
#include "cia_tpl.h"
#include "digest.h"
#include "fsx.h"
#include "i18n.h"
#include "util.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MU 0x200u        /* unidad de medida del NCCH */
#define BLK 0x1000u      /* bloque de la RomFS (IVFC) */
#define CODE_MAX (32u << 20)
#define HI_APP 0x00040000u

static u32 le32(const u8 *b) { return b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24; }
static void wle16(u8 *b, u16 v) { b[0] = v, b[1] = v >> 8; }
static void wle32(u8 *b, u32 v) { b[0] = v, b[1] = v >> 8, b[2] = v >> 16, b[3] = v >> 24; }
static void wle64(u8 *b, u64 v) { wle32(b, (u32)v), wle32(b + 4, (u32)(v >> 32)); }
static void wbe16(u8 *b, u16 v) { b[0] = v >> 8, b[1] = v; }
static void wbe32(u8 *b, u32 v) { b[0] = v >> 24, b[1] = v >> 16, b[2] = v >> 8, b[3] = v; }
static void wbe64(u8 *b, u64 v) { wbe32(b, (u32)(v >> 32)), wbe32(b + 4, (u32)v); }
static u64 up(u64 x, u64 a) { return (x + a - 1) / a * a; }

static void sha(const void *d, size_t n, u8 *out)
{
	Sha256 s;
	sha256_init(&s);
	sha256_update(&s, d, n);
	sha256_final(&s, out);
}

/* ---------------------------------------------------------------- leer lo instalado */

// un archivo del NCCH de un título de la SD: type 0 la RomFS (su nivel 3), 2 un archivo del ExeFS por su nombre
static Result ncch_open(u64 tid, u32 type, const char *name, Handle *h)
{
	u32 ap[4] = {(u32)tid, (u32)(tid >> 32), MEDIATYPE_SD, 0};
	u32 fp[5] = {0, 0, type, 0, 0};
	if (name)
		memcpy(&fp[3], name, strnlen(name, 8));
	return FSUSER_OpenFileDirectly(h, ARCHIVE_SAVEDATA_AND_CONTENT, (FS_Path){PATH_BINARY, sizeof ap, ap}, (FS_Path){PATH_BINARY, sizeof fp, fp},
	                               FS_OPEN_READ, 0);
}

static bool exefs_file(u64 tid, const char *name, u8 **out, u32 *n)
{
	*out = NULL, *n = 0;
	Handle h;
	if (R_FAILED(ncch_open(tid, 2, name, &h)))
		return false;
	u64 sz = 0;
	bool ok = R_SUCCEEDED(FSFILE_GetSize(h, &sz)) && sz > 0 && sz <= CODE_MAX;
	u8 *b = ok ? malloc(sz) : NULL;
	u32 rd = 0;
	ok = b && R_SUCCEEDED(FSFILE_Read(h, &rd, 0, b, (u32)sz)) && rd == sz;
	FSFILE_Close(h);
	if (!ok) {
		free(b);
		return false;
	}
	*out = b, *n = (u32)sz;
	return true;
}

static void smdh_text(const u8 *smdh, int lang, int off, int chars, char *out, size_t n)
{
	const u8 *t = smdh + 8 + lang * 0x200 + off;
	if (!t[0] && !t[1])
		t = smdh + 8 + 0x200 + off; // sin ese idioma: el inglés
	u16 tmp[0x81] = {0};
	for (int i = 0; i < chars && i < 0x80; i++)
		tmp[i] = t[i * 2] | t[i * 2 + 1] << 8;
	util_utf16_to_utf8(out, n, tmp, chars);
}

static void smdh_icon(const u8 *smdh, u16 *px)
{
	const u16 *ic = (const u16 *)(smdh + 0x24C0);
	static const u8 tbl[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
	for (int y = 0; y < 48; y++)
		for (int x = 0; x < 48; x++)
			px[y * 48 + x] = ic[((y >> 3) * 6 + (x >> 3)) * 64 + (tbl[x & 7] | tbl[y & 7] << 1)];
}

// todo lo comercial trae alguna clasificación por edades activa (bit 7); el homebrew, ninguna
static bool smdh_rated(const u8 *smdh)
{
	for (int i = 0; i < 16; i++)
		if (smdh[0x2008 + i] & 0x80)
			return true;
	return false;
}

// el contenido principal cifrado (CDN) es de la eShop o de un cartucho; un error al preguntarlo no decide (false)
static bool content_encrypted(u64 tid)
{
	u32 n = 0;
	AM_ContentInfo ci[4];
	if (R_FAILED(AM_ListExistingContentInfos(&n, ci, 0, 4, tid, MEDIATYPE_SD)))
		return false;
	for (u32 i = 0; i < n && i < 4; i++)
		if (ci[i].index == 0)
			return ci[i].type & AM_CONTENT_ENCRYPTED;
	return false;
}

// los títulos con ticket personalizado (comprados en la eShop): no se comparten
static int personalized(u64 **out)
{
	*out = NULL;
	AM_TicketInfo *ti = malloc(sizeof *ti * 512);
	u32 n = 0;
	if (!ti || R_FAILED(AM_GetPersonalizedTicketInfos(&n, ti, 512))) {
		free(ti);
		return 0;
	}
	u64 *ids = malloc(sizeof *ids * (n ? n : 1));
	for (u32 i = 0; ids && i < n; i++)
		ids[i] = ti[i].titleId;
	free(ti);
	*out = ids;
	return ids ? (int)n : 0;
}

static bool in_list(const u64 *l, int n, u64 v)
{
	for (int i = 0; i < n; i++)
		if (l[i] == v)
			return true;
	return false;
}

// ¿homebrew? (con AM ya abierto). why: por qué no (para el registro). Sin icono (SMDH) también vale: todo lo comercial
// lo trae (con su clasificación por edades), así que una app sin él es homebrew; se enseña con su número
static bool homebrew_am(u64 tid, const u64 *pers, int npers, u8 *smdh_out, bool *has_smdh, const char **why)
{
	const char *w = NULL;
	if ((u32)(tid >> 32) != HI_APP)
		w = "no es una aplicación";
	else if (in_list(pers, npers, tid))
		w = "comprada en la eShop (ticket personal)";
	else if (content_encrypted(tid))
		w = "contenido cifrado (eShop o cartucho)";
	if (why)
		*why = w;
	if (has_smdh)
		*has_smdh = false;
	if (w)
		return false;
	u8 *smdh = NULL;
	u32 n = 0;
	bool got = exefs_file(tid, "icon", &smdh, &n) && n >= 0x36C0 && !memcmp(smdh, "SMDH", 4);
	if (got && smdh_rated(smdh)) {
		free(smdh);
		if (why)
			*why = "clasificación por edades (comercial)";
		return false;
	}
	if (got && smdh_out)
		memcpy(smdh_out, smdh, 0x36C0);
	if (has_smdh)
		*has_smdh = got;
	free(smdh);
	return true;
}

int cb_list(CbTitle **out)
{
	*out = NULL;
	Result ar = amInit();
	if (R_FAILED(ar)) {
		util_log("compartir: amInit %08lX", (unsigned long)ar);
		return 0;
	}
	u32 n = 0;
	u64 *ids = NULL, *pers = NULL;
	AM_TitleEntry *info = NULL;
	int cnt = 0, np = personalized(&pers);
	u8 *smdh = malloc(0x36C0);
	if (smdh && R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n && (ids = malloc(n * sizeof *ids)) && (info = malloc(n * sizeof *info)) &&
	    R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, ids)) && R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, n, ids, info))) {
		CbTitle *t = calloc(n, sizeof *t);
		int lang = g_lang == LANG_JA ? 0 : g_lang == LANG_ES ? 5 : 1;
		for (u32 i = 0; t && i < n; i++) {
			bool has;
			const char *why;
			if (!homebrew_am(ids[i], pers, np, smdh, &has, &why)) {
				if ((u32)(ids[i] >> 32) == HI_APP) // (las que no salen y por qué: para saber si alguna se queda fuera sin motivo)
					util_log("compartir: %016llX no se ofrece: %s", (unsigned long long)ids[i], why ? why : "?");
				continue;
			}
			CbTitle *x = &t[cnt++];
			x->tid = ids[i], x->version = info[i].version, x->size = info[i].size;
			if (has) {
				smdh_text(smdh, lang, 0x80, 0x80, x->name, sizeof x->name);
				if (!x->name[0])
					smdh_text(smdh, lang, 0, 0x40, x->name, sizeof x->name);
				smdh_text(smdh, lang, 0x180, 0x40, x->author, sizeof x->author);
				smdh_icon(smdh, x->icon);
			}
			x->has_icon = has;
			if (!x->name[0])
				snprintf(x->name, sizeof x->name, "%016llX", (unsigned long long)x->tid);
		}
		*out = t;
		if (!t)
			cnt = 0;
	}
	util_log("compartir: %lu títulos en la SD, %d homebrew", (unsigned long)n, cnt);
	free(smdh), free(ids), free(info), free(pers);
	amExit();
	return cnt;
}

bool cb_is_homebrew(u64 tid)
{
	if (R_FAILED(amInit()))
		return false;
	u64 *pers = NULL;
	int np = personalized(&pers);
	bool ok = homebrew_am(tid, pers, np, NULL, NULL, NULL);
	free(pers);
	amExit();
	return ok;
}

// Luma3DS: svcControlService (0xB0) con SERVICEOP_STEAL_CLIENT_SESSION (0): una sesión de un servicio que ya no admite
// más (la comparte con quien la tenga). Solo si es Luma (GetSystemInfo 0x10000 solo existe en Luma): en otro sistema,
// esa llamada no existe y colgaría la consola
static bool is_luma(void)
{
	s64 v = 0;
	bool ok = R_SUCCEEDED(svcGetSystemInfo(&v, 0x10000, 0));
	if (ok) // (la versión: mayor, menor y revisión en los bytes 3, 2 y 1)
		util_log("compartir: Luma3DS %u.%u.%u", (unsigned)(v >> 24 & 0xFF), (unsigned)(v >> 16 & 0xFF), (unsigned)(v >> 8 & 0xFF));
	return ok;
}
// la llamada, como en Luma3DS (csvc.s): una función aparte, para que op, out y name vayan en r0, r1 y r2 sin depender del
// compilador (con ensamblador en línea, la sesión llegaba vacía aunque Luma respondía 0)
__asm__(".section .text.luma_control_service, \"ax\", %progbits\n"
        ".arm\n"
        ".global luma_control_service\n"
        ".type luma_control_service, %function\n"
        ".align 2\n"
        "luma_control_service:\n"
        "    svc 0xB0\n"
        "    bx lr\n"
        ".previous\n");
Result luma_control_service(u32 op, Handle *out, const char *name);
static Result luma_steal_session(Handle *out, const char *name)
{
	return luma_control_service(0, out, name); // SERVICEOP_STEAL_CLIENT_SESSION
}

// la cabecera del programa (ExHeader_Info, 0x400), como la pide loader: el programa se registra en PxiPM (Process9, que
// descifra el NCCH) y se le pide su cabecera. (fs:REG solo sirve para lo que se carga desde el PC: con un título de la
// SD respondía C8804465, «no encontrado».) La sesión de PxiPM la tiene loader: si no hay otra libre, se usa la suya a
// través de Luma3DS
static bool get_exheader(u64 tid, u8 *exh, char *err, size_t en)
{
	srvSetBlockingPolicy(true); // (no bloquear: si no hay sesión libre, error al momento)
	Result r = pxiPmInit();
	srvSetBlockingPolicy(false);
	bool own = R_SUCCEEDED(r), stolen = false;
	if (!own && is_luma()) {
		Handle h = 0;
		Result r2 = luma_steal_session(&h, "PxiPM") /* (el nombre del servicio; «pxi:pm» no existe) */;
		util_log("compartir: PxiPM ocupado (%08lX); sesión compartida por Luma3DS: %08lX, handle %08lX", (unsigned long)r, (unsigned long)r2,
		         (unsigned long)h);
		if (R_SUCCEEDED(r2) && h) {
			*pxiPmGetSessionHandle() = h;
			stolen = true, r = 0;
		}
	}
	if (own || stolen) {
		FS_ProgramInfo pi;
		memset(&pi, 0, sizeof pi);
		pi.programId = tid, pi.mediaType = MEDIATYPE_SD;
		u64 ph = 0;
		if (R_SUCCEEDED(r = PXIPM_RegisterProgram(&ph, &pi, &pi))) { // (sin actualización: la misma, como hace pm)
			r = PXIPM_GetProgramInfo((ExHeader_Info *)exh, ph);
			PXIPM_UnregisterProgram(ph);
		} else
			util_log("compartir: PXIPM_RegisterProgram: %08lX", (unsigned long)r);
		if (own)
			pxiPmExit();
		else {
			svcCloseHandle(*pxiPmGetSessionHandle());
			*pxiPmGetSessionHandle() = 0;
		}
	}
	util_log("compartir: cabecera de %016llX por PxiPM: %08lX", (unsigned long long)tid, (unsigned long)r);
	if (R_SUCCEEDED(r))
		return true;
#ifdef TEST_CA_SD
	{ // (solo en las pruebas con el emulador, que no tiene PxiPM: la cabecera, de un archivo)
		char p[96];
		snprintf(p, sizeof p, APP_DIR "/prueba_exh_%016llX.bin", (unsigned long long)tid);
		FILE *f = fopen(p, "rb");
		bool ok = f && fread(exh, 1, 0x400, f) == 0x400;
		if (f)
			fclose(f);
		if (ok)
			return true;
	}
#endif
	snprintf(err, en, _("No se pudo leer la cabecera de la app (PxiPM: %08lX)."), (unsigned long)r);
	return false;
}

// ¿el .code viene comprimido (como está en el ExeFS) o ya descomprimido? El comprimido acaba con su pie (LZ inverso)
static bool code_compressed(const u8 *d, u32 n)
{
	if (n < 8)
		return false;
	u32 a = le32(d + n - 8), extra = le32(d + n - 4), hl = a >> 24, cl = a & 0xFFFFFF;
	return hl >= 8 && hl <= 0x0B && cl >= hl && cl <= n && extra > 0 && extra < CODE_MAX;
}

/* ---------------------------------------------------------------- armar */

/* el archivo, con el servicio de archivos del sistema y posiciones de 64 bits (con fseek, que usa un long de 32 bits, lo
 * que pasa de 2 GB se escribía en otro sitio). Todo lo que no es dato se escribe con ceros: ningún hueco queda con lo
 * que hubiera antes en la SD, porque las huellas se calculan con ceros */
typedef struct {
	FS_Archive ar;
	Handle h;
	bool ar_open;
} Out;

static bool wr_at(Out *o, u64 off, const void *d, u64 n)
{
	u32 w = 0;
	return !n || (R_SUCCEEDED(FSFILE_Write(o->h, &w, off, d, (u32)n, 0)) && w == n);
}
static bool rd_at(Handle h, u64 off, void *d, u32 n)
{
	u32 r = 0;
	return !n || (R_SUCCEEDED(FSFILE_Read(h, &r, off, d, n)) && r == n);
}
static const u8 ZEROS[BLK * 4];
static bool zero_at(Out *o, u64 from, u64 to) // [from, to)
{
	while (from < to) {
		u64 n = to - from < sizeof ZEROS ? to - from : sizeof ZEROS;
		if (!wr_at(o, from, ZEROS, n))
			return false;
		from += n;
	}
	return true;
}
static void out_close(Out *o)
{
	if (o->h)
		FSFILE_Close(o->h);
	if (o->ar_open)
		FSUSER_CloseArchive(o->ar);
	o->h = 0, o->ar_open = false;
}

/* ---------------------------------------------------------------- comprobar el instalador */

/* lee el CIA terminado y lo comprueba entero, como «Verificar» de GodMode9: las huellas de la cabecera del programa, de
 * cada archivo del ExeFS, de los cuatro niveles de la RomFS, del contenido entero contra el TMD, y que el ticket, el
 * TMD y el programa digan la misma app y versión. Las firmas no (el instalador va sin firma, como cualquier CIA
 * casero). Si algo no cuadra, err dice qué parte y devuelve -1 */
static u16 be16(const u8 *b) { return (u16)(b[0] << 8 | b[1]); }
static u32 be32(const u8 *b) { return (u32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static u64 be64(const u8 *b) { return (u64)be32(b) << 32 | be32(b + 4); }
static u64 le64(const u8 *b) { return le32(b) | (u64)le32(b + 4) << 32; }
static u32 sig_skip(u32 type) // la firma y su relleno, delante del ticket o del TMD
{
	switch (type) {
	case 0x10000: case 0x10003: return 0x240;
	case 0x10001: case 0x10004: return 0x140;
	case 0x10002: case 0x10005: return 0x80;
	default: return 0;
	}
}

static int cb_verify(const char *path, u64 tid, volatile u64 *done, volatile bool *cancel, char *err, size_t en)
{
	const char *part = NULL; // qué no cuadra
	int ret = -1;
	FS_Archive ar = 0;
	bool ar_open = false;
	Handle h = 0;
	u8 *blk = NULL, *l1 = NULL, *l2 = NULL, *exh = malloc(0x400), *hdr = malloc(MU), *efs = malloc(MU), *rfs = malloc(MU);
	u8 *tmdb = NULL;
	if (!exh || !hdr || !efs || !rfs || !(blk = malloc(BLK * 16))) {
		snprintf(err, en, "%s", _("No hay memoria suficiente"));
		goto out;
	}
	if (R_SUCCEEDED(FSUSER_OpenArchive(&ar, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
		ar_open = true;
	if (!ar_open || R_FAILED(FSUSER_OpenFile(&h, ar, fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0))) {
		h = 0;
		snprintf(err, en, "%s", _("No se pudo verificar lo escrito en la tarjeta SD"));
		goto out;
	}
	u64 fsize = 0;
	FSFILE_GetSize(h, &fsize);

	// la cabecera del CIA y dónde va cada parte
	part = _("cabecera");
	u8 ch[0x30];
	if (!rd_at(h, 0, ch, sizeof ch) || le32(ch) != 0x2020)
		goto bad;
	u32 cs = le32(ch + 8), ts = le32(ch + 12), tms = le32(ch + 16), mts = le32(ch + 20);
	u64 csz = le64(ch + 24);
	u64 o_tik = up(up(0x2020, 64) + cs, 64), o_tmd = up(o_tik + ts, 64), o_con = up(o_tmd + tms, 64);
	if (tms > 0x10000 || ts > 0x1000 || !csz || o_con + csz + (mts ? up(csz, 64) - csz + mts : 0) > fsize)
		goto bad;
	// el ticket: de esta app y esta versión
	u8 tk[0x300];
	if (ts < 0x150 || !rd_at(h, o_tik, tk, ts < sizeof tk ? ts : sizeof tk))
		goto bad;
	u32 tsk = sig_skip(be32(tk));
	if (!tsk || tsk + 0xA8 > (ts < sizeof tk ? ts : sizeof tk) || be64(tk + tsk + 0x9C) != tid)
		goto bad;
	u16 tver = be16(tk + tsk + 0xA6);
	// el TMD: su app, su versión, un contenido (el 0) con el tamaño del CIA, y las huellas de su tabla
	part = "TMD";
	if (!(tmdb = malloc(tms)) || !rd_at(h, o_tmd, tmdb, tms))
		goto bad;
	u32 msk = sig_skip(be32(tmdb));
	if (!msk || msk + 0xC4 + 64 * 0x24 + 0x30 > tms)
		goto bad;
	const u8 *th = tmdb + msk, *cir = th + 0xC4, *cc = cir + 64 * 0x24;
	u16 ncont = be16(th + 0x9E);
	u8 x[32];
	sha(cir, 64 * 0x24, x);
	if (be64(th + 0x4C) != tid || be16(th + 0x9C) != tver || ncont != 1 || memcmp(x, th + 0xA4, 32) || be16(cir) != 0 ||
	    be16(cir + 2) != 1 || be16(cc + 4) != 0 || be64(cc + 8) != csz || (be16(cc + 6) & 1))
		goto bad;
	sha(cc, 0x30, x);
	if (memcmp(x, cir + 4, 32))
		goto bad;

	// el programa (NCCH): la cabecera, la de la app (exheader) y el ExeFS
	part = _("programa");
	if (!rd_at(h, o_con, hdr, MU) || memcmp(hdr + 0x100, "NCCH", 4) || (u64)le32(hdr + 0x104) * MU != csz || le64(hdr + 0x118) != tid)
		goto bad;
	u32 exh_sz = le32(hdr + 0x180);
	if (exh_sz) {
		if (exh_sz != 0x400 || !rd_at(h, o_con + MU, exh, 0x400))
			goto bad;
		sha(exh, 0x400, x);
		if (memcmp(x, hdr + 0x160, 32))
			goto bad;
	}
	u64 e_off = (u64)le32(hdr + 0x1A0) * MU, e_sz = (u64)le32(hdr + 0x1A4) * MU, e_hs = (u64)le32(hdr + 0x1A8) * MU;
	if (!e_sz || e_off + e_sz > csz || e_hs != MU || !rd_at(h, o_con + e_off, efs, MU))
		goto bad;
	sha(efs, MU, x);
	if (memcmp(x, hdr + 0x1C0, 32))
		goto bad;
	for (int i = 0; i < 10; i++) {
		const u8 *fe = efs + i * 16;
		if (!fe[0])
			continue;
		u64 fo = MU + (u64)le32(fe + 8), fz = le32(fe + 12);
		if (fo + fz > e_sz)
			goto bad;
		Sha256 s;
		sha256_init(&s);
		for (u64 at = 0; at < fz;) {
			if (*cancel)
				goto out;
			u32 n = (u32)(fz - at < BLK * 16 ? fz - at : BLK * 16);
			if (!rd_at(h, o_con + e_off + fo + at, blk, n))
				goto bad;
			sha256_update(&s, blk, n);
			at += n;
		}
		sha256_final(&s, x);
		if (memcmp(x, efs + 0xC0 + (9 - i) * 32, 32))
			goto bad;
	}

	// los datos (RomFS): su cabecera, el hash maestro, el nivel 1 y el nivel 2 (el 3 va en la pasada de abajo)
	part = _("datos");
	u64 r_off = (u64)le32(hdr + 0x1B0) * MU, r_sz = (u64)le32(hdr + 0x1B4) * MU, l3_at = 0, l3_sz = 0, n3 = 0;
	if (r_sz) {
		if (r_off + r_sz > csz || (u64)le32(hdr + 0x1B8) * MU != MU || !rd_at(h, o_con + r_off, rfs, MU))
			goto bad;
		sha(rfs, MU, x);
		if (memcmp(x, hdr + 0x1E0, 32) || memcmp(rfs, "IVFC", 4) || le32(rfs + 4) != 0x10000)
			goto bad;
		u32 ms = le32(rfs + 8);
		u64 ls[3];
		for (int i = 0; i < 3; i++) {
			ls[i] = le64(rfs + 0x14 + i * 24);
			if (le32(rfs + 0x1C + i * 24) != 12) // (bloques de 4 KB, como los arma esta app)
				goto bad;
		}
		u64 n1 = up(ls[0], BLK) / BLK, n2 = up(ls[1], BLK) / BLK;
		n3 = up(ls[2], BLK) / BLK;
		u64 p3 = up(0x60 + ms, BLK), p1 = up(p3 + ls[2], BLK), p2 = up(p1 + ls[0], BLK);
		if (0x60 + ms > MU || ms != n1 * 32 || ls[0] != n2 * 32 || ls[1] != n3 * 32 || p2 + n2 * BLK > r_sz)
			goto bad;
		if (!(l1 = malloc(n1 * BLK)) || !(l2 = malloc(n2 * BLK)) || !rd_at(h, o_con + r_off + p1, l1, (u32)(n1 * BLK)) ||
		    !rd_at(h, o_con + r_off + p2, l2, (u32)(n2 * BLK)))
			goto bad;
		for (u64 b = 0; b < n1; b++) {
			sha(l1 + b * BLK, BLK, x);
			if (memcmp(x, rfs + 0x60 + b * 32, 32))
				goto bad;
		}
		for (u64 b = 0; b < n2; b++) {
			sha(l2 + b * BLK, BLK, x);
			if (memcmp(x, l1 + b * 32, 32))
				goto bad;
		}
		l3_at = r_off + p3, l3_sz = n3 * BLK;
		if (l3_at % BLK) // (siempre alineado: el bucle de abajo lee de 4 KB en 4 KB desde el principio del contenido)
			goto bad;
	}

	// una pasada por el contenido entero: su huella contra el TMD y, de paso, cada bloque del nivel 3 de la RomFS
	{
		Sha256 s;
		sha256_init(&s);
		for (u64 at = 0; at < csz;) {
			if (*cancel)
				goto out;
			u32 n = (u32)(csz - at < BLK * 16 ? csz - at : BLK * 16);
			part = _("contenido");
			if (!rd_at(h, o_con + at, blk, n))
				goto bad;
			sha256_update(&s, blk, n);
			part = _("datos");
			for (u32 b = 0; b < n; b += BLK) {
				u64 p = at + b;
				if (p < l3_at || p >= l3_at + l3_sz)
					continue;
				if (b + BLK > n)
					goto bad;
				sha(blk + b, BLK, x);
				if (memcmp(x, l2 + (p - l3_at) / BLK * 32, 32))
					goto bad;
			}
			at += n;
			*done += n;
		}
		sha256_final(&s, x);
		part = _("contenido");
		if (memcmp(x, cc + 16, 32))
			goto bad;
	}
	util_log("compartir: CIA de %016llX verificado", (unsigned long long)tid);
	ret = 0;
	goto out;
bad:
	util_log("compartir: CIA de %016llX NO verificado (%s)", (unsigned long long)tid, part ? part : "?");
	snprintf(err, en, _("El instalador generado no superó la verificación (%s)."), part ? part : "?");
out:
	if (h)
		FSFILE_Close(h);
	if (ar_open)
		FSUSER_CloseArchive(ar);
	free(blk), free(l1), free(l2), free(exh), free(hdr), free(efs), free(rfs), free(tmdb);
	return ret;
}

int cb_build(u64 tid, const char *path, volatile u64 *done, volatile u64 *total, volatile bool *cancel, char *err, size_t en)
{
	err[0] = 0;
	*done = 0, *total = 1;
	int ret = -1;
	u8 *exh = calloc(1, 0x800), *smdh = malloc(0x36C0), *hdr = calloc(1, MU), *exefs_h = calloc(1, MU);
	u8 *file[4] = {0};
	u32 fsz[4] = {0};
	u8 *l2 = NULL, *l1 = NULL, *buf = NULL;
	Handle rh = 0;
	Out o = {0};
	char prod[16] = "CTR-H-SHAR";
	u16 version = 0;
	if (!exh || !smdh || !hdr || !exefs_h) {
		snprintf(err, en, "%s", _("No hay memoria suficiente"));
		goto out;
	}
	// lo de AM: que siga siendo homebrew, su versión y su código de producto
	if (R_FAILED(amInit())) {
		snprintf(err, en, "%s", _("No se pudo abrir el gestor de títulos"));
		goto out;
	}
	{
		u64 *pers = NULL;
		int np = personalized(&pers);
		bool has = false;
		bool hb = homebrew_am(tid, pers, np, smdh, &has, NULL);
		if (!has) // (sin icono: el meta del CIA, sin él)
			memset(smdh, 0, 0x36C0);
		free(pers);
		AM_TitleEntry te;
		u64 id = tid;
		if (R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &id, &te)))
			version = te.version;
		char pc[16] = {0};
		if (R_SUCCEEDED(AM_GetTitleProductCode(MEDIATYPE_SD, tid, pc)) && pc[0])
			memcpy(prod, pc, sizeof prod);
		amExit();
		if (!hb) {
			snprintf(err, en, "%s", _("Solo se pueden compartir apps homebrew"));
			goto out;
		}
	}
	if (!get_exheader(tid, exh, err, en))
		goto out;
	// el ExeFS, archivo a archivo (.code tal cual lo da el sistema: si ya viene descomprimido, se marca así)
	static const char *const NAMES[4] = {".code", "banner", "icon", "logo"};
	for (int i = 0; i < 4; i++)
		exefs_file(tid, NAMES[i], &file[i], &fsz[i]);
	if (!file[0]) {
		snprintf(err, en, "%s", _("No se pudo leer el programa de la app"));
		goto out;
	}
	if ((exh[0xD] & 1) && !code_compressed(file[0], fsz[0]))
		exh[0xD] &= ~1;
	// la descripción de acceso: la misma que la cabecera (su firma la acepta el sistema con los parches de firma)
	memcpy(exh + 0x600, exh + 0x200, 0x200);
	u64 exefs_size = MU;
	{
		int k = 0;
		for (int i = 0; i < 4; i++) {
			if (!file[i])
				continue;
			u8 *e = exefs_h + k * 16;
			memcpy(e, NAMES[i], strlen(NAMES[i]));
			wle32(e + 8, (u32)(exefs_size - MU));
			wle32(e + 12, fsz[i]);
			sha(file[i], fsz[i], exefs_h + 0xC0 + (9 - k) * 32);
			exefs_size += up(fsz[i], MU);
			k++;
		}
	}
	// la RomFS (su nivel 3); si no tiene, sin RomFS
	u64 l3 = 0;
	if (R_SUCCEEDED(ncch_open(tid, 0, NULL, &rh)) && (R_FAILED(FSFILE_GetSize(rh, &l3)) || !l3)) {
		FSFILE_Close(rh);
		rh = 0, l3 = 0;
	}
	const u64 exefs_off = 0xA00, romfs_off = rh ? up(exefs_off + exefs_size, BLK) : 0;
	u64 n3 = up(l3, BLK) / BLK, l2s = n3 * 32, n2 = up(l2s, BLK) / BLK, l1s = n2 * 32, n1 = up(l1s, BLK) / BLK, ms = n1 * 32;
	u64 lv2log = up(l1s, BLK), lv3log = up(lv2log + l2s, BLK);
	u64 p3 = up(0x60 + ms, BLK), p1 = up(p3 + l3, BLK), p2 = up(p1 + l1s, BLK), romfs_size = rh ? up(p2 + l2s, BLK) : 0;
	u64 ncch_size = rh ? romfs_off + romfs_size : exefs_off + exefs_size;
	// el CIA: cabecera, certificados, ticket, TMD, contenido y metadatos (cada parte alineada a 64)
	const u64 o_cert = up(0x2020, 64), o_tik = up(o_cert + sizeof CIA_CERTS, 64), o_tmd = up(o_tik + sizeof CIA_TIK, 64),
	          o_con = up(o_tmd + sizeof CIA_TMD, 64), o_meta = up(o_con + ncch_size, 64);
	// (escribir la RomFS, leer lo escrito para su huella y la comprobación final, que lo vuelve a leer todo)
	*total = l3 + exefs_size + ncch_size * 2;
	if (R_SUCCEEDED(FSUSER_OpenArchive(&o.ar, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
		o.ar_open = true;
	FSUSER_DeleteFile(o.ar, fsMakePath(PATH_ASCII, path));
	if (!o.ar_open || R_FAILED(FSUSER_OpenFile(&o.h, o.ar, fsMakePath(PATH_ASCII, path), FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) {
		o.h = 0;
		snprintf(err, en, "%s", _("No se pudo crear el archivo en la SD"));
		goto out;
	}
	// lo que va antes del contenido (cabecera, certificados, ticket y TMD, con sus rellenos): ceros, y luego lo suyo
	if (!zero_at(&o, 0, o_con)) {
		snprintf(err, en, "%s", _("No se pudo escribir en la SD. Comprueba el espacio disponible."));
		goto out;
	}
	buf = malloc(BLK * 16);
	if (!buf) {
		snprintf(err, en, "%s", _("No hay memoria suficiente"));
		goto out;
	}
	// RomFS: nivel 3 (con su hash por bloque), nivel 1, nivel 2 y su cabecera IVFC con el hash maestro
	u8 rfs_hdr[MU];
	memset(rfs_hdr, 0, sizeof rfs_hdr);
	if (rh) {
		if (!(l2 = calloc(1, up(l2s, BLK))) || !(l1 = calloc(1, up(l1s, BLK)))) {
			snprintf(err, en, "%s", _("La app es demasiado grande para la memoria libre"));
			goto out;
		}
		for (u64 off = 0; off < l3;) {
			if (*cancel)
				goto out;
			u32 want = (u32)(l3 - off < BLK * 16 ? l3 - off : BLK * 16), rd = 0;
			if (R_FAILED(FSFILE_Read(rh, &rd, off, buf, want)) || rd != want) {
				snprintf(err, en, "%s", _("No se pudo leer la RomFS de la app"));
				goto out;
			}
			memset(buf + want, 0, up(want, BLK) - want);
			for (u32 b = 0; b < up(want, BLK); b += BLK)
				sha(buf + b, BLK, l2 + (off + b) / BLK * 32);
			if (!wr_at(&o, o_con + romfs_off + p3 + off, buf, up(want, BLK))) { // (el último bloque, con sus ceros)
				snprintf(err, en, "%s", _("No se pudo escribir en la SD. Comprueba el espacio disponible."));
				goto out;
			}
			off += want;
			*done += want;
		}
		for (u64 b = 0; b < n2; b++)
			sha(l2 + b * BLK, BLK, l1 + b * 32);
		u8 *m = rfs_hdr + 0x60;
		for (u64 b = 0; b < n1 && 0x60 + (b + 1) * 32 <= MU; b++)
			sha(l1 + b * BLK, BLK, m + b * 32);
		if (0x60 + ms > MU) { // (no cabe en la región de hash: más de ~13 MB de nivel 1… no pasa con tamaños reales)
			snprintf(err, en, "%s", _("La app es demasiado grande"));
			goto out;
		}
		memcpy(rfs_hdr, "IVFC", 4);
		wle32(rfs_hdr + 4, 0x10000);
		wle32(rfs_hdr + 8, (u32)ms);
		const u64 lo[3] = {0, lv2log, lv3log}, ls[3] = {l1s, l2s, l3};
		for (int i = 0; i < 3; i++) {
			wle64(rfs_hdr + 0x0C + i * 24, lo[i]);
			wle64(rfs_hdr + 0x14 + i * 24, ls[i]);
			wle32(rfs_hdr + 0x1C + i * 24, 12);
		}
		wle32(rfs_hdr + 0x54, 0x5C);
		if (!zero_at(&o, o_con + romfs_off, o_con + romfs_off + p3) || !wr_at(&o, o_con + romfs_off, rfs_hdr, MU) ||
		    !wr_at(&o, o_con + romfs_off + p1, l1, up(l1s, BLK)) || !wr_at(&o, o_con + romfs_off + p2, l2, up(l2s, BLK))) {
			snprintf(err, en, "%s", _("No se pudo escribir en la SD. Comprueba el espacio disponible."));
			goto out;
		}
	}
	// ExeFS (cada archivo con su relleno a ceros) y, si hay RomFS, ceros hasta ella
	if (!wr_at(&o, o_con + exefs_off, exefs_h, MU))
		goto out;
	{
		u64 at = o_con + exefs_off + MU;
		for (int i = 0; i < 4; i++) {
			if (!file[i])
				continue;
			if (!wr_at(&o, at, file[i], fsz[i]) || !zero_at(&o, at + fsz[i], at + up(fsz[i], MU)))
				goto out;
			*done += fsz[i];
			at += up(fsz[i], MU);
		}
		if (rh && !zero_at(&o, o_con + exefs_off + exefs_size, o_con + romfs_off))
			goto out;
	}
	// cabecera NCCH (sin cifrar) y la del programa
	memcpy(hdr + 0x100, "NCCH", 4);
	wle32(hdr + 0x104, (u32)(ncch_size / MU));
	wle64(hdr + 0x108, tid);
	memcpy(hdr + 0x110, "00", 2);
	wle16(hdr + 0x112, 2);
	wle64(hdr + 0x118, tid);
	memcpy(hdr + 0x150, prod, strnlen(prod, 16));
	sha(exh, 0x400, hdr + 0x160);
	wle32(hdr + 0x180, 0x400);
	hdr[0x188 + 4] = 1;    // CTR
	hdr[0x188 + 5] = 0x03; // datos + ejecutable
	hdr[0x188 + 7] = 0x05; // sin cifrar (FixedCryptoKey | NoCrypto, como makerom)
	wle32(hdr + 0x1A0, (u32)(exefs_off / MU));
	wle32(hdr + 0x1A4, (u32)(exefs_size / MU));
	wle32(hdr + 0x1A8, 1);
	sha(exefs_h, MU, hdr + 0x1C0);
	if (rh) {
		wle32(hdr + 0x1B0, (u32)(romfs_off / MU));
		wle32(hdr + 0x1B4, (u32)(romfs_size / MU));
		wle32(hdr + 0x1B8, 1);
		sha(rfs_hdr, MU, hdr + 0x1E0);
	}
	if (!wr_at(&o, o_con, hdr, MU) || !wr_at(&o, o_con + MU, exh, 0x800))
		goto out;
	// el hash del contenido entero (se vuelve a leer lo escrito)
	u8 chash[32];
	{
		FSFILE_Flush(o.h);
		Sha256 s;
		sha256_init(&s);
		for (u64 at = o_con, left = ncch_size; left;) {
			if (*cancel)
				goto out;
			u32 want = left < BLK * 16 ? (u32)left : BLK * 16;
			if (!rd_at(o.h, at, buf, want)) {
				snprintf(err, en, "%s", _("No se pudo verificar lo escrito en la tarjeta SD"));
				goto out;
			}
			sha256_update(&s, buf, want);
			left -= want, at += want;
			*done += want;
		}
		sha256_final(&s, chash);
	}
	// ticket y TMD (de la plantilla, con lo de esta app) y los metadatos (dependencias e icono)
	u8 tik[sizeof CIA_TIK], tmd[sizeof CIA_TMD], *meta = calloc(1, 0x3AC0);
	if (!meta)
		goto out;
	memcpy(tik, CIA_TIK, sizeof tik);
	wbe64(tik + 0x1D0, 0x0004000000000000ull | (tid & 0xFFFFFFFFull));
	wbe64(tik + 0x1DC, tid);
	wbe16(tik + 0x1E6, version);
	memcpy(tmd, CIA_TMD, sizeof tmd);
	wbe64(tmd + 0x18C, tid);
	u64 save = 0;
	memcpy(&save, exh + 0x1C0, 8);
	wle32(tmd + 0x19A, (u32)save);
	wbe16(tmd + 0x1DC, version);
	wbe16(tmd + 0x1DE, 1);
	u8 *cc = tmd + 0xB04;
	memset(cc, 0, 0x30);
	wbe32(cc, 0);         // id del contenido
	wbe16(cc + 4, 0);     // índice
	wbe16(cc + 6, 0);     // sin cifrar
	wbe64(cc + 8, ncch_size);
	memcpy(cc + 16, chash, 32);
	u8 *cir = tmd + 0x204;
	memset(cir, 0, 64 * 0x24);
	wbe16(cir, 0), wbe16(cir + 2, 1);
	sha(cc, 0x30, cir + 4);
	sha(cir, 64 * 0x24, tmd + 0x1E4);
	memcpy(meta, exh + 0x40, 0x180); // dependencias
	memcpy(meta + 0x400, smdh, 0x36C0);
	u8 ch[0x2020];
	memset(ch, 0, sizeof ch);
	wle32(ch, 0x2020);
	wle32(ch + 8, sizeof CIA_CERTS);
	wle32(ch + 12, sizeof tik);
	wle32(ch + 16, sizeof tmd);
	wle32(ch + 20, 0x3AC0);
	wle64(ch + 24, ncch_size);
	ch[0x20] = 0x80; // contenido 0
	bool ok = wr_at(&o, 0, ch, sizeof ch) && wr_at(&o, o_cert, CIA_CERTS, sizeof CIA_CERTS) && wr_at(&o, o_tik, tik, sizeof tik) &&
	          wr_at(&o, o_tmd, tmd, sizeof tmd) && zero_at(&o, o_con + ncch_size, o_meta) && wr_at(&o, o_meta, meta, 0x3AC0);
	free(meta);
	if (!ok || R_FAILED(FSFILE_Flush(o.h))) {
		snprintf(err, en, "%s", _("No se pudo escribir en la SD. Comprueba el espacio disponible."));
		goto out;
	}
	util_log("compartir: CIA de %016llX armado (%llu bytes, RomFS %llu)", (unsigned long long)tid, (unsigned long long)(o_meta + 0x3AC0),
	         (unsigned long long)l3);
	// y antes de darlo por bueno, se comprueba entero, como «Verificar» de GodMode9: si algo no cuadra, no se envía
	out_close(&o);
	if (cb_verify(path, tid, done, cancel, err, en) != 0)
		goto out;
	*done = *total;
	ret = 0;
out:
	if (rh)
		FSFILE_Close(rh);
	out_close(&o);
	if (ret) {
		if (!err[0] && *cancel)
			snprintf(err, en, "%s", _("Operación cancelada"));
		else if (!err[0])
			snprintf(err, en, "%s", _("No se pudo escribir en la SD. Comprueba el espacio disponible."));
		char sd2[300];
		snprintf(sd2, sizeof sd2, "sdmc:%s", path);
		remove(sd2); // (ya cerrado)
		util_log("compartir: no se pudo armar el CIA de %016llX: %s", (unsigned long long)tid, err);
	}
	for (int i = 0; i < 4; i++)
		free(file[i]);
	free(exh), free(smdh), free(hdr), free(exefs_h), free(l2), free(l1), free(buf);
	return ret;
}
