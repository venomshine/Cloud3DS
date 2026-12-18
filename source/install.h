/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Instalar CIA de la SD pedidos desde la web. La consola siempre confirma:
 * cada petición queda pendiente hasta que se elige Instalar, Solo guardar o
 * Rechazar. Las aceptadas se instalan de una en una en un hilo propio (AM). */

#define MAX_INS 8

enum { INS_FREE, INS_PENDING, INS_QUEUED, INS_RUNNING, INS_DONE, INS_FAILED, INS_KEPT, INS_REJECTED };
enum { INS_ACCEPT, INS_KEEP, INS_REJECT, INS_ACCEPT_DEL }; /* ACCEPT_DEL: instalar y, si sale bien, borrar el .cia recibido */

typedef struct {
	int  st;
	int  id;
	char path[256];     /* en la SD: "/cias/juego.cia" */
	char file[128];     /* nombre del archivo */
	char title[64];     /* nombre del juego (SMDH), o el del archivo */
	char publisher[64];
	char device[48];    /* quién lo pidió */
	u64  tid;
	u16  ver;           /* versión del CIA */
	int  inst_ver;      /* versión instalada, -1 si no está */
	bool self;          /* es i3DS: se actualiza desde Ajustes */
	bool uploaded;      /* recién subido para instalarlo: rechazar cancela la copia (se borra) */
	bool deleted;       /* se rechazó y se borró de la SD (o se borró tras instalarlo) */
	bool del_after;     /* borrar el .cia al terminar de instalarlo bien */
	bool n3ds_only;     /* solo para New 3DS */
	bool zcia;          /* comprimido (.zcia, zcia.h): se descomprime al instalarlo */
	bool fetched;       /* se acaba de descargar (Descargas): «Descargado de» y «No instalar» */
	bool web_ok;        /* se pidió con «Instalar» en la web: ya se eligió allí, la consola no vuelve a preguntar */
	u64  need;          /* espacio que pide AM para instalarlo */
	bool has_icon;
	u16  icon[48 * 48]; /* RGB565, ya sin teselar */
	u64  size, done;
	char err[24];
	u64  t_end;         /* ms */
} InsReq;

void ins_init(void);
void ins_exit(void);
/* desde el servidor (con el cerrojo de estado NO tomado): devuelve el id o <0 */
int  ins_request(const char *path, const char *device, bool uploaded, char *err, size_t errn);
void ins_mark_fetched(int id);       /* lo pedido viene de una descarga (para decirlo así) */
void ins_mark_web(int id);           /* lo pedido viene de la web (ya confirmado allí) */
void ins_decide(int id, int what);   /* id < 0: todas las pendientes. Sin el cerrojo de estado tomado */
int  ins_pending(void);
/* copia de la cola para dibujar o para la web */
int  ins_snapshot(InsReq *out, int max);
bool ins_busy(void);
bool ins_streaming(void); /* se está instalando un CIA mientras se descarga (o se baja para instalarlo al acabar) */
bool ins_peek(const char *path, InsReq *out); /* solo leer el CIA (nombre, icono, versión) */
bool ins_icon(const char *path, u16 *px);     /* solo el icono 48×48 (RGB565), sin tocar AM */
const char *ins_ver_text(u16 v, char *buf, size_t n); /* «1.2.3» */

/* instalar mientras se descarga (los bytes van a AM según llegan, sin guardar el .cia) */
typedef struct InsStream InsStream;
int  ins_stream_need(const u8 *h, size_t n);  /* bytes del principio que hacen falta; -1 no es un CIA */
InsStream *ins_stream_begin(const u8 *h, size_t n, char *err, size_t en); /* NULL: no se puede (err) */
bool ins_stream_write(InsStream *s, const void *d, size_t n, char *err, size_t en);
const char *ins_stream_end(InsStream *s, bool ok); /* NULL instalado; si no, el error */
/* el nombre y el icono del CIA que se instala (o se instaló el último) según se descarga: del SMDH de su ExeFS en
 * cuanto pasa por la red, o del título ya instalado. gen cambia cada vez que hay datos nuevos; false: aún nada */
bool ins_stream_info(InsReq *out, int *gen);
/* lo mismo para un CIA que se baja a la SD (en varias conexiones) y se instala al acabar: */
typedef struct CiaPeek CiaPeek;
void ins_info_reset(void);
CiaPeek *ins_peek_new(void);
void ins_peek_feed(CiaPeek *k, u64 at, const void *d, size_t n); /* (lo que llega, desde la posición at) */
void ins_peek_free(CiaPeek *k);
bool ins_peek_want(const CiaPeek *k, u64 *at, u32 *len); /* lo que falta para el icono: se puede pedir aparte */
void ins_fetch_set(bool on); /* mientras se baja: la pantalla de instalación (ins_streaming) */
