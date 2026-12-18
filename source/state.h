/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Estado compartido entre el hilo del servidor y la interfaz.
 * Todo acceso va con state_lock()/state_unlock(). */

#define MAX_XFERS    6
#define MAX_HISTORY  60
#define MAX_DEVICES  16
#define MAX_REVOKED  8
#define MAX_MARKS    96

typedef enum { XF_UPLOAD, XF_DOWNLOAD, XF_COPY, XF_INSTALL, XF_ZIP, XF_UNZIP, XF_FETCH } XferKind;
typedef enum { XS_FREE, XS_RUNNING, XS_DONE, XS_FAILED, XS_CANCELED, XS_PAUSED } XferState;

typedef struct {
	XferState st;
	XferKind kind;
	int id;
	char name[128];
	char device[48];
	u64 total, done;
	u64 t_start, t_end;  /* ms */
	u64 speed;           /* bytes/s suavizado */
	u64 spd_t, spd_done; /* última muestra */
} Xfer;

typedef enum {
	EV_UPLOAD,
	EV_DOWNLOAD,
	EV_UPLOAD_FAIL,
	EV_MKDIR,
	EV_RENAME,
	EV_DELETE,
	EV_PAIRED,
	EV_REVOKED,
	EV_PIN_LOCK,   /* bloqueo por intentos fallidos: device = IP, size = segundos */
	EV_COPY,
	EV_MOVE,
	EV_INSTALL,
	EV_EDIT,       /* archivo de texto editado */
	EV_CREATE,     /* documento nuevo creado en la consola */
	EV_RESTORE,    /* recuperado de la papelera */
	EV_ZIP,        /* ZIP creado en la consola */
	EV_UNZIP,      /* ZIP extraído */
	EV_FETCH,      /* descargado de Internet: device = el sitio */
} EventKind;

typedef struct {
	EventKind kind;
	u64 when; /* unix */
	u64 size;
	char name[128];
	char device[48];
	char path[256]; /* (lo recibido) dónde quedó en la SD, para abrirlo o instalarlo desde Compartir */
} Event;

enum { NAME_AUTO, NAME_FOUND, NAME_CUSTOM };

typedef struct {
	bool used;
	char token[33];
	char name[48];   /* el que se enseña: el de la red, el que puso el usuario o "iPhone · Safari" */
	char model[48];  /* "iPhone · Safari", sacado del navegador */
	u8   named;      /* NAME_AUTO, NAME_FOUND (de la red) o NAME_CUSTOM (puesto a mano) */
	char tried_ip[16]; /* IP con la que ya se buscó el nombre */
	int  kind;       /* 0 móvil, 1 ordenador, 2 tableta */
	char ip[16];
	u64  created;    /* unix */
	u64  last_seen;  /* unix */
	u64  last_ms;    /* ms, para «conectado ahora» */
} Device;

/* carpetas o archivos destacados con un color (1-6) desde la web */
typedef struct {
	char path[200];
	u8   color;
} Mark;

typedef struct {
	/* ajustes */
	int  lang;        /* 0 sistema, 1 es, 2 en, 3 ja */
	bool light;       /* tema claro */
	int  icon_style;  /* iconos del inicio: 0 grafito, 1 colores, 2 blanco y negro, 3 un solo color */
	int  a11y_text;   /* Accesibilidad: tamaño del texto (0 normal, 1 grande, 2 muy grande) */
	bool a11y_bold, a11y_contrast, a11y_motion, a11y_shapes; /* negrita, más contraste, reducir movimiento, formas de botón */
	bool a11y_sounds;  /* sonidos de la interfaz (sfx.h) */
	bool readonly;
	bool protect_sys; /* pedir confirmación en carpetas del sistema */
	bool mdns;        /* responder a «net_name.local» */
	bool fbi_remote;  /* aceptar lo que mandan las apps de PC para FBI (puerto 5000) */
	char net_name[41];
	u32  remote_rev;  /* cambia al tocar lo anterior: el servidor lo vuelve a abrir */
	int  remote_ok;   /* 1 mDNS en marcha, 2 FBI remoto escuchando */
	bool shots_live;  /* mandar las capturas nuevas (Rosalina) a la web abierta */
	u32  shot_rev;    /* cambia con cada captura nueva */
	char shot_top[128], shot_bot[128]; /* sus nombres en /luma/screenshots */
	int  shot_seen;   /* a cuántos dispositivos llegó la última */
	u32  card_rev;    /* Enlaces → Enviar al móvil: la última tarjeta (su hora unix: la web recuerda la que ya vio) */
	char card_tok[33];    /* para qué dispositivo es */
	char card_path[160];  /* el PNG en la SD ("/3ds/i3DS/Tarjetas/…png") */
	char card_title[128]; /* el nombre del enlace */
	bool card_req;        /* la web pide la tarjeta de un enlace (Enlaces → QR): la dibuja la consola y se la manda */
	char card_req_url[2048], card_req_tok[33], card_req_dev[48];
	bool qr_min;      /* tarjeta del QR minimizada */
	bool srv_off;     /* servidor apagado desde Ajustes */
	u8   f_sort;      /* explorador de la consola: 0 nombre, 1 fecha, 2 tamaño, 3 tipo */
	bool f_desc;      /* orden al revés */
	u8   f_group;     /* agrupar: 0 no, 1 tipo, 2 fecha, 3 tamaño, 4 color */
	bool f_sysapart;  /* carpetas del sistema en su propio apartado */
	bool ins_del;     /* lo recibido: borrar el .cia tras instalarlo (se elige en la tarjeta de instalar) */
	bool f_pin;       /* destacadas con color, arriba del todo */
	bool f_grid;      /* vista de iconos en vez de lista */
	bool upd_auto;    /* buscar actualizaciones al abrir */
	bool mu_lid;      /* la música sigue con la tapa cerrada (si no, se pausa y la consola se duerme) */
	u16  cc_hide;     /* botones del centro de control que no salen (un bit por cada uno) */
	bool nw_home;     /* Ajustes → Notificaciones: también en las Notificaciones de la consola (menú HOME) */
	u8   nw_mask;     /* cuáles: NW_* (news.h) */
	bool upd_6h;      /* buscar actualizaciones también cada 6 horas, mientras la app esté abierta */
	char nw_ver[16];  /* la última versión nueva que se avisó en el menú HOME (no se repite al abrir otra vez) */

	/* servidor */
	char console[48]; /* «Mi 3DS» */
	u32  ip;
	int  port;
	bool running;
	char srv_error[96];
	u32  net_err;     /* último código de error de socInit (0 = ninguno) */
	int  wifi;        /* ACU_GetStatus: -1 desconocido, 1 sin conexión, 3 conectado */
	char pin[5];
	char qr_key[9];
	int  pin_fails;
	u64  stat_up, stat_down; /* bytes totales en esta sesión */

	Xfer   xfers[MAX_XFERS];
	Event  hist[MAX_HISTORY];
	int    hist_n, hist_head; /* anillo: hist_head es el más reciente */
	Device dev[MAX_DEVICES];
	u32    rev; /* cambia en cada modificación visible */
	u32    fsrev; /* cambia cuando cambia algo en la SD (archivos o colores): la web y la consola recargan */
	bool   dirty_cfg;
	char   revoked[MAX_REVOKED][33]; /* expulsados recientes, para avisarles */
	int    revoked_next;
	Mark   marks[MAX_MARKS];
	int    marks_n;
} AppState;

extern AppState G;

void state_init(void);
void state_lock(void);
void state_unlock(void);
bool state_trylock(void); /* sin esperar: false si otro hilo lo tiene */

/* Llamar con el cerrojo tomado */
int    xfer_begin(XferKind k, const char *name, const char *device, u64 total);
void   xfer_progress(int id, u64 done);
void   xfer_end(int id, XferState st);
Xfer  *xfer_get(int id);
int    xfer_active(void);
void   event_add(EventKind k, const char *name, const char *device, u64 size);
void   event_set_path(const char *path); /* al último añadido: dónde quedó (con o sin «sdmc:») */
const Event *event_at(int i); /* 0 = más reciente */
void   pin_regen(void);           /* PIN y QR nuevos al azar */
bool   pin_set(const char *pin);   /* PIN elegido (4 cifras) y QR nuevo */
void   device_revoke(int i); /* expulsa y recuerda el token */
void   device_rename(int i, const char *name); /* "" vuelve al nombre automático */
int    mark_get(const char *path);              /* 0 = sin color */
void   mark_set(const char *path, int color);   /* 0 quita la marca */
void   mark_moved(const char *from, const char *to); /* también lo de dentro */
void   mark_deleted(const char *path);

/* Configuración en la SD (config.json) */
void config_load(void);
void config_save(void);
