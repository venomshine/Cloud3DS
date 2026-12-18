/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Compartir: pasar aplicaciones homebrew de una consola a otra en la misma Wi-Fi.
 * - Las consolas se encuentran con un aviso UDP por difusión (puerto SHARE_PORT) o se añaden por su IP.
 * - Se vinculan una vez: las dos enseñan el mismo código de 4 cifras y la que recibe la petición la acepta. Cada una
 *   le da a la otra un token; con él se ven sus apps y se piden.
 * - Se ofrecen las apps homebrew instaladas: al aceptar un pedido, se arma su instalador (CIA) a partir de lo instalado
 *   (ciabuild.c) y se envía. Nada del sistema, de cartucho ni de la eShop: se vuelve a comprobar justo antes de enviar.
 * - Cada pedido lo acepta quien lo da, salvo que tenga a quien lo pide como «de confianza».
 * - Lo recibido se baja con el gestor de descargas, a /Downloads (también los .3dsx), y un CIA se instala.
 * - También se pueden enviar archivos y carpetas a una consola vinculada: la otra lo acepta (siempre se le pregunta)
 *   y se los baja, uno a uno, a /Downloads. Se envía un lote cada vez.
 * - Lo pasado con cada consola queda en su historial (apps y archivos, en las dos direcciones). */

#define SHARE_PORT 47331
#define SHARE_PEERS 16
#define SHARE_ITEMS 96

enum { SK_3DSX, SK_CIA, SK_TITLE }; /* SK_TITLE: una app instalada (se envía su CIA, armado al aceptarla) */
/* lo pedido a otra consola: PREP, la otra arma el instalador; luego se baja y, al llegar, lo que pase con su instalación */
enum { SHR_NONE, SHR_WAIT, SHR_DOWNLOADING, SHR_DONE, SHR_REFUSED, SHR_FAIL, SHR_PREP, SHR_ASK, SHR_INSTALLING, SHR_INSTFAIL, SHR_KEPT, SHR_CANCELED, SHR_NOTFOUND };

typedef struct {
	char id[17], name[48];
	u32  ip;          /* en orden de red */
	int  port;
	bool paired, trusted, online;
	char tok_out[33]; /* para entrar en ella */
	char tok_in[33];  /* para que entre ella aquí */
} SharePeer;

typedef struct {
	int  id;
	char name[64], author[64];
	int  kind;        /* SK_* */
	u64  size;
	bool has_icon;
	u16  icon[48 * 48];
	char path[256];   /* (solo en las propias) */
	bool hidden;      /* (propias) no se comparte */
	int  st;          /* (de otra consola) SHR_*: lo pedido */
	u32  did;         /* (de otra consola) su descarga, para seguirla hasta instalarse */
	u64  tid;         /* (apps instaladas) la app y su versión: al recibirla se comprueba que de verdad quedó instalada */
	u16  ver;
} ShareItem;

/* algo que esta consola tiene que contestar */
enum { SP_PAIR = 1, SP_SEND, SP_FILES };
typedef struct {
	int  rid, kind;
	char who[48], code[8], item[64];
	u64  size;
	int  count;       /* (SP_FILES) cuántos elementos */
} SharePrompt;

/* enviar o recibir archivos: cómo va */
enum { SF_NONE, SF_PREP, SF_WAIT, SF_RUN, SF_DONE, SF_REFUSED, SF_FAIL, SF_CANCELED, SF_NOSPACE };
typedef struct {
	int  st;          /* SF_* */
	int  peer;        /* (enviando) a cuál */
	char who[48];     /* con quién */
	char first[64];   /* el primero de lo elegido (o «3 elementos») */
	int  count;       /* lo elegido (las carpetas cuentan como uno) */
	int  files, cur;  /* los archivos que son en total y el que va */
	u64  total, done; /* bytes */
	char name[64];    /* el archivo que va */
	char dir[160];    /* (recibiendo) dónde se guarda */
	u32  rev;         /* cambia cuando empieza otro */
} ShareXfer;

#define SHARE_RECV_DIR DL_DIR /* lo recibido, todo en /Downloads */

/* historial: lo pasado con cada consola */
enum { SH_APP, SH_FILES };
enum { HS_RUN, HS_OK, HS_REFUSED, HS_FAIL, HS_CANCELED };
typedef struct {
	u32  id;
	char peer[17];    /* el id de la otra consola */
	bool out;         /* lo envió esta consola */
	int  kind;        /* SH_APP o SH_FILES */
	char name[64];    /* la app, el archivo o el primero de lo enviado */
	int  count;       /* (archivos) cuántos elementos */
	int  dirs;        /* (archivos) cuántos eran carpetas */
	u64  size;
	int  st;          /* HS_* */
	u64  when;        /* unix */
	char path[160];   /* dónde está (para abrirlo en Archivos) */
} ShareHist;
#define SHARE_HIST 200

void share_init(void);
void share_exit(void);
const char *share_my_name(void);

/* ---- pantalla */
void share_discover(void);                         /* buscar consolas (y comprobar las vinculadas) */
bool share_add_ip(const char *ip);                 /* añadir una a mano */
int  share_peers(SharePeer *out, int max);
u32  share_rev(void);
bool share_pair(int peer, char *code, size_t cn);  /* empieza a vincular: el código que hay que comprobar */
int  share_pair_state(int *peer, char *code, size_t cn); /* 0 nada, 1 esperando, 2 vinculada, 3 rechazada, 4 fallo */
void share_pair_cancel(void);
void share_set_trusted(int peer, bool on);
void share_unpair(int peer);
void share_open_catalog(int peer);                 /* lo que ofrece (se baja en su hilo) */
int  share_catalog(ShareItem *out, int max, int *peer, bool *loading, bool *failed);
void share_request(int peer, int item);            /* pedir una app (y bajarla cuando la acepten) */
int  share_mine(ShareItem *out, int max);          /* lo que ofrece esta consola */
void share_hide(const char *path, bool hide);
/* armando el instalador de una app para otra consola: 1 (name, who, done/total), -1 falló hace poco (name: el porqué), 0 nada */
int  share_build_state(char *name, size_t nn, char *who, size_t wn, u64 *done, u64 *total);
/* lo que hay que contestar (el primero); share_answer lo contesta */
bool share_prompt(SharePrompt *out);
/* lo que espera respuesta, sin darlo por preguntado (para avisar en el menú HOME desde otro hilo) */
int  share_pending(SharePrompt *out, int max);
void share_answer(int rid, bool yes);
/* enviar archivos y carpetas (rutas de la SD) a una consola vinculada; false si ya hay un envío en marcha */
bool share_send_files(int peer, const char *const *paths, int n);
void share_send_state(ShareXfer *out);
void share_send_cancel(void);
void share_send_clear(void);                       /* (ya visto cómo acabó) */
void share_recv_state(ShareXfer *out);
void share_recv_cancel(void);
/* el historial con una consola (por su id), lo más viejo primero; peer NULL: todas */
int  share_history(const char *peer, ShareHist *out, int max);
bool share_hist_last(const char *peer, ShareHist *out);
void share_hist_del(u32 id);
void share_hist_clear(const char *peer);

/* ---- servidor (server.c, en su hilo). ip: de quién viene la petición */
void share_srv_hello(char *out, size_t n);
int  share_srv_pair(const char *from, const char *name, const char *code, const char *tok, u32 ip, int port);
int  share_srv_pair_st(int rid, char *tok, size_t tn);   /* 0 esperando, 1 aceptada (tok), 2 rechazada, -1 no existe */
int  share_srv_auth(const char *tok, u32 ip);             /* la consola vinculada con ese token; -1 si no */
char *share_srv_catalog(int peer);                        /* JSON (malloc) */
bool share_srv_icon(int peer, int item, u16 *px);
int  share_srv_req(int peer, int item);                   /* el número del pedido; <0 no se puede */
int  share_srv_req_st(int peer, int rid);                 /* 0 esperando, 1 aceptado, 2 rechazado, -1 no existe */
bool share_srv_file(int peer, int rid, char *path, size_t n, char *who, size_t wn); /* aceptado y aún homebrew */
/* archivos: lo que ofrece otra consola (quien recibe) y lo que se baja de esta (quien envía) */
int  share_srv_offer(int peer, const char *oid, int count, int dirs, int files, u64 size, const char *first); /* el número; <0 no */
int  share_srv_offer_st(int peer, int rid, u64 *done, char *cur, size_t cn); /* SF_* de quien recibe */
void share_srv_offer_cancel(int peer, int rid);
char *share_srv_olist(int peer, const char *oid);                     /* JSON (malloc) o NULL */
bool share_srv_ofile(int peer, const char *oid, int i, char *path, size_t n, char *who, size_t wn);

/* ¿un CIA es una aplicación homebrew (sin cifrar)? */
bool share_cia_homebrew(const char *path);
