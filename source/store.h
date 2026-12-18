/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* La tienda: las apps de VENOMSHiNE y las que recomienda. La lista es un JSON en GitHub
 * (STORE_URL); de cada app se lee su última release (versión, fecha, notas y el .cia).
 * Todo en un hilo propio, con una copia en la SD para abrir al momento. */

#define ST_MAX   24
#define ST_SHOTS 3

enum { STS_IDLE, STS_LOADING, STS_OK, STS_ERROR };

typedef struct {
	char repo[64];        /* «venomshine/RadioNeon» */
	char name[48];
	char author[40];
	char desc[3][520];    /* en español, inglés y japonés (el que falte: el que haya) */
	char lang[32];        /* «ES · EN · JA» */
	bool mine;            /* sección «mias» (si no, recomendada) */
	u32  c0, c1;          /* su degradado (0xRRGGBB) */
	u64  tid;             /* para saber si está instalada y abrirla (0: no se sabe) */
	bool tid_given;       /* vino en la lista (si no, se buscó entre lo instalado por su nombre) */
	char icon[256];       /* ruta en la SD del icono descargado (vacía: sin icono) */
	char shot[ST_SHOTS][256];
	/* de su última release */
	bool rel;
	char ver[20];
	char date[12];        /* «2026-12-12» */
	char notes[1200];
	char cia[300];        /* enlace del .cia */
	u64  size;
} StApp;

typedef struct {
	int  st;
	u32  rev;             /* cambia con cada novedad */
	char err[24];         /* offline, tls, rate, http, bad_json… */
	int  n;
	bool cached;          /* lo que hay viene de la copia de la SD (aún sin la red) */
} StInfo;

void st_init(void);
void st_refresh(bool force);  /* vuelve a leer la lista (sin force: solo si la copia tiene más de 30 min) */
void st_rematch(void);        /* vuelve a buscar entre lo instalado las que no traen title_id (tras instalar una) */
void st_get(StInfo *out);
int  st_apps(StApp *out, int max);
const char *st_desc(const StApp *a); /* en el idioma de la consola */
void st_exit(void);
