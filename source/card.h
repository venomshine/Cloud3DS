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

/* La tarjeta 4:3 de un enlace (Enlaces → Enviar al móvil): el logo de i3DS, el QR con el logo en medio y, al lado, qué
 * es (el nombre propio si lo tiene y debajo el del archivo, de dónde y cuánto ocupa). Se dibuja sin la GPU, en memoria,
 * para poder guardarla como PNG y mandarla al móvil. Los textos ya vienen traducidos. */
typedef struct {
	const char *url;
	const char *kind;   /* "APLICACIÓN CIA"… (versalitas) */
	const char *title;  /* el nombre propio, o el del archivo sin la extensión */
	const char *file;   /* el nombre del archivo, debajo, si el título es uno propio ("" = no) */
	const char *meta;   /* "github.com · 24,6 MB" */
	const char *hint;   /* "Escanéalo con la cámara para descargarlo en tu 3DS." */
	const char *foot;   /* "Compartido con i3DS para Nintendo 3DS" */
	const char *date;   /* "16/12/2026" */
	bool dark;
} CardInfo;

/* la tarjeta en RGBA (w × h, mejor 4:3); NULL sin memoria o sin la fuente. Se libera con free() */
u8 *card_render(const CardInfo *ci, int w, int h);
/* la guarda como PNG en path (ruta de la SD con "sdmc:") */
bool card_save_png(const u8 *rgba, int w, int h, const char *path);
