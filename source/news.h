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

/* Los avisos de i3DS también en las Notificaciones de la consola (las del menú HOME). Van en un hilo propio porque,
 * con la app detrás del menú HOME, el bucle principal se queda parado en aptMainLoop y solo siguen los hilos. Con la
 * app cerrada no hay nada que avise. Ajustes → Notificaciones elige cuáles (G.nw_home y G.nw_mask). Este hilo también
 * vuelve a buscar actualizaciones cada 6 horas si G.upd_6h. */

enum { NW_UPD = 1, NW_DL = 2, NW_SHARE = 4, NW_REQ = 8 };

void news_init(void);
/* a las Notificaciones de la consola, ya (de cualquier hilo; sin mirar los ajustes) */
void news_post(const char *title, const char *msg);
void news_exit(void);

/* los avisos de la campanita de la app, también para la web (la campanita de la web): los últimos NF_MAX */
#define NF_MAX 30
typedef struct {
	u32 id;
	int src;          /* de dónde viene (los NA_* de la app: 0 descargas, 1 títulos, 2 actualización, 3 compartir, 4 nube, 5 música, 6 sistema) */
	u64 at;           /* cuándo (unix) */
	char title[96];
	char body[160];
} NewsItem;
void news_feed_add(int src, const char *title, const char *body); /* de cualquier hilo */
u32  news_feed_rev(void);                                        /* cambia con cada aviso nuevo */
int  news_feed_list(NewsItem *out, int max);                     /* del más nuevo al más viejo */
