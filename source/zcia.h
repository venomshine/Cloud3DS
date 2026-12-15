/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>

/* .zcia: un CIA comprimido como lo hace Azahar (formato Z3DS). Una cabecera de
 * 32 bytes, unos metadatos con nombre (Azahar guarda ahí el «smdh»: nombre e
 * icono) y luego el CIA en tramas de zstd, con su tabla al final en una trama
 * que zstd salta sola. Para instalarlo basta con descomprimir de principio a
 * fin y dar los bytes a AM, como si fuera un .cia. Sin libzstd al compilar
 * (HAVE_ZSTD), se reconoce pero no se instala (error «no_zstd»). */

typedef struct {
	u32 meta_off, meta_size;
	u64 data_off, csize, usize; /* dónde empiezan las tramas, cuánto ocupan y lo que mide el CIA */
} ZciaHdr;

bool zcia_is_name(const char *name);                 /* termina en .zcia */
bool zcia_header(Handle in, ZciaHdr *z);             /* «Z3DS» v1 con un CIA dentro */
bool zcia_smdh(Handle in, const ZciaHdr *z, u8 *out, size_t n); /* el «smdh» de los metadatos (n = 0x36C0) */

typedef struct ZciaRd ZciaRd;
ZciaRd *zcia_begin(Handle in, const ZciaHdr *z, const char **err);
/* hasta n bytes del CIA en out; devuelve los que dio (0 = terminado) o -1 (err) */
long zcia_read(ZciaRd *r, void *out, size_t n, const char **err);
void zcia_end(ZciaRd *r);
