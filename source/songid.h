/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Reconocer canciones: escucha con el micrófono de la consola (hasta 12 segundos), saca la huella del audio
 * (songsig.c) y la consulta al servicio de reconocimiento de Shazam (el mismo método, no oficial, que SongRec).
 * Lo reconocido se guarda en una lista («Reconocidas», en Música), con su carátula. Necesita Wi-Fi. */

enum {
	SID_IDLE,   /* nada en marcha */
	SID_LISTEN, /* escuchando (y probando cada pocos segundos) */
	SID_DONE,   /* reconocida (y guardada en la lista) */
	SID_NONE,   /* no se encontró */
	SID_NOMIC,  /* el micrófono no se pudo usar */
	SID_NONET,  /* sin conexión, o el servicio no respondió */
};

#define SID_MAX 100

typedef struct {
	u64 at;               /* cuándo (util_unix_now) */
	char title[96], artist[96], album[96], year[8];
	char cover[16];       /* el archivo de la carátula (en APP_DIR/reconocidas), "" si no hay */
} SidSong;

/* empezar a escuchar (desde el hilo principal); save: lo reconocido se guarda solo en la lista (si no, con
 * sid_save_last; lo que no se guarda se descarta al volver a SID_IDLE) */
void sid_start(bool save);
bool sid_save_last(void);
bool sid_saved(void);          /* la última ya está en la lista */
void sid_cancel(void);
int sid_state(void);           /* SID_* */
void sid_ack(void);            /* visto el resultado: vuelve a SID_IDLE */
float sid_level(void);         /* el volumen de lo que se oye ahora (0..1), para dibujar la onda */
float sid_progress(void);      /* lo escuchado (0..1) */
u32 sid_rev(void);             /* cambia cuando cambia el estado o la lista */
/* la última reconocida y su carátula (rgba de *w × *h, del módulo: no liberar; NULL si no hay) */
bool sid_last(SidSong *out, const u8 **rgba, int *w, int *h);

/* la lista de reconocidas (la más reciente primero) */
int sid_count(void);
bool sid_get(int i, SidSong *out);
void sid_remove(int i);
void sid_exit(void);
