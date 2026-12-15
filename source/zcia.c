/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "zcia.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef HAVE_ZSTD
#include <zstd.h>
#include <zstd_errors.h>
#endif

#define IN_SIZE (128 * 1024)
#define MAX_WINDOW_LOG 25 /* Azahar comprime con el nivel normal (ventana de 2 MiB); más de 32 MiB no cabe en la 3DS */

static u16 le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u64 le64(const u8 *p) { return le32(p) | (u64)le32(p + 4) << 32; }

static bool rd(Handle in, u64 off, void *buf, u32 n)
{
	u32 got = 0;
	return R_SUCCEEDED(FSFILE_Read(in, &got, off, buf, n)) && got == n;
}

bool zcia_is_name(const char *name)
{
	size_t l = strlen(name);
	return l > 5 && !strcasecmp(name + l - 5, ".zcia");
}

bool zcia_header(Handle in, ZciaHdr *z)
{
	u8 h[0x20];
	if (!rd(in, 0, h, sizeof h) || memcmp(h, "Z3DS", 4) || memcmp(h + 4, "CIA\0", 4) || h[8] != 1)
		return false;
	u16 hs = le16(h + 0x0A);
	if (hs < 0x20)
		return false;
	z->meta_off = hs;
	z->meta_size = le32(h + 0x0C);
	z->data_off = (u64)hs + z->meta_size;
	z->csize = le64(h + 0x10);
	z->usize = le64(h + 0x18);
	u64 fsz = 0;
	if (R_SUCCEEDED(FSFILE_GetSize(in, &fsz)) && z->data_off + z->csize > fsz)
		return false; /* a medias: la descarga no terminó */
	return z->meta_size < 1024 * 1024 && z->usize >= 0x2020 && z->csize > 0;
}

bool zcia_smdh(Handle in, const ZciaHdr *z, u8 *out, size_t n)
{
	if (!z->meta_size)
		return false;
	u8 *m = malloc(z->meta_size);
	if (!m)
		return false;
	bool ok = false;
	/* un byte de versión y luego: tipo, largo del nombre, largo de los datos (16 bits), nombre, datos; tipo 0 termina */
	if (rd(in, z->meta_off, m, z->meta_size) && m[0] == 1) {
		size_t at = 1;
		while (at + 4 <= z->meta_size) {
			u8 type = m[at];
			size_t nl = m[at + 1], dl = le16(m + at + 2);
			at += 4;
			if (!type || at + nl + dl > z->meta_size)
				break;
			if (type == 1 && nl == 4 && !memcmp(m + at, "smdh", 4) && dl >= n) {
				memcpy(out, m + at + nl, n);
				ok = !memcmp(out, "SMDH", 4);
				break;
			}
			at += nl + dl;
		}
	}
	free(m);
	return ok;
}

#ifdef HAVE_ZSTD
struct ZciaRd {
	Handle in;
	ZSTD_DCtx *dc;
	u8 *buf;
	ZSTD_inBuffer ib;
	u64 next, end; /* el siguiente byte comprimido por leer y dónde acaban las tramas */
	bool frame_done;
};

ZciaRd *zcia_begin(Handle in, const ZciaHdr *z, const char **err)
{
	ZciaRd *r = calloc(1, sizeof *r);
	if (r)
		r->buf = malloc(IN_SIZE);
	if (r && r->buf)
		r->dc = ZSTD_createDCtx();
	if (!r || !r->buf || !r->dc) {
		*err = "memory";
		zcia_end(r);
		return NULL;
	}
	ZSTD_DCtx_setParameter(r->dc, ZSTD_d_windowLogMax, MAX_WINDOW_LOG);
	r->in = in;
	r->next = z->data_off;
	r->end = z->data_off + z->csize;
	r->ib.src = r->buf;
	r->frame_done = true;
	return r;
}

long zcia_read(ZciaRd *r, void *out, size_t n, const char **err)
{
	ZSTD_outBuffer ob = {out, n, 0};
	while (ob.pos < ob.size) {
		if (r->ib.pos == r->ib.size) { /* hace falta más de lo comprimido */
			if (r->next >= r->end) {
				if (!r->frame_done) {
					*err = "bad_zcia"; /* acaba a mitad de una trama */
					return -1;
				}
				break;
			}
			u32 want = r->end - r->next > IN_SIZE ? IN_SIZE : (u32)(r->end - r->next);
			if (!rd(r->in, r->next, r->buf, want)) {
				*err = "io";
				return -1;
			}
			r->next += want;
			r->ib.size = want;
			r->ib.pos = 0;
		}
		size_t ret = ZSTD_decompressStream(r->dc, &ob, &r->ib);
		if (ZSTD_isError(ret)) {
			ZSTD_ErrorCode c = ZSTD_getErrorCode(ret);
			*err = c == ZSTD_error_memory_allocation || c == ZSTD_error_frameParameter_windowTooLarge ? "memory" : "bad_zcia";
			return -1;
		}
		r->frame_done = ret == 0;
	}
	return (long)ob.pos;
}

void zcia_end(ZciaRd *r)
{
	if (!r)
		return;
	if (r->dc)
		ZSTD_freeDCtx(r->dc);
	free(r->buf);
	free(r);
}
#else
struct ZciaRd {
	int unused;
};

ZciaRd *zcia_begin(Handle in, const ZciaHdr *z, const char **err)
{
	(void)in, (void)z;
	*err = "no_zstd";
	return NULL;
}

long zcia_read(ZciaRd *r, void *out, size_t n, const char **err)
{
	(void)r, (void)out, (void)n;
	*err = "no_zstd";
	return -1;
}

void zcia_end(ZciaRd *r)
{
	(void)r;
}
#endif
