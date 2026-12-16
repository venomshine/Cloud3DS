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

/* Enlaces: el de cada archivo descargado de Internet, para volver a bajarlo (por ejemplo, una app que se desinstaló),
 * copiarlo o borrarlo, y los guardados «para luego», que aún no se han descargado. Cada uno puede llevar un nombre
 * puesto a mano. Se guarda en APP_DIR/historial.json, lo más nuevo primero. */

#define HIST_MAX 120

typedef struct {
	char url[2048];
	char name[128];
	char host[64];
	u64  when;      /* unix */
	u64  size;
	bool installed; /* era un CIA y se instaló */
	bool later;     /* guardado para luego: aún no se ha descargado */
	char label[128]; /* el nombre que le puso el usuario ("" = el del archivo) */
} HistEnt;

void hist_init(void);
/* se llama al terminar una descarga (desde su hilo); un enlace que ya estaba sube arriba */
void hist_add(const char *url, const char *name, const char *host, u64 size, bool installed);
int  hist_count(void);
u32  hist_rev(void);                   /* cambia con cada novedad */
bool hist_get(int i, HistEnt *out);    /* copia la entrada i (0 = la más nueva) */
void hist_del(int i);
void hist_clear(void);
/* guarda un enlace para luego (sin descargarlo); false si no es un enlace o ya estaba guardado */
bool hist_later(const char *url, const char *name, const char *host);
void hist_set_label(int i, const char *label); /* "" vuelve al nombre del archivo */
void hist_clear_done(void);                   /* borra lo descargado; lo guardado para luego se queda */
int  hist_find(const char *url);              /* su índice, o -1 */
