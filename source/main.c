/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
// Cloud3DS - bucle principal e interfaz de la consola
#include "app.h"
#include "fsx.h"
#include "browser.h"
#include "cloud.h"
#include "netfile.h"
#include "i18n.h"
#include "ops.h"
#include "hist.h"
#include "card.h"
#include "news.h"
#include "sfx.h"
#include "led.h"
#include "lcd.h"
#include "update.h"
#include "install.h"
#include "img.h"
#include "txt.h"
#include "hl.h"
#include "dl.h"
#include "hash.h"
#include "music.h"
#include "wx.h"
#include "songid.h"
#include "sc.h"
#include "sclib.h"
#include "reader.h"
#include "mlib.h"
#include "share.h"
#include "otra3ds.h"
#include "live.h"
#include "titles.h"
#include "remote.h"
#include "qrcam.h"
#include "zipjob.h"
#include "search.h"
#include "trash.h"
#include <ctype.h>
#include <time.h>
#include <stdlib.h>
#include <strings.h>
#include "server.h"
#include "state.h"
#include "ui.h"
#include "util.h"

// pila del hilo principal: el navegador recorre árboles de páginas grandes de forma recursiva
u32 __stacksize__ = 256 * 1024;

#include <arpa/inet.h>
#include <math.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>

// escalas de texto: siempre las mismas en toda la interfaz
#define TS_TITLE 0.58f
#define TS_BODY  0.48f
#define TS_SUB   0.40f
#define TS_HDR   0.45f

// pantalla superior
#define HDR_H  22
#define CARD_X 12
#define CARD_Y 28
#define CARD_W (TOP_W - 24)
#define CARD_H 204
#define QR_X   24
#define QR_Y   40
#define QR_S   180
#define COL_X  216
#define COL_W  160

// pantalla inferior
#define TABBAR_H 0 /* (sin barra de pestañas: cada aplicación ocupa su pantalla; el inicio, con su botón) */
#define VIEW_Y   32
#define VIEW_H   (SCR_H - TABBAR_H - VIEW_Y)
#define QR_PAD   8
#define MINI_H   30 // tira de arriba con el QR cerrado
#define SDB_H    44 // tarjeta de la SD, al pie de la pantalla de arriba
static float g_body_y = CARD_Y + MINI_H + 8; // lo de en medio, entre la tira y la tarjeta de la SD (sin la tira, desde arriba)
#define BODY_Y   g_body_y
#define BODY_B   (SCR_H - 8 - SDB_H - 6)

// hoja del botón central (ver qa_draw)
static struct {
	bool open, just;
	float anim;
	int sel;
	float pos;        // posición del carrusel (se acerca a sel; arrastrando, sigue al dedo)
	bool drag;
	float drag_pos;
} QA = {.sel = 1, .pos = 1};

enum { QA_CLOUD, QA_CONNECT, QA_SCAN, QA_LINK, QA_WEB, QA_N };
/* las aplicaciones del inicio (ver hm_*) */
enum { AP_FILES, AP_TITLES, AP_CONNECT, AP_DL, AP_CLOUD, AP_HIST, AP_MUSIC, AP_READER, AP_SHARE, AP_SETTINGS, AP_N };
// de dónde viene una notificación (su app en el panel)
enum { NA_DL, NA_TITLES, NA_UPD, NA_SHARE, NA_CLOUD, NA_MUSIC, NA_SYS, NA_N };
static void nt_post(int src, int ic, const char *title, const char *body);
static int nt_hdr_count(float *pop);
static bool nt_is_open(void);
static float g_bell_x = -1, g_bell_t = -1; // dónde quedó la campanita de la cabecera (la pone en cada fotograma)
// estilo de los iconos del inicio (Ajustes → Iconos)
enum { IS_GRAPHITE, IS_COLOR, IS_BW, IS_MONO, IS_COUNT };
#define AP_WEB AP_HIST // el navegador: su pantalla de «próximamente» se conserva para una versión futura


// actualizar desde un archivo: los CIA de Cloud3DS que hay en la SD, para elegir uno
static struct {
	bool open, just;
	float anim;
	int sel, n;
	UpdLocal f[6];
} UL;
static void settings_top(float a);
static bool set_is_engine(int page);  // las páginas de Ajustes por secciones

#define ABOUT_TEXT "Tu nube local para Nintendo 3DS. Gestiona la tarjeta SD desde el móvil o el PC con solo escanear un código QR: sin apps, sin cables y sin configuración. Tus archivos no salen de tu red local; solo se consulta GitHub para buscar actualizaciones."

enum { TAB_FILES, TAB_ACTIVITY, TAB_DEVICES, TAB_SETTINGS, TAB_COUNT };
enum { PAGE_MAIN, PAGE_LANG, PAGE_ABOUT, PAGE_PIN, PAGE_UPDATE, PAGE_CONN, PAGE_A11Y, PAGE_ICONS,
       PAGE_FSET, PAGE_MSET, PAGE_CSET, PAGE_SSET, PAGE_SHAPPS, PAGE_TRUST, PAGE_OTHERS, PAGE_CCSET, PAGE_NSET, PAGE_N };
enum { PIN_CUSTOM, PIN_RANDOM, PIN_COUNT };
enum { SET_CONSOLE, SET_READONLY, SET_PROTECT, SET_THEME, SET_ICONS, SET_LANG, SET_A11Y, SET_FILES, SET_MUSIC, SET_CLOUD, SET_SHARE, SET_CC, SET_NOTIF,
       SET_UPDATE, SET_ABOUT, SET_RESET, SET_EXIT, SET_COUNT };
enum { AB_APP, AB_REPORT, AB_GITHUB, AB_DISCORD, AB_KOFI, AB_COUNT };
enum { DLG_REVOKE = 1, DLG_NEWPIN, DLG_EXIT, DLG_CLEAR, DLG_UPDATE, DLG_FDELETE, DLG_FEXISTS, DLG_TXTDISCARD, DLG_TXTOVER, DLG_FDELMULTI, DLG_TRASHEMPTY, DLG_TRASHDEL, DLG_UNINSTALL, DLG_UNINSTALL2, DLG_DLINSECURE, DLG_UPDFILE, DLG_UPDRESTART, DLG_CLDEL, DLG_CLDELN, DLG_CLOUT, DLG_MLDEL, DLG_SHARE, DLG_UNUPD, DLG_UNDLC, DLG_EXTDEL, DLG_SCDEL, DLG_HISTCLEAR, DLG_NODEV, DLG_RESTORE, DLG_SHTRUST, DLG_RESET };
enum { CC_SERVER, CC_QR, CC_FAST, CC_SOUND, CC_PLAYER, CC_BRIGHT, CC_SONG, CC_THEME, CC_DL, CC_N, CC_SD = CC_N };

typedef struct {
	float off, target;
	int sel;
} List;

// la nube (OneDrive): pantalla propia que se abre desde el carrusel
static struct {
	bool open;
	List l;
	CloudItem *it;
	int n;
	u32 rev;
	bool loading;
	CloudInfo info;
	bool om, om_just; // opciones de un elemento
	float om_anim;
	int om_sel, om_item;
	bool hm, hm_just; // opciones de la cuenta (cabecera)
	float hm_anim;
	int hm_sel;
	bool bk;          // página «Copia en la nube»
	int bk_sel;
	int want_ren;     // cambiar el nombre del elemento want_ren - 1 (el teclado, fuera del dibujo)
	bool want_mkdir;  // carpeta nueva
	bool ms;          // seleccionando varios (mark: cuáles, en la carpeta ms_folder)
	bool mark[400];
	char ms_folder[64];
	bool mo, mo_just; // opciones de lo seleccionado
	float mo_anim;
	int mo_sel;
	char top_id[64];  // arriba: lo que se enseña (al cambiar, entra con un desliz)
	float top_k;
	float enter, push; // la entrada de la lista (escalonada) y por qué lado llega (1 al entrar, -1 al salir)
	int depth;
	char folder[64];  // la carpeta de la que es la entrada
	float hl_y, hl_for; // el resaltado que se desliza hasta la elegida
	bool was_loading;
} CLU;

// portapapeles de la nube: lo copiado o cortado en OneDrive. Se pega en otra carpeta de la nube (copiar o
// mover) o, copiado, en una carpeta de Archivos (se descarga ahí). Con el de Archivos (FP) es uno solo: lo
// último que se copia, de un sitio o de otro, es lo que se pega
enum { CC_NONE, CC_COPY, CC_CUT };
static struct {
	int mode;
	int n;
	CloudItem it[64];
} CC;
static bool vw_cloud_open(void);           // el visor tiene abierto un archivo de la nube
static void cl_open_item(int i);           // abrir como en Archivos (carpeta, foto, texto, música, CIA, ZIP…)
static int fp_count(void);                 // cuántos hay copiados en Archivos (0: nada)
static void fp_clear(void);
static int fp_upload(const char *parent);  // sube lo copiado en Archivos a esa carpeta de la nube
static void cl_top(void);
static void cl_bottom(void);

static struct {
	int tab, page;
	float tab_anim;
	List list[TAB_COUNT + PAGE_N - 1]; // una por pestaña y por subpágina de Ajustes
	bool buttons;                // la última interacción fue con botones (se ve la selección)
	int dlg_arg;
	bool quit;
	float splash;                // segundos de presentación (-1 = terminada)
	float fade;                  // fundido de la presentación a la app (1 -> 0)
	bool lid_off;
	bool want_pin;               // abrir el teclado del PIN fuera del dibujo
	int want_rename;             // dispositivo a renombrar con el teclado (-1 = ninguno)
	char dev_tok[33];            // dispositivo elegido en la lista: su información sale arriba
	bool want_frename;           // renombrar el archivo elegido en Archivos
	bool want_fnew;              // crear una carpeta en Archivos
	bool want_tnew;              // crear un documento de texto en Archivos
	bool want_search;            // buscar desde la carpeta abierta (teclado)
	bool want_scq;               // buscar en SoundCloud (teclado)
	int want_sclist;             // SoundCloud: 1 nueva lista (y añadir SCV.am_t, si hay); 2 renombrar la abierta
	int app;                     // la aplicación abierta (AP_*, del inicio): de ella depende la pantalla de arriba
	char app_root[512];          // en las que son una vista de Archivos (Capturas, Títulos…): su carpeta; ahí, B vuelve al inicio
	bool want_dlurl;             // descargar un enlace escrito en la consola (teclado)
	bool want_web;               // abrir el navegador (de momento, su pantalla de «próximamente»)
	bool soon;                   // la pantalla de «próximamente» del navegador, a la vista
	bool want_netname;           // cambiar el nombre en la red (teclado)
	bool nav_eat;                // se cambió de carpeta en este frame: lo pulsado ya se usó
	int want_txt;                // editor de texto: 1 editar la línea, 2 añadir una debajo
	float qr_anim;               // 1 = tarjeta del QR abierta, 0 = minimizada
	float t_upd;                 // interruptor «Buscar al abrir»
	UpdInfo upd;                 // estado de las actualizaciones (copia por frame)
	u32 upd_seen;                // para avisar una sola vez de una versión nueva
	InsReq ins[MAX_INS];         // cola de CIA para instalar (copia)
	int ins_n, ins_pend;
	int ins_icon_id;             // de qué petición es el icono cargado
	Texture ins_icon;
	float ins_anim;
} U;

static AppState V;               // copia del estado para dibujar sin el cerrojo
static u32 s_rev = ~0u;
static u64 s_copy_t;
static int s_hist_n, s_hist_head;
static bool s_events_seen;

static const char *const LINKS[3] = {LINK_GITHUB, LINK_DISCORD, LINK_KOFI};

// lo que se instala: .cia y .zcia (comprimido, zcia.h)
static bool is_cia_ext(const char *x) { return !strcasecmp(x, "cia") || !strcasecmp(x, "zcia"); }

// ------------------------------------------------------------ datos
static bool dev_online(const Device *d)
{
	return d->last_ms && util_ms() - d->last_ms < 30000;
}

static int online_count(void)
{
	int n = 0;
	for (int i = 0; i < MAX_DEVICES; i++)
		n += V.dev[i].used && dev_online(&V.dev[i]);
	return n;
}

static void url_text(char *out, size_t n, bool scheme)
{
	struct in_addr a = {V.ip};
	if (V.port == 80)
		snprintf(out, n, "%s%s", scheme ? "http://" : "", inet_ntoa(a));
	else
		snprintf(out, n, "%s%s:%d", scheme ? "http://" : "", inet_ntoa(a), V.port);
}

// transferencias a la vista: las activas y las que acaban de terminar
static int visible_xfers(const Xfer **out, int max)
{
	int n = 0;
	u64 now = util_ms();
	for (int i = 0; i < MAX_XFERS && n < max; i++)
		if (V.xfers[i].st == XS_RUNNING)
			out[n++] = &V.xfers[i];
	for (int i = 0; i < MAX_XFERS && n < max; i++) {
		const Xfer *x = &V.xfers[i];
		if (x->st != XS_FREE && x->st != XS_RUNNING && now - x->t_end < 2500)
			out[n++] = x;
	}
	return n;
}

static const Event *ev(int i) { return &V.hist[(V.hist_head - i + MAX_HISTORY) % MAX_HISTORY]; }

static void ev_info(const Event *e, char *title, size_t tn, char *sub, size_t sn, IconId *ic, u32 *col)
{
	char sz[24];
	util_fmt_size(sz, sizeof sz, e->size);
	util_strlcpy(title, e->name, tn);
	switch (e->kind) {
	// desde la consola: lo que sube la web es algo que la consola recibe (flecha hacia dentro)
	case EV_UPLOAD:
		*ic = IC_DOWNLOAD; *col = T.ok;
		snprintf(sub, sn, "%s · %s · %s", _("Recibido"), sz, e->device);
		break;
	case EV_DOWNLOAD:
		*ic = IC_UPLOAD; *col = T.accent;
		snprintf(sub, sn, "%s · %s · %s", _("Enviado"), sz, e->device);
		break;
	case EV_UPLOAD_FAIL:
		*ic = IC_CLOSE; *col = T.danger;
		snprintf(sub, sn, "%s · %s", _("Transferencia incompleta"), e->device);
		break;
	case EV_MKDIR:
		*ic = IC_FOLDER; *col = T.warn;
		snprintf(sub, sn, "%s · %s", _("Carpeta creada"), e->device);
		break;
	case EV_RENAME:
		*ic = IC_PEN; *col = T.accent2;
		snprintf(sub, sn, "%s · %s", _("Renombrado"), e->device);
		break;
	case EV_DELETE:
		*ic = IC_TRASH; *col = T.danger;
		snprintf(sub, sn, "%s · %s", _("Enviado a la papelera"), e->device);
		break;
	case EV_PAIRED:
		*ic = IC_LINK; *col = T.accent2;
		util_strlcpy(title, _("Nuevo dispositivo vinculado"), tn);
		util_strlcpy(sub, e->device, sn);
		break;
	case EV_REVOKED:
		*ic = IC_LOGOUT; *col = T.text3;
		util_strlcpy(title, _("Dispositivo desvinculado"), tn);
		util_strlcpy(sub, e->device, sn);
		break;
	case EV_COPY:
		*ic = IC_FOLDER; *col = T.accent;
		snprintf(sub, sn, "%s · %s · %s", _("Copiado"), sz, e->device);
		break;
	case EV_MOVE:
		*ic = IC_FOLDER; *col = T.accent2;
		snprintf(sub, sn, "%s · %s", _("Movido"), e->device);
		break;
	case EV_RESTORE:
		*ic = IC_REFRESH; *col = T.ok;
		snprintf(sub, sn, "%s · %s", _("Recuperado de la papelera"), e->device);
		break;
	case EV_FETCH:
		*ic = IC_GLOBE; *col = T.accent;
		snprintf(sub, sn, "%s · %s · %s", _("Descargado"), sz, e->device);
		break;
	case EV_ZIP:
		*ic = IC_ARCHIVE; *col = T.warn;
		snprintf(sub, sn, "%s · %s · %s", _("ZIP creado"), sz, e->device);
		break;
	case EV_UNZIP:
		*ic = IC_ARCHIVE; *col = T.warn;
		snprintf(sub, sn, "%s · %s · %s", _("Extraído"), sz, e->device);
		break;
	case EV_CREATE:
		*ic = IC_NOTE; *col = T.accent;
		snprintf(sub, sn, "%s · %s", _("Creado"), e->device);
		break;
	case EV_EDIT:
		*ic = IC_NOTE; *col = T.accent2;
		snprintf(sub, sn, "%s · %s", _("Editado"), e->device);
		break;
	case EV_INSTALL:
		*ic = IC_CHECK; *col = T.ok;
		snprintf(sub, sn, "%s · %s · %s", _("Instalado"), sz, e->device);
		break;
	default: {
		char dur[24];
		*ic = IC_LOCK; *col = T.warn;
		util_fmt_eta(dur, sizeof dur, e->size);
		util_strlcpy(title, _("Intentos de PIN fallidos"), tn);
		if (e->size)
			snprintf(sub, sn, _("Bloqueado %s · %s"), dur, e->device);
		else
			util_strlcpy(sub, _("Demasiados intentos fallidos"), sn);
		break;
	}
	}
}

static IconId dev_icon(const Device *d)
{
	return d->kind == 0 ? IC_PHONE : d->kind == 2 ? IC_TABLET : d->kind == 3 ? IC_3DS : IC_LAPTOP;
}

// lista de dispositivos: los conectados primero
static int device_order(int *idx)
{
	int n = 0;
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < MAX_DEVICES; i++)
			if (V.dev[i].used && dev_online(&V.dev[i]) == (pass == 0))
				idx[n++] = i;
	return n;
}

// ------------------------------------------------------------ piezas comunes
// círculo de color con un icono blanco: el mismo tamaño en todas las listas
static void row_icon(float cx, float cy, IconId ic, u32 col)
{
	draw_circle(cx, cy, 13, col);
	draw_icon(ic, cx, cy, 15, 0xFFFFFFFF);
}

static void toggle(float x, float y, float anim)
{
	float w = 36, h = 20;
	u32 off = col_lerp(T.surface2, T.text3, 0.45f);
	draw_rrect(x, y, w, h, h / 2, col_lerp(off, T.fill_ok, anim)); // (verde, como en iOS)
	if (g_a11y.shapes) { // Formas de botón: «I» encendido, «O» apagado, sin depender del color
		if (anim > 0.5f)
			draw_rect(x + 9, y + 6, 1.5f, h - 12, 0xFFFFFFFF);
		else
			draw_ring(x + w - 10, y + h / 2, 3.5f, 1.2f, T.text);
	}
	draw_circle(x + 10 + (w - 20) * anim, y + h / 2, 7.5f, 0xFFFFFFFF);
}

// el espacio libre de la SD, para dibujar: preguntar a la tarjeta en cada fotograma frena el dibujo (y mientras la
// consola instala o borra, la tarjeta tarda en contestar): se pregunta como mucho cada 2 s, y nunca con la pantalla
// de espera puesta (entonces vale lo último que se supo)
static bool guard_on(void);
static bool sd_space(u64 *fr, u64 *tot)
{
	static u64 f, t, at;
	static bool ok;
	u64 now = util_ms();
	if ((!at || now - at > 2000) && !guard_on()) {
		ok = fsx_space(&f, &t);
		at = now;
	}
	*fr = f, *tot = t;
	return ok;
}

static void brand_bar(float x, float y, float w, float h, float frac)
{
	draw_rrect(x, y, w, h, h / 2, T.surface2);
	frac = clampf(frac, 0, 1);
	if (frac <= 0)
		return;
	float fw = fmaxf(w * frac, h);
	// el degradado es fijo sobre toda la barra; el avance lo va descubriendo
	gfx_clip(x, y, fw, h);
	draw_circle(x + h / 2, y + h / 2, h / 2, T.accent);
	draw_grad_h(x + h / 2, y, w - h, h, T.accent, T.accent2);
	draw_circle(x + w - h / 2, y + h / 2, h / 2, T.accent2);
	gfx_clip_off();
	draw_circle(x + fw - h / 2, y + h / 2, h * 0.28f, T.on_fill);
}

// texto centrado línea a línea dentro de un ancho
// (devuelve cuántas líneas ocupó)
static int wrap_center_n(const char *text, float cx, float y, float maxw, float sc, int maxl, u32 c)
{
	const char *p = text;
	int l = 0;
	for (; l < maxl && *p; l++) {
		char line[240];
		int n = 0, last_n = 0;
		float w = 0;
		const char *last_sp = NULL;
		while (*p && *p != '\n') {
			const char *q = p;
			u32 cp = utf8_next(&q);
			float gw = glyph_w(cp, sc);
			if (w + gw > maxw && n)
				break;
			if (cp == ' ') { last_sp = q; last_n = n; }
			memcpy(line + n, p, q - p);
			n += (int)(q - p);
			w += gw;
			p = q;
			if (n > 220)
				break;
		}
		if (*p && *p != '\n' && last_sp) { n = last_n; p = last_sp; }
		line[n] = 0;
		if (*p == '\n') p++;
		while (*p == ' ') p++;
		text_draw_center(line, cx, y + l * text_lineh(sc), sc, c);
	}
	return l;
}
// lo mismo, alineado a la izquierda (cx: dónde empieza)
static int wrap_left(const char *text, float cx, float y, float maxw, float sc, int maxl, u32 c)
{
	const char *p = text;
	int l = 0;
	for (; l < maxl && *p; l++) {
		char line[240];
		int n = 0, last_n = 0;
		float w = 0;
		const char *last_sp = NULL;
		while (*p && *p != '\n') {
			const char *q = p;
			u32 cp = utf8_next(&q);
			float gw = glyph_w(cp, sc);
			if (w + gw > maxw && n)
				break;
			if (cp == ' ') { last_sp = q; last_n = n; }
			memcpy(line + n, p, q - p);
			n += (int)(q - p);
			w += gw;
			p = q;
			if (n > 220)
				break;
		}
		if (*p && *p != '\n' && last_sp) { n = last_n; p = last_sp; }
		line[n] = 0;
		if (*p == '\n') p++;
		while (*p == ' ') p++;
		text_draw(line, cx, y + l * text_lineh(sc), sc, c);
	}
	return l;
}
static void wrap_center(const char *text, float cx, float y, float maxw, float sc, int maxl, u32 c)
{
	wrap_center_n(text, cx, y, maxw, sc, maxl, c);
}

// ------------------------------------------------------------ actualizaciones

static const char *upd_err_text(const char *e)
{
	if (!strcmp(e, "offline"))
		return _("Sin conexión a Internet. Comprueba el Wi-Fi e inténtalo de nuevo.");
	if (!strcmp(e, "tls"))
		return _("No se pudo verificar la conexión segura. Comprueba la fecha y la hora de la consola.");
	if (!strcmp(e, "rate"))
		return _("GitHub ha limitado temporalmente las consultas. Inténtalo de nuevo en unos minutos.");
	if (!strcmp(e, "no_release"))
		return _("Todavía no hay versiones publicadas.");
	if (!strcmp(e, "sha"))
		return _("El archivo descargado no coincide con su SHA-256 y no se ha instalado.");
	if (!strcmp(e, "am"))
		return _("La consola no pudo instalar la actualización. Inténtalo de nuevo o instálala con FBI.");
	if (!strcmp(e, "io"))
		return _("No se pudo escribir en la tarjeta SD.");
	if (!strcmp(e, "not_self"))
		return _("Este archivo CIA no corresponde a i3DS.");
	if (!strcmp(e, "space"))
		return _("No hay espacio suficiente en la tarjeta SD para la actualización. Libera espacio e inténtalo de nuevo.");
	if (!strcmp(e, "older"))
		return _("El archivo corresponde a una versión anterior a la instalada. La consola no permite instalar versiones anteriores.");
	if (!strcmp(e, "bad_cia") || !strcmp(e, "bad_file"))
		return _("El archivo está dañado o no es válido.");
	if (!strcmp(e, "not_found"))
		return _("El archivo ya no se encuentra en la tarjeta SD.");
	return _("No se pudo completar. Inténtalo de nuevo más tarde.");
}

static const char *upd_title(void)
{
	switch (U.upd.st) {
	case UPD_CHECKING: return _("Buscando actualizaciones…");
	case UPD_LATEST: return _("i3DS está al día");
	case UPD_AVAILABLE: return _("Hay una versión nueva");
	case UPD_DOWNLOADING: return _("Descargando la actualización");
	case UPD_INSTALLING: return _("Instalando la actualización");
	case UPD_DONE: return _("Actualización instalada");
	case UPD_ERROR: return _("No se pudo actualizar");
	default: return _("Actualizaciones");
	}
}


// ------------------------------------------------------------ piezas con el estilo del banner (instalar, descargar)
#define TS_CAPS 0.34f // las etiquetas pequeñas en mayúsculas
#define TS_HUGE 1.5f  // el tanto por ciento grande
// el icono de un juego en su baldosa con volumen (o uno genérico)
static void ui_tile(Texture *tex, IconId fb, float x, float y, float s, float a)
{
	draw_tile_body(x, y, s, a);
	if (tex && tex->ok)
		draw_texture_round(tex, x, y, s, s, s * 0.27f, a);
	else
		draw_icon(fb, x + s / 2, y + s / 2, s * 0.46f, col_alpha(T.text, a));
}

// una pastilla con un dato (y su icono); devuelve lo que mide. Con draw a false, solo lo mide
static float ui_chip(float x, float y, const char *t, IconId ic, bool has_ic, u32 fg, u32 bg, bool draw, float a)
{
	const float h = 20;
	float w = text_width(t, TS_SUB) + 16 + (has_ic ? 14 : 0);
	if (!draw)
		return w;
	draw_rrect(x, y, w, h, h / 2, col_alpha(bg ? bg : T.dark ? T.surface2 : T.surface, a));
	if (!bg && !T.dark)
		draw_rrect_outline(x, y, w, h, h / 2, 1, RGBA(0, 0, 0, (u8)(30 * a)));
	float tx = x + 8;
	if (has_ic)
		draw_icon(ic, tx + 5, y + h / 2, 10, col_alpha(fg, a)), tx += 14;
	text_draw(t, tx, y + (h - text_lineh(TS_SUB)) / 2, TS_SUB, col_alpha(fg, a));
	return w;
}

// los pasos, en una cápsula como el control segmentado de iOS: ✓ hechos, el de ahora resaltado, ○ los que faltan
static void ui_steps(const char *const *names, int n, int cur, float x, float y, float w, float a)
{
	const float h = 26, sw = w / n;
	draw_rrect(x, y, w, h, h / 2, col_alpha(T.dark ? T.surface2 : col_hex(0xE5E5EA), a));
	for (int i = 0; i < n; i++) {
		float sx = x + i * sw, my = y + h / 2;
		if (i == cur) {
			draw_shadow(sx + 2, y + 3, sw - 4, h - 4, 11, col_alpha(T.shadow, 0.6f * a));
			draw_rrect_vgrad(sx + 2, y + 2, sw - 4, h - 4, 11, col_alpha(T.dark ? col_hex(0x48484A) : col_hex(0xFFFFFF), a),
			                 col_alpha(T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF), a));
		}
		float lw = fminf(text_width(names[i], TS_SUB), sw - 26), tx = sx + sw / 2 - (lw + 14) / 2;
		if (i < cur) {
			draw_circle(tx + 5, my, 5.5f, col_alpha(T.ok, a));
			draw_icon(IC_CHECK, tx + 5, my, 7, col_alpha(0xFFFFFFFF, a));
		} else if (i == cur)
			draw_circle(tx + 5, my, 4, col_alpha(T.text, a));
		else
			draw_ring(tx + 5, my, 3.8f, 1.2f, col_alpha(T.text3, a));
		text_draw_clip(names[i], tx + 14, my - text_lineh(TS_SUB) / 2, sw - 26, TS_SUB, col_alpha(i <= cur ? T.text : T.text3, a));
	}
}

// arriba, algo en curso (instalar, descargar): a la izquierda el icono dentro del anillo que se llena; a la derecha qué
// es, el nombre, el tanto por ciento en grande, la barra y cuánto lleva; abajo, los pasos
typedef struct {
	const char *caps, *title, *line, *line2;
	Texture *icon;
	IconId fb;
	bool mark;   // el logo de i3DS en lugar del icono
	float f;     // lo hecho (0-1); < 0: aún no se sabe
	bool paused; // la barra, gris
	const char *const *steps;
	int ns, cur;
	bool plain; // sin el brillo de detrás: solo el anillo
} Hero;
static void ui_hero(const Hero *h, float a)
{
	const float cx = 104, cy = h->ns ? 106 : 118, R = 58, S = 74;
	if (!h->plain)
		draw_halo_col(cx, cy, 70, col_alpha(T.text, (T.dark ? 0.08f : 0.05f) * a));
	draw_metal_ring(cx, cy, R, 5, h->f, h->paused ? 0.4f * a : a);
	if (h->mark)
		draw_mark(cx, cy, S, a);
	else
		ui_tile(h->icon, h->fb, cx - S / 2, cy - S / 2, S, a);
	const float tx = 188, tw = TOP_W - 18 - tx, lh = text_lineh(TS_SUB);
	float y = cy - 56;
	text_draw_clip(h->caps, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += text_lineh(TS_CAPS) + 1;
	text_draw_clip(h->title, tx, y, tw, 0.66f, col_alpha(T.text, a));
	y += text_lineh(0.66f);
	if (h->f >= 0) {
		char pc[8];
		snprintf(pc, sizeof pc, "%d", (int)(h->f * 100));
		text_draw(pc, tx, y, TS_HUGE, col_alpha(T.text, a));
		float pw = text_width(pc, TS_HUGE);
		text_draw("%", tx + pw + 3, y + text_lineh(TS_HUGE) - text_lineh(TS_TITLE) - 6, TS_TITLE, col_alpha(T.text2, a));
		y += text_lineh(TS_HUGE) - 4;
	} else {
		y += 8;
		text_draw_clip(_("Preparando…"), tx, y, tw, TS_TITLE, col_alpha(T.text2, a));
		y += text_lineh(TS_TITLE) + 6;
	}
	if (h->paused) {
		draw_rrect(tx, y, tw, 6, 3, col_alpha(T.surface2, a));
		draw_rrect(tx, y, fmaxf(6, tw * fmaxf(h->f, 0)), 6, 3, col_alpha(T.text3, a));
	} else
		draw_metal_bar(tx, y, tw, 6, fmaxf(h->f, 0), a);
	y += 12;
	if (h->line && h->line[0])
		text_draw_clip(h->line, tx, y, tw, TS_SUB, col_alpha(T.text2, a)), y += lh + 1;
	if (h->line2 && h->line2[0])
		text_draw_clip(h->line2, tx, y, tw, TS_SUB, col_alpha(T.text3, a));
	if (h->ns)
		ui_steps(h->steps, h->ns, h->cur, 26, SCR_H - 44, TOP_W - 52, a);
}

// ------------------------------------------------------------ instalar CIA (pedido desde la web)
static void text_draw_center_clip(const char *t, float cx, float y, float maxw, float sc, u32 c)
{
	float w = fminf(text_width(t, sc), maxw);
	text_draw_clip(t, cx - w / 2, y, maxw, sc, c);
}

// ------------------------------------------------------------ Archivos, con la estética del banner
static float g_fa = 1; // la entrada de lo que se dibuja ahora (filas que llegan escalonadas, hojas que suben)
static inline u32 FA(u32 c) { return col_alpha(c, g_fa); }

// la entrada de la pieza i de una lista: llegan una tras otra (t va de 0 a 1 en el tiempo de la entrada)
static float f_stagger(float t, int i)
{
	if (g_a11y.reduce_motion)
		return 1;
	return ease_out_cubic(clampf(t * 2.2f - (i < 12 ? i : 12) * 0.09f, 0, 1));
}

// el resaltado de una fila: un velo del color del texto y, con la cruceta, el contorno
static void f_hl(float x, float y, float w, float h, float r, bool outline)
{
	draw_rrect(x, y, w, h, r, FA(col_alpha(T.text, T.dark ? 0.10f : 0.055f)));
	if (outline)
		draw_rrect_outline(x, y, w, h, r, 1.5f, FA(T.accent));
}

// el icono de su tipo: su color, muy suave, de fondo y el dibujo encima
static void f_kicon(IconId ic, u32 col, float x, float y, float s, float r)
{
	draw_rrect(x, y, s, s, r, FA(col_alpha(col, 0.18f)));
	draw_icon(ic, x + s / 2, y + s / 2, s * 0.56f, FA(col));
}

// una tarjeta de filas (con su sombra); solo lo que se ve de ella, que puede ser muy larga
static void f_card(float x, float y, float w, float h, float r)
{
	float top = fmaxf(y, VIEW_Y - 20), bot = fminf(y + h, SCR_H + 20);
	if (bot <= top)
		return;
	draw_shadow(x, top + 3, w, bot - top, r, FA(T.shadow));
	draw_surface(x, top, w, bot - top, r, g_fa);
}

// las letras pequeñas en mayúsculas sobre una tarjeta
static void f_caps(const char *t, float x, float y, float maxw)
{
	text_draw_clip(t, x, y, maxw, TS_CAPS, FA(T.text3));
}

// un botón con su glifo: kind 0 el principal (relleno), 1 secundario, 2 peligroso
static bool f_btn(float x, float y, float w, float h, const char *glyph, const char *label, int kind, bool focus)
{
	bool p = touch_in(x, y, w, h);
	u32 bg = kind == 0 ? T.fill : kind == 2 ? T.fill_danger : T.dark ? T.surface2 : 0xFFFFFFFF, fg = kind == 1 ? T.text : kind == 0 ? T.on_fill : 0xFFFFFFFF;
	draw_button_body(x, y, w, h, h / 2, FA(bg), p, g_fa);
	if (kind == 1 && !T.dark)
		draw_rrect_outline(x, y + (p ? 1 : 0), w, h, h / 2, 1, FA(RGBA(0, 0, 0, 30)));
	if (focus)
		draw_rrect_outline(x - 3, y - 3, w + 6, h + 6, h / 2 + 3, 1.5f, FA(T.accent));
	char t[96];
	snprintf(t, sizeof t, glyph && *glyph ? "%s %s" : "%s%s", glyph ? glyph : "", label);
	text_draw_center_clip(t, x + w / 2, y + (p ? 1 : 0) + (h - text_lineh(TS_BODY)) / 2, w - 16, TS_BODY, FA(fg));
	return !g_dialog.open && tap(x, y, w, h);
}

// en mayúsculas (también las letras con tilde y las cirílicas), sobre el mismo texto
static void f_upper(char *t)
{
	for (u8 *p = (u8 *)t; *p; p++) {
		if (*p < 0x80)
			*p = (u8)toupper(*p);
		else if (*p == 0xC3 && p[1] >= 0xA0 && p[1] <= 0xBE && p[1] != 0xB7)
			p[1] -= 0x20, p++;
		else if (*p == 0xD0 && p[1] >= 0xB0 && p[1] <= 0xBF)
			p[1] -= 0x20, p++;
		else if (*p == 0xD1 && p[1] >= 0x80 && p[1] <= 0x8F)
			p[0] = 0xD0, p[1] += 0x20, p++;
	}
}

// la casilla para elegir varios: un círculo vacío o relleno con ✓
static void f_check(float cx, float cy, bool on)
{
	if (on) {
		draw_circle(cx, cy, 8, FA(T.fill));
		draw_icon(IC_CHECK, cx, cy, 10, FA(T.on_fill));
	} else {
		draw_circle(cx, cy, 8, FA(T.surface));
		draw_ring(cx, cy, 7.4f, 1.3f, FA(T.text3));
	}
}

// el fondo de una hoja: el velo, la tarjeta pegada abajo y su agarradera; sube con un pequeño rebote. Devuelve su y
static float g_sheet_off; // (lo que se ha bajado arrastrándola)
static float f_sheet_bg(float anim, float h)
{
	float a = ease_out_cubic(anim), k = g_a11y.reduce_motion ? a : ease_out_back(anim);
	gfx_sheet_note(a * (1 - fminf(1, g_sheet_off / h)));
	gfx_view_unshrink();
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a * (1 - fminf(1, g_sheet_off / h))));
	float y = SCR_H - h + (1 - k) * (h + 12) + g_sheet_off;
	draw_shadow(6, y + 2, BOT_W - 12, SCR_H - y + 24, 20, col_alpha(T.shadow, a));
	draw_surface(6, y, BOT_W - 12, SCR_H - y + 24, 20, 1);
	draw_rrect(BOT_W / 2 - 18, y + 6, 36, 4, 2, T.divider);
	return y;
}

// la cabecera de una hoja: el icono de lo que es (o su foto), el nombre y, debajo, un dato
static void f_sheet_head(float x, float y, IconId ic, u32 col, const Texture *thumb, const char *title, const char *sub, float maxw)
{
	if (thumb) {
		float k = fmaxf(30.0f / thumb->w, 30.0f / thumb->h);
		gfx_clip(x, y, 30, 30);
		draw_texture((Texture *)thumb, x + 15 - thumb->w * k / 2, y + 15 - thumb->h * k / 2, thumb->w * k, thumb->h * k, g_fa);
		gfx_clip_off();
	} else if (col)
		f_kicon(ic, col, x, y, 30, 8);
	else {
		draw_rrect(x, y, 30, 30, 8, FA(T.surface2));
		draw_icon(ic, x + 15, y + 15, 15, FA(T.text2));
	}
	text_draw_clip(title, x + 42, y - 1, maxw - 42, TS_BODY, FA(T.text));
	if (sub && *sub)
		text_draw_clip(sub, x + 42, y + 15, maxw - 42, TS_SUB, FA(T.text3));
}

// las opciones de una hoja en una tarjeta agrupada: su icono, la etiqueta y, a la derecha, un dato o «›».
// Llegan una tras otra con la hoja (t, su entrada). Devuelve la que se tocó o -1
static int f_opts(float x, float y, float w, float RH, int n, const IconId *ic, const char *const *lab, const u32 *col,
                  const char *const *right, int sel, bool live, float t)
{
	float sa = g_fa;
	draw_shadow(x, y + 2, w, n * RH, 12, FA(col_alpha(T.shadow, 0.6f)));
	draw_surface(x, y, w, n * RH, 12, g_fa);
	int hit = -1;
	for (int i = 0; i < n; i++) {
		float ry = y + i * RH;
		float k = f_stagger(t, i), dy = (1 - k) * 6;
		g_fa = sa * k;
		if (i)
			draw_rect(x + 36, ry, w - 40, 1, FA(T.divider));
		bool pr = live && touch_in(x, ry, w, RH);
		if (pr || (U.buttons && sel == i))
			f_hl(x + 3, ry + 2, w - 6, RH - 4, 8, U.buttons && sel == i);
		bool plain = col[i] == T.text;
		draw_icon(ic[i], x + 18, ry + RH / 2 + dy, 13, FA(plain ? T.text2 : col[i]));
		text_draw_clip(lab[i], x + 36, ry + dy + (RH - text_lineh(TS_BODY)) / 2, w - 36 - 34, TS_BODY, FA(col[i]));
		if (right && right[i] && *right[i])
			text_draw_right(right[i], x + w - 12, ry + dy + (RH - text_lineh(TS_SUB)) / 2, TS_SUB, FA(T.text3));
		else if (plain)
			draw_icon(IC_CHEV_RIGHT, x + w - 14, ry + RH / 2 + dy, 10, FA(T.text3));
		if (live && tap(x, ry, w, RH))
			hit = i;
	}
	g_fa = sa;
	return hit;
}

// se puede instalar: ni Cloud3DS (va por Actualizaciones) ni bajar de versión (AM no deja)
static bool ins_can(const InsReq *r)
{
	return !(r->inst_ver >= 0 && r->inst_ver > r->ver);
}

static const InsReq *ins_first_pending(void)
{
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING)
			return &U.ins[i];
	return NULL;
}

// versión del CIA frente a la instalada, con el color que le toca
static void ins_version_line(const InsReq *r, char *out, size_t n, u32 *col)
{
	char a[16], b[16];
	ins_ver_text(r->ver, a, sizeof a);
	*col = T.text3;
	if (r->self) {
		snprintf(out, n, _("Es i3DS %s. Se instalará como actualización y la aplicación se reiniciará."), a);
		*col = T.ok;
	} else if (r->inst_ver < 0) {
		snprintf(out, n, _("Versión %s · No instalado"), a);
	} else if (r->inst_ver == r->ver) {
		snprintf(out, n, _("Versión %s · Ya instalada (se reinstalará)"), a);
	} else if (r->inst_ver > r->ver) {
		snprintf(out, n, _("Versión %s · Hay una versión más reciente instalada (%s). La consola no permite instalar versiones anteriores."), a,
		         ins_ver_text((u16)r->inst_ver, b, sizeof b));
		*col = T.warn;
	} else {
		snprintf(out, n, _("Versión %s · Actualiza la versión %s instalada"), a, ins_ver_text((u16)r->inst_ver, b, sizeof b));
		*col = T.ok;
	}
}

static void ins_refresh(void)
{
	U.ins_n = ins_snapshot(U.ins, MAX_INS);
	U.ins_pend = 0;
	static int failed_seen; // la última que falló y ya se avisó
	for (int i = 0; i < U.ins_n; i++) {
		U.ins_pend += U.ins[i].st == INS_PENDING;
		if (U.ins[i].st == INS_FAILED && U.ins[i].id > failed_seen) {
			failed_seen = U.ins[i].id;
			char msg[120];
			snprintf(msg, sizeof msg, _("No se instaló: %s"), U.ins[i].title);
			toast_icon(msg, IC_CLOSE, T.danger);
		}
	}
	const InsReq *r = ins_first_pending();
	if (r && r->id != U.ins_icon_id) {
		U.ins_icon_id = r->id;
		if (r->has_icon)
			tex_from_rgb565(&U.ins_icon, r->icon, 48, 48);
		else
			tex_free(&U.ins_icon);
	}
}

// CIA esperando: el primero, con el estilo del banner. El icono grande con su volumen; al lado qué es, el nombre, quién
// lo publica, unas pastillas (tamaño, versión, si es nuevo) y de dónde vino; debajo, cuánto ocupará en la SD
static void install_top(float a)
{
	const InsReq *r = ins_first_pending();
	if (!r)
		return;
	const float S = 92, x = 26, y = BODY_Y + 12;
	draw_halo_col(x + S / 2, y + S / 2, 60, col_alpha(T.text, (T.dark ? 0.10f : 0.06f) * a));
	if (r->self)
		draw_mark(x + S / 2, y + S / 2, S, a);
	else
		ui_tile(&U.ins_icon, IC_GAMEPAD, x, y, S, a);
	const float tx = x + S + 20, tw = TOP_W - 18 - tx;
	float ty = y + 2;
	text_draw_clip(r->self ? _("ACTUALIZACIÓN DE i3DS") : _("LISTO PARA INSTALAR"), tx, ty, tw, TS_CAPS, col_alpha(T.text3, a));
	if (U.ins_pend > 1) {
		char more[48];
		snprintf(more, sizeof more, _("y %d más en espera"), U.ins_pend - 1);
		text_draw_right(more, tx + tw, ty, TS_CAPS, col_alpha(T.text3, a));
	}
	ty += text_lineh(TS_CAPS) + 1;
	float ts = 0.74f; // el nombre, grande; si no cabe, se encoge un poco antes de cortarse
	while (text_width(r->title, ts) > tw && ts > 0.55f)
		ts -= 0.01f;
	text_draw_clip(r->title, tx, ty, tw, ts, col_alpha(T.text, a));
	ty += text_lineh(0.74f) + 1;
	if (r->publisher[0])
		text_draw_clip(r->publisher, tx, ty, tw, TS_BODY, col_alpha(T.text2, a));
	ty += text_lineh(TS_BODY) + 6;
	// las pastillas: tamaño, versión y si es nuevo, actualiza o ya está
	char sz[24], vv[24], v[16], b[16];
	util_fmt_size(sz, sizeof sz, r->size);
	snprintf(vv, sizeof vv, "v%s", ins_ver_text(r->ver, v, sizeof v));
	const char *st;
	u32 sc;
	if (r->self || (r->inst_ver >= 0 && r->inst_ver < r->ver))
		st = _("Actualización"), sc = T.ok;
	else if (r->inst_ver < 0)
		st = _("Nuevo"), sc = T.ok;
	else if (r->inst_ver == r->ver)
		st = _("Ya instalado"), sc = T.text2;
	else
		st = _("Hay una más reciente"), sc = T.warn;
	float w1 = ui_chip(0, 0, sz, 0, false, 0, 0, false, a), w2 = ui_chip(0, 0, vv, 0, false, 0, 0, false, a),
	      w3 = ui_chip(0, 0, st, 0, false, 0, 0, false, a);
	bool show_v = w1 + w2 + w3 + 12 <= tw;
	float cx = tx;
	cx += ui_chip(cx, ty, sz, 0, false, T.text2, 0, true, a) + 6;
	if (show_v)
		cx += ui_chip(cx, ty, vv, 0, false, T.text2, 0, true, a) + 6;
	ui_chip(cx, ty, st, 0, false, sc, col_lerp(T.bg, sc, 0.16f), true, a);
	ty += 28;
	// una línea: lo que hay que saber (se reiniciará, no se puede, solo New 3DS) o, si no, de dónde vino
	bool n3ds = false;
	APT_CheckNew3DS(&n3ds);
	char line[200];
	u32 lc = T.text3;
	if (r->self)
		util_strlcpy(line, _("Se instalará como actualización y la aplicación se reiniciará."), sizeof line), lc = T.ok;
	else if (r->inst_ver > r->ver) {
		snprintf(line, sizeof line, _("Ya tienes la versión %s. La consola no permite instalar versiones anteriores."), ins_ver_text((u16)r->inst_ver, b, sizeof b));
		lc = T.warn;
	} else if (r->n3ds_only && !n3ds)
		util_strlcpy(line, _("Este juego es solo para New 3DS."), sizeof line), lc = T.warn;
	else
		line[0] = 0;
	if (line[0])
		text_wrap_lines(line, tw, TS_SUB, 2, tx, ty - 2, col_alpha(lc, a), true);
	else {
		snprintf(line, sizeof line, r->fetched ? _("Descargado de %s") : _("Enviado desde %s"), r->device);
		draw_icon(r->fetched ? IC_GLOBE : IC_DEVICES, tx + 5, ty + text_lineh(TS_SUB) / 2, 10, col_alpha(T.text3, a));
		text_draw_clip(line, tx + 14, ty, tw - 14, TS_SUB, col_alpha(T.text3, a));
	}
	// la tarjeta de la SD: lo usado con el brillo del banner y, al final, lo que ocupará (en verde; en rojo si no cabe)
	u64 fr = 0, tot = 0, need = r->need ? r->need : r->size;
	for (int i = 0; i < U.ins_n; i++) // (con varios, lo de todos)
		if (U.ins[i].st == INS_PENDING && &U.ins[i] != r)
			need += U.ins[i].need ? U.ins[i].need : U.ins[i].size;
	const float cy = SCR_H - 82, cw = TOP_W - 52;
	draw_shadow(x, cy + 3, cw, 62, 14, col_alpha(T.shadow, a));
	draw_surface(x, cy, cw, 62, 14, a);
	float lx = x + 14, lw = cw - 28;
	char ns[24], t1[96];
	util_fmt_size(ns, sizeof ns, need);
	snprintf(t1, sizeof t1, "+%s", ns);
	text_draw_clip(_("Espacio en la tarjeta SD"), lx, cy + 8, lw - text_width(t1, TS_SUB) - 10, TS_SUB, col_alpha(T.text2, a));
	text_draw_right(t1, lx + lw, cy + 8, TS_SUB, col_alpha(T.text, a));
	float by = cy + 29;
	if (!sd_space(&fr, &tot) || !tot) {
		draw_rrect(lx, by, lw, 7, 3.5f, col_alpha(T.surface2, a));
		text_draw_clip(_("No se puede leer el espacio disponible"), lx, cy + 41, lw, TS_SUB, col_alpha(T.text3, a));
		return;
	}
	bool fits = need < fr;
	float used = (float)((double)(tot - fr) / tot), add = (float)((double)need / tot);
	draw_metal_bar(lx, by, lw, 7, used, a);
	float nx = lx + lw * clampf(used, 0, 1);
	draw_rrect(nx - 3.5f, by, fmaxf(10, fminf(lw * add, lx + lw - nx + 3.5f)), 7, 3.5f, col_alpha(fits ? T.ok : T.danger, a));
	char fs[24], ts2[24];
	if (fits) {
		util_fmt_size(fs, sizeof fs, fr - need), util_fmt_size(ts2, sizeof ts2, tot);
		snprintf(t1, sizeof t1, _("Quedarán %s libres de %s"), fs, ts2);
	} else {
		util_fmt_size(fs, sizeof fs, need - fr);
		snprintf(t1, sizeof t1, _("No hay espacio suficiente: faltan %s"), fs);
	}
	text_draw_clip(t1, lx, cy + 41, lw, TS_SUB, col_alpha(fits ? T.text3 : T.danger, a));
}

// tarjeta de abajo (una hoja de iOS): Instalar, grande; debajo Solo guardar | No instalar (o Cerrar); y, con lo recibido,
// el interruptor de borrar el .cia al terminar
#define INS_BX 16.0f
#define INS_BW (BOT_W - 32.0f)

// botones de la tarjeta: si lo que espera se acaba de subir o descargar, «Solo guardar» y «No instalar» / «Cancelar la
// copia» (que lo borra); si ya estaba en la SD, solo «Instalar» o «Cerrar» (se queda en la SD)
typedef struct {
	const char *glyph, *label;
	u32 fg, bg;
	bool on;
	int what;
	u32 key;
} InsBtn;

static int ins_buttons(InsBtn *b)
{
	bool can = false, up = false, got = false;
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING) {
			can |= ins_can(&U.ins[i]);
			up |= U.ins[i].uploaded;
			got |= U.ins[i].fetched;
		}
	int n = 0;
	const InsReq *f = ins_first_pending();
	b[n++] = (InsBtn){GLYPH_A, U.ins_pend > 1 ? _("Instalar todos") : f && f->self ? _("Actualizar i3DS") : _("Instalar"), T.on_fill, T.fill, can, INS_ACCEPT, KEY_A};
	if (up) {
		b[n++] = (InsBtn){GLYPH_X, _("Solo guardar"), T.text, T.surface2, true, INS_KEEP, KEY_X};
		b[n++] = (InsBtn){GLYPH_B, got ? _("No instalar") : _("Cancelar la copia"), T.danger, col_alpha(T.danger, 0.13f), true, INS_REJECT, KEY_B};
	} else {
		b[n++] = (InsBtn){GLYPH_B, _("Cerrar"), T.text, T.surface2, true, INS_REJECT, KEY_B};
	}
	return n;
}

static bool ins_up(void)
{
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING && U.ins[i].uploaded && !U.ins[i].self)
			return true;
	return false;
}
static bool ins_got(void)
{
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING && U.ins[i].fetched)
			return true;
	return false;
}

// dónde va cada cosa (lo mismo al dibujar que al tocar): la hoja mide lo que lleva y queda pegada abajo
typedef struct {
	float y, h;           // la hoja
	float by[3], bx[3], bw[3], bh[3];
	float ty;             // el interruptor (si lo hay)
	bool del, note;
} InsLay;
static void ins_layout(int n, InsLay *L)
{
	L->del = ins_up(), L->note = L->del && ins_got();
	float h = 64 + 50 + 46 + (L->del ? 48 : 0) + (L->note ? 26 : 10);
	L->h = h, L->y = SCR_H - h;
	float y = L->y + 64;
	L->bx[0] = INS_BX, L->bw[0] = INS_BW, L->by[0] = y, L->bh[0] = 42;
	y += 50;
	if (n == 3) {
		float hw = (INS_BW - 8) / 2;
		L->bx[1] = INS_BX, L->bx[2] = INS_BX + hw + 8, L->bw[1] = L->bw[2] = hw;
		L->by[1] = L->by[2] = y, L->bh[1] = L->bh[2] = 38;
	} else
		L->bx[1] = INS_BX, L->bw[1] = INS_BW, L->by[1] = y, L->bh[1] = 38;
	y += 46;
	L->ty = y;
}

static void ins_button(const InsLay *L, int k, const InsBtn *b)
{
	float x = L->bx[k], y = L->by[k], w = L->bw[k], h = L->bh[k];
	bool p = b->on && touch_in(x, y, w, h);
	draw_button_body(x, y, w, h, 13, b->on ? b->bg : T.surface2, p, 1);
	if (!(((b->bg >> 24) & 0xFF) > 200)) // (el de quitar: su filo, del color del texto)
		draw_rrect_outline(x, y, w, h, 13, 1, col_alpha(b->fg, 0.28f));
	char t[96];
	snprintf(t, sizeof t, "%s %s", b->glyph, b->label);
	text_draw_center_clip(t, x + w / 2, y + (h - text_lineh(TS_BODY)) / 2, w - 12, TS_BODY, b->on ? b->fg : T.text3);
}

static void install_card(void)
{
	U.ins_anim = approach(U.ins_anim, U.ins_pend ? 1 : 0, 14);
	if (U.ins_anim < 0.01f)
		return;
	const InsReq *r = ins_first_pending();
	float a = ease_out_cubic(U.ins_anim);
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a));
	InsBtn b[3];
	int n = ins_buttons(b);
	InsLay L;
	ins_layout(n, &L);
	float dy = g_a11y.reduce_motion ? 0 : (1 - a) * 40, y = L.y + dy;
	draw_shadow(6, y + 2, BOT_W - 12, L.h + 30, 22, col_alpha(T.shadow, a));
	draw_surface(6, y, BOT_W - 12, L.h + 30, 22, 1);
	draw_rrect(BOT_W / 2 - 18, y + 6, 36, 4, 2, T.divider); // el asa de la hoja
	if (!r)
		return;
	// la cabecera: el icono pequeño, la pregunta y qué es
	if (r->self)
		draw_mark(20 + 19, y + 18 + 19, 38, 1);
	else
		ui_tile(&U.ins_icon, IC_GAMEPAD, 20, y + 18, 38, 1);
	char title[96], sub[140], sz[24];
	if (U.ins_pend > 1)
		snprintf(title, sizeof title, _("%d CIA para instalar"), U.ins_pend);
	else if (r->self)
		util_strlcpy(title, _("¿Actualizar i3DS?"), sizeof title);
	else
		util_strlcpy(title, _("¿Instalarlo ahora?"), sizeof title);
	util_fmt_size(sz, sizeof sz, r->size);
	if (U.ins_pend > 1)
		snprintf(sub, sizeof sub, _("%s y %d más"), r->title, U.ins_pend - 1);
	else
		snprintf(sub, sizeof sub, "%s · %s", r->title, sz);
	text_draw_clip(title, 68, y + 17, BOT_W - 88, TS_TITLE, T.text);
	text_draw_clip(sub, 68, y + 19 + text_lineh(TS_TITLE), BOT_W - 88, TS_SUB, T.text2);
	for (int k = 0; k < n; k++) {
		InsLay M = L;
		M.by[k] += dy;
		ins_button(&M, k, &b[k]);
	}
	if (L.del) { // lo recibido: ¿se borra el .cia al instalarlo? (lo decide quien instala; se recuerda)
		float ty = L.ty + dy;
		draw_rrect(INS_BX, ty, INS_BW, 40, 12, T.dark ? T.surface2 : T.bg);
		toggle(INS_BX + INS_BW - 48, ty + 10, V.ins_del ? 1 : 0); // un interruptor, como en Ajustes
		char t[96];
		snprintf(t, sizeof t, "%s %s", GLYPH_Y, _("Borrar el .cia al terminar"));
		text_draw_clip(t, INS_BX + 12, ty + (40 - text_lineh(TS_SUB)) / 2, INS_BW - 70, TS_SUB, T.text);
		if (L.note)
			text_draw_center_clip(_("«No instalar» borra el archivo descargado."), BOT_W / 2, ty + 48, BOT_W - 40, TS_CAPS, T.text3);
	}
}

// botones de la tarjeta; devuelve true si se ha decidido algo
static bool install_input(void)
{
	if (!U.ins_pend || g_dialog.open)
		return false;
	InsBtn b[3];
	int n = ins_buttons(b), what = -1;
	InsLay L;
	ins_layout(n, &L);
	if (L.del) { // Y o tocarla: borrar (o no) el .cia al instalarlo
		if ((g_kdown & KEY_Y) || tap(INS_BX, L.ty, INS_BW, 40)) {
			state_lock();
			G.ins_del = !G.ins_del, G.dirty_cfg = true;
			V.ins_del = G.ins_del;
			state_unlock();
			g_kdown &= ~KEY_Y;
			return true;
		}
	}
	for (int k = 0; k < n && what < 0; k++)
		if (b[k].on && ((g_kdown & b[k].key) || tap(L.bx[k], L.by[k], L.bw[k], L.bh[k])))
			what = b[k].what;
	if (what < 0)
		return true; // la tarjeta tapa lo de debajo: no pasa nada más
	bool del = what == INS_ACCEPT && ins_up() && V.ins_del;
	bool up = false, got = false;
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING)
			up |= U.ins[i].uploaded, got |= U.ins[i].fetched;
	// Cloud3DS no se instala por la cola: va al actualizador (y luego se ofrece reiniciar)
	bool self_upd = false;
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING && U.ins[i].self && what == INS_ACCEPT && ins_can(&U.ins[i]) && !upd_busy()) {
			upd_install_file(U.ins[i].path);
			ins_decide(U.ins[i].id, INS_KEEP);
			self_upd = true;
		}
	ins_decide(-1, del ? INS_ACCEPT_DEL : what);
	ins_refresh();
	// el toque que decidió no sigue a lo de debajo (el botón del QR está justo bajo el último)
	g_kdown &= ~(KEY_A | KEY_B | KEY_X);
	g_touch.up = false;
	if (self_upd)
		toast_icon(_("Actualizando i3DS…"), IC_DOWNLOAD, T.ok);
	else if (what == INS_ACCEPT)
		toast_icon(del ? _("Instalando. El archivo .cia se eliminará al terminar.") : _("Instalando…"), IC_DOWNLOAD, T.ok);
	else if (what == INS_KEEP)
		toast_icon(_("Guardado en la SD sin instalar"), IC_FOLDER, T.accent);
	else if (got)
		toast_icon(_("No se instaló. El archivo se eliminó de la SD."), IC_TRASH, T.text3);
	else if (up)
		toast_icon(_("Copia cancelada. El archivo se eliminó de la SD."), IC_TRASH, T.text3);
	return true;
}

// ------------------------------------------------------------ pantalla superior
static void draw_battery(float x, float y, int pct, bool charging)
{
	float w = 19, h = 10;
	draw_rrect_outline(x, y, w, h, 2.5f, 1.2f, T.text3);
	draw_rrect(x + w + 0.5f, y + 3, 2, h - 6, 1, T.text3);
	if (pct >= 0) {
		u32 c = charging ? T.accent : (pct <= 15 ? T.danger : (pct <= 30 ? T.warn : T.ok));
		draw_rrect(x + 2, y + 2, fmaxf(1.5f, (w - 4) * pct / 100.0f), h - 4, 1.2f, c);
	}
	if (charging)
		draw_icon(IC_BOLT, x + w / 2, y + h / 2, 9, T.bg);
}

// señal Wi-Fi: tres arcos encendidos según la intensidad (0-3); -1 = sin conexión
static void draw_wifi(float cx, float by, int bars)
{
	for (int i = 0; i < 3; i++) {
		u32 c = bars > i ? T.text2 : T.divider;
		draw_arc(cx, by, 3.5f + i * 3.5f, 1.6f, (float)(-M_PI * 0.75), (float)(-M_PI * 0.25), c);
	}
	draw_circle(cx, by - 0.5f, 1.4f, bars > 0 ? T.text2 : T.divider);
	if (bars < 0)
		draw_line(cx - 6, by - 11, cx + 6, by + 1, 1.4f, T.danger);
}

/* el estado de la Nube en una línea, como iCloud (subiendo, al día, falló); devuelve su color */
static u32 cl_sync_text(const CloudInfo *ci, char *out, size_t n)
{
	if (ci->syncing) {
		if (ci->sync_kind == 1)
			util_strlcpy(out, _("Subiendo capturas"), n);
		else if (ci->sync_kind == 2)
			util_strlcpy(out, _("Copiando partidas"), n);
		else
			snprintf(out, n, _("Subiendo %s"), ci->sync_name);
		if (ci->sync_left > 0) {
			size_t l = strlen(out);
			snprintf(out + l, n - l, " · +%d", ci->sync_left);
		}
		return T.accent;
	}
	if (ci->sync_fail) {
		util_strlcpy(out, _("La última subida no terminó"), n);
		return T.danger;
	}
	util_strlcpy(out, _("Todo está al día"), n);
	return T.ok;
}

static void draw_header(void)
{
	draw_mark(18, 11, 16, 1);
	text_draw(APP_NAME, 32, 3, 0.5f, T.text);
	// derecha: fecha · hora   [Wi-Fi] [batería] 87 %
	float rx = TOP_W - 10;
	bool chg = false;
	int pct = util_battery(&chg);
	char bp[8];
	snprintf(bp, sizeof bp, "%d%%", pct);
	text_draw_right(bp, rx, 4, TS_HDR, T.text2);
	rx -= text_width(bp, TS_HDR) + 4;
	draw_battery(rx - 22, 6, pct, chg);
	rx -= 22 + 8;
	draw_wifi(rx - 7, 16, V.ip ? osGetWifiStrength() : -1);
	rx -= 14 + 10;
	// la Nube, siempre a la vista si está conectada: gris al día, azul latiendo al subir, rojo si algo falló
	static CloudInfo hci;
	static float hci_t = -10;
	if (g_time - hci_t > 0.5f || g_time < hci_t)
		cloud_get(&hci), hci_t = g_time;
	if (hci.st == CLS_ON) {
		u32 cc = hci.sync_fail ? T.danger : hci.syncing ? T.accent : T.text3;
		float ca = hci.syncing && !G.a11y_motion ? 0.6f + 0.4f * sinf(g_time * 4) : 1;
		draw_icon(IC_CLOUD, rx - 8, 11, 15, col_alpha(cc, ca));
		rx -= 16 + 8;
	}
	char clk[8], day[32];
	util_fmt_now(clk, sizeof clk);
	text_draw_right(clk, rx, 4, TS_HDR, T.text2);
	rx -= text_width(clk, TS_HDR) + 5;
	draw_circle(rx - 1.5f, 11, 1.3f, T.text3);
	rx -= 6;
	util_fmt_today(day, sizeof day);
	text_draw_right(day, rx, 4, TS_HDR, T.text3);
	rx -= text_width(day, TS_HDR) + 10;
	// la campanita, con las notificaciones que no se han visto (aquí se encogen las tiras al irse)
	{
		float pop;
		int nc = nt_hdr_count(&pop);
		char cs[12];
		snprintf(cs, sizeof cs, "%d", nc);
		float cw = text_width(cs, TS_HDR);
		g_bell_x = rx - cw - 2 - 6, g_bell_t = g_time;
		if (nc > 0) {
			float p1 = fminf(pop, 1), k = 1 + (g_a11y.reduce_motion ? 0 : 0.35f * sinf(p1 * (float)M_PI));
			// (al llegar una, la campana se balancea un par de veces mientras crece)
			float sw = g_a11y.reduce_motion || p1 >= 1 ? 0 : 1.8f * sinf(p1 * (float)M_PI * 6) * (1 - p1);
			draw_icon(IC_BELL, g_bell_x + sw, 11, 13 * k, T.text2);
			text_draw_right(cs, rx, 4, TS_HDR, T.text2);
		}
	}
	// con un aviso en la cabecera (según su estilo), lo de siempre se aparta
	float ha = toast_header_alpha();
	if (ha < 1)
		draw_rect(0, 0, TOP_W, HDR_H, col_alpha(T.bg, 1 - ha));
	// algo en curso (también con el QR abierto): una línea fina bajo la cabecera con su avance
	const Xfer *xs[1];
	if (visible_xfers(xs, 1) && xs[0]->st == XS_RUNNING) {
		float p = g_time * 1.2f, f = xs[0]->total ? clampf((float)((double)xs[0]->done / xs[0]->total), 0, 1) : 0;
		draw_rect(0, HDR_H, TOP_W, 2, T.surface2);
		draw_grad_h(0, HDR_H, fmaxf(4, TOP_W * f), 2, col_alpha(brand_grad(p), 0.95f), col_alpha(brand_grad(p + 0.5f), 0.95f));
	}
}

static void xfer_head(const Xfer *x, const char **head, u32 *col, IconId *ic)
{
	bool up = x->kind == XF_UPLOAD;
	*head = up ? _("Recibiendo") : _("Enviando");
	*col = up ? T.ok : T.accent;
	*ic = up ? IC_DOWNLOAD : IC_UPLOAD; // la consola recibe (↓) o envía (↑)
	if (x->kind == XF_COPY) {
		*head = _("Copiando");
		*col = T.accent2;
		*ic = IC_FOLDER;
	} else if (x->kind == XF_INSTALL) {
		*head = _("Instalando");
		*col = T.ok;
		*ic = IC_DOWNLOAD;
	} else if (x->kind == XF_FETCH) {
		*head = _("Descargando");
		*col = T.accent;
		*ic = IC_GLOBE;
	} else if (x->kind == XF_ZIP || x->kind == XF_UNZIP) {
		*head = x->kind == XF_ZIP ? _("Comprimiendo") : _("Descomprimiendo");
		*col = T.warn;
		*ic = IC_ARCHIVE;
	}
	if (x->st == XS_PAUSED) { // una descarga en pausa: no es un fallo
		*head = _("En pausa");
		*col = T.text3;
		*ic = IC_CLOCK;
	} else if (x->st == XS_DONE) {
		*head = _("Completado");
		*col = T.ok;
		*ic = IC_CHECK;
	} else if (x->st != XS_RUNNING) {
		*head = _("Transferencia incompleta");
		*col = T.danger;
		*ic = IC_CLOSE;
	}
}

// transferencia a lo ancho, para la pantalla con el QR minimizado
static void xfer_wide(float x0, float y, float w, float a)
{
	const Xfer *xs[3];
	int n = visible_xfers(xs, 3);
	if (!n)
		return;
	const Xfer *x = xs[0];
	const char *head;
	u32 col;
	IconId ic;
	xfer_head(x, &head, &col, &ic);
	float frac = x->st == XS_DONE ? 1 : x->total ? (float)((double)x->done / x->total) : 0;
	char pc[12], line[96], d[24], t[24];
	snprintf(pc, sizeof pc, "%d%%", (int)(frac * 100));
	draw_circle(x0 + 13, y + 13, 13, col_alpha(col, a));
	draw_icon(ic, x0 + 13, y + 13, 15, col_alpha(0xFFFFFFFF, a));
	float pw = text_width(pc, 0.62f);
	text_draw_clip(head, x0 + 34, y + 4, w - 34 - pw - 10, 0.55f, col_alpha(T.text, a));
	text_draw_right(pc, x0 + w, y + 2, 0.62f, col_alpha(T.accent, a));
	text_draw_clip(x->name, x0, y + 28, w, TS_BODY, col_alpha(T.text, a));
	snprintf(line, sizeof line, x->kind != XF_DOWNLOAD ? _("de %s") : _("a %s"), x->device);
	text_draw_clip(line, x0, y + 46, w * 0.6f, TS_SUB, col_alpha(T.text3, a));
	brand_bar(x0, y + 64, w, 6, frac);
	util_fmt_size(d, sizeof d, x->done);
	util_fmt_size(t, sizeof t, x->total);
	snprintf(line, sizeof line, _("%s de %s"), d, t);
	text_draw_clip(line, x0, y + 76, w / 2, TS_SUB, col_alpha(T.text2, a));
	if (x->st == XS_RUNNING && x->speed > 0) {
		char sp[24], eta[24];
		util_fmt_speed(sp, sizeof sp, x->speed);
		util_fmt_eta(eta, sizeof eta, (x->total - x->done) / x->speed);
		snprintf(line, sizeof line, _("%s · quedan %s"), sp, eta);
		text_draw_right(line, x0 + w, y + 76, TS_SUB, col_alpha(T.text3, a));
	}
	if (n > 1) {
		snprintf(line, sizeof line, _("y %d más"), n - 1);
		text_draw_right(line, x0 + w, y + 46, TS_SUB, col_alpha(T.text3, a));
	}
}


// tira compacta: dirección, PIN y estado; el resto de la pantalla queda libre
static void xfer_head(const Xfer *x, const char **head, u32 *col, IconId *ic);


// debajo de la tira: las transferencias a lo ancho o una pista para volver a abrir el QR
// debajo de la tira, con el QR cerrado: toda la cola (transferencias, copias e instalaciones)
// ---- reproductor de música: lo que suena (copia por frame), su carátula y su hoja
static struct {
	MusicState s;
	bool open, just;
	float anim;
	int sel;          // botón elegido con la cruceta en la hoja
	Texture cover;
	Texture blur;     // la carátula en 16 × 16, suavizada: el fondo difuminado de arriba
	u32 cover_track, cover_rev;
	float bars[24];   // la onda de arriba
	char from[128];   // de dónde sale lo que suena en SoundCloud («Desde Me gusta»), o nada
} MU = {.cover_track = 0xFFFFFFFF};

static int g_sheets_now; // hojas de opciones a la vista en esta vuelta (la barra de la música no se pone encima)
#define ST_SC (T.accent2) // el acento de Música: el azul violeta del resto de Cloud3DS, el único color
#define MU_ACC ST_SC

// «Me gusta»: el corazón que se acaba de marcar late una vez y suelta unas chispas
static char g_like_id[24];
static float g_like_at = -10;
static void like_heart(const char *id, float cx, float cy, float s, u32 c)
{
	float t = (g_time - g_like_at) / 0.5f, sc = 1;
	if (id && t >= 0 && t < 1 && !strcmp(id, g_like_id) && !g_a11y.reduce_motion) {
		sc = 1 + 0.45f * sinf((float)M_PI * fminf(1, t * 1.6f)) * (1 - t);
		for (int k = 0; k < 6; k++) {
			float an = k * (float)M_PI / 3 - (float)M_PI / 2, r = s * (0.6f + 0.9f * ease_out_cubic(t));
			draw_circle(cx + cosf(an) * r, cy + sinf(an) * r, 1.6f * (1 - t), col_alpha(c, 1 - t));
		}
	}
	draw_icon(IC_HEART, cx, cy, s * sc, c);
}
// reconocer canciones: cinco barras de onda (con level > 0, se mueven con lo que se oye)
#define SID_ACC RGBA(255, 45, 85, 255)
static void sid_wave(float cx, float cy, float s, float level, u32 c)
{
	static const float base[5] = {0.38f, 0.7f, 1, 0.7f, 0.38f};
	float t = (float)(util_ms() % 100000) / 1000.0f, bw = s * 0.11f, gap = s * 0.2f;
	for (int k = 0; k < 5; k++) {
		float h = base[k];
		if (level > 0 && !g_a11y.reduce_motion)
			h = fmaxf(0.25f, fminf(1, base[k] * (0.45f + level * (0.7f + 0.35f * sinf(t * 9 + k * 1.7f)))));
		float bh = fmaxf(bw, s * h), x = cx + (k - 2) * gap;
		draw_rrect(x - bw / 2, cy - bh / 2, bw, bh, bw / 2, c);
	}
}

// ---- ajustes de SoundCloud (APP_DIR/soundcloud_ajustes.txt): la radio al acabar la lista y los comentarios
#define SCS_FILE APP_DIR "/soundcloud_ajustes.txt"
static struct {
	bool loaded, radio, comments, verified; // verified: buscar solo artistas verificados
} SCS = {.radio = true, .comments = true};

static void scs_load(void)
{
	if (SCS.loaded)
		return;
	SCS.loaded = true;
	FILE *f = fopen(SCS_FILE, "r");
	char ln[64];
	while (f && fgets(ln, sizeof ln, f)) {
		if (!strncmp(ln, "radio=", 6))
			SCS.radio = ln[6] == '1';
		else if (!strncmp(ln, "comentarios=", 12))
			SCS.comments = ln[12] == '1';
		else if (!strncmp(ln, "verificados=", 12))
			SCS.verified = ln[12] == '1';
	}
	if (f)
		fclose(f);
}

// la insignia de artista verificado (un círculo azul con una marca), centrada en cx, cy
#define SC_VER_COL MU_ACC // (del acento, como todo)
static void draw_verified(float cx, float cy, float r)
{
	draw_circle(cx, cy, r, SC_VER_COL);
	draw_line(cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, r * 0.3f, 0xFFFFFFFF);
	draw_line(cx - r * 0.12f, cy + r * 0.38f, cx + r * 0.5f, cy - r * 0.35f, r * 0.3f, 0xFFFFFFFF);
}

// un texto con la insignia detrás de sus primeros split bytes (el nombre del artista); maxw: hasta dónde llega
static void text_badge(const char *s, int split, float x, float y, float maxw, float sc, u32 c)
{
	float r = text_lineh(sc) * 0.32f, w1 = text_width_n(s, split, sc);
	if (w1 + 2 * r + 4 > maxw) { // (no cabe ni el nombre: sin insignia)
		text_draw_clip(s, x, y, maxw, sc, c);
		return;
	}
	text_draw_n(s, split, x, y, sc, c);
	draw_verified(x + w1 + r + 3, y + text_lineh(sc) / 2, r);
	float x2 = x + w1 + 2 * r + 5;
	if (s[split])
		text_draw_clip(s + split, x2, y, maxw - (x2 - x), sc, c);
}

static void scs_save(void)
{
	FILE *f = fopen(SCS_FILE, "w");
	if (!f)
		return;
	fprintf(f, "radio=%d\ncomentarios=%d\nverificados=%d\n", SCS.radio, SCS.comments, SCS.verified);
	fclose(f);
}

// ▶ o ❚❚ dibujados (sin depender de la fuente)
// play y pausa se transforman el uno en el otro: las dos mitades del triángulo se vuelven las dos barras
static void mu_icon(float cx, float cy, float s, bool playing, u32 c)
{
	static float m = -1, at = -1;
	if (m < 0) m = playing;
	if (at != g_time) { // (una vez por fotograma, aunque se dibuje en varios sitios)
		at = g_time;
		m = g_a11y.reduce_motion ? playing : approach(m, playing ? 1 : 0, 16);
	}
	static const float P[2][4][2] = {{{-.28f, -.42f}, {.07f, -.21f}, {.07f, .21f}, {-.28f, .42f}}, {{.07f, -.21f}, {.42f, 0}, {.42f, 0}, {.07f, .21f}}};
	static const float Q[2][4][2] = {{{-.32f, -.4f}, {-.10f, -.4f}, {-.10f, .4f}, {-.32f, .4f}}, {{.10f, -.4f}, {.32f, -.4f}, {.32f, .4f}, {.10f, .4f}}};
	for (int k = 0; k < 2; k++) {
		float v[4][2];
		for (int i = 0; i < 4; i++)
			for (int j = 0; j < 2; j++)
				v[i][j] = (j ? cy : cx) + s * (P[k][i][j] + (Q[k][i][j] - P[k][i][j]) * m);
		draw_tri(v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], c);
		draw_tri(v[0][0], v[0][1], v[2][0], v[2][1], v[3][0], v[3][1], c);
	}
}

static bool mu_on(void)
{
	return MU.s.st == MU_PLAY || MU.s.st == MU_PAUSE;
}

// ¿suena de OneDrive? (la primera de una carpeta o las siguientes, que se piden al llegarles el turno)
static bool mu_cloud(void)
{
	return nf_is(MU.s.name) || !strncmp(MU.s.name, "od:", 3);
}

// ---- moverse por la canción con el Circle Pad (de lado): mientras se mueve, una marca recorre la canción (más
// deprisa cuanto más se inclina); al soltarlo, se salta ahí. Hasta que el reproductor llega, se enseña la marca
static struct {
	bool on, pending;
	float ms;
	u64 rel, since, last;
} SEEK;

static u32 mu_pos(void)
{
	return SEEK.on || SEEK.pending ? (u32)SEEK.ms : MU.s.pos_ms;
}

static void mu_scrub(void)
{
	u64 now = util_ms();
	float dt = SEEK.last ? fminf(0.1f, (now - SEEK.last) / 1000.0f) : 0;
	SEEK.last = now;
	if (SEEK.pending && (now - SEEK.since > 4000 || (MU.s.pos_ms + 1500 > SEEK.ms && MU.s.pos_ms < SEEK.ms + 3000)))
		SEEK.pending = false; // (ya llegó, o no llegará)
	if (!mu_on() || !MU.s.dur_ms || MU.s.loading) {
		SEEK.on = false;
		return;
	}
	circlePosition cp;
	hidCircleRead(&cp);
	int ax = abs(cp.dx);
	if (ax > 36 && ax > abs(cp.dy)) {
		if (!SEEK.on)
			SEEK.on = true, SEEK.pending = false, SEEK.ms = (float)MU.s.pos_ms;
		float k = (ax - 36) / 120.0f;
		k = k > 1 ? 1 : k;
		SEEK.ms += (cp.dx > 0 ? 1 : -1) * (3000 + 37000 * k * k) * dt; // (de 3 a 40 s por segundo)
		SEEK.ms = clampf(SEEK.ms, 0, (float)MU.s.dur_ms - 800);
		SEEK.rel = now;
		// (de lado, el Circle Pad es solo para esto: que las listas no se muevan con él)
		g_kdown &= ~(KEY_CPAD_LEFT | KEY_CPAD_RIGHT), g_krepeat &= ~(KEY_CPAD_LEFT | KEY_CPAD_RIGHT);
	} else if (SEEK.on && now - SEEK.rel > 180) {
		SEEK.on = false, SEEK.pending = true, SEEK.since = now;
		music_seek((u32)SEEK.ms);
	}
}

static void mu_fmt(u32 ms, char *out, size_t n)
{
	snprintf(out, n, "%lu:%02lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60));
}

// arriba: la carátula (o una nota), lo que suena, la onda y el tiempo
static void mu_sync_cover(void);
static void music_top(float a)
{
	mu_sync_cover();
	float y0 = BODY_Y, h = BODY_B - y0;
	draw_shadow(CARD_X, y0 + 3, CARD_W, h, 16, col_alpha(T.shadow, a));
	draw_surface(CARD_X, y0, CARD_W, h, 16, a);
	const float X = CARD_X + 14, W = CARD_W - 28, PS = h - 20;
	float px = X - 4, py0 = y0 + 10;
	draw_rrect(px, py0, PS, PS, 12, col_alpha(T.surface2, a));
	if (MU.cover.ok) {
		float k = fminf(PS / MU.cover.w, PS / MU.cover.h), cw = MU.cover.w * k, ch = MU.cover.h * k;
		draw_texture(&MU.cover, px + (PS - cw) / 2, py0 + (PS - ch) / 2, cw, ch, a);
	} else
		draw_icon(IC_SPEAKER, px + PS / 2, py0 + PS / 2, 38, col_alpha(T.accent2, a));
	float rx = px + PS + 14, rw = X + W - rx, y = py0 + 1;
	const char *d = strrchr(MU.s.dir, '/');
	char head[160];
	bool scs = !strncmp(MU.s.name, "sc:", 3);
	if (MU.s.loading)
		snprintf(head, sizeof head, _("Cargando · %s"), mu_cloud() ? "OneDrive" : "SoundCloud");
	else
		snprintf(head, sizeof head, MU.s.st == MU_PAUSE ? _("En pausa · %s") : _("Reproduciendo · %s"),
		         scs ? "SoundCloud" : mu_cloud() ? "OneDrive" : d && d[1] ? d + 1 : "SD");
	text_draw_clip(head, rx, y, rw, TS_SUB, col_alpha(MU.s.st == MU_PAUSE ? T.text3 : T.accent, a));
	y += 15;
	bool liked_now = !strncmp(MU.s.name, "sc:", 3) && scl_liked(MU.s.name + 3);
	text_draw_clip(MU.s.title, rx, y, rw - (liked_now ? 20 : 0), TS_TITLE, col_alpha(T.text, a));
	if (liked_now) // (SoundCloud: te gusta)
		like_heart(MU.s.name + 3, rx + rw - 8, y + text_lineh(TS_TITLE) / 2, 12, col_alpha(MU_ACC, a));
	y += text_lineh(TS_TITLE) + 2;
	if (MU.s.artist[0])
		text_draw_clip(MU.s.artist, rx, y, rw, TS_SUB, col_alpha(T.text2, a));
	// la onda: barras que siguen lo fuerte que suena
	float wy = y + 18, wh = 22;
	for (int i = 0; i < 24; i++) {
		float target = MU.s.st == MU_PLAY ? MU.s.level * (0.35f + 0.65f * fabsf(sinf(g_time * (2.1f + i * 0.37f) + i))) : 0.04f;
		MU.bars[i] = approach(MU.bars[i], target, 10);
		float bw = rw / 24.0f, bh = fmaxf(2, MU.bars[i] * wh);
		draw_rrect(rx + i * bw + 1, wy + (wh - bh) / 2, bw - 2, bh, 1.5f, col_alpha(T.accent2, a * 0.85f));
	}
	// tiempo
	float py = py0 + PS - 4 - text_lineh(TS_SUB) - 8, f = MU.s.dur_ms ? fminf(1, (float)mu_pos() / MU.s.dur_ms) : 0;
	char t1[16], t2[16];
	mu_fmt(mu_pos(), t1, sizeof t1);
	mu_fmt(MU.s.dur_ms, t2, sizeof t2);
	text_draw(t1, rx, py + 8, TS_SUB, col_alpha(T.text3, a));
	if (MU.s.dur_ms)
		text_draw_right(t2, rx + rw, py + 8, TS_SUB, col_alpha(T.text3, a));
	draw_rrect(rx, py, rw, 4, 2, col_alpha(T.surface2, a));
	draw_rrect(rx, py, fmaxf(4, rw * f), 4, 2, col_alpha(T.accent, a));
}

// abajo, sobre las pestañas mientras suena: play/pausa, lo que suena y siguiente; tocarla abre el reproductor
#define MU_BAR_H 30
static bool vw_is_open(void);
static bool mu_bar_shown(void)
{
	return mu_on() && !MU.open && !g_sheets_now && !(U.tab == TAB_FILES && vw_is_open()) && !U.ins_pend;
}

static void music_bar(void)
{
	if (!mu_bar_shown())
		return;
	mu_sync_cover();
	float y = SCR_H - TABBAR_H - MU_BAR_H - 4, x = 8, w = BOT_W - 16;
	draw_shadow(x, y + 2, w, MU_BAR_H, 12, T.shadow);
	draw_rrect(x, y, w, MU_BAR_H, 12, T.surface2);
	float f = MU.s.dur_ms ? fminf(1, (float)mu_pos() / MU.s.dur_ms) : 0;
	draw_rect(x + 12, y + MU_BAR_H - 2.5f, (w - 24) * f, 1.5f, MU_ACC);
	// la carátula (o una nota), lo que suena y, a la derecha, play/pausa y siguiente
	float as = MU_BAR_H - 8;
	if (MU.cover.ok)
		draw_texture_round(&MU.cover, x + 4, y + 4, as, as, 5, 1);
	else {
		draw_rrect(x + 4, y + 4, as, as, 5, col_alpha(MU_ACC, 0.25f));
		draw_icon(IC_SPEAKER, x + 4 + as / 2, y + 4 + as / 2, 11, MU_ACC);
	}
	float px = x + w - 50, nx = x + w - 18;
	bool pp = touch_in(px - 14, y, 28, MU_BAR_H);
	if (pp)
		draw_circle(px, y + MU_BAR_H / 2, 12, col_alpha(MU_ACC, 0.25f));
	mu_icon(px, y + MU_BAR_H / 2, 12, MU.s.st == MU_PLAY, T.text);
	draw_tri(nx - 7, y + MU_BAR_H / 2 - 5, nx - 7, y + MU_BAR_H / 2 + 5, nx, y + MU_BAR_H / 2, T.text); // ▶▶
	draw_tri(nx, y + MU_BAR_H / 2 - 5, nx, y + MU_BAR_H / 2 + 5, nx + 7, y + MU_BAR_H / 2, T.text);
	char t[300];
	snprintf(t, sizeof t, MU.s.artist[0] ? "%s · %s" : "%s", MU.s.title, MU.s.artist);
	float tx = x + 4 + as + 8;
	text_draw_clip(t, tx, y + MU_BAR_H / 2 - text_lineh(TS_SUB) / 2, px - 18 - tx, TS_SUB, T.text);
	if (tap(px - 14, y, 28, MU_BAR_H))
		music_toggle(), g_touch.up = false;
	else if (tap(nx - 14, y, 30, MU_BAR_H))
		music_next(), g_touch.up = false;
	else if (tap(x, y, w, MU_BAR_H)) {
		MU.open = MU.just = true, MU.sel = 2;
		g_touch.up = false;
	}
}

static void mini_body(float a)
{
	if (a <= 0.01f)
		return;
	float y = BODY_Y + 2, h = BODY_B - y;
	const Xfer *xs[MAX_XFERS];
	int nx = visible_xfers(xs, MAX_XFERS);
	const InsReq *wait[MAX_INS];
	int nw = 0;
	for (int i = 0; i < U.ins_n; i++)
		if (U.ins[i].st == INS_PENDING || U.ins[i].st == INS_QUEUED)
			wait[nw++] = &U.ins[i];
	if (!nx && !nw && mu_on()) { // sin transferencias: lo que suena
		music_top(a);
		return;
	}
	if (!nx && !nw) {
		float cy = y + h / 2 - 18;
		draw_halo_col(TOP_W / 2, cy, 64, col_alpha(T.text, 0.10f * a));
		draw_mark(TOP_W / 2, cy, 40, a);
		text_draw_center(_("Tu nube está lista"), TOP_W / 2, cy + 28, TS_BODY, col_alpha(T.text2, a));
		text_draw_center(_("SELECT vuelve al inicio"), TOP_W / 2, cy + 48, TS_SUB, col_alpha(T.text3, a));
		return;
	}
	if (nx == 1 && !nw) { // una sola: a lo grande
		draw_shadow(CARD_X, y + 3, CARD_W, h, 16, col_alpha(T.shadow, a));
		draw_surface(CARD_X, y, CARD_W, h, 16, a);
		xfer_wide(CARD_X + 16, y + 12, CARD_W - 32, a);
		return;
	}
	draw_shadow(CARD_X, y + 3, CARD_W, h, 16, col_alpha(T.shadow, a));
	draw_surface(CARD_X, y, CARD_W, h, 16, a);
	const float X = CARD_X + 14, W = CARD_W - 28, RH = 36;
	char head[48];
	snprintf(head, sizeof head, _("En curso: %d"), nx + nw);
	text_draw_clip(head, X, y + 8, W, TS_SUB, col_alpha(T.text3, a));
	float ry = y + 26;
	int shown = 0, max = (int)((h - 30) / RH);
	for (int i = 0; i < nx && shown < max; i++, shown++, ry += RH) {
		const Xfer *x = xs[i];
		const char *hd;
		u32 col;
		IconId ic;
		xfer_head(x, &hd, &col, &ic);
		float frac = x->st == XS_DONE ? 1 : x->total ? (float)((double)x->done / x->total) : 0;
		draw_circle(X + 12, ry + 14, 11, col_alpha(col, a));
		draw_icon(ic, X + 12, ry + 14, 12, col_alpha(0xFFFFFFFF, a));
		char pc[16], sub[96];
		snprintf(pc, sizeof pc, "%d%%", (int)(frac * 100));
		text_draw_clip(x->name, X + 30, ry + 1, W - 80, TS_BODY, col_alpha(T.text, a));
		text_draw_right(pc, X + W, ry + 1, TS_BODY, col_alpha(T.accent, a));
		snprintf(sub, sizeof sub, "%s · %s", hd, x->device);
		text_draw_clip(sub, X + 30, ry + 17, W - 30 - 90, TS_SUB, col_alpha(T.text3, a));
		brand_bar(X + W - 84, ry + 21, 84, 5, frac);
	}
	for (int i = 0; i < nw && shown < max; i++, shown++, ry += RH) {
		draw_circle(X + 12, ry + 14, 11, col_alpha(T.surface2, a));
		draw_icon(IC_GEM, X + 12, ry + 14, 12, col_alpha(T.ok, a));
		text_draw_clip(wait[i]->title, X + 30, ry + 1, W - 30, TS_BODY, col_alpha(T.text, a));
		text_draw_clip(wait[i]->st == INS_PENDING ? _("Pendiente de confirmación") : _("En cola para instalar"), X + 30, ry + 17, W - 30,
		               TS_SUB, col_alpha(T.text3, a));
	}
	if (nx + nw > shown) {
		char more[32];
		snprintf(more, sizeof more, _("y %d más"), nx + nw - shown);
		text_draw_right(more, X + W, y + 8, TS_SUB, col_alpha(T.text3, a));
	}
}

// subpágina «Acerca de»: la tarjeta muestra el enlace elegido (al salir vuelve el QR de conexión)
/* «Acerca de» ocupa toda la pantalla de arriba: sin cabecera ni tarjeta */
// ---- informar de un problema: un QR que abre en el móvil un informe de GitHub con los datos de la consola ya puestos
static struct {
	bool ok;
	char model[24], sys[32], kind[8];
	char url[640];
} RP;

static void rp_enc(char **o, char *end, const char *s) // codifica para la URL (percent-encoding)
{
	static const char HX[] = "0123456789ABCDEF";
	for (; *s && *o + 4 < end; s++) {
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~')
			*(*o)++ = c;
		else {
			*(*o)++ = '%';
			*(*o)++ = HX[c >> 4];
			*(*o)++ = HX[c & 15];
		}
	}
	**o = 0;
}

static const char *rp_url(void)
{
	if (RP.ok)
		return RP.url;
	RP.ok = true;
	static const char *const MODELS[] = {"Old 3DS", "Old 3DS XL", "New 3DS", "Old 2DS", "New 3DS XL", "New 2DS XL"};
	u8 m = 0xFF;
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetSystemModel(&m);
		cfguExit();
	}
	util_strlcpy(RP.model, m < ARRAY_LEN(MODELS) ? MODELS[m] : "3DS", sizeof RP.model);
	OS_VersionBin nv = {0}, cv = {0};
	if (R_FAILED(osGetSystemVersionDataString(&nv, &cv, RP.sys, sizeof RP.sys)))
		util_strlcpy(RP.sys, "?", sizeof RP.sys);
	util_strlcpy(RP.kind, envIsHomebrew() ? "3DSX" : "CIA", sizeof RP.kind);
	char title[48], body[200];
	snprintf(title, sizeof title, "[%s] ", APP_VERSION);
	snprintf(body, sizeof body, "i3DS %s (%s)\n%s · %s\n\n", APP_VERSION, RP.kind, RP.model, RP.sys);
	char *o = RP.url, *end = RP.url + sizeof RP.url;
	o += snprintf(o, end - o, "%s?title=", LINK_ISSUES);
	rp_enc(&o, end, title);
	if (o + 8 < end) {
		memcpy(o, "&body=", 7);
		o += 6;
	}
	rp_enc(&o, end, body);
	return RP.url;
}



// ------------------------------------------------------------ presentación
static void splash_top(float alpha)
{
	float t = U.splash >= 0 ? U.splash : 2.0f;
	bool mv = !G.a11y_motion; // con «Reducir movimiento», el logo aparece ya montado y solo se funde
	const float CX = 200, CY = 92, SZ = 84;
	float a = ease_out_cubic(clampf(t / 0.9f, 0, 1));
	// halo radial suave que «respira» detrás del logo
	float breathe = mv ? 1 + 0.04f * sinf(t * 3.0f) : 1;
	draw_halo_col(CX, CY + 12, (120 + 110 * a) * breathe, col_alpha(T.text, 0.12f * a * alpha));
	// 1) el fondo del icono aparece con una escala amortiguada
	float in = clampf(t / 0.2f, 0, 1) * alpha;
	float sc = mv ? ease_out_back(clampf(t / 0.5f, 0, 1)) : 1;
	// 3) el guiño: la esquina se corta con un pequeño latido de todo el icono
	float w = mv ? clampf((t - 0.78f) / 0.12f, 0, 1) : 1;
	float beat = mv ? 1 + 0.06f * sinf((float)M_PI * clampf((t - 0.78f) / 0.3f, 0, 1)) : 1;
	float sz = SZ * sc * beat;
	draw_mark_part(MARK_GLOW, CX, CY, sz * 2.1f, 0.45f * a * alpha * breathe);
	if (sz < 1) return;
	draw_mark_part(MARK_BG, CX, CY, sz, in);
	// 2) las dos mitades de la consola llegan desde arriba y desde abajo y encajan
	float k = mv ? ease_out_cubic(clampf((t - 0.22f) / 0.45f, 0, 1)) : 1;
	float pa = (mv ? clampf((t - 0.22f) / 0.18f, 0, 1) : 1) * in;
	float d = (1 - k) * sz * 0.24f;
	draw_mark_part(MARK_BOT, CX, CY + d, sz, pa);
	if (w < 1) draw_mark_part(MARK_TOP, CX, CY - d, sz, pa * (1 - w));
	if (w > 0) draw_mark_part(MARK_TOPB, CX, CY - d, sz, pa * w);
	// el nombre sube un poco mientras aparece
	float ta = clampf((t - 0.5f) / 0.5f, 0, 1) * alpha;
	float tw = text_width(APP_NAME, 1.1f);
	text_draw(APP_NAME, CX - tw / 2, 150 + (mv ? (1 - ta) * 10 : 0), 1.1f, col_alpha(T.text, ta));
	text_draw_center(_("Tu nube local"), CX, 190, 0.5f, col_alpha(T.text3, ta));
}

static void splash_bot(float alpha)
{
	float t = U.splash >= 0 ? U.splash : 2.0f;
	float ta = clampf((t - 0.7f) / 0.4f, 0, 1) * alpha;
	for (int i = 0; i < 3; i++) {
		float ph = G.a11y_motion ? 0.5f : sinf(g_time * 6 - i * 0.7f) * 0.5f + 0.5f;
		draw_circle(148 + i * 12, 112, 3 + ph * 1.5f, col_alpha(T.text, ta * (0.4f + ph * 0.6f)));
	}
	text_draw_center("v" APP_VERSION, 160, 200, TS_SUB, col_alpha(T.text3, ta));
	text_draw_center(_("desarrollado por VENOMSHiNE"), 160, 214, TS_SUB, col_alpha(T.text3, ta));
}

static void files_top(float a);
static void f_sd_bar(float a);
static bool f_trash_now(void);
static void vw_top(void);
static bool vw_is_open(void);
static bool device_top(float a);

static bool qrs_is_open(void);
static void qr_top(void);
static bool ox_is_open(void); // (Conectar: abrir otra 3DS)
static void ox_top(void);
static void ox_bottom(void);
static void ox_qr_bottom(void);

// ------------------------------------------------------------ desinstalar (en un hilo)
// AM_DeleteTitle no dice cuánto lleva: se enseñan las partes (juego, actualización, DLC) con la que
// se está borrando, el tiempo y que no se apague. HOME queda bloqueado hasta que termine
static struct {
	Thread thr;
	bool busy;
	volatile bool done;
	volatile int part; // la que se está borrando (0 juego, 1 actualización, 2 DLC)
	int res;
	u64 tid, size[3];
	bool has[3];
	char name[64];
	u64 t0;
	Texture icon;
	float anim;
	int kind;          // UN_ALL desinstalar entero, UN_UPD la actualización, UN_DLC los DLC, UN_EXT copiar y borrar los datos extra
	TitleInfo ti;      // (UN_EXT: el título, para su copia)
	char extra[200];   // (UN_EXT: dónde quedó la copia)
	int ins_icon_id;   // instalando: de qué petición es el icono cargado
	bool ins_mode;     // la pantalla es de una instalación (se recuerda mientras se desvanece)
	bool upd;          // y es la de Cloud3DS
	Texture ins_icon;
} UN = {.ins_icon_id = -1};
enum { UN_ALL, UN_UPD, UN_DLC, UN_EXT };

static void un_step(int part)
{
	UN.part = part;
}

static void un_thread(void *arg)
{
	(void)arg;
	if (UN.kind == UN_ALL)
		UN.res = title_uninstall(UN.tid, un_step);
	else if (UN.kind == UN_UPD || UN.kind == UN_DLC)
		UN.part = UN.kind == UN_UPD ? 1 : 2, UN.res = title_uninstall_part(UN.tid, UN.kind == UN_UPD ? 1 : 2);
	else { // los datos extra: primero su copia; sin copia, no se borra nada
		UN.part = 3;
		UN.res = extdata_backup(&UN.ti, UN.extra, sizeof UN.extra);
		if (UN.res == 0) {
			UN.part = 4, UN.res = extdata_delete(&UN.ti);
			if (UN.res == -4) // compartidos con otro juego: no se borró nada, la copia sobra
				fsx_rmrf(UN.extra);
		} else
			UN.res = -3;
	}
	UN.done = true;
}

// la pantalla de espera: desinstalando o borrando (UN.busy), o instalando un CIA (de un archivo, del móvil, mientras se
// descarga o la actualización de Cloud3DS)
static bool guard_on(void)
{
	return UN.busy || ins_busy() || ins_streaming() || upd_installing();
}

static const char *un_part_name(int k)
{
	return k == 0 ? _("Juego") : k == 1 ? _("Actualización") : k == 2 ? _("Contenido descargable") : k == 3 ? _("Copia de seguridad") : _("Datos extra");
}

static void un_elapsed(char *out, size_t n)
{
	u64 s = (util_ms() - UN.t0) / 1000;
	snprintf(out, n, "%llu:%02llu", (unsigned long long)(s / 60), (unsigned long long)(s % 60));
}

// ---- la pantalla de espera, al estilo de iOS (y del orden de pantallas de 3dsDL): arriba, el juego con su progreso
// (un anillo que se llena sobre el icono, los pasos, la barra, la velocidad y el tiempo que falta); abajo, el aviso de
// no apagar. Al terminar, el resultado se queda hasta pulsar A (antes solo salía un aviso que se iba solo)
static struct {
	bool on;        // enseñando el resultado
	bool ok;
	bool ins;       // de una instalación (si no, de una desinstalación)
	float anim;     // entrada del círculo con la marca
	char title[64]; // el juego
	char line[160]; // «Instalado · versión 1.2.0», el motivo del fallo…
	u64 secs;       // lo que tardó
	bool self;      // la actualización de Cloud3DS: se reinicia sola
	bool hold;      // …salvo si hay transferencias en marcha
	float left;     // segundos hasta reiniciar
	u64 tid;        // lo que se instaló, para Abrir (como en 3dsDL)
	bool can_open;  // es un juego o una demo y Cloud3DS está instalada como CIA (abierta como .3dsx no puede saltar)
	u64 size;       // lo que ocupaba el CIA
	bool cia_del;   // y se borró al terminar
} UR;

static bool un_screen(void)
{
	return guard_on() || UR.on;
}

// la progresión, suave (con Reducir movimiento, tal cual)
static float un_ease(float *v, float target)
{
	if (g_a11y.reduce_motion || target < *v)
		*v = target;
	else
		*v = approach(*v, target, 6);
	return *v;
}

// indicador de actividad de iOS: ocho rayos que se van apagando en círculo
static void un_spinner(float cx, float cy, float r, u32 c, float a)
{
	int head = g_a11y.reduce_motion ? 0 : (int)(g_time * 10) % 8;
	for (int k = 0; k < 8; k++) {
		float ang = k * (float)M_PI / 4 - (float)M_PI / 2;
		float fade = 1 - ((k - head + 8) % 8) / 8.0f * 0.8f;
		if (g_a11y.reduce_motion)
			fade = 0.75f;
		draw_line(cx + cosf(ang) * r * 0.45f, cy + sinf(ang) * r * 0.45f, cx + cosf(ang) * r, cy + sinf(ang) * r, r * 0.22f, col_alpha(c, a * fade));
	}
}

// el icono del juego en su baldosa (o uno genérico)
static void un_icon(Texture *tex, IconId fb, float x, float y, float s, float a)
{
	draw_rrect(x, y, s, s, s * 0.23f, col_alpha(T.surface2, a));
	if (tex && tex->ok)
		draw_texture_round(tex, x, y, s, s, s * 0.23f, a);
	else
		draw_icon(fb, x + s / 2, y + s / 2, s * 0.45f, col_alpha(T.text2, a));
}

// la velocidad (bytes/s, suavizada) y los segundos que faltan; false si aún no se sabe
static bool un_speed(u64 done, u64 tot, float *speed, u64 *left)
{
	static u64 t0, d0;
	static float sp;
	u64 now = util_ms();
	if (done < d0 || !t0) // otra operación: se empieza a medir de nuevo
		t0 = now, d0 = done, sp = 0;
	if (now - t0 >= 1000) {
		float inst = (float)(done - d0) * 1000.0f / (float)(now - t0);
		sp = sp > 0 ? sp * 0.6f + inst * 0.4f : inst;
		t0 = now, d0 = done;
	}
	if (sp < 1 || !tot || done >= tot)
		return false;
	*speed = sp, *left = (u64)((tot - done) / sp) + 1;
	return true;
}

// «1,2 MB/s · quedan 12 s» (vacío si aún no se sabe)
static void un_rate(u64 done, u64 tot, char *out, size_t n)
{
	float sp;
	u64 left;
	out[0] = 0;
	if (!un_speed(done, tot, &sp, &left))
		return;
	char s1[24];
	util_fmt_speed(s1, sizeof s1, (u64)sp);
	if (left < 60)
		snprintf(out, n, _("%s · quedan %d s"), s1, (int)left);
	else
		snprintf(out, n, _("%s · quedan %d min"), s1, (int)((left + 59) / 60));
}

static void un_top_status(const char *label, float a)
{
	text_draw(label, 14, 8, TS_SUB, col_alpha(T.text2, a));
	char el[24];
	un_elapsed(el, sizeof el);
	if (guard_on())
		text_draw_right(el, TOP_W - 14, 8, TS_SUB, col_alpha(T.text3, a));
}

// arriba: el resultado, con el estilo del banner: el icono con su marca en la esquina, un brillo de su color y, si salió
// bien, unos destellos; el nombre, cómo acabó y unas pastillas (lo que tardó, lo que ocupa, si se borró el .cia)
static void un_result_top(float a)
{
	const float cx = TOP_W / 2, cy = 86, S = 90, ix = cx - S / 2, iy = cy - S / 2;
	u32 cc = UR.ok ? T.ok : T.danger;
	float k = g_a11y.reduce_motion ? 1 : ease_out_cubic(clampf(UR.anim, 0, 1));
	draw_halo_col(cx, cy, 74, col_alpha(cc, (T.dark ? 0.34f : 0.26f) * a * k));
	if (UR.ok) { // los destellos, que aparecen con el resultado y titilan despacio
		static const float sp[6][3] = {{-72, -34, 7}, {76, -22, 5}, {62, 36, 8}, {-60, 40, 4}, {100, 10, 3}, {-90, 4, 3}};
		for (int i = 0; i < 6; i++) {
			float tw = g_a11y.reduce_motion ? 1 : 0.65f + 0.35f * sinf(g_time * 2.2f + i * 1.7f);
			draw_sparkle_mono(cx + sp[i][0], cy + sp[i][1], sp[i][2] * k * tw, 0, col_alpha(T.dark ? T.ok : T.fill_ok, 0.85f * a));
		}
	}
	if (UR.self) // el logo de i3DS
		draw_mark(cx, cy, S, a);
	else
		ui_tile(UR.ins ? &UN.ins_icon : &UN.icon, IC_GAMEPAD, ix, iy, S, a);
	// la marca en la esquina
	float bx = ix + S - 8, by = iy + S - 8;
	draw_circle(bx, by, 17, col_alpha(T.bg, a));
	draw_rrect_vgrad(bx - 14, by - 14, 28, 28, 14, col_alpha(UR.ok ? col_hex(0x34C759) : col_hex(0xFF6961), a),
	                 col_alpha(UR.ok ? T.fill_ok : T.fill_danger, a));
	draw_icon(UR.ok ? IC_CHECK : IC_CLOSE, bx, by, 15, col_alpha(0xFFFFFFFF, a));
	float ty = iy + S + 12;
	float ts = 0.7f;
	while (text_width(UR.title, ts) > TOP_W - 60 && ts > 0.5f)
		ts -= 0.01f;
	text_draw_center_clip(UR.title, cx, ty + (text_lineh(0.7f) - text_lineh(ts)) / 2, TOP_W - 60, ts, col_alpha(T.text, a));
	ty += text_lineh(0.7f) + 2;
	int nl = wrap_center_n(UR.line, cx, ty, TOP_W - 60, TS_SUB, 2, col_alpha(cc, a));
	ty += nl * text_lineh(TS_SUB) + 10;
	// las pastillas, centradas
	char c1[48] = "", c2[24] = "";
	if (UR.secs)
		snprintf(c1, sizeof c1, _("Tardó %d:%02d"), (int)(UR.secs / 60), (int)(UR.secs % 60));
	if (UR.size && UR.ok)
		util_fmt_size(c2, sizeof c2, UR.size);
	const char *c3 = UR.cia_del ? _(".cia borrado") : "";
	const char *cs[3] = {c1, c2, c3};
	const IconId ci[3] = {IC_CLOCK, IC_ARCHIVE, IC_TRASH};
	float w[3], tw = 0;
	int nc = 0;
	for (int i = 0; i < 3; i++)
		if (cs[i][0])
			w[i] = ui_chip(0, 0, cs[i], ci[i], true, 0, 0, false, a), tw += w[i] + (nc++ ? 6 : 0);
	float x = cx - tw / 2, y = fminf(ty, SCR_H - 30);
	for (int i = 0; i < 3; i++)
		if (cs[i][0])
			x += ui_chip(x, y, cs[i], ci[i], true, T.text2, 0, true, a) + 6;
}

static void un_top(void)
{
	float a = ease_out_cubic(UN.anim);
	draw_rect(0, 0, TOP_W, SCR_H, un_screen() ? T.bg : col_alpha(T.bg, a)); // (puesta, se dibuja sola: el fondo, entero)
	if (UR.on && !guard_on()) {
		un_top_status(UR.self ? _("Actualización") : UR.ins ? _("Instalación") : _("Desinstalación"), a);
		un_result_top(a);
		return;
	}
	static float shown; // la parte hecha, suavizada
	if (UN.ins_mode) { // instalando un CIA: su icono con el anillo, su nombre, los pasos y cuánto lleva
		const InsReq *ir = NULL;
		for (int i = 0; i < U.ins_n && !ir; i++)
			if (U.ins[i].st == INS_RUNNING)
				ir = &U.ins[i];
		const Xfer *xs = NULL; // (o el que se instala mientras se descarga)
		for (int i = 0; i < MAX_XFERS && !xs; i++)
			if (V.xfers[i].st == XS_RUNNING && V.xfers[i].kind == XF_FETCH)
				xs = &V.xfers[i];
		if (ir && ir->has_icon && UN.ins_icon_id != ir->id) {
			UN.ins_icon_id = ir->id;
			tex_from_rgb565(&UN.ins_icon, ir->icon, 48, 48);
		}
		bool icon = ir && ir->has_icon && UN.ins_icon.ok;
		// aún descargándose: su icono y su nombre en cuanto pasan por la red (o los del título, si ya está instalado)
		static InsReq si;
		static bool si_ok;
		if (!ir) {
			int gen = 0;
			si_ok = ins_stream_info(&si, &gen);
			if (si_ok && UN.ins_icon_id != -2 - gen) {
				UN.ins_icon_id = -2 - gen;
				tex_from_rgb565(&UN.ins_icon, si.icon, 48, 48);
			}
			icon = si_ok && UN.ins_icon_id == -2 - gen && UN.ins_icon.ok;
		}
		char t[136], l[120], r[64];
		u64 done = ir ? ir->done : xs ? xs->done : 0, tot = ir ? ir->size : xs ? xs->total : 0;
		snprintf(t, sizeof t, "%s", ir ? ir->title : si_ok && !ir && si.title[0] ? si.title : xs ? xs->name : "CIA");
		const char *steps[3];
		int ns, cur;
		const char *label, *caps;
		if (!ir && !xs && UN.upd) { // la actualización de Cloud3DS: primero se descarga y luego se instala
			UpdInfo ui;
			upd_get(&ui);
			done = ui.done, tot = ui.total;
			snprintf(t, sizeof t, "%s", "i3DS");
			cur = ui.st == UPD_DOWNLOADING ? 0 : 1;
			steps[0] = cur ? _("Descargado") : _("Descargando"), steps[1] = cur ? _("Instalando") : _("Instalar"), steps[2] = _("Listo"), ns = 3;
			label = _("Actualizando i3DS");
			caps = cur ? _("INSTALANDO LA VERSIÓN NUEVA") : _("DESCARGANDO LA VERSIÓN NUEVA");
		} else if (xs || ins_streaming()) { // se instala según llega
			steps[0] = _("Descargando e instalando"), steps[1] = _("Listo"), ns = 2, cur = 0;
			label = _("Descargando e instalando");
			caps = _("DESCARGANDO E INSTALANDO");
		} else if (ir && ir->fetched) { // se acaba de descargar
			steps[0] = _("Descargado"), steps[1] = _("Instalando"), steps[2] = _("Listo"), ns = 3, cur = 1;
			label = _("Instalando");
			caps = _("INSTALANDO EN LA CONSOLA");
		} else {
			steps[0] = _("Instalando"), steps[1] = _("Listo"), ns = 2, cur = 0;
			label = _("Instalando");
			caps = _("INSTALANDO EN LA CONSOLA");
		}
		un_top_status(label, a);
		// con el estilo del banner: el icono dentro de su anillo metálico, el tanto por ciento grande, la barra y los pasos
		float f = tot ? clampf((float)((double)done / tot), 0, 1) : 0;
		un_ease(&shown, f);
		char d1[24], d2[24];
		util_fmt_size(d1, sizeof d1, done), util_fmt_size(d2, sizeof d2, tot);
		if (tot)
			snprintf(l, sizeof l, _("%s de %s"), d1, d2);
		else
			l[0] = 0;
		un_rate(done, tot, r, sizeof r);
		const char *l2 = xs || ins_streaming() ? r : NULL; // (si no, la velocidad y lo que falta van abajo)
		Hero h = {caps, t, l, l2, icon ? &UN.ins_icon : NULL, IC_GAMEPAD, !ir && !xs && UN.upd, tot ? shown : -1, false, steps, ns, cur};
		ui_hero(&h, a);
		return;
	}
	// desinstalando o borrando: por partes (AM no dice cuánto lleva), cada una con su tamaño
	un_top_status(UN.kind == UN_EXT ? _("Borrando los datos extra") : _("Desinstalando"), a);
	const float S = 76, ix = 34, iy = 44;
	un_icon(&UN.icon, IC_GAMEPAD, ix, iy, S, a);
	un_spinner(ix + S / 2, iy + S + 30, 12, T.text2, a);
	int parts[3], np = 0;
	if (UN.kind == UN_ALL) {
		for (int k = 0; k < 3; k++)
			if (UN.has[k])
				parts[np++] = k;
		if (!np)
			parts[np++] = 0;
	} else if (UN.kind == UN_UPD)
		parts[np++] = 1;
	else if (UN.kind == UN_DLC)
		parts[np++] = 2;
	else
		parts[np++] = 3, parts[np++] = 4;
	int cur = 0;
	for (int i = 0; i < np; i++)
		if (parts[i] == UN.part)
			cur = i;
	float rx = ix + S + 24, rw = TOP_W - 18 - rx, y = iy - 4;
	text_draw_clip(UN.name, rx, y, rw, TS_TITLE, col_alpha(T.text, a));
	y += text_lineh(TS_TITLE) + 2;
	char st[48];
	snprintf(st, sizeof st, _("Paso %d de %d"), cur + 1, np);
	text_draw(st, rx, y, TS_SUB, col_alpha(T.text3, a));
	y += text_lineh(TS_SUB) + 10;
	const float RH = 30;
	draw_rrect(rx - 6, y, rw + 6, RH * np, 12, col_alpha(T.surface, a));
	for (int i = 0; i < np; i++) {
		int k = parts[i];
		float ry = y + i * RH, my = ry + RH / 2;
		bool done = i < cur, now = i == cur;
		if (i)
			draw_rect(rx + 18, ry, rw - 24, 1, col_alpha(T.divider, a));
		if (done)
			draw_icon(IC_CHECK, rx + 6, my, 12, col_alpha(T.ok, a));
		else if (now)
			draw_circle(rx + 6, my, 4.5f, col_alpha(T.accent, a));
		else
			draw_ring(rx + 6, my, 4, 1.3f, col_alpha(T.text3, a));
		u32 c = now ? T.text : done ? T.text2 : T.text3;
		char sz[24] = "";
		if (k < 3 || k == 3)
			util_fmt_size(sz, sizeof sz, UN.size[k < 3 ? k : 0]);
		float sw = sz[0] ? text_width(sz, TS_SUB) : 0;
		text_draw_clip(un_part_name(k), rx + 18, my - text_lineh(TS_BODY) / 2, rw - 34 - sw, TS_BODY, col_alpha(c, a));
		if (sz[0])
			text_draw_right(sz, rx + rw - 8, my - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(T.text3, a));
	}
}

// el botón ancho de abajo (Cancelar la descarga, Aceptar)
#define UN_BX 16.0f
#define UN_BW (BOT_W - 32.0f)
#define UN_BY (SCR_H - 54.0f)
#define UN_BH 40.0f
static void un_button(const char *glyph, const char *label, u32 fg, u32 bg, bool focus, float a)
{
	bool p = touch_in(UN_BX, UN_BY, UN_BW, UN_BH);
	draw_button_body(UN_BX, UN_BY, UN_BW, UN_BH, 13, bg, p, a);
	if (!(((bg >> 24) & 0xFF) > 200))
		draw_rrect_outline(UN_BX, UN_BY, UN_BW, UN_BH, 13, 1, col_alpha(fg, 0.28f * a));
	if (focus)
		draw_rrect_outline(UN_BX - 3, UN_BY - 3, UN_BW + 6, UN_BH + 6, 15, 2, col_alpha(T.accent, a));
	char t[96];
	snprintf(t, sizeof t, "%s %s", glyph, label);
	text_draw_center_clip(t, BOT_W / 2, UN_BY + (UN_BH - text_lineh(TS_BODY)) / 2, UN_BW - 16, TS_BODY, col_alpha(fg, a));
}

// Abrir lo recién instalado sale de Cloud3DS: solo si no queda nada a medias (descargas, copias, instalaciones)
static bool un_open_ok(void)
{
	return UR.can_open && !xfer_active() && !dl_active() && !ins_busy() && !upd_busy();
}

// los dos botones del resultado (Aceptar | Abrir), lado a lado
#define UN_B2W ((UN_BW - 10) / 2)
#define UN_OKW 108.0f // (al instalar: Aceptar, estrecho; Abrir ahora, ancho)
static void un_button_at(float x, float w, const char *glyph, const char *label, u32 fg, u32 bg, bool focus, float a)
{
	bool p = touch_in(x, UN_BY, w, UN_BH);
	draw_button_body(x, UN_BY, w, UN_BH, 13, bg, p, a);
	if (!(((bg >> 24) & 0xFF) > 200)) // (el de quitar o cancelar: su filo, del color del texto)
		draw_rrect_outline(x, UN_BY, w, UN_BH, 13, 1, col_alpha(fg, 0.28f * a));
	if (focus)
		draw_rrect_outline(x - 3, UN_BY - 3, w + 6, UN_BH + 6, 15, 2, col_alpha(T.accent, a));
	char t[96];
	snprintf(t, sizeof t, "%s %s", glyph, label);
	text_draw_center_clip(t, x + w / 2, UN_BY + (UN_BH - text_lineh(TS_BODY)) / 2, w - 12, TS_BODY, col_alpha(fg, a));
}

// abajo: el aviso de no apagar (sin mayúsculas ni cintas que se mueven), o el resultado
static void un_card(void)
{
	bool g = guard_on();
	if (g) {
		UN.ins_mode = !UN.busy, UN.upd = upd_installing();
	}
	UN.anim = approach(UN.anim, un_screen() ? 1 : 0, g_a11y.reduce_motion ? 40 : 10);
	if (UN.anim < 0.01f)
		return;
	float a = ease_out_cubic(UN.anim);
	draw_rect(0, 0, BOT_W, SCR_H, un_screen() ? T.bg : col_alpha(T.bg, a * 0.93f)); // (al irse, se adivina lo de debajo)
	const float cx = BOT_W / 2;
	if (UR.on && !g) { // el resultado: un círculo con la marca, lo que pasó y Aceptar
		if (UR.anim == 0) { // (la primera vez que se ve) su sonido y, con la tapa cerrada, la luz
			sfx_play(UR.ok ? SFX_DONE : SFX_ERROR);
			led_finished(UR.ok);
		}
		static float t0;
		if (UR.anim == 0)
			t0 = g_time;
		UR.anim = g_a11y.reduce_motion ? 1 : approach(UR.anim, 1, 7);
		float k = g_a11y.reduce_motion ? 1 : ease_out_back(UR.anim), tt = g_a11y.reduce_motion ? 9 : g_time - t0;
		if (UR.ok) {
			// bien: el anillo se cierra, el círculo se llena, la marca se dibuja de un trazo y saltan unas chispas
			u32 g0 = col_hex(0x34C759);
			float e1 = ease_out_cubic(clampf(tt / 0.4f, 0, 1)), e2 = ease_out_back(clampf((tt - 0.3f) / 0.3f, 0, 1));
			if (e2 < 1)
				draw_arc(cx, 66, 30, 3, -(float)M_PI / 2, -(float)M_PI / 2 + 2 * (float)M_PI * e1, col_alpha(g0, a));
			if (e2 > 0)
				draw_glow_disc(cx, 66, 30 * e2, g0, T.fill_ok, a);
			float c1 = clampf((tt - 0.5f) / 0.14f, 0, 1), c2 = clampf((tt - 0.64f) / 0.2f, 0, 1);
			const float ax = cx - 12, ay = 67, bx = cx - 4, by = 75, qx = cx + 13, qy = 57;
			u32 wc = col_alpha(0xFFFFFFFF, a);
			if (c1 > 0)
				draw_line(ax, ay, ax + (bx - ax) * c1, ay + (by - ay) * c1, 4, wc);
			if (c2 > 0)
				draw_line(bx, by, bx + (qx - bx) * c2, by + (qy - by) * c2, 4, wc);
			if (c1 > 0)
				draw_circle(ax, ay, 2, wc), draw_circle(bx, by, c1 >= 1 ? 2 : 0, wc);
			if (c2 >= 1)
				draw_circle(qx, qy, 2, wc);
			float sp = clampf((tt - 0.6f) / 0.6f, 0, 1);
			for (int q = 0; sp > 0 && sp < 1 && q < 8; q++) {
				float an = q * (float)M_PI / 4 + 0.3f, rr = 34 + 20 * ease_out_cubic(sp);
				draw_circle(cx + cosf(an) * rr, 66 + sinf(an) * rr, 2.2f * (1 - sp), col_alpha(g0, a * (1 - sp)));
			}
			a *= clampf((tt - 0.45f) / 0.3f, 0, 1); // (lo de debajo, después)
		} else {
			draw_glow_disc(cx, 66, 30 * k, col_hex(0xFF6961), T.fill_danger, a);
			draw_icon(IC_CLOSE, cx, 66, 30 * k, col_alpha(0xFFFFFFFF, a));
		}
		if (UR.self) { // Cloud3DS se reinicia sola con la versión nueva (o se cierra, abierta como .3dsx)
			text_draw_center(_("i3DS actualizada"), cx, 114, TS_TITLE, col_alpha(T.text, a));
			char m[160];
			if (UR.hold)
				util_strlcpy(m, envIsHomebrew() ? _("Hay transferencias en curso. Cierra i3DS cuando terminen para usar la nueva versión.")
				                                : _("Hay transferencias en curso. Reinicia cuando terminen para usar la nueva versión."), sizeof m);
			else
				snprintf(m, sizeof m, envIsHomebrew() ? _("Se cerrará en %d s; ábrela de nuevo desde el Homebrew Launcher.") : _("Se reiniciará en %d s con la nueva versión."),
				         (int)ceilf(fmaxf(UR.left, 0)));
			wrap_center(m, cx, 114 + text_lineh(TS_TITLE) + 4, BOT_W - 40, TS_BODY, 3, col_alpha(T.text2, a));
			char later[48];
			snprintf(later, sizeof later, "%s %s", GLYPH_B, _("Más tarde"));
			text_draw_center(later, cx, UN_BY - 8 - text_lineh(TS_SUB), TS_SUB, col_alpha(T.text3, a));
			un_button(GLYPH_A, envIsHomebrew() ? _("Cerrar ahora") : _("Reiniciar ahora"), T.on_fill, T.fill, U.buttons, a);
			return;
		}
		const char *h = UR.ins ? (UR.ok ? (UR.can_open ? _("Listo para jugar") : _("Instalado")) : _("No se instaló"))
		                       : (UR.ok ? _("Desinstalado") : _("No se pudo desinstalar"));
		text_draw_center(h, cx, 122, 0.66f, col_alpha(T.text, a));
		if (UR.ok && UR.ins)
			wrap_center(_("Ya está en el menú HOME."), cx, 124 + text_lineh(0.66f), BOT_W - 40, TS_BODY, 2, col_alpha(T.text2, a));
		if (un_open_ok()) { // como en 3dsDL: abrirlo ya, sin pasar por el menú HOME
			un_button_at(UN_BX, UN_OKW, GLYPH_B, _("Aceptar"), T.text, T.surface2, false, a);
			un_button_at(UN_BX + UN_OKW + 8, UN_BW - UN_OKW - 8, GLYPH_A, _("Abrir ahora"), T.on_fill, T.fill, U.buttons, a);
		} else
			un_button(GLYPH_A, _("Aceptar"), T.on_fill, T.fill, U.buttons, a);
		return;
	}
	// el aviso, sin pisar lo de abajo (con «Texto más grande», menos líneas y el icono más arriba): instalando, debajo
	// van lo hecho, la velocidad y lo que queda; descargando e instalando a la vez, el botón de cancelar
	bool cancel = UN.ins_mode && ins_streaming(); // descargando e instalando a la vez: se puede cancelar sin riesgo
	bool stats = UN.ins_mode && !cancel;
	const float sy = SCR_H - 68; // la tarjeta de las cifras
	float bottom = (cancel ? UN_BY : stats ? sy : SCR_H) - 10, lb = text_lineh(TS_BODY), lt = text_lineh(TS_TITLE);
	float icy = clampf(bottom - 2 * lb - lt - 4 - 36 - 26, 30, 62);
	draw_glow_disc(cx, icy, 26, col_lerp(T.warn, 0xFFFFFFFF, 0.15f), T.warn, a);
	draw_icon(IC_POWER, cx, icy, 24, col_alpha(T.dark ? col_hex(0x1C1C1E) : 0xFFFFFFFF, a));
	float ty = icy + 38;
	text_draw_center(_("No apagues la consola"), cx, ty, TS_TITLE, col_alpha(T.text, a));
	int ml = (int)((bottom - (ty + lt + 4)) / lb);
	wrap_center(UN.ins_mode ? _("No retires la tarjeta SD ni pulses HOME.")
	                        : _("No retires la tarjeta SD ni pulses HOME: la lista de títulos podría dañarse. i3DS continuará automáticamente al terminar."),
	            cx, ty + lt + 4, BOT_W - 40, TS_BODY, ml < 1 ? 1 : ml > 4 ? 4 : ml, col_alpha(T.text2, a));
	if (cancel)
		un_button(GLYPH_B, _("Cancelar la descarga"), T.danger, col_alpha(T.danger, 0.13f), false, a);
	if (stats) { // HECHO · VELOCIDAD · QUEDA
		const InsReq *ir = NULL;
		for (int i = 0; i < U.ins_n && !ir; i++)
			if (U.ins[i].st == INS_RUNNING)
				ir = &U.ins[i];
		u64 done = ir ? ir->done : 0, tot = ir ? ir->size : 0;
		if (!ir && UN.upd) {
			UpdInfo ui;
			upd_get(&ui);
			done = ui.done, tot = ui.total;
		}
		float sp = 0;
		u64 left = 0;
		bool known = un_speed(done, tot, &sp, &left);
		char v[3][32];
		util_fmt_size(v[0], sizeof v[0], done);
		if (known) {
			util_fmt_speed(v[1], sizeof v[1], (u64)sp);
			if (left < 60)
				snprintf(v[2], sizeof v[2], _("%d s"), (int)left);
			else
				snprintf(v[2], sizeof v[2], _("%d min"), (int)((left + 59) / 60));
		} else
			util_strlcpy(v[1], "—", sizeof v[1]), util_strlcpy(v[2], "—", sizeof v[2]);
		const char *k3[3] = {_("HECHO"), _("VELOCIDAD"), _("QUEDA")};
		const float x = 14, w = BOT_W - 28, cw = w / 3;
		draw_shadow(x, sy + 3, w, 54, 14, col_alpha(T.shadow, a));
		draw_surface(x, sy, w, 54, 14, a);
		for (int i = 0; i < 3; i++) {
			float mx = x + i * cw + cw / 2;
			text_draw_center_clip(k3[i], mx, sy + 9, cw - 8, TS_CAPS, col_alpha(T.text3, a));
			text_draw_center_clip(v[i], mx, sy + 12 + text_lineh(TS_CAPS), cw - 8, 0.52f, col_alpha(T.text, a));
			if (i)
				draw_rect(x + i * cw, sy + 12, 1, 30, col_alpha(T.divider, a));
		}
	}
}

// por qué no se instaló, en palabras (como 3dsDL: cada error de AM con lo que significa y qué hacer)
static const char *ins_fail_text(const char *e)
{
	static const struct { const char *k, *v; } E[] = {
		{"no_zstd", N_("Esta versión de i3DS no puede descomprimir archivos .zcia.")},
		{"bad_zcia", N_("El archivo .zcia está dañado o incompleto.")},
		{"memory", N_("No hay memoria suficiente para descomprimir este archivo.")},
		{"newer", N_("Ya tienes instalada una versión más reciente. Desinstálala en Juegos si quieres volver a esta.")},
		{"same", N_("Esta misma versión ya está instalada.")},
		{"damaged", N_("El CIA está dañado o incompleto. Vuelve a descargarlo.")},
		{"am_busy", N_("El servicio de instalación estaba ocupado. Reinicia la consola y vuelve a intentarlo.")},
		{"no_space", N_("No hay espacio suficiente en la tarjeta SD.")},
		{"not_found", N_("El archivo ya no está en la tarjeta SD.")},
		{"io", N_("No se pudo leer el archivo de la tarjeta SD.")}};
	for (size_t i = 0; e && i < ARRAY_LEN(E); i++)
		if (!strcmp(e, E[i].k))
			return tr(E[i].v);
	return _("No se pudo completar la instalación. El juego no ha cambiado.");
}

// al terminar una instalación: su resultado (el de la última que acabó)
static void un_result_install(void)
{
	if (UN.upd) // la de Cloud3DS sigue con su propio aviso (reiniciar)
		return;
	const InsReq *best = NULL;
	for (int i = 0; i < U.ins_n; i++)
		if ((U.ins[i].st == INS_DONE || U.ins[i].st == INS_FAILED) && U.ins[i].t_end >= UN.t0 && (!best || U.ins[i].t_end > best->t_end))
			best = &U.ins[i];
	memset(&UR, 0, sizeof UR);
	if (best) {
		UR.ok = best->st == INS_DONE;
		util_strlcpy(UR.title, best->title, sizeof UR.title);
		char v[16];
		ins_ver_text(best->ver, v, sizeof v);
		UR.size = best->size;
		UR.cia_del = UR.ok && best->deleted;
		if (UR.ok) {
			snprintf(UR.line, sizeof UR.line, _("Instalado · versión %s"), v);
			u32 hi = (u32)(best->tid >> 32);
			UR.tid = best->tid;
			UR.can_open = !envIsHomebrew() && (hi == 0x00040000 || hi == 0x00040002);
		}
		else
			snprintf(UR.line, sizeof UR.line, "%s", ins_fail_text(best->err));
		if (!best->has_icon)
			tex_free(&UN.ins_icon);
	} else { // se instalaba según se descargaba
		const Xfer *x = NULL;
		for (int i = 0; i < MAX_XFERS; i++)
			if (V.xfers[i].kind == XF_FETCH && V.xfers[i].st != XS_RUNNING && V.xfers[i].t_end >= UN.t0 && (!x || V.xfers[i].t_end > x->t_end))
				x = &V.xfers[i];
		if (!x)
			return;
		UR.ok = x->st == XS_DONE;
		InsReq *si = malloc(sizeof *si); // su nombre y su icono, si se supieron (al pasar o del título instalado)
		int gen = 0;
		bool sok = si && ins_stream_info(si, &gen);
		util_strlcpy(UR.title, sok && si->title[0] ? si->title : x->name, sizeof UR.title);
		snprintf(UR.line, sizeof UR.line, "%s", UR.ok ? _("Instalado") : x->st == XS_CANCELED ? _("Descarga cancelada. No se ha instalado nada.") : _("No se pudo completar la instalación. El juego no ha cambiado."));
		if (sok && UN.ins_icon_id != -2 - gen) {
			UN.ins_icon_id = -2 - gen;
			tex_from_rgb565(&UN.ins_icon, si->icon, 48, 48);
		} else if (!sok)
			tex_free(&UN.ins_icon);
		free(si);
	}
	UR.ins = true;
	UR.secs = (util_ms() - UN.t0) / 1000;
	UR.on = true;
	nt_post(NA_TITLES, -1, UR.ok ? _("Instalado") : _("No se instaló"), UR.title);
}

// Cloud3DS se ha actualizado: el mismo resultado, que cuenta unos segundos y la vuelve a abrir con la versión nueva
static void un_result_self(void)
{
	memset(&UR, 0, sizeof UR);
	UR.on = UR.ok = UR.ins = UR.self = true;
	util_strlcpy(UR.title, "i3DS", sizeof UR.title);
	if (U.upd.latest[0])
		snprintf(UR.line, sizeof UR.line, _("Actualizada · versión %s"), U.upd.latest);
	else
		util_strlcpy(UR.line, _("Actualizada"), sizeof UR.line);
	for (int i = 0; i < MAX_XFERS; i++)
		UR.hold |= V.xfers[i].st == XS_RUNNING;
	UR.left = 5;
	U.buttons = true;
}

static void un_restart(void)
{
	if (!envIsHomebrew())
		aptSetChainloaderToSelf(); // vuelve a abrir Cloud3DS, ya con la versión nueva
	U.quit = true;                 // abierta como .3dsx, el Homebrew Launcher carga la nueva al volver a abrirla
}

// el resultado se cierra con A, B o tocando la pantalla; devuelve true si lo estaba enseñando
static bool un_result_input(void)
{
	if (!UR.on || guard_on())
		return false;
	if (UR.self) { // A (o el botón) reinicia ya; B lo deja para más tarde; si nadie toca nada, se reinicia sola
		bool now = (g_kdown & KEY_A) || (g_touch.up && !g_touch.drag && touch_in(UN_BX, UN_BY, UN_BW, UN_BH));
		if (!UR.hold)
			UR.left -= g_dt;
		if (now || (!UR.hold && UR.left <= 0))
			un_restart();
		else if (g_kdown & KEY_B)
			UR.on = false;
		g_kdown = g_kheld = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
		return true;
	}
	if (un_open_ok() && ((g_kdown & KEY_A) || (g_touch.up && !g_touch.drag && touch_in(UN_BX + UN_OKW + 8, UN_BY, UN_BW - UN_OKW - 8, UN_BH)))) {
		util_log("abrir %016llX tras instalarlo", (unsigned long long)UR.tid);
		aptSetChainloader(UR.tid, MEDIATYPE_SD); // al cerrar Cloud3DS, el sistema salta al juego
		U.quit = true;
		UR.on = false;
	} else if ((g_kdown & (KEY_A | KEY_B)) || (g_touch.up && !g_touch.drag)) {
		UR.on = false;
		UN.ins_icon_id = -1;
	}
	g_kdown = g_kheld = g_krepeat = 0;
	memset(&g_touch, 0, sizeof g_touch);
	return true;
}

// cada vuelta: al terminar el hilo, se avisa y se vuelve a leer la lista
static void titles_reload(void);
static void tl_poll(void);
static void un_poll(void)
{
	if (!UN.busy || !UN.done)
		return;
	threadJoin(UN.thr, U64_MAX);
	threadFree(UN.thr);
	UN.busy = false;
	// el resultado se queda en pantalla hasta pulsar A
	memset(&UR, 0, sizeof UR);
	UR.on = true, UR.ok = UN.res == 0, UR.secs = (util_ms() - UN.t0) / 1000;
	util_strlcpy(UR.title, UN.name, sizeof UR.title);
	if (UN.kind != UN_ALL) { // por partes
		const char *ok = UN.kind == UN_UPD ? _("Actualización desinstalada") : UN.kind == UN_DLC ? _("DLC desinstalados") : _("Datos extra borrados (con copia en la SD)");
		const char *ko = UN.res == -3 ? _("No se pudo crear la copia de seguridad. No se ha eliminado nada.")
		               : UN.res == -4 ? _("Otro título instalado usa estos datos extra. No se han eliminado.")
		                              : _("No se pudo completar");
		util_strlcpy(UR.line, UN.res == 0 ? ok : ko, sizeof UR.line);
		titles_reload();
		return;
	}
	if (UN.res == 0) {
		util_strlcpy(UR.line, _("Se ha borrado de la consola."), sizeof UR.line);
		state_lock();
		event_add(EV_DELETE, UN.name, G.console, 0);
		state_unlock();
	} else
		util_strlcpy(UR.line, _("No se ha completado. Vuelve a intentarlo desde Juegos."), sizeof UR.line);
	titles_reload();
}

static bool hm_is_open(void);
static void dl_top(void);
static bool DLV;      // Descargas: viendo lo descargado (si no, sus tarjetas)
static bool DLQ;      // Descargas: la cola (pausar, reanudar, cancelar…)
static int DLV_n = -1; // cuántos hay en la carpeta (-1: contarlos)
static u64 DLV_sz;     // y cuánto ocupan
static void hm_top(void);
static void hm_bottom(void);
static void hm_show(void);

// arriba, en una aplicación sin nada elegido: su icono y una frase
static void app_idle_top(IconId ic, const char *title, const char *text)
{
	float y = BODY_Y, h = SCR_H - 8 - y, cy = y + h / 2 - 20;
	draw_shadow(CARD_X, y + 3, CARD_W, h, 16, T.shadow);
	draw_surface(CARD_X, y, CARD_W, h, 16, 1);
	draw_circle(TOP_W / 2, cy, 30, T.surface2);
	draw_icon(ic, TOP_W / 2, cy, 30, T.text2);
	text_draw_center(title, TOP_W / 2, cy + 40, TS_TITLE, T.text);
	if (text)
		wrap_center(text, TOP_W / 2, cy + 64, 300, TS_SUB, 2, T.text3);
}

// ---- Conectar con el estilo del banner. Arriba no hay botones: todo se hace abajo
static IconId hi_icon(const char *name, const char **kind);
// un aviso que ocupa la pantalla de arriba (sin Wi-Fi, servidor apagado…): su ficha, la etiqueta, el título y qué hacer
static void conn_state(IconId ic, const char *cap, const char *title, const char *text, bool spin)
{
	const float x = 26, w = TOP_W - 52, y = BODY_Y + 6, h = 176, cx = TOP_W / 2;
	draw_shadow(x, y + 3, w, h, 18, T.shadow);
	draw_surface(x, y, w, h, 18, 1);
	ui_tile(NULL, ic, cx - 34, y + 18, 68, 1);
	if (spin)
		draw_arc(cx, y + 52, 42, 2.5f, g_time * 6, g_time * 6 + 4.2f, T.text3);
	text_draw_center(cap, cx, y + 99.5f, TS_CAPS, T.text3);
	text_draw_center_clip(title, cx, y + 111, w - 24, 0.62f, T.text);
	wrap_center(text, cx, y + 136, w - 40, TS_SUB, 2, T.text2);
}

// al pie de arriba: quién está conectado (o que se espera) y, a la derecha, lo recibido y lo enviado
static void conn_foot(bool addr)
{
	const float fy = SCR_H - 16 - text_lineh(TS_SUB) / 2;
	int on = online_count();
	char s[96];
	if (on == 1) {
		for (int i = 0; i < MAX_DEVICES; i++)
			if (V.dev[i].used && dev_online(&V.dev[i]))
				snprintf(s, sizeof s, _("%s está conectado"), V.dev[i].name);
	} else if (on)
		snprintf(s, sizeof s, _("%d dispositivos conectados"), on);
	else
		snprintf(s, sizeof s, _("Esperando conexión%.*s"), (int)(g_time * 2) % 4, "...");
	draw_circle(30, fy + text_lineh(TS_SUB) / 2, 4, on ? T.ok : T.text3);
	text_draw_clip(s, 39, fy, 190, TS_SUB, on ? T.ok : T.text3);
	float rx = TOP_W - 26;
	if (addr) { // con algo en marcha, la dirección y el PIN siguen a la vista
		char url[48], a[96];
		url_text(url, sizeof url, false);
		if (V.mdns && (V.remote_ok & 1))
			snprintf(url, sizeof url, V.port == 80 ? "%s.local" : "%s.local:%d", V.net_name, V.port);
		snprintf(a, sizeof a, _("%s · PIN %s"), url, V.pin);
		text_draw_right(a, rx, fy, TS_SUB, T.text3);
	} else if (V.stat_up || V.stat_down) { // recibido (↓) y enviado (↑), como en el historial
		char b[24];
		util_fmt_size(b, sizeof b, V.stat_down);
		float x = rx - text_width(b, TS_SUB);
		text_draw(b, x, fy, TS_SUB, T.text3);
		draw_icon(IC_UPLOAD, x - 8, fy + text_lineh(TS_SUB) / 2, 11, T.text3);
		util_fmt_size(b, sizeof b, V.stat_up);
		x -= 26 + text_width(b, TS_SUB);
		text_draw(b, x, fy, TS_SUB, T.text3);
		draw_icon(IC_DOWNLOAD, x - 8, fy + text_lineh(TS_SUB) / 2, 11, T.text3);
	}
}

// Conectar: el código QR y la dirección (o por qué aún no se puede)
static void conn_top(void)
{
	if (!strcmp(V.srv_error, "soc")) {
		char msg[160];
		snprintf(msg, sizeof msg, _("El servicio de red de la consola no responde (error %08lX). Reintentando automáticamente…"), (unsigned long)V.net_err);
		conn_state(IC_REFRESH, _("RED"), _("Iniciando la red"), msg, true);
	} else if (!V.ip && V.wifi == 3)
		conn_state(IC_WIFI, _("CONECTADO AL WI-FI"), _("Esperando una dirección"), _("Esperando a que el router asigne una dirección IP…"), true);
	else if (!V.ip)
		conn_state(IC_WIFI_OFF, _("SIN CONEXIÓN"), _("No hay Wi-Fi"),
		           _("Conecta la consola a una red Wi-Fi. Si no dispones de router, puedes usar el punto de acceso de tu móvil."), false);
	else if (V.srv_error[0])
		conn_state(IC_INFO, _("SERVIDOR"), _("No se pudo iniciar el servidor"), _("Cierra otras aplicaciones de red (como FTPD) y vuelve a abrir i3DS."), false);
	else if (V.srv_off)
		conn_state(IC_POWER, _("SERVIDOR APAGADO"), _("Nadie puede conectarse"), _("Actívalo en Ajustes > Conexión para que tu móvil o tu PC puedan entrar."), false);
	else if (!V.running)
		conn_state(IC_WIFI, _("SERVIDOR"), _("Iniciando el servidor…"), _("En un momento aparecerá el código para conectarte."), true);
	else {
		// el código sobre blanco siempre (para que la cámara lo lea), en su tarjeta con volumen
		char url[64], qr[96];
		url_text(url, sizeof url, true);
		snprintf(qr, sizeof qr, "%s/#k=%s", url, V.qr_key);
		const float QS = 160, qx = 26, qy = BODY_Y + 6;
		draw_shadow(qx, qy + 3, QS, QS, 14, T.shadow);
		draw_rrect(qx, qy, QS, QS, 14, 0xFFFFFFFF);
		if (!T.dark)
			draw_rrect_outline(qx, qy, QS, QS, 14, 1, RGBA(0, 0, 0, 20));
		draw_qr(qr, qx + 2, qy + 2, QS - 4, 1);
		// a la derecha: qué hacer, la dirección y el PIN
		const float x = qx + QS + 20, w = TOP_W - 26 - x;
		float y = qy + 2;
		text_draw_clip(_("CONECTA TU MÓVIL O TU PC"), x, y + 1.5f, w, TS_CAPS, T.text3);
		y += 13;
		text_draw_clip(_("Escanea el código"), x, y, w, 0.62f, T.text);
		y += text_lineh(0.62f) + 3;
		int nl = text_wrap_lines(_("Con la cámara del móvil, en la misma red Wi-Fi."), w, TS_SUB, 2, x, y, T.text2, true);
		y = fmaxf(y + nl * text_lineh(TS_SUB) + 8, qy + 72);
		text_draw_clip(_("O ESCRIBE EN EL NAVEGADOR"), x, y + 1.5f, w, TS_CAPS, T.text3);
		y += 12;
		char nm[64];
		bool named = V.mdns && (V.remote_ok & 1);
		url_text(url, sizeof url, false);
		if (named)
			snprintf(nm, sizeof nm, V.port == 80 ? "%s.local" : "%s.local:%d", V.net_name, V.port);
		const char *main_t = named ? nm : url;
		float sc = 0.64f;
		while (sc > 0.44f && text_width(main_t, sc) > w)
			sc -= 0.02f;
		text_draw_clip(main_t, x, y, w, sc, T.text);
		y += text_lineh(sc);
		if (named) {
			char alt[64];
			snprintf(alt, sizeof alt, _("o %s"), url);
			text_draw_clip(alt, x, y - 1, w, TS_SUB, T.text3);
		}
		// el PIN, abajo del todo (en japonés las líneas son más altas: no se pisa con lo de arriba)
		float py = qy + QS - 30;
		text_draw(_("PIN"), x, py - 12 + 1.5f, TS_CAPS, T.text3);
		for (int i = 0; i < 4; i++) {
			float bx = x + i * 30;
			draw_shadow(bx, py + 1, 26, 30, 8, col_alpha(T.shadow, 0.5f));
			draw_rrect_vgrad(bx, py, 26, 30, 8, T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF), T.dark ? col_hex(0x2C2C2E) : col_hex(0xEFEFF4));
			if (!T.dark)
				draw_rrect_outline(bx, py, 26, 30, 8, 1, RGBA(0, 0, 0, 26));
			char d[2] = {V.pin[i], 0};
			text_draw_center(d, bx + 13, py + (30 - text_lineh(0.62f)) / 2, 0.62f, T.text);
		}
		conn_foot(false);
	}
}

// Conectar con algo en marcha (lo que llega del móvil, lo que se envía, una copia…): como en Descargas, en grande
static void conn_live_top(void)
{
	const Xfer *xs[MAX_XFERS];
	int n = visible_xfers(xs, MAX_XFERS);
	if (!n)
		return;
	const Xfer *xf = xs[0];
	const float S = 74, x = 26, y = BODY_Y + 6, tx = x + S + 18, tw = TOP_W - 26 - tx;
	ui_tile(NULL, hi_icon(xf->name, NULL), x, y, S, 1);
	const char *what = xf->kind == XF_UPLOAD ? _("RECIBIENDO") : xf->kind == XF_DOWNLOAD ? _("ENVIANDO") : xf->kind == XF_COPY ? _("COPIANDO")
	                 : xf->kind == XF_INSTALL ? _("INSTALANDO") : xf->kind == XF_ZIP ? _("COMPRIMIENDO") : xf->kind == XF_UNZIP ? _("DESCOMPRIMIENDO")
	                 : _("DESCARGANDO");
	if (xf->st == XS_PAUSED)
		what = _("EN PAUSA");
	else if (xf->st == XS_DONE)
		what = _("COMPLETADO");
	else if (xf->st != XS_RUNNING)
		what = _("INCOMPLETA");
	char cap[120];
	if (xf->device[0])
		snprintf(cap, sizeof cap, "%s · %s", what, xf->device);
	else
		util_strlcpy(cap, what, sizeof cap);
	text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
	text_draw_clip(xf->name, tx, y + 13, tw, 0.66f, T.text);
	float py = y + 34, f = xf->st == XS_DONE ? 1 : xf->total ? (float)((double)xf->done / xf->total) : 0;
	char big[16], rate[80] = "";
	snprintf(big, sizeof big, "%d", (int)(f * 100));
	text_draw(big, tx, py, 1.1f, T.text);
	text_draw("%", tx + text_width(big, 1.1f) + 3, py + text_lineh(1.1f) - text_lineh(TS_BODY) - 5, TS_BODY, T.text2);
	if (xf->st == XS_RUNNING && xf->speed > 0) {
		char sp[24], eta[24];
		util_fmt_speed(sp, sizeof sp, xf->speed);
		util_fmt_eta(eta, sizeof eta, (xf->total > xf->done ? xf->total - xf->done : 0) / xf->speed);
		snprintf(rate, sizeof rate, _("%s · quedan %s"), sp, eta);
	}
	text_draw_right(rate, TOP_W - 26, py + text_lineh(1.1f) - text_lineh(TS_SUB) - 5, TS_SUB, T.text3);
	draw_metal_bar(tx, y + S - 4, tw, 5, f, xf->st == XS_PAUSED ? 0.45f : 1);
	// debajo: lo que viene detrás o, si es la única, de dónde viene y cuánto lleva
	const float X = 26, W = TOP_W - 52, RH = 34;
	float cy = BODY_Y + 96;
	if (n > 1) {
		int k = n - 1 > 2 ? 2 : n - 1;
		text_draw(_("A CONTINUACIÓN"), X, cy + 1.5f, TS_CAPS, T.text3);
		cy += 15;
		draw_shadow(X, cy + 3, W, RH * k, 14, T.shadow);
		draw_surface(X, cy, W, RH * k, 14, 1);
		for (int i = 0; i < k; i++) {
			const Xfer *o = xs[i + 1];
			const char *hd;
			u32 col;
			IconId ic;
			xfer_head(o, &hd, &col, &ic);
			char st[96];
			float of = o->total ? (float)((double)o->done / o->total) : 0;
			snprintf(st, sizeof st, "%d %% · %s", (int)(of * 100), hd);
			float ry = cy + i * RH, sw = fminf(text_width(st, TS_SUB), W * 0.48f);
			if (i)
				draw_rect(X + 40, ry, W - 48, 1, col_alpha(T.divider, 0.7f));
			ui_tile(NULL, hi_icon(o->name, NULL), X + 10, ry + (RH - 24) / 2, 24, 1);
			text_draw_clip(o->name, X + 44, ry + RH / 2 - text_lineh(TS_BODY) / 2, W - 44 - sw - 22, TS_BODY, T.text);
			text_draw_clip(st, X + W - 12 - sw, ry + RH / 2 - text_lineh(TS_SUB) / 2, sw, TS_SUB, T.text3);
		}
	} else {
		text_draw(xf->kind == XF_DOWNLOAD ? _("PARA") : _("DE"), X, cy + 1.5f, TS_CAPS, T.text3);
		cy += 15;
		draw_shadow(X, cy + 3, W, RH, 14, T.shadow);
		draw_surface(X, cy, W, RH, 14, 1);
		const Device *dv = NULL;
		for (int i = 0; i < MAX_DEVICES && !dv; i++)
			if (V.dev[i].used && !strcmp(V.dev[i].name, xf->device))
				dv = &V.dev[i];
		draw_icon(dv ? dev_icon(dv) : IC_DEVICES, X + 18, cy + RH / 2, 13, T.text2);
		char a[24], b[24], line[64];
		util_fmt_size(a, sizeof a, xf->done);
		util_fmt_size(b, sizeof b, xf->total);
		snprintf(line, sizeof line, _("%s de %s"), a, b);
		float lw = text_width(line, TS_SUB);
		text_draw_clip(xf->device[0] ? xf->device : G.console, X + 34, cy + RH / 2 - text_lineh(TS_BODY) / 2, W - 34 - lw - 22, TS_BODY, T.text);
		text_draw_right(line, X + W - 12, cy + RH / 2 - text_lineh(TS_SUB) / 2, TS_SUB, T.text3);
	}
	conn_foot(true);
}

// Actividad: lo que está en curso o, sin nada, cómo funciona
static void activity_top(void)
{
	const Xfer *xs[1];
	bool any = visible_xfers(xs, 1) > 0;
	for (int i = 0; i < U.ins_n && !any; i++)
		any = U.ins[i].st == INS_PENDING || U.ins[i].st == INS_QUEUED;
	if (any || mu_on())
		mini_body(1);
	else
		app_idle_top(IC_CLOCK, _("Sin transferencias en curso"), _("Aquí se muestra el progreso de lo que envíes, recibas, descargues o instales."));
}


static void tab_header(const char *title, bool back);
static void qrs_open(void);
static const char *dl_dest_dir(const char *url);
// Descargas: desde un enlace o escaneando un QR; arriba, lo que se está descargando
static void dl_recent_top(void);
static void dlv_top(void);
static void dlv_body(void);
static void hi_seal(float cx, float cy, float r, u32 ring);
static void dl_view_close(void);
static bool f_open_item(int vi);
static void f_menu_open(void);
static void dl_top(void)
{
	const Xfer *xs[MAX_XFERS];
	int n = visible_xfers(xs, MAX_XFERS), f = 0;
	for (int i = 0; i < n; i++)
		f += xs[i]->kind == XF_FETCH;
	(void)f;
	if (DLV) {
		dlv_top();
		return;
	}
	dl_recent_top();
}
static void titles_space_bar(void);
static bool f_is_titles(void);
static void ml_top(void);
static void sh_top(void);
static void hi_top(void);
static const TitleInfo *tt_selected(void);
static void tt_colors(const u16 *px);
static void fmt_play(char *out, size_t n, u32 min);
static void fmt_last(char *out, size_t n, u32 when);
static void rl_top(void);
static void rv_top(void);
static bool rv_is_open(void);
static u32 ap_col(int i);
static void ap_icon_body(int style, int i, float x, float y, float s, float a);

// ---- la pantalla de descarga, como en 3dsDL: una sola barra, sea lo que sea lo que baja. Se puede minimizar (sigue en
// segundo plano y se vuelve a abrir desde Descargas). Al acabar, si es un CIA, la consola pregunta si instalarlo y la
// instalación va aparte, con su propia pantalla y su barra; si no, se dice dónde quedó
static const char *dl_err_text(const char *e);
static struct {
	bool open;     // en pantalla
	bool res;      // enseñando cómo acabó (no era un CIA, o falló)
	u32 id;        // cuál
	u32 auto_id;   // la última que se abrió sola (una vez por descarga)
	float anim;
	DlItem d;      // lo último que se sabe de ella
	u32 rev;
	u64 t0;        // cuándo se abrió (para el tiempo)
	u64 secs;      // lo que tardó
	int gen;       // el nombre y el icono del CIA, en cuanto pasan por la red
	bool has_icon;
	Texture icon;
	char title[64];
} DW;

static void dw_show(const DlItem *d)
{
	DW.open = true, DW.res = false;
	DW.id = d->id, DW.d = *d;
	DW.rev = ~dl_rev(), DW.t0 = util_ms(), DW.secs = 0;
	DW.gen = -1, DW.has_icon = false, DW.title[0] = 0;
}

static bool dw_retrying(const DlItem *d)
{
	return d->st == DL_FAIL && d->tries < DL_RETRIES && (!strcmp(d->err, "offline") || !strcmp(d->err, "net"));
}

// cada vuelta: la que empieza (pedida desde la consola) se abre sola; la que está en pantalla, al día
static void dw_poll(void)
{
	DW.anim = approach(DW.anim, DW.open && !guard_on() ? 1 : 0, g_a11y.reduce_motion ? 40 : 10);
	u32 r = dl_rev();
	if (r == DW.rev)
		return;
	DW.rev = r;
	static DlItem it[DL_MAX];
	int n = dl_list(it, DL_MAX);
	for (int i = 0; i < n && !DW.open; i++)
		if (it[i].st == DL_RUN && (it[i].after & DLA_STREAM) && it[i].id > DW.auto_id) {
			DW.auto_id = it[i].id;
			dw_show(&it[i]);
			DW.rev = r;
		}
	if (!DW.open || DW.res)
		return;
	const DlItem *d = NULL;
	for (int i = 0; i < n && !d; i++)
		if (it[i].id == DW.id)
			d = &it[i];
	if (!d || d->st == DL_CANCELED) { // quitada o cancelada
		DW.open = false;
		return;
	}
	DW.d = *d;
	if (d->st == DL_DONE) {
		DW.secs = (util_ms() - DW.t0) / 1000;
		if (d->after_done && (d->after & DLA_INSTALL) && !d->err[0]) // era un CIA: ahora la consola pregunta si instalarlo
			DW.open = false;
		else
			DW.res = true;
	} else if (d->st == DL_FAIL && !dw_retrying(d))
		DW.res = true;
}

// el nombre: el del CIA (en cuanto se sabe), el del archivo o el del servidor
static const char *dw_name(void)
{
	return DW.title[0] ? DW.title : DW.d.name[0] ? DW.d.name : DW.d.host;
}

static void dw_top(void)
{
	float a = ease_out_cubic(DW.anim);
	draw_rect(0, 0, TOP_W, SCR_H, DW.anim > 0.99f ? T.bg : col_alpha(T.bg, a));
	const DlItem *d = &DW.d;
	const float cx = TOP_W / 2;
	static InsReq si;
	int gen = 0;
	if ((d->after & DLA_STREAM) && ins_stream_info(&si, &gen) && gen != DW.gen) { // si es un CIA, su nombre y su icono
		DW.gen = gen;
		if (si.title[0])
			util_strlcpy(DW.title, si.title, sizeof DW.title);
		if (si.has_icon)
			DW.has_icon = tex_from_rgb565(&DW.icon, si.icon, 48, 48);
	}
	if (DW.res) { // cómo acabó: el icono con su marca, un brillo de su color, el nombre y dónde quedó (o por qué no)
		bool ok = d->st == DL_DONE;
		u32 cc = ok ? T.ok : T.danger;
		text_draw(_("Descarga"), 14, 8, TS_SUB, col_alpha(T.text2, a));
		const float cy = 86, S = 90, ix = cx - S / 2, iy = cy - S / 2;
		draw_halo_col(cx, cy, 74, col_alpha(cc, (T.dark ? 0.30f : 0.22f) * a));
		ui_tile(DW.has_icon ? &DW.icon : NULL, IC_DOWNLOAD, ix, iy, S, a);
		float bx = ix + S - 8, by = iy + S - 8;
		draw_circle(bx, by, 17, col_alpha(T.bg, a));
		draw_rrect_vgrad(bx - 14, by - 14, 28, 28, 14, col_alpha(ok ? col_hex(0x34C759) : col_hex(0xFF6961), a), col_alpha(ok ? T.fill_ok : T.fill_danger, a));
		draw_icon(ok ? IC_CHECK : IC_CLOSE, bx, by, 15, col_alpha(0xFFFFFFFF, a));
		float ty = iy + S + 12;
		text_draw_center_clip(dw_name(), cx, ty, TOP_W - 60, 0.7f, col_alpha(T.text, a));
		ty += text_lineh(0.7f) + 2;
		char l[160], sz[24];
		util_fmt_size(sz, sizeof sz, d->total);
		if (ok)
			snprintf(l, sizeof l, _("Descargado · %s"), sz);
		else
			util_strlcpy(l, dl_err_text(d->err), sizeof l);
		int nl = wrap_center_n(l, cx, ty, TOP_W - 60, TS_SUB, 2, col_alpha(cc, a));
		if (ok && DW.secs) {
			char t[48];
			snprintf(t, sizeof t, _("Tardó %d:%02d"), (int)(DW.secs / 60), (int)(DW.secs % 60));
			float w = ui_chip(0, 0, t, IC_CLOCK, true, 0, 0, false, a);
			ui_chip(cx - w / 2, fminf(ty + nl * text_lineh(TS_SUB) + 10, SCR_H - 30), t, IC_CLOCK, true, T.text2, 0, true, a);
		}
		return;
	}
	// arriba, cómo va (y el tiempo); con el estilo del banner: el icono dentro de su anillo metálico, el tanto por ciento
	// grande, la barra, cuánto lleva, de dónde viene y a qué velocidad; abajo, los pasos
	const char *label = d->st == DL_PAUSED ? _("En pausa") : d->st == DL_QUEUED ? _("En cola") : dw_retrying(d) ? _("Sin conexión: se reintentará") : _("Descargando");
	text_draw(label, 14, 8, TS_SUB, col_alpha(T.text2, a));
	char el[24];
	u64 s = (util_ms() - DW.t0) / 1000;
	snprintf(el, sizeof el, "%llu:%02llu", (unsigned long long)(s / 60), (unsigned long long)(s % 60));
	text_draw_right(el, TOP_W - 14, 8, TS_SUB, col_alpha(T.text3, a));
	static float shown;
	float f = d->total ? clampf((float)((double)d->done / d->total), 0, 1) : 0;
	un_ease(&shown, f);
	char l[120], r[64], r2[140], d1[24], d2[24];
	util_fmt_size(d1, sizeof d1, d->done), util_fmt_size(d2, sizeof d2, d->total);
	if (d->total)
		snprintf(l, sizeof l, _("%s de %s"), d1, d2);
	else
		util_strlcpy(l, d->done ? d1 : "", sizeof l);
	r[0] = 0;
	if (d->st == DL_RUN)
		un_rate(d->done, d->total, r, sizeof r);
	if (r[0])
		snprintf(r2, sizeof r2, "%s · %s", d->host, r);
	else
		snprintf(r2, sizeof r2, _("de %s"), d->host);
	// los pasos: si es un CIA para instalar, Descargando · Instalar · Listo; si no, Descargando · Listo
	size_t nl = strlen(d->name);
	bool cia = (d->after & DLA_INSTALL) && (DW.title[0] || (nl > 4 && !strcasecmp(d->name + nl - 4, ".cia")) || (nl > 5 && !strcasecmp(d->name + nl - 5, ".zcia")));
	const char *st3[3] = {_("Descargando"), _("Instalar"), _("Listo")}, *st2[2] = {_("Descargando"), _("Listo")};
	const char *caps = d->st == DL_PAUSED ? _("DESCARGA EN PAUSA") : d->st == DL_QUEUED ? _("EN COLA") : dw_retrying(d) ? _("ESPERANDO LA CONEXIÓN") : _("DESCARGANDO");
	Hero h = {caps, dw_name(), l, r2, DW.has_icon ? &DW.icon : NULL, IC_FILE, false,
	          d->total ? shown : (d->st == DL_RUN ? -1 : 0), d->st != DL_RUN, cia ? st3 : st2, cia ? 3 : 2, 0, true};
	ui_hero(&h, a);
}

// abajo: dónde se guarda, y Minimizar o Cancelar; al acabar, el resultado
static void dw_card(void)
{
	if (DW.anim < 0.01f)
		return;
	float a = ease_out_cubic(DW.anim);
	draw_rect(0, 0, BOT_W, SCR_H, DW.anim > 0.99f ? T.bg : col_alpha(T.bg, a * 0.93f));
	const float cx = BOT_W / 2, lb = text_lineh(TS_BODY), lt = text_lineh(TS_TITLE);
	const DlItem *d = &DW.d;
	if (DW.res) {
		bool ok = d->st == DL_DONE;
		draw_glow_disc(cx, 62, 28, ok ? col_hex(0x34C759) : col_hex(0xFF6961), ok ? T.fill_ok : T.fill_danger, a);
		draw_icon(ok ? IC_CHECK : IC_CLOSE, cx, 62, 28, col_alpha(0xFFFFFFFF, a));
		text_draw_center(ok ? _("Descargado") : _("No se descargó"), cx, 108, 0.62f, col_alpha(T.text, a));
		char m[300];
		if (ok)
			snprintf(m, sizeof m, _("Guardado en %s"), d->path[0] ? d->path : d->dir);
		else
			util_strlcpy(m, dl_err_text(d->err), sizeof m);
		wrap_center(m, cx, 110 + text_lineh(0.62f), BOT_W - 40, TS_BODY, 3, col_alpha(T.text2, a));
		if (ok)
			un_button(GLYPH_A, _("Aceptar"), T.on_fill, T.fill, U.buttons, a);
		else {
			un_button_at(UN_BX, UN_B2W, GLYPH_B, _("Cerrar"), T.text, T.surface2, false, a);
			un_button_at(UN_BX + UN_B2W + 10, UN_B2W, GLYPH_A, _("Reintentar"), T.on_fill, T.fill, U.buttons, a);
		}
		return;
	}
	// arriba, qué pasa; debajo, una tarjeta con la carpeta donde se guarda (sin otro círculo ni otra flecha)
	float ty = 26;
	text_draw_center_clip(_("Puedes seguir usando i3DS"), cx, ty, BOT_W - 32, TS_TITLE, col_alpha(T.text, a));
	text_draw_center_clip(_("Minimízala y seguirá descargándose."), cx, ty + lt + 4, BOT_W - 32, TS_BODY, col_alpha(T.text2, a));
	text_draw_center_clip(_("La encontrarás en Descargas."), cx, ty + lt + 4 + lb, BOT_W - 32, TS_BODY, col_alpha(T.text2, a));
	const float x = 16, w = BOT_W - 32, h = 54;
	float sy = fminf(ty + lt + 4 + 2 * lb + 16, UN_BY - 10 - h);
	draw_shadow(x, sy + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, sy, w, h, 14, a);
	const float bx = x + 14, by = sy + h / 2 - 17;
	draw_rrect_vgrad(bx, by, 34, 34, 10, col_alpha(col_lerp(T.fill, 0xFFFFFFFF, 0.12f), a), col_alpha(T.fill, a));
	draw_icon(IC_FOLDER, bx + 17, by + 17, 18, col_alpha(T.on_fill, a));
	const float lx = bx + 46, lw = x + w - 12 - lx;
	text_draw_clip(_("SE GUARDA EN"), lx, sy + 11, lw, TS_CAPS, col_alpha(T.text3, a));
	text_draw_clip(d->dir, lx, sy + 12 + text_lineh(TS_CAPS), lw, TS_BODY, col_alpha(T.text, a));
	un_button_at(UN_BX, UN_B2W, GLYPH_B, _("Minimizar"), T.text, T.surface2, false, a);
	un_button_at(UN_BX + UN_B2W + 10, UN_B2W, GLYPH_X, _("Cancelar"), T.danger, col_alpha(T.danger, 0.13f), false, a);
}

static bool dw_input(void)
{
	if (!DW.open || guard_on() || g_dialog.open || U.ins_pend)
		return false;
	bool tap = g_touch.up && !g_touch.drag;
	bool tap_l = tap && touch_in(UN_BX, UN_BY, UN_B2W, UN_BH), tap_r = tap && touch_in(UN_BX + UN_B2W + 10, UN_BY, UN_B2W, UN_BH);
	if (DW.res) {
		if (DW.d.st == DL_DONE) {
			if ((g_kdown & (KEY_A | KEY_B)) || (tap && touch_in(UN_BX, UN_BY, UN_BW, UN_BH)))
				DW.open = false;
		} else if ((g_kdown & KEY_A) || tap_r) { // otra vez, en la misma pantalla
			dl_op(DW.id, DL_RESUME);
			DW.res = false, DW.t0 = util_ms(), DW.rev = ~dl_rev();
		} else if ((g_kdown & KEY_B) || tap_l)
			DW.open = false;
	} else if ((g_kdown & KEY_B) || tap_l) {
		DW.open = false;
		toast_icon(_("La descarga sigue en Descargas"), IC_DOWNLOAD, T.accent);
	} else if ((g_kdown & KEY_X) || tap_r) {
		dl_op(DW.id, DL_CANCEL);
		DW.open = false;
		toast_icon(_("Descarga cancelada"), IC_CLOSE, T.text2);
	}
	g_kdown = g_kheld = g_krepeat = 0;
	memset(&g_touch, 0, sizeof g_touch);
	return true;
}

static void soon_top(void);
static void soon_bottom(void);
static void draw_top(void)
{
	gfx_target(g_top, T.bg);
	if (U.splash >= 0) {
		splash_top(1);
		return;
	}
	if (UN.anim > 0.99f || un_screen()) { // instalando o borrando (o su resultado): solo esa pantalla (lo de debajo podría esperar a la SD)
		un_top();
		return;
	}
	if (DW.anim > 0.99f) { // descargando (sin minimizar): su pantalla
		dw_top();
		toast_draw_top();
		return;
	}
	if (U.soon) { // el navegador, próximamente
		soon_top();
		toast_draw_top();
		return;
	}
	if (br_is_open()) { // navegador: las dos pantallas
		br_top();
		toast_draw_float();
		return;
	}
	if (rv_is_open()) { // leyendo: las dos pantallas
		rv_top();
		return;
	}
	if (CLU.open) { // la nube (y lo que se abre desde ella: el visor o el reproductor)
		if (vw_cloud_open()) {
			vw_top();
			toast_draw_top();
		} else if (MU.open) {
			draw_screen_bg(TOP_W);
			draw_header();
			music_top(1);
			toast_draw_top();
		} else
			cl_top();
		return;
	}
	if (qrs_is_open()) { // escáner de QR: la cámara a pantalla completa
		qr_top();
		toast_draw_top();
		return;
	}
	if (hm_is_open()) { // el inicio por aplicaciones
		hm_top();
		if (U.ins_pend && U.ins_anim > 0.01f) { // un CIA esperando (p. ej. recién descargado): sus datos, bajo la cabecera
			float ia = ease_out_cubic(U.ins_anim);
			draw_rect(0, HDR_H, TOP_W, SCR_H - HDR_H, col_alpha(T.bg, ia));
			g_body_y = CARD_Y;
			install_top(ia);
		}
		if (DW.anim > 0.01f)
			dw_top();
		if (UN.anim > 0.01f)
			un_top();
		if (U.fade > 0) {
			draw_rect(0, 0, TOP_W, SCR_H, col_alpha(T.bg, U.fade));
			splash_top(U.fade);
		}
		return;
	}
	if (U.tab == TAB_FILES && vw_is_open()) { // visor: pantalla completa, sin cabecera
		vw_top();
		toast_draw_top();
		return;
	}
	draw_header();
	g_body_y = CARD_Y; // (sin la tira del servidor: cada aplicación, su pantalla de arriba entera)
	if (U.ins_pend)
		install_top(1);
	else if (U.app == AP_CONNECT && ox_is_open())
		ox_top();
	else if (U.app == AP_CONNECT) {
		const Xfer *xs[1];
		bool busy = visible_xfers(xs, 1) > 0;
		if (busy)
			conn_live_top();
		else if (!(U.tab == TAB_DEVICES && device_top(1)))
			conn_top();
	} else if (U.app == AP_DL)
		dl_top();
	else if (U.app == AP_MUSIC)
		ml_top();
	else if (U.app == AP_SHARE)
		sh_top();
	else if (U.app == AP_HIST)
		hi_top();
	else if (U.app == AP_READER)
		rl_top();
	else if (MU.open)
		music_top(1);
	else if (U.tab == TAB_FILES) {
		files_top(1);
		if (f_is_titles()) {
			if (!tt_selected())
				titles_space_bar();
		}
		else if (!f_trash_now())
			f_sd_bar(1);
	} else if (U.tab == TAB_SETTINGS && set_is_engine(U.page))
		settings_top(1);
	else if (U.tab == TAB_SETTINGS)
		app_idle_top(IC_GEAR, _("Ajustes"), NULL);
	else if (U.tab == TAB_DEVICES) {
		if (!device_top(1))
			app_idle_top(IC_DEVICES, _("Dispositivos"), _("Elige un dispositivo para ver su información y sus permisos."));
	} else
		activity_top();
	if (DW.anim > 0.01f)
		dw_top();
	if (UN.anim > 0.01f)
		un_top();
	toast_draw_top();
	if (U.fade > 0) {
		draw_rect(0, 0, TOP_W, SCR_H, col_alpha(T.bg, U.fade));
		splash_top(U.fade);
	}
}

// ------------------------------------------------------------ pantalla inferior
static List *cur_list(void)
{
	if (U.tab == TAB_SETTINGS && U.page > PAGE_MAIN && U.page < PAGE_N)
		return &U.list[TAB_COUNT + U.page - 1];
	return &U.list[U.tab];
}

static bool hdr_enter(void);
static void sc_show(void);   // la app Música, en SoundCloud
static void sc_toggle_like(const ScTrack *t);
static void sc_open_art(int lk, const char *id, const char *title, int mine, const char *art);
enum { SV_HOME, SV_RESULTS, SV_LIST };
enum { LK_SC, LK_ARTIST, LK_LIKES, LK_MINE, LK_NEW, LK_FOLLOWS };

static void ml_top(void);    // la app Música: su biblioteca
static void rc_open(void);   // Música: reconocer canciones
static void rv_open(const char *path, int ret_app); // Lector: abrir un documento (al cerrarlo, vuelve a ret_app)
static void rv_cfg_load(void);
static const char *rb_title(const RBook *b, char *buf, size_t n);
static void ml_bottom(void);
static void sh_bottom(void);
static void hi_bottom(void);
static void sh_prompts(void);
static void hm_launch(int i); // (↑ en lo primero de una lista: a los botones de la cabecera)
static float g_list_bar; // lo que tapa una barra al pie de la lista (la de pegar, por ejemplo): se puede bajar hasta verlo todo
static void list_update(List *l, int count, float rh)
{
	float vh = VIEW_H - g_list_bar;
	float max = count * rh + QR_PAD - vh; // al final, un poco de aire
	if (max < 0)
		max = 0;
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H) {
		l->target -= g_touch.y - g_touch.py;
		l->off = l->target;
	}
	if (U.buttons && !g_dialog.open) {
		if (g_krepeat & KEY_DOWN) l->sel++;
		if ((g_krepeat & KEY_UP) && !(l->sel == 0 && hdr_enter())) l->sel--;
		if (l->sel >= count) l->sel = count - 1;
		if (l->sel < 0) l->sel = 0;
		if (g_krepeat & (KEY_UP | KEY_DOWN)) {
			float y = l->sel * rh;
			if (y < l->target) l->target = y;
			if (y + rh > l->target + vh) l->target = y + rh - vh;
		}
	}
	l->target = clampf(l->target, 0, max);
	l->off = approach(l->off, l->target, 18);
}

// lo mismo, con cada fila en su sitio (ys: dónde empieza; encima puede llevar un título) y algo fijo arriba (band)
static void list_update_v(List *l, int count, const float *ys, float rh, float total, float band)
{
	float vh = VIEW_H - g_list_bar - band;
	float max = total + QR_PAD - vh;
	if (max < 0)
		max = 0;
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H) {
		l->target -= g_touch.y - g_touch.py;
		l->off = l->target;
	}
	if (U.buttons && !g_dialog.open) {
		if (g_krepeat & KEY_DOWN) l->sel++;
		if ((g_krepeat & KEY_UP) && !(l->sel == 0 && hdr_enter())) l->sel--;
		if (l->sel >= count) l->sel = count - 1;
		if (l->sel < 0) l->sel = 0;
		if ((g_krepeat & (KEY_UP | KEY_DOWN)) && count) {
			float y = l->sel ? ys[l->sel - 1] + rh : 0; // (con su título, si lo lleva)
			if (y < l->target) l->target = y;
			if (ys[l->sel] + rh > l->target + vh) l->target = ys[l->sel] + rh - vh;
		}
	}
	l->target = clampf(l->target, 0, max);
	l->off = approach(l->off, l->target, 18);
}

// fila: resaltado (selección con botones o al pulsar) y si se tocó
static bool row(List *l, int i, float y, float h)
{
	bool vis = y + h > VIEW_Y && y < VIEW_Y + VIEW_H;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H;
	bool press = vis && inview && touch_in(6, y, BOT_W - 12, h);
	bool focus = U.buttons && i == l->sel && !g_dialog.open;
	if (press || focus)
		draw_rrect(6, y + 1, BOT_W - 12, h - 2, 10, T.surface);
	if (focus) // con la cruceta: un contorno del color de acento, que se ve sin depender del tono del fondo
		draw_rrect_outline(6, y + 1, BOT_W - 12, h - 2, 10, 2, T.accent);
	bool t = vis && inview && !g_dialog.open && tap(6, y, BOT_W - 12, h);
	if (t)
		l->sel = i;
	return t;
}

static bool activate(List *l, int i)
{
	return U.buttons && !g_dialog.open && l->sel == i && (g_kdown & KEY_A);
}

// título de una pestaña (con «‹» si se puede volver); maxw: hasta dónde llega el texto
static void hm_show(void);
// ---- los botones de la cabecera, también con la cruceta: ↑ desde lo primero de la lista entra en ellos, ← → eligen,
// A pulsa y ↓ o B vuelven a la lista. Cada botón se apunta al dibujarse (hdr_hit), de izquierda a derecha
static struct {
	int n, prev;   // los apuntados en esta vuelta y en la anterior
	int focus;     // el elegido (-1: se está en la lista)
	int fire;      // el que se pulsó con A (se atiende al dibujarlo)
} HB = {.focus = -1, .fire = -1};

static bool hdr_hit(float x, float y, float w, float h)
{
	int i = HB.n++;
	if (HB.focus == i)
		draw_rrect_outline(x - 2, y - 2, w + 4, h + 4, fminf(w, h) / 2 + 2, 2, T.accent);
	bool f = HB.fire == i;
	if (f)
		HB.fire = -1;
	// la zona que responde al toque mide al menos 32 × 32 (el dedo tapa más que el dibujo)
	float tw = fmaxf(w, 32), th = fmaxf(h, 32), tx = x - (tw - w) / 2, ty = fmaxf(0, y - (th - h) / 2);
	return tap(tx, ty, tw, th) || f;
}

// ↑ en lo primero de una lista: a la cabecera (al botón de más a la derecha, el principal)
static bool hdr_enter(void)
{
	if (HB.prev <= 0)
		return false;
	HB.focus = HB.prev - 1;
	U.buttons = true;
	return true;
}

// al empezar a dibujar la pantalla de abajo. active: sin hojas ni diálogos encima (si no, la cabecera no mira nada)
static void hdr_frame(bool active)
{
	HB.prev = HB.n;
	HB.n = 0;
	HB.fire = -1;
	if (HB.focus >= HB.prev)
		HB.focus = HB.prev - 1;
	if (HB.focus < 0 || !active || g_dialog.open)
		return;
	if (g_touch.down) { // con el dedo, a la lista
		HB.focus = -1;
		return;
	}
	if (g_krepeat & KEY_LEFT)
		HB.focus = HB.focus > 0 ? HB.focus - 1 : 0;
	if (g_krepeat & KEY_RIGHT)
		HB.focus = HB.focus < HB.prev - 1 ? HB.focus + 1 : HB.focus;
	if (g_kdown & KEY_A)
		HB.fire = HB.focus;
	if (g_kdown & (KEY_DOWN | KEY_B))
		HB.focus = -1;
	g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
	g_krepeat &= ~(KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
}

static void tab_header_w(const char *title, bool back, float maxw)
{
	float x = 14;
	if (!back) { // en la raíz de una aplicación: al inicio (como B)
		bool hp = touch_in(0, 0, 34, VIEW_Y);
		draw_rrect(6, 5, 26, 22, 11, hp ? col_alpha(T.accent, 0.35f) : col_alpha(T.accent, 0.18f));
		for (int q = 0; q < 4; q++)
			draw_rrect(13 + (q % 2) * 6.5f, 10 + (q / 2) * 6.5f, 5, 5, 1.4f, T.accent);
		if (!g_dialog.open && hdr_hit(6, 5, 26, 22)) {
			HB.focus = -1;
			hm_show();
		}
		x = 40;
	} else {
		float pw = fminf(text_width(title, TS_TITLE), maxw) + 36;
		if (touch_in(0, 0, 170, VIEW_Y))
			draw_rrect(6, 4, pw, 24, 12, T.surface);
		else if (g_a11y.shapes) // Formas de botón: «‹ Título» se ve como un botón
			draw_rrect_outline(6, 4, pw, 24, 12, 1.5f, T.divider);
		draw_icon(IC_CHEV_LEFT, 20, 16, 14, T.accent);
		if (hdr_hit(8, 6, 24, 20) && !g_touch.up) // (con A en la cabecera: como B, atrás; el toque lo mira cada pantalla)
			g_kdown |= KEY_B, HB.focus = -1;
		x = 32;
	}
	text_draw_clip(title, x, 7, maxw, TS_TITLE, T.text);
}

static void tab_header(const char *title, bool back)
{
	tab_header_w(title, back, 190);
}

static void empty_state(IconId ic, const char *title, const char *text)
{
	float cy = VIEW_Y + VIEW_H / 2 - 26;
	draw_circle(BOT_W / 2, cy, 24, T.surface);
	draw_icon(ic, BOT_W / 2, cy, 24, T.text3);
	text_draw_center(title, BOT_W / 2, cy + 32, TS_BODY, T.text);
	wrap_center(text, BOT_W / 2, cy + 52, 260, TS_SUB, 3, T.text3);
}

// descargas de Internet: una copia de la cola (se renueva cuando cambia) y la hoja de una
static struct {
	DlItem it[DL_MAX];
	int n;
	u32 rev;
	bool open, just;
	float anim;
	int sel;
	u32 id; // de cuál es la hoja
} DS = {.rev = 0xFFFFFFFF};

static void ds_refresh(void)
{
	if (dl_rev() != DS.rev) {
		DS.rev = dl_rev();
		DS.n = dl_list(DS.it, DL_MAX);
	}
}

static const DlItem *ds_find(u32 id)
{
	for (int i = 0; i < DS.n; i++)
		if (DS.it[i].id == id)
			return &DS.it[i];
	return NULL;
}

static const char *dl_err_text(const char *e)
{
	static const struct { const char *k, *v; } E[] = {
		{"offline", N_("Sin conexión a Internet")}, {"tls", N_("No se pudo comprobar el certificado")}, {"net", N_("Error de red")},
		{"not_found", N_("No existe (404)")}, {"denied", N_("El servidor ha denegado el acceso")}, {"http", N_("Error del servidor")},
		{"no_space", N_("No hay espacio en la SD")}, {"io", N_("No se pudo escribir en la SD")}, {"no_cia", N_("Esa versión de GitHub no incluye ningún archivo .cia")},
		{"unzip", N_("No se pudo descomprimir")}, {"too_big", N_("Pesa 4 GB o más: la tarjeta SD no admite archivos tan grandes")}};
	for (size_t i = 0; i < ARRAY_LEN(E); i++)
		if (!strcmp(e, E[i].k))
			return tr(E[i].v);
	return _("No se pudo descargar");
}

// la línea de debajo del nombre: cómo va
static void dl_status(const DlItem *d, char *out, size_t n, u32 *col)
{
	char a[24], b[24], sp[24];
	*col = T.text3;
	util_fmt_size(a, sizeof a, d->done);
	util_fmt_size(b, sizeof b, d->total);
	switch (d->st) {
	case DL_RUN:
		if (d->installing && d->total) {
			*col = T.ok;
			snprintf(out, n, _("Instalando durante la descarga · %d %%"), (int)(d->done * 100 / d->total));
		} else if (d->total && d->speed) {
			util_fmt_speed(sp, sizeof sp, d->speed);
			snprintf(out, n, "%d %% · %s · %s", (int)(d->done * 100 / d->total), sp, d->host);
		} else
			snprintf(out, n, "%s · %s", a, d->host);
		break;
	case DL_QUEUED:
		if (d->tries) { // se cortó: la vuelve a intentar sola
			*col = T.warn;
			char rt[48];
			snprintf(rt, sizeof rt, _("Reintentando (%d de %d)"), d->tries, DL_RETRIES);
			snprintf(out, n, "%s · %s", rt, dl_err_text(d->err));
		} else
			snprintf(out, n, "%s · %s", _("En cola"), d->host);
		break;
	case DL_PAUSED: snprintf(out, n, d->total ? "%s · %s / %s" : "%s · %s", _("En pausa"), a, b); break;
	case DL_CANCELED: snprintf(out, n, "%s", _("Cancelada")); break;
	case DL_FAIL:
		*col = T.danger;
		snprintf(out, n, "%s", dl_err_text(d->err));
		break;
	default:
		*col = T.ok;
		if (d->installed)
			snprintf(out, n, "%s · %s", _("Instalado"), b);
		else if (d->hash[0] && d->hash_ok == 0)
			*col = T.danger, snprintf(out, n, "%s · %s", b, _("la suma de comprobación no coincide"));
		else
			snprintf(out, n, d->hash_ok == 1 ? "%s · %s · %s" : "%s · %s", b, d->hash_ok == 1 ? _("suma de comprobación correcta") : d->host, d->host);
	}
}

static bool dl_count_cb(const FsxEntry *e, void *u);
// el icono de una descarga, por su nombre (un .cia, un .3dsx, un comprimido…)
static IconId hi_icon(const char *name, const char **kind);
static IconId dl_icon(const DlItem *d)
{
	const char *n = d->name[0] ? d->name : d->url;
	const char *s = strrchr(n, '/');
	char b[256];
	snprintf(b, sizeof b, "%.*s", (int)strcspn(s ? s + 1 : n, "?#"), s ? s + 1 : n);
	if (!d->name[0] && strstr(d->url, "github.com/"))
		return IC_GAMEPAD; // (una release de GitHub: casi siempre un .cia)
	return hi_icon(b, NULL);
}

static bool dl_live(const DlItem *d) { return d->st == DL_RUN || d->st == DL_QUEUED || d->st == DL_PAUSED; }

// cómo va, en pocas palabras (para las filas de arriba)
static void dl_short(const DlItem *d, char *out, size_t n, u32 *col)
{
	char sz[24];
	*col = T.text3;
	switch (d->st) {
	case DL_RUN:
		if (d->total)
			snprintf(out, n, "%d %% · %s", (int)(d->done * 100 / d->total), d->host);
		else
			util_fmt_size(sz, sizeof sz, d->done), snprintf(out, n, "%s · %s", sz, d->host);
		break;
	case DL_QUEUED:
		if (d->tries)
			*col = T.warn, snprintf(out, n, "%s", _("Reintentando"));
		else
			snprintf(out, n, "%s · %s", _("En cola"), d->host);
		break;
	case DL_PAUSED: snprintf(out, n, "%s", _("En pausa")); break;
	case DL_CANCELED: snprintf(out, n, "%s", _("Cancelada")); break;
	case DL_FAIL: *col = T.danger, snprintf(out, n, "%s", dl_err_text(d->err)); break;
	default:
		util_fmt_size(sz, sizeof sz, d->total);
		*col = d->installed ? T.ok : T.text3;
		snprintf(out, n, "%s · %s", d->installed ? _("Instalado") : _("Descargado"), sz);
	}
}

// lo que hay en /Downloads: cuántos y cuánto ocupan (se cuenta una vez; -1, contarlo otra vez)
static void dlv_count(void)
{
	if (DLV_n >= 0)
		return;
	DLV_n = 0;
	DLV_sz = 0;
	fsx_list(DL_DIR, false, dl_count_cb, &DLV_n);
}

// el pie de arriba: lo guardado en /Downloads y las descargas de la semana
static void dl_top_foot(void)
{
	dlv_count();
	int week = 0;
	u64 now = (u64)time(NULL);
	for (int i = 0; i < V.hist_n; i++) {
		const Event *e = ev(i);
		if (e->kind == EV_FETCH && e->when + 7 * 86400 >= now)
			week++;
	}
	float fy = SCR_H - 10 - text_lineh(TS_SUB);
	const char *k = _("EN /DOWNLOADS");
	text_draw(k, 26, fy + 1.5f, TS_CAPS, T.text3);
	char f[96], sz[24];
	if (!DLV_n)
		util_strlcpy(f, _("Sin archivos"), sizeof f);
	else {
		util_fmt_size(sz, sizeof sz, DLV_sz);
		if (DLV_n == 1)
			snprintf(f, sizeof f, _("1 elemento · %s"), sz);
		else
			snprintf(f, sizeof f, _("%d elementos · %s"), DLV_n, sz);
	}
	text_draw(f, 26 + text_width(k, TS_CAPS) + 6, fy, TS_SUB, T.text2);
	if (week) {
		char w[64];
		snprintf(w, sizeof w, week == 1 ? _("1 descarga esta semana") : _("%d descargas esta semana"), week);
		text_draw_right(w, TOP_W - 26, fy, TS_SUB, T.text2);
	}
}

// una fila de las de arriba: su ficha, el nombre y, a la derecha, cómo va
static void dl_top_row(IconId ic, const char *name, const char *st, u32 sc, float y, float RH, bool first)
{
	const float X = 26, W = TOP_W - 52;
	if (!first)
		draw_rect(X + 40, y, W - 48, 1, col_alpha(T.divider, 0.7f));
	ui_tile(NULL, ic, X + 10, y + (RH - 24) / 2, 24, 1);
	float sw = fminf(text_width(st, TS_SUB), W * 0.48f);
	text_draw_clip(name, X + 44, y + RH / 2 - text_lineh(TS_BODY) / 2, W - 44 - sw - 22, TS_BODY, T.text);
	text_draw_clip(st, X + W - 12 - sw, y + RH / 2 - text_lineh(TS_SUB) / 2, sw, TS_SUB, sc);
}

// Descargas, arriba: la que se está bajando en grande (su ficha, el tanto por ciento y la barra), lo que espera
// detrás y, al pie, lo guardado. Sin nada en marcha, las últimas descargas. Aquí no hay botones: todo se hace abajo
static void dl_recent_top(void)
{
	ds_refresh();
	int cur = -1, live = 0;
	for (int i = 0; i < DS.n; i++)
		if (dl_live(&DS.it[i])) { // (la de ahora: la primera que se está bajando; si no, la primera que espera)
			live++;
			if (cur < 0 || (DS.it[i].st == DL_RUN && DS.it[cur].st != DL_RUN))
				cur = i;
		}
	const float RH = 34, X = 26, W = TOP_W - 52;
	if (cur >= 0) {
		const DlItem *d = &DS.it[cur];
		const float S = 74, x = 26, y = BODY_Y + 6, tx = x + S + 18, tw = TOP_W - 26 - tx;
		ui_tile(NULL, dl_icon(d), x, y, S, 1);
		char cap[96];
		const char *what = d->st == DL_PAUSED ? _("EN PAUSA") : d->st == DL_QUEUED ? _("EN COLA") : d->installing ? _("INSTALANDO") : _("DESCARGANDO");
		if (live > 1) {
			char more[48];
			snprintf(more, sizeof more, live == 2 ? _("1 MÁS EN COLA") : _("%d MÁS EN COLA"), live - 1);
			snprintf(cap, sizeof cap, "%s · %s", what, more);
		} else
			util_strlcpy(cap, what, sizeof cap);
		text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
		text_draw_clip(d->name[0] ? d->name : d->host, tx, y + 13, tw, 0.66f, T.text);
		float py = y + 34, f = d->total ? (float)((double)d->done / d->total) : 0;
		char big[16], rate[80] = "";
		if (d->total) {
			snprintf(big, sizeof big, "%d", (int)(f * 100));
			text_draw(big, tx, py, 1.1f, T.text);
			text_draw("%", tx + text_width(big, 1.1f) + 3, py + text_lineh(1.1f) - text_lineh(TS_BODY) - 5, TS_BODY, T.text2);
		} else {
			util_fmt_size(big, sizeof big, d->done);
			text_draw(big, tx, py + text_lineh(1.1f) - text_lineh(TS_TITLE) - 5, TS_TITLE, T.text);
		}
		if (d->st == DL_RUN && d->speed) {
			char sp[24];
			util_fmt_speed(sp, sizeof sp, d->speed);
			if (d->total > d->done) {
				u64 left = (d->total - d->done) / d->speed;
				if (left < 60)
					snprintf(rate, sizeof rate, _("%s · quedan %d s"), sp, (int)left);
				else
					snprintf(rate, sizeof rate, _("%s · quedan %d min"), sp, (int)((left + 59) / 60));
			} else
				util_strlcpy(rate, sp, sizeof rate);
		} else if (d->st != DL_RUN) {
			u32 c;
			dl_short(d, rate, sizeof rate, &c);
		}
		text_draw_right(rate, TOP_W - 26, py + text_lineh(1.1f) - text_lineh(TS_SUB) - 5, TS_SUB, T.text3);
		draw_metal_bar(tx, y + S - 4, tw, 5, f, d->st == DL_PAUSED ? 0.45f : 1);
		// a continuación: lo que espera detrás (lo más nuevo, abajo)
		float cy = BODY_Y + 96;
		int nx = 0, nxt[2];
		for (int i = 0; i < DS.n && nx < 2; i++)
			if (i != cur && dl_live(&DS.it[i]))
				nxt[nx++] = i;
		if (nx) {
			text_draw(_("A CONTINUACIÓN"), X, cy, TS_CAPS, T.text3);
			cy += 15;
			draw_shadow(X, cy + 3, W, RH * nx, 14, T.shadow);
			draw_surface(X, cy, W, RH * nx, 14, 1);
			for (int k = 0; k < nx; k++) {
				const DlItem *o = &DS.it[nxt[k]];
				char st[160];
				u32 sc;
				dl_short(o, st, sizeof st, &sc);
				dl_top_row(dl_icon(o), o->name[0] ? o->name : o->host, st, sc, cy + k * RH, RH, !k);
			}
		}
		dl_top_foot();
		return;
	}
	// sin nada en marcha: las últimas (las de la cola o, si está vacía, las del historial de la consola)
	IconId ic[4];
	char nm[4][128], st[4][96];
	u32 sc[4];
	int ne = 0;
	for (int k = DS.n - 1; k >= 0 && ne < 4; k--, ne++) {
		const DlItem *d = &DS.it[k];
		ic[ne] = dl_icon(d);
		util_strlcpy(nm[ne], d->name[0] ? d->name : d->host, sizeof nm[0]);
		dl_short(d, st[ne], sizeof st[0], &sc[ne]);
	}
	const Event *evs[4];
	int nev = 0;
	for (int i = 0; i < V.hist_n && !DS.n && nev < 4; i++) {
		const Event *e = ev(i);
		if (e->kind != EV_FETCH && e->kind != EV_INSTALL)
			continue;
		bool dup = false; // (una descarga instalada deja dos: se enseña una)
		for (int k = 0; k < nev && !dup; k++)
			dup = !strcmp(evs[k]->name, e->name) && (evs[k]->when > e->when ? evs[k]->when - e->when : e->when - evs[k]->when) < 600;
		if (dup)
			continue;
		evs[nev++] = e;
		bool inst = e->kind == EV_INSTALL;
		for (int j = 0; j < V.hist_n && !inst; j++) { // ¿se instaló también?
			const Event *o = ev(j);
			inst = o->kind == EV_INSTALL && !strcmp(o->name, e->name);
		}
		char sz[24], when[24];
		util_fmt_size(sz, sizeof sz, e->size);
		util_fmt_when(when, sizeof when, e->when);
		ic[ne] = hi_icon(e->name, NULL);
		util_strlcpy(nm[ne], e->name, sizeof nm[0]);
		snprintf(st[ne], sizeof st[0], "%s · %s", inst ? _("Instalado") : sz, when);
		sc[ne++] = inst ? T.ok : T.text3;
	}
	if (!ne) {
		app_idle_top(IC_DOWNLOAD, _("Sin descargas recientes"), _("Los archivos CIA se instalan durante la descarga. Los archivos descargados se guardan en /Downloads."));
		return;
	}
	float cy = BODY_Y + 10;
	text_draw(_("ÚLTIMAS DESCARGAS"), X, cy, TS_CAPS, T.text3);
	cy += 15;
	draw_shadow(X, cy + 3, W, RH * ne, 14, T.shadow);
	draw_surface(X, cy, W, RH * ne, 14, 1);
	for (int k = 0; k < ne; k++)
		dl_top_row(ic[k], nm[k], st[k], sc[k], cy + k * RH, RH, !k);
	dl_top_foot();
}

// ------------------------------------------------------------ nube (OneDrive)
static int sheet_list(bool *open, bool *just, float *anim, int *sel, const char *title, const IconId *ic, const char *const *lab,
                      const u32 *col, int n);
static int segmented(float x, float y, float w, float h, const char *const *opts, int n, int cur, bool focus);

static void cl_open(void)
{
	CLU.open = true;
	CLU.enter = 0, CLU.push = 1, CLU.hl_for = -1, CLU.top_id[0] = 0; // (entra desde la derecha)
	if (!CLU.it)
		CLU.it = malloc(sizeof(CloudItem) * 400);
	cloud_get(&CLU.info);
	if (CLU.info.st == CLS_ON && !cloud_depth())
		cloud_list("", "OneDrive");
	CLU.rev = (u32)-1;
}

static void cl_refresh(void)
{
	CloudInfo ci;
	cloud_get(&ci);
	if (ci.rev != CLU.rev && CLU.it) {
		CLU.rev = ci.rev;
		CLU.info = ci;
		CLU.n = cloud_items(CLU.it, 400, &CLU.loading);
		if (CLU.l.sel >= CLU.n)
			CLU.l.sel = CLU.n ? CLU.n - 1 : 0;
	}
}

static const char *cl_err_text(const char *e)
{
	if (!strcmp(e, "offline"))
		return _("No se pudo conectar con Microsoft. Comprueba el Wi-Fi.");
	if (!strcmp(e, "expired"))
		return _("El código caducó. Vuelve a pulsar «Conectar».");
	if (!strcmp(e, "declined"))
		return _("Se denegó el permiso desde el móvil.");
	if (!strcmp(e, "revoked"))
		return _("El permiso se retiró desde la cuenta de Microsoft. Vuelve a conectar.");
	if (!strcmp(e, "upload"))
		return _("No se pudo subir el archivo.");
	if (!strcmp(e, "download"))
		return _("No se pudo empezar la descarga.");
	if (!strcmp(e, "delete"))
		return _("No se pudo eliminar.");
	if (!strcmp(e, "full"))
		return _("Hay demasiadas operaciones en cola. Espera a que terminen e inténtalo de nuevo.");
	if (!strcmp(e, "backup"))
		return _("La última copia no terminó. Se volverá a intentar.");
	return _("Microsoft no respondió como se esperaba. Inténtalo de nuevo.");
}

static const char *cl_parent(void) // la carpeta que se ve, para subir, crear o pegar ("root": la raíz)
{
	const char *id = cloud_folder_id();
	return id[0] ? id : "root";
}

static void qrs_open(void);

// Conectar: el inicio y sus secciones (Actividad · Dispositivos), también con L y R
static int segmented(float x, float y, float w, float h, const char *const *opts, int n, int cur, bool focus);
static float f_hpill(float rx, const char *t, IconId ic, bool has_ic, u32 fg, u32 bg, bool *hit);
static void ox_open(void);
static void conn_header(void)
{
	tab_header_w("", false, 0);
	bool ot; // a la derecha, con el logo de la app: abrir otra 3DS
	f_hpill(BOT_W - 8, NULL, IC_3DS, true, T.text, 0, &ot);
	if (ot)
		ox_open();
	const char *opts[2] = {_("Actividad"), _("Dispositivos")};
	int cur = U.tab == TAB_DEVICES;
	const float w = 168, x = (BOT_W - w) / 2, y = 5, h = 22, sw = w / 2;
	draw_rrect(x, y, w, h, h / 2, T.dark ? T.surface2 : col_hex(0xE5E5EA));
	for (int k = 0; k < 2; k++) {
		float sx = x + k * sw;
		if (k == cur) { // el elegido, levantado (como el control segmentado de iOS)
			draw_shadow(sx + 2, y + 3, sw - 4, h - 4, 9, col_alpha(T.shadow, 0.6f));
			draw_rrect_vgrad(sx + 2, y + 2, sw - 4, h - 4, 9, T.dark ? col_hex(0x48484A) : col_hex(0xFFFFFF), T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF));
		} else if (touch_in(sx, y, sw, h))
			draw_rrect(sx + 2, y + 2, sw - 4, h - 4, 9, col_alpha(T.text, 0.06f));
		text_draw_center_clip(opts[k], sx + sw / 2, y + (h - text_lineh(TS_SUB)) / 2, sw - 6, TS_SUB, k == cur ? T.text : T.text2);
		if (!g_dialog.open && hdr_hit(sx, y, sw, h))
			U.tab = k ? TAB_DEVICES : TAB_ACTIVITY;
	}
}

static void dl_badge(float cx, float cy, bool ok);
static bool lb_btn(float x, float y, float w, float h, const char *glyph, const char *label, u32 fg, u32 bg);
// en la esquina de la ficha: ↓ lo que llega, ↑ lo que sale, + un dispositivo nuevo
static void conn_badge(float cx, float cy, IconId ic)
{
	draw_circle(cx, cy, 7.5f, T.bg);
	draw_circle(cx, cy, 6, T.fill);
	draw_icon(ic, cx, cy, 7, T.on_fill);
}

// Conectar → Actividad: lo que está en marcha arriba y, debajo, lo de cada día (HOY, AYER…), cada grupo en su tarjeta
static void conn_activity(void)
{
	if ((g_kdown & KEY_B) && !g_dialog.open) { // en la raíz de la aplicación: al inicio
		hm_show();
		return;
	}
	conn_header();
	if (V.hist_n) { // borrar la actividad: arriba a la derecha, junto al botón de la otra consola (también con Y)
		float cx = BOT_W - 8 - 26 - 6 - 13, cy = 16;
		bool p = touch_in(cx - 14, cy - 14, 28, 28);
		draw_circle(cx, cy, 12, p ? col_alpha(T.danger, 0.30f) : col_alpha(T.danger, 0.14f));
		draw_icon(IC_TRASH, cx, cy, 13, T.danger);
		if (!g_dialog.open && (hdr_hit(cx - 13, cy - 13, 26, 26) || (g_kdown & KEY_Y)))
			dialog_open(DLG_CLEAR, _("¿Borrar el historial?"), _("Se borrará la lista de actividad. Tus archivos no se modifican."), _("Borrar"), true);
	}
	const Xfer *xs[MAX_XFERS], *lv[MAX_XFERS];
	int nx0 = visible_xfers(xs, MAX_XFERS), nx = 0;
	for (int i = 0; i < nx0; i++)
		if (xs[i]->st == XS_RUNNING || xs[i]->st == XS_PAUSED)
			lv[nx++] = xs[i];
	int n = nx + V.hist_n;
	List *l = cur_list();
	if (!n) {
		l->sel = 0;
		empty_state(IC_CLOUD, _("Sin actividad reciente"), _("Aquí aparecerá lo que envíes, recibas, descargues o instales. Para conectar el móvil o el PC, escanea el código QR de la pantalla superior."));
		return;
	}
	// los grupos: 0 en curso, 1 hoy, 2 ayer, 3 esta semana, 4 antes
	const float RH = 36, LRH = 44, CAP = 18, GAP = 8, CX = 12, CW = BOT_W - 24;
	static float ry[MAX_XFERS + MAX_HISTORY], rh[MAX_XFERS + MAX_HISTORY];
	static signed char rg[MAX_XFERS + MAX_HISTORY];
	long today = (long)(time(NULL) / 86400);
	float cur = 4;
	for (int r = 0; r < n; r++) {
		int g = 0;
		if (r >= nx) {
			long d = today - (long)(ev(r - nx)->when / 86400);
			g = d <= 0 ? 1 : d == 1 ? 2 : d < 7 ? 3 : 4;
		}
		rg[r] = (signed char)g;
		rh[r] = g ? RH : LRH;
		if (!r || g != rg[r - 1])
			cur += (r ? GAP : 0) + CAP;
		ry[r] = cur, cur += rh[r];
	}
	float vh = VIEW_H - g_list_bar, max = fmaxf(0, cur + 8 + QR_PAD - vh);
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H) {
		l->target -= g_touch.y - g_touch.py;
		l->off = l->target;
	}
	if (l->sel >= n)
		l->sel = n - 1;
	if (U.buttons && !g_dialog.open) { // con la cruceta se recorre la lista (y se lee lo que no cabe)
		if (g_krepeat & KEY_DOWN)
			l->sel = l->sel + 1 < n ? l->sel + 1 : l->sel;
		if ((g_krepeat & KEY_UP) && !(l->sel == 0 && hdr_enter()))
			l->sel = l->sel > 0 ? l->sel - 1 : 0;
		if (g_krepeat & (KEY_UP | KEY_DOWN)) {
			bool first = !l->sel || rg[l->sel] != rg[l->sel - 1];
			float top = ry[l->sel] - (first ? CAP : 0) - 4;
			if (top < l->target)
				l->target = top;
			if (ry[l->sel] + rh[l->sel] + 4 > l->target + vh)
				l->target = ry[l->sel] + rh[l->sel] + 4 - vh;
		}
	}
	l->target = clampf(l->target, 0, max);
	l->off = approach(l->off, l->target, 18);
	const char *gn[5] = {_("EN CURSO"), _("HOY"), _("AYER"), _("ESTA SEMANA"), _("ANTES")};
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	for (int r = 0; r < n; r++) {
		float y = VIEW_Y + ry[r] - l->off, h = rh[r];
		bool first = !r || rg[r] != rg[r - 1];
		if (first) {
			int last = r;
			while (last + 1 < n && rg[last + 1] == rg[r])
				last++;
			float gh = ry[last] + rh[last] - ry[r];
			if (y + gh >= VIEW_Y && y - CAP <= VIEW_Y + VIEW_H) {
				text_draw(gn[(int)rg[r]], CX + 12, y - CAP + 2, TS_CAPS, T.text3);
				draw_shadow(CX, y + 3, CW, gh, 14, T.shadow);
				draw_surface(CX, y, CW, gh, 14, 1);
			}
		}
		if (y + h < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		bool focus = U.buttons && r == l->sel && !g_dialog.open;
		if (focus) {
			draw_rrect(CX + 3, y + 3, CW - 6, h - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
			draw_rrect_outline(CX + 3, y + 3, CW - 6, h - 6, 11, 1.5f, T.accent);
		} else if (!first && !(U.buttons && r - 1 == l->sel))
			draw_rect(56, y, CX + CW - 56, 1, col_alpha(T.divider, 0.7f));
		g_clip_ell = !focus; // solo la marcada se desplaza si no cabe
		if (r < nx) { // en marcha: su ficha, cuánto lleva y la barra
			const Xfer *x = lv[r];
			const char *hd;
			u32 col;
			IconId ic;
			xfer_head(x, &hd, &col, &ic);
			ui_tile(NULL, hi_icon(x->name, NULL), CX + 10, y + 8, 28, 1);
			if (x->kind == XF_UPLOAD || x->kind == XF_DOWNLOAD)
				conn_badge(CX + 36, y + 34, x->kind == XF_UPLOAD ? IC_DOWN : IC_UP);
			float f = x->total ? (float)((double)x->done / x->total) : 0;
			char pc[16], sub[128];
			snprintf(pc, sizeof pc, "%d %%", (int)(f * 100));
			float pw = text_width(pc, TS_BODY);
			text_draw_clip(x->name, 58, y + 5, CX + CW - 24 - 58 - pw - 8, TS_BODY, T.text);
			text_draw_right(pc, CX + CW - 12, y + 5, TS_BODY, T.text2);
			draw_metal_bar(58, y + 23, CX + CW - 12 - 58, 4, f, x->st == XS_PAUSED ? 0.45f : 1);
			if (x->st == XS_RUNNING && x->speed > 0) {
				char sp[24];
				util_fmt_speed(sp, sizeof sp, x->speed);
				snprintf(sub, sizeof sub, x->device[0] ? "%s · %s · %s" : "%s · %s", hd, sp, x->device);
			} else
				snprintf(sub, sizeof sub, x->device[0] ? "%s · %s" : "%s", hd, x->device);
			text_draw_clip(sub, 58, y + 29, CX + CW - 12 - 58, TS_SUB, T.text3);
			continue;
		}
		const Event *e = ev(r - nx);
		char title[128], sub[140], when[48];
		IconId ic = IC_INFO;
		u32 col = T.accent;
		ev_info(e, title, sizeof title, sub, sizeof sub, &ic, &col);
		// la ficha: la del archivo (por su tipo) o, si no va de un archivo, la de lo que pasó
		bool file = e->kind != EV_PAIRED && e->kind != EV_REVOKED && e->kind != EV_PIN_LOCK && e->kind != EV_MKDIR;
		IconId tic = e->kind == EV_PAIRED || e->kind == EV_REVOKED ? IC_DEVICES : file ? hi_icon(e->name, NULL) : ic;
		ui_tile(NULL, tic, CX + 10, y + (RH - 26) / 2, 26, 1);
		if (e->kind == EV_UPLOAD)
			conn_badge(CX + 34, y + RH / 2 + 11, IC_DOWN);
		else if (e->kind == EV_DOWNLOAD)
			conn_badge(CX + 34, y + RH / 2 + 11, IC_UP);
		else if (e->kind == EV_PAIRED)
			conn_badge(CX + 34, y + RH / 2 + 11, IC_PLUS);
		else if (e->kind == EV_UPLOAD_FAIL)
			dl_badge(CX + 34, y + RH / 2 + 11, false);
		if (rg[r] <= 2) {
			time_t ts = (time_t)e->when;
			struct tm tm;
			gmtime_r(&ts, &tm);
			snprintf(when, sizeof when, "%02d:%02d", tm.tm_hour, tm.tm_min);
		} else
			util_fmt_when(when, sizeof when, e->when);
		float ww = text_width(when, TS_SUB);
		text_draw_clip(title, 56, y + 4, CX + CW - 12 - 56 - ww - 8, TS_BODY, T.text);
		text_draw_right(when, CX + CW - 12, y + 5, TS_SUB, T.text3);
		text_draw_clip(sub, 56, y + 19, CX + CW - 12 - 56, TS_SUB, col == T.danger ? T.danger : T.text3);
	}
	gfx_clip_off();
	g_clip_ell = false;
}

static void tab_activity(void)
{
	if (U.app == AP_CONNECT) {
		conn_activity();
		return;
	}
	if ((g_kdown & KEY_B) && !g_dialog.open) { // en la raíz de la aplicación: al inicio
		hm_show();
		return;
	}
	List *l = cur_list();
	if (U.app == AP_CONNECT)
		conn_header();
	else
		tab_header(_("Actividad"), false);
	float hx = BOT_W - 14;
	if (V.hist_n) {
		// borrar el historial: siempre a mano, arriba a la derecha (también con Y)
		float cx = BOT_W - 24, cy = 16;
		bool p = touch_in(cx - 14, cy - 14, 28, 28);
		draw_circle(cx, cy, 12, p ? col_alpha(T.danger, 0.35f) : T.surface);
		draw_icon(IC_TRASH, cx, cy, 14, T.danger);
		if (!g_dialog.open && (hdr_hit(cx - 13, cy - 13, 26, 26) || (g_kdown & KEY_Y)))
			dialog_open(DLG_CLEAR, _("¿Borrar el historial?"), _("Se borrará la lista de actividad. Tus archivos no se modifican."),
			            _("Borrar"), true);
		hx = cx - 20;
	}
	if ((V.stat_up || V.stat_down) && U.app != AP_CONNECT) { // (en Conectar, ahí van sus secciones)
		char a[24], b[24];
		util_fmt_size(a, sizeof a, V.stat_up);
		util_fmt_size(b, sizeof b, V.stat_down);
		float x = hx - text_width(b, TS_SUB);
		// enviado (↑) a la derecha y recibido (↓) a su izquierda, con los colores del historial
		text_draw(b, x, 11, TS_SUB, T.text3);
		draw_icon(IC_UPLOAD, x - 9, 16, 12, T.accent);
		x -= 26 + text_width(a, TS_SUB);
		text_draw(a, x, 11, TS_SUB, T.text3);
		draw_icon(IC_DOWNLOAD, x - 9, 16, 12, T.ok);
	}
	int n = V.hist_n;
	const float RH = 40;
	ds_refresh();
	int nd = DS.n; // las descargas, arriba (la más reciente primero)
	enum { NA = 0 }; // descargar y escanear van en el botón central
	int rows = NA + n + nd;
	list_update(l, rows, RH);
	if (!rows) {
		empty_state(IC_CLOUD, _("Sin actividad reciente"), _("Aquí aparecerá lo que envíes, recibas, descargues o instales. Para conectar el móvil o el PC, escanea el código QR de la pantalla superior."));
		return;
	}
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	for (int r = 0; r < rows; r++) {
		float y = VIEW_Y + r * RH - l->off;
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		g_clip_ell = l->sel != r; // solo la marcada se desplaza si no cabe
		int i = r - NA;
		if (i < nd) {
			const DlItem *d = &DS.it[nd - 1 - i];
			bool t = row(l, r, y, RH);
			if (t || activate(l, r)) {
				DS.id = d->id;
				DS.open = DS.just = true, DS.sel = 0;
			}
			u32 sc;
			char st[160];
			dl_status(d, st, sizeof st, &sc);
			row_icon(28, y + RH / 2, IC_GLOBE, d->st == DL_FAIL ? T.danger : d->st == DL_DONE ? T.ok : T.accent);
			text_draw_clip(d->name[0] ? d->name : d->host, 50, y + 5, BOT_W - 64, TS_BODY, T.text);
			text_draw_clip(st, 50, y + 22, BOT_W - 64, TS_SUB, sc);
			if ((d->st == DL_RUN || d->st == DL_PAUSED) && d->total) {
				float w = BOT_W - 64 - 50;
				draw_rrect(50, y + RH - 5, w, 3, 1.5f, T.surface2);
				draw_rrect(50, y + RH - 5, fmaxf(3, w * (float)((double)d->done / d->total)), 3, 1.5f, d->st == DL_RUN ? T.accent : T.text3);
			}
			continue;
		}
		row(l, r, y, RH);
		const Event *e = ev(i - nd);
		char title[128], sub[140], when[24];
		IconId ic = IC_INFO;
		u32 col = T.accent;
		ev_info(e, title, sizeof title, sub, sizeof sub, &ic, &col);
		util_fmt_when(when, sizeof when, e->when);
		row_icon(28, y + RH / 2, ic, col);
		float ww = text_width(when, TS_SUB);
		text_draw_clip(title, 50, y + 5, BOT_W - 64 - ww - 8, TS_BODY, T.text);
		text_draw_right(when, BOT_W - 14, y + 7, TS_SUB, T.text3);
		text_draw_clip(sub, 50, y + 22, BOT_W - 64, TS_SUB, T.text3);
	}
	gfx_clip_off();
	g_clip_ell = false;
}

static void ask_revoke(int d)
{
	char msg[200];
	snprintf(msg, sizeof msg, _("%s tendrá que volver a escanear el QR o escribir el PIN."), V.dev[d].name);
	U.dlg_arg = d;
	dialog_open(DLG_REVOKE, _("¿Desvincular este dispositivo?"), msg, _("Desvincular"), true);
}

static int sheet_list(bool *open, bool *just, float *anim, int *sel, const char *title, const IconId *ic, const char *const *lab,
                      const u32 *col, int n);

// opciones de un dispositivo: renombrarlo o desvincularlo
static struct {
	bool open, just;
	float anim;
	int sel, dev;
} DVS;

static void dvs_draw(void)
{
	const Device *d = DVS.dev >= 0 && DVS.dev < MAX_DEVICES && V.dev[DVS.dev].used ? &V.dev[DVS.dev] : NULL;
	if (!d && DVS.open)
		DVS.open = false;
	static const IconId ic[2] = {IC_PEN, IC_LOGOUT};
	const char *lab[2] = {_("Cambiar el nombre"), _("Desvincular")};
	const u32 col[2] = {T.text, T.danger};
	int r = sheet_list(&DVS.open, &DVS.just, &DVS.anim, &DVS.sel, d ? d->name : "", ic, lab, col, 2);
	if (r == 0)
		U.want_rename = DVS.dev;
	else if (r == 1)
		ask_revoke(DVS.dev);
}

// Conectar → Dispositivos: los conectados ahora y, debajo, los demás vinculados. Tocar uno lo elige (arriba se ve su
// ficha) y tocar el elegido abre sus opciones; al pie, Opciones y Desvincular
static void conn_devices(void)
{
	if ((g_kdown & KEY_B) && !g_dialog.open && !DVS.open) { // en la raíz de la aplicación: al inicio
		hm_show();
		return;
	}
	conn_header();
	List *l = cur_list();
	int idx[MAX_DEVICES];
	int n = device_order(idx); // (los conectados primero)
	if (!n) {
		empty_state(IC_DEVICES, _("Sin dispositivos"), _("Escanea el código QR de la pantalla superior para vincular tu móvil."));
		return;
	}
	int cur = -1;
	for (int i = 0; i < n; i++)
		if (!strcmp(U.dev_tok, V.dev[idx[i]].token))
			cur = i;
	if (cur < 0)
		cur = 0, util_strlcpy(U.dev_tok, V.dev[idx[0]].token, sizeof U.dev_tok);
	const float RH = 40, CAP = 18, GAP = 8, CX = 12, CW = BOT_W - 24, Y0 = VIEW_Y, BY = SCR_H - 46, vh = BY - 6 - Y0;
	float ry[MAX_DEVICES];
	signed char rg[MAX_DEVICES];
	float cy = 4;
	for (int r = 0; r < n; r++) {
		rg[r] = dev_online(&V.dev[idx[r]]) ? 0 : 1;
		if (!r || rg[r] != rg[r - 1])
			cy += (r ? GAP : 0) + CAP;
		ry[r] = cy, cy += RH;
	}
	float max = fmaxf(0, cy + 8 - vh);
	bool keys = U.buttons && !g_dialog.open && !DVS.open;
	if (g_touch.held && g_touch.drag && g_touch.sy >= Y0 && g_touch.sy < BY) {
		l->target -= g_touch.y - g_touch.py;
		l->off = l->target;
	}
	if (keys) {
		int was = cur;
		if (g_krepeat & KEY_DOWN)
			cur = cur + 1 < n ? cur + 1 : cur;
		if ((g_krepeat & KEY_UP) && !(cur == 0 && hdr_enter()))
			cur = cur > 0 ? cur - 1 : 0;
		if (cur != was) {
			util_strlcpy(U.dev_tok, V.dev[idx[cur]].token, sizeof U.dev_tok);
			bool first = !cur || rg[cur] != rg[cur - 1];
			float top = ry[cur] - (first ? CAP : 0) - 4;
			if (top < l->target)
				l->target = top;
			if (ry[cur] + RH + 4 > l->target + vh)
				l->target = ry[cur] + RH + 4 - vh;
		}
	}
	l->sel = cur;
	l->target = clampf(l->target, 0, max);
	l->off = approach(l->off, l->target, 18);
	const char *gn[2] = {_("CONECTADOS AHORA"), _("VINCULADOS")};
	gfx_clip(0, Y0, BOT_W, BY - Y0);
	bool inview = g_touch.sy >= Y0 && g_touch.sy < BY && !g_dialog.open && !DVS.open;
	bool opts = false;
	for (int r = 0; r < n; r++) {
		float y = Y0 + ry[r] - l->off;
		bool first = !r || rg[r] != rg[r - 1];
		if (first) {
			int last = r;
			while (last + 1 < n && rg[last + 1] == rg[r])
				last++;
			float h = ry[last] + RH - ry[r];
			if (y + h >= Y0 && y - CAP <= BY) {
				text_draw(gn[(int)rg[r]], CX + 12, y - CAP + 2, TS_CAPS, T.text3);
				draw_shadow(CX, y + 3, CW, h, 14, T.shadow);
				draw_surface(CX, y, CW, h, 14, 1);
			}
		}
		if (y + RH < Y0 || y > BY)
			continue;
		const Device *d = &V.dev[idx[r]];
		bool on = rg[r] == 0, sel = r == cur, press = inview && touch_in(CX, y, CW, RH);
		if (press || sel)
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (sel)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 1.5f, U.buttons ? T.accent : col_alpha(T.text, 0.25f));
		if (!first && !sel && !press && r - 1 != cur)
			draw_rect(58, y, CX + CW - 58, 1, col_alpha(T.divider, 0.7f));
		ui_tile(NULL, dev_icon(d), CX + 10, y + 6, 28, 1);
		if (on) {
			draw_circle(CX + 35, y + 31, 6, T.bg);
			draw_circle(CX + 35, y + 31, 4, T.ok);
		}
		char sub[128], when[24];
		if (on && d->kind == 3) { // otra 3DS dentro de esta (desde su Conectar): qué hace
			util_strlcpy(sub, _("Explorando tu tarjeta SD"), sizeof sub);
			for (int k = 0; k < MAX_XFERS; k++) {
				const Xfer *x = &V.xfers[k];
				if (x->st == XS_RUNNING && (x->kind == XF_DOWNLOAD || x->kind == XF_UPLOAD) && !strcmp(x->device, d->name)) {
					char w[96];
					snprintf(w, sizeof w, x->kind == XF_DOWNLOAD ? _("Descargando %s") : _("Enviándote %s"), x->name);
					util_strlcpy(sub + strlen(sub), " · ", sizeof sub - strlen(sub));
					util_strlcpy(sub + strlen(sub), w, sizeof sub - strlen(sub));
					break;
				}
			}
		} else if (on)
			snprintf(sub, sizeof sub, d->ip[0] ? "%s · %s" : "%s", _("Conectado"), d->ip);
		else if (d->last_seen) {
			util_fmt_when(when, sizeof when, d->last_seen);
			snprintf(sub, sizeof sub, _("Última conexión: %s"), when);
		} else
			util_strlcpy(sub, _("Desconectado"), sizeof sub);
		g_clip_ell = !sel;
		text_draw_clip(d->name, 58, y + 5, CX + CW - 26 - 58, TS_BODY, T.text);
		g_clip_ell = false;
		text_draw_clip(sub, 58, y + 21, CX + CW - 26 - 58, TS_SUB, on ? T.ok : T.text3);
		draw_icon(IC_CHEV_RIGHT, CX + CW - 14, y + RH / 2, 11, T.text3);
		if (inview && tap(CX, y, CW, RH)) { // tocar elige; tocar el elegido, sus opciones
			if (sel)
				opts = true;
			else
				cur = r, util_strlcpy(U.dev_tok, d->token, sizeof U.dev_tok);
		}
	}
	gfx_clip_off();
	// al pie: Opciones (cambiar el nombre o desvincular) y Desvincular directamente
	draw_grad_v(0, BY - 16, BOT_W, 16, col_alpha(T.bg, 0), T.bg);
	draw_rect(0, BY, BOT_W, SCR_H - BY, T.bg);
	draw_rect(0, BY - 1, BOT_W, 1, col_alpha(T.divider, 0.8f));
	const float bw = (BOT_W - 32 - 10) / 2;
	bool rev = false;
	if (lb_btn(16, BY + 4, bw, 36, GLYPH_A, _("Opciones"), T.on_fill, T.fill) && !DVS.open)
		opts = true;
	if (lb_btn(16 + bw + 10, BY + 4, bw, 36, GLYPH_X, _("Desvincular"), T.danger, T.surface2) && !DVS.open)
		rev = true;
	if (keys) {
		opts |= (g_kdown & (KEY_A | KEY_Y)) != 0;
		rev |= (g_kdown & KEY_X) != 0;
		g_kdown &= ~(KEY_A | KEY_X | KEY_Y);
	}
	if (opts) {
		DVS.dev = idx[cur];
		DVS.open = DVS.just = true, DVS.sel = 0;
	} else if (rev)
		ask_revoke(idx[cur]);
}

static void tab_devices(void)
{
	if (U.app == AP_CONNECT) {
		conn_devices();
		return;
	}
	if ((g_kdown & KEY_B) && !g_dialog.open) { // en la raíz de la aplicación: al inicio
		hm_show();
		return;
	}
	List *l = cur_list();
	int idx[MAX_DEVICES];
	int n = device_order(idx);
	if (U.app == AP_CONNECT)
		conn_header();
	else
		tab_header(_("Dispositivos"), false);
	if (n) {
		char r[48];
		int on = online_count();
		snprintf(r, sizeof r, on == 1 ? _("%d conectado") : _("%d conectados"), on);
		text_draw_right(r, BOT_W - 14, 11, TS_SUB, on ? T.ok : T.text3);
	}
	const float RH = 44;
	list_update(l, n, RH);
	if (!n) {
		empty_state(IC_DEVICES, _("Sin dispositivos"), _("Escanea el código QR de la pantalla superior para vincular tu móvil."));
		return;
	}
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	for (int i = 0; i < n; i++) {
		float y = VIEW_Y + i * RH - l->off;
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const Device *d = &V.dev[idx[i]];
		bool on = dev_online(d);
		g_clip_ell = !(l->sel == i || !strcmp(U.dev_tok, d->token)); // solo la marcada se desplaza si no cabe
		// el marcado lleva ⋮ (sus opciones); tocar otro lo marca y tocar el marcado abre sus opciones
		bool selected = !strcmp(U.dev_tok, d->token);
		float mx = BOT_W - 30;
		bool vis = g_touch.sy >= VIEW_Y && !g_dialog.open;
		bool mt = selected && vis && tap(mx - 4, y, 34, RH);
		bool rt = !mt && row(l, i, y, RH);
		if (!U.buttons && selected)
			draw_rrect(6, y + 1, BOT_W - 12, RH - 2, 10, T.surface);
		draw_circle(28, y + RH / 2, 14, on ? col_alpha(T.ok, 0.16f) : T.surface2);
		draw_icon(dev_icon(d), 28, y + RH / 2, 16, on ? T.ok : T.text3);
		if (on) {
			draw_circle(39, y + RH / 2 + 10, 4.5f, T.bg);
			draw_circle(39, y + RH / 2 + 10, 3, T.ok);
		}
		float tw = (selected ? mx - 14 : BOT_W - 14) - 52;
		text_draw_clip(d->name, 52, y + 7, tw, TS_BODY, T.text);
		char sub[128], when[24];
		if (on)
			util_strlcpy(sub, _("Conectado"), sizeof sub);
		else {
			util_fmt_when(when, sizeof when, d->last_seen);
			snprintf(sub, sizeof sub, _("Última conexión: %s"), when);
		}
		text_draw_clip(sub, 52, y + 24, tw, TS_SUB, on ? T.ok : T.text3);
		if (selected) {
			draw_circle(mx + 12, y + RH / 2, 11, touch_in(mx - 4, y, 34, RH) ? T.surface2 : col_alpha(T.accent, 0.3f));
			draw_icon(IC_DOTS, mx + 12, y + RH / 2, 14, T.accent);
		}
		bool mine = U.buttons && !g_dialog.open && l->sel == i;
		if (mt || (rt && selected) || (mine && (g_kdown & KEY_Y))) {
			DVS.dev = idx[i];
			DVS.open = DVS.just = true, DVS.sel = 0;
		} else if (mine && (g_kdown & KEY_X))
			ask_revoke(idx[i]);
		if (rt || mine)
			util_strlcpy(U.dev_tok, d->token, sizeof U.dev_tok);
	}
	gfx_clip_off();
	g_clip_ell = false;
}

// ------------------------------------------------------------ explorador (pestaña Archivos)
#define F_MAX 2000
typedef struct {
	char name[128];
	bool dir, sys;
	u8 color;
	u8 grp; // grupo al agrupar (por tipo, fecha o tamaño)
	u32 tid; // en la papelera: su número
	u16 sdir; // en la búsqueda: su carpeta (SR.dirs)
	u64 size, mtime;
} FEnt;
enum { FV_CHIPS, FV_ITEM, FV_SYSHDR, FV_GROUP, FV_TRASH, FV_FILTER, FV_CAPS };
typedef struct {
	u8 kind;
	short idx;   // elemento de F.e; en las cabeceras, el grupo o cuántos hay
	float y, h;
	float x, w;  // en la vista de iconos, cada casilla de la fila
	short n;     // cabecera de grupo: cuántos tiene
} FView;
enum { CH_HOME, CH_SHOTS, CH_PHOTOS, CH_CIAS, CH_HB, CH_SAVES, CH_TITLES, CH_COUNT };
#define CH_SHOWN CH_SAVES /* (fuera de los accesos rápidos: las partidas se gestionan con Checkpoint y los títulos son su propia aplicación) */
static const char *const CHIP_PATH[CH_COUNT] = {"/", "/luma/screenshots", "/DCIM", "/cias", "/3ds", "@saves", "@titles"};
static const char *const SAVE_DIRS[3] = {"/3ds/Checkpoint/saves", "/JKSV/Saves", "/JKSV"};

static struct {
	char path[512];
	FEnt *e;
	int n;
	bool err, truncated;
	FView v[F_MAX + 24];
	u32 gclosed;       // grupos plegados (se despliegan al cambiar de carpeta)
	bool chips_on;     // accesos rápidos a la vista fuera de la raíz (se sacan tirando hacia abajo)
	bool trash;        // se está viendo la papelera (F.path = "@trash")
	bool search;       // se ven los resultados de una búsqueda (F.path = "@search")
	bool titles;       // los títulos instalados (F.path = "@titles"); FEnt.tid es su posición en TI
	char ret_from[512], ret_to[512]; // una categoría abierta (ret_from) y desde dónde: atrás vuelve ahí
	float pull;        // cuánto se está tirando hacia abajo estando arriba del todo
	int nv;
	float off, target, total;
	int sel, chip;
	bool sys_open;
	bool missing;      // la carpeta no existe (acceso rápido): se ofrece crearla
	bool nosaves;      // «Partidas» sin copias de Checkpoint ni JKSM
	bool need_reload;  // algo cambió en la SD (web, copias…): se vuelve a leer
	int info_for;      // de qué elemento es la información de arriba
	InsReq *cia;       // datos del CIA elegido (si lo es)
	bool cia_ok;
	Texture cia_icon;
	Texture thumb;     // foto elegida, en pequeño
	int iw, ih;        // su tamaño original
	char app_title[64], app_pub[64]; // de un .3dsx (su SMDH)
	int dir_count;     // elementos de la carpeta elegida
	bool dir_more;     // (se dejó de contar: hay más)
	int mt_next;       // fechas: se leen poco a poco tras abrir la carpeta (pedirlas todas a la vez la trababa)
	bool mt_pending;
	char preview[600]; // principio de un texto, para verlo arriba
	float enter;       // entrada de la carpeta (0 → 1): las filas llegan escalonadas desde el lado por el que se va
	int push;          // 1 se entra en una carpeta (llega desde la derecha), -1 se vuelve (desde la izquierda)
	float hl_y;        // el resaltado de la fila elegida, que se desliza hasta ella
	int hl_for;        // de qué fila es (otra tarjeta: aparece sin deslizarse)
	float top_k;       // arriba, la entrada de lo elegido (0 → 1)
	int top_for;
} F = {.path = "/", .sys_open = true, .info_for = -1, .sel = 1};

// selección múltiple: los nombres elegidos en la carpeta abierta (se olvidan al cambiar de carpeta)
static struct {
	bool on;
	int n;
	char (*nm)[128];
} MS;

// títulos instalados: los de la última lectura
static TitleInfo *TI;
static int TI_n;
static bool f_is_titles(void) { return F.titles; }

// Títulos: en vez de la barra de la SD, en qué se va su espacio (juegos, actualizaciones, DLC, otros archivos y libre)
static void titles_space_bar(void)
{
	u64 g = 0, up = 0, dl = 0, fr = 0, tot = 0;
	for (int i = 0; i < TI_n; i++)
		g += TI[i].size, up += TI[i].upd_size, dl += TI[i].dlc_size;
	sd_space(&fr, &tot);
	float x = CARD_X, y = SCR_H - 8 - SDB_H, w = CARD_W;
	draw_shadow(x, y + 3, w, SDB_H, 14, T.shadow);
	draw_surface(x, y, w, SDB_H, 14, 1);
	if (!tot)
		return;
	const u64 v[4] = {g, up, dl, tot > fr + g + up + dl ? tot - fr - g - up - dl : 0};
	const u32 c[4] = {T.warn, T.accent, T.accent2, T.text3};
	const char *n[4] = {_("Juegos"), _("Actualizaciones"), _("DLC"), _("Otros")};
	float bx = x + 14, bw = w - 28, by = y + 9, acc = 0;
	draw_rrect(bx, by, bw, 8, 4, T.surface2);
	for (int k = 0; k < 4; k++) {
		float pw = bw * (float)((double)v[k] / tot);
		if (pw >= 1)
			draw_rect(bx + acc, by, pw, 8, c[k]);
		acc += pw;
	}
	// la leyenda: si no cabe en una línea (otros idiomas), letra algo más pequeña y menos hueco
	char lt[4][64], z[24], ft[48];
	for (int k = 0; k < 4; k++)
		util_fmt_size(z, sizeof z, v[k]), snprintf(lt[k], sizeof lt[k], "%s %s", n[k], z);
	util_fmt_size(z, sizeof z, fr);
	snprintf(ft, sizeof ft, _("%s libres"), z);
	float sc = 0.34f, gap = 18;
	for (int tries = 0; tries < 6; tries++) {
		float need = text_width(ft, sc) + 8;
		for (int k = 0; k < 4; k++)
			need += 9 + text_width(lt[k], sc) + gap;
		if (need <= bw)
			break;
		sc -= 0.01f, gap = fmaxf(8, gap - 3);
	}
	float lx = bx, ly = by + 14;
	for (int k = 0; k < 4; k++) {
		draw_circle(lx + 3, ly + 6, 3, c[k]);
		text_draw(lt[k], lx + 9, ly, sc, T.text2);
		lx += 9 + text_width(lt[k], sc) + gap;
	}
	text_draw_right(ft, bx + bw, ly, sc, T.ok);
}


// comprimir en ZIP: lo elegido espera aquí a que se escriba el nombre (teclado, fuera del dibujo)
static struct {
	bool want;
	char base[512];
	char (*names)[256];
	int n;
} ZQ;

static void zq_set(const char *base, char (*names)[128], int n)
{
	free(ZQ.names);
	ZQ.names = n > 0 ? malloc(n * sizeof *ZQ.names) : NULL;
	if (!ZQ.names)
		return;
	for (int i = 0; i < n; i++)
		util_strlcpy(ZQ.names[i], names[i], sizeof ZQ.names[0]);
	ZQ.n = n;
	util_strlcpy(ZQ.base, base, sizeof ZQ.base);
	ZQ.want = true;
}

static const char *zip_err_text(int r)
{
	switch (r) {
	case ZIP_BAD: return _("El archivo no es un ZIP válido o está dañado");
	case ZIP_UNSUP: return _("Este ZIP está protegido con contraseña o usa un formato no compatible");
	case ZIP_NO_SPACE: return _("No hay espacio suficiente en la SD");
	case ZIP_CANCELED: return _("Operación cancelada");
	case ZIP_CRC: return _("Un archivo del ZIP está dañado");
	case ZIP_TOO_BIG: return _("Supera los 4 GB, el tamaño máximo de un ZIP");
	case ZIP_BUSY: return _("Ya hay una compresión o extracción en curso");
	case ZIP_EMPTY: return _("No hay nada que comprimir");
	default: return _("No se pudo leer o escribir en la SD");
	}
}

// búsqueda: un hilo recorre la carpeta y sus subcarpetas y deja aquí lo que encuentra
#define SR_MAX 500
#define SR_DIRS 400
#define SR_KINDS 12 // los tipos de archivo (FK_*) y, el último, las carpetas
static struct {
	char q[128];
	char scope[512];      // dónde se buscó (B vuelve ahí)
	char back[512];       // carpeta abierta desde un resultado: B en ella vuelve a los resultados
	char (*dirs)[384];    // las carpetas de los resultados
	int ndirs;
	FEnt *r;
	int n, shown;
	int cnt[SR_KINDS];
	int kind;             // filtro: -1 todo
	volatile bool cancel;
	bool running, done;
	u64 t0;
	int sel_keep;
	LightLock lock;
	Thread thr;
} SR = {.kind = -1};
static int sr_nkinds(void);

// acciones sobre archivos (menú de un elemento y selección múltiple)
enum { FA_INSTALL, FA_RENAME, FA_MOVE, FA_COPY, FA_DELETE, FA_COLORS, FA_ASTEXT, FA_TYPE, FA_SELECT, FA_HASH, FA_ZIP, FA_CLOUD, FA_READ, FA_SEND };

static const char *chip_name(int i)
{
	switch (i) {
	case CH_HOME: return _("SD"); // (la raíz de la tarjeta; «inicio» es el menú de aplicaciones)
	case CH_SHOTS: return _("Capturas");
	case CH_PHOTOS: return _("Fotos");
	case CH_CIAS: return _("CIAs");
	case CH_HB: return _("Homebrew");
	case CH_TITLES: return _("Instalados");
	default: return _("Partidas");
	}
}

static IconId chip_icon(int i)
{
	static const IconId IC[CH_COUNT] = {IC_CLOUD, IC_CAMERA, IC_IMAGE, IC_GEM, IC_CODE, IC_STAR, IC_GAMEPAD};
	return IC[i];
}

static void f_full(int i, char *out, size_t n)
{
	if (F.titles) { // un título no es un archivo: su «ruta» es su ID (las miniaturas la usan para el icono)
		snprintf(out, n, "@t%016llX", F.e[i].tid < (u32)TI_n ? (unsigned long long)TI[F.e[i].tid].tid : 0ull);
		return;
	}
	const char *dir = F.search ? SR.dirs[F.e[i].sdir] : F.path;
	snprintf(out, n, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", F.e[i].name);
}

static const char *f_ext(const char *n)
{
	const char *d = strrchr(n, '.');
	return d ? d + 1 : "";
}

// tipos de archivo por extensión: icono, color y nombre (los mismos grupos que la web)
enum { FK_OTHER, FK_IMG, FK_VIDEO, FK_AUDIO, FK_APP, FK_ROM, FK_SAVE, FK_TEXT, FK_ARCHIVE, FK_FONT, FK_DOC };
typedef struct {
	const char *x;
	u8 k;
	const char *label; // NULL: el genérico del grupo con la extensión («Imagen PNG»)
	const char *name;  // si label lleva %s: el nombre del lenguaje («Código Python»)
} FType;
#define CODE(x, n) {x, FK_TEXT, N_("Código %s"), n}
static const FType FTYPES[] = {
	{"png", FK_IMG}, {"jpg", FK_IMG}, {"jpeg", FK_IMG}, {"bmp", FK_IMG}, {"gif", FK_IMG}, {"tga", FK_IMG},
	{"mpo", FK_IMG, N_("Foto 3D (MPO)")},
	{"mp4", FK_VIDEO}, {"mov", FK_VIDEO}, {"avi", FK_VIDEO}, {"mkv", FK_VIDEO}, {"webm", FK_VIDEO}, {"3gp", FK_VIDEO},
	{"moflex", FK_VIDEO, N_("Vídeo de 3DS (MOFLEX)")},
	{"mp3", FK_AUDIO}, {"wav", FK_AUDIO}, {"ogg", FK_AUDIO}, {"m4a", FK_AUDIO}, {"flac", FK_AUDIO}, {"aac", FK_AUDIO},
	{"opus", FK_AUDIO}, {"mid", FK_AUDIO}, {"midi", FK_AUDIO},
	{"bcstm", FK_AUDIO, N_("Sonido de 3DS (BCSTM)")}, {"bcwav", FK_AUDIO, N_("Sonido de 3DS (BCWAV)")},
	{"cia", FK_APP, N_("Programa instalable (CIA)")}, {"zcia", FK_APP, N_("Programa instalable comprimido (ZCIA)")}, {"3dsx", FK_APP, N_("Homebrew (3DSX)")},
	{"3ds", FK_APP, N_("Volcado de cartucho de 3DS")}, {"cci", FK_APP, N_("Volcado de cartucho de 3DS")},
	{"cxi", FK_APP, N_("Programa de 3DS (CXI)")}, {"firm", FK_APP, N_("Firmware (FIRM)")},
	{"tik", FK_APP, N_("Ticket (TIK)")}, {"smdh", FK_APP, N_("Icono de programa (SMDH)")},
	{"nds", FK_ROM, N_("Juego de Nintendo DS")}, {"gba", FK_ROM, N_("Juego de Game Boy Advance")},
	{"gb", FK_ROM, N_("Juego de Game Boy")}, {"gbc", FK_ROM, N_("Juego de Game Boy Color")},
	{"nes", FK_ROM, N_("Juego de NES")}, {"sfc", FK_ROM, N_("Juego de Super Nintendo")}, {"smc", FK_ROM, N_("Juego de Super Nintendo")},
	{"md", FK_TEXT, N_("Texto con formato (Markdown)")}, {"gen", FK_ROM, N_("Juego de Mega Drive")},
	{"sms", FK_ROM, N_("Juego de Master System")}, {"gg", FK_ROM, N_("Juego de Game Gear")},
	{"sav", FK_SAVE, N_("Partida guardada (SAV)")}, {"srm", FK_SAVE, N_("Partida guardada (SRM)")},
	{"txt", FK_TEXT}, {"ini", FK_TEXT, N_("Configuración (INI)")}, {"cfg", FK_TEXT, N_("Configuración (CFG)")},
	{"conf", FK_TEXT, N_("Configuración (CONF)")}, {"json", FK_TEXT}, {"log", FK_TEXT, N_("Registro (LOG)")},
	{"xml", FK_TEXT}, {"csv", FK_TEXT}, {"yml", FK_TEXT}, {"yaml", FK_TEXT}, {"toml", FK_TEXT}, {"nfo", FK_TEXT},
	{"srt", FK_TEXT, N_("Subtítulos (SRT)")}, {"gm9", FK_TEXT, N_("Script de GodMode9")}, {"lua", FK_TEXT, N_("Script de Lua")},
	CODE("py", "Python"), CODE("sh", "Shell"), CODE("c", "C"), CODE("h", "C"), CODE("cpp", "C++"), CODE("hpp", "C++"),
	CODE("cc", "C++"), CODE("java", "Java"), CODE("js", "JavaScript"), CODE("ts", "TypeScript"), CODE("cs", "C#"),
	CODE("go", "Go"), CODE("rs", "Rust"), CODE("kt", "Kotlin"), CODE("swift", "Swift"), CODE("php", "PHP"),
	CODE("rb", "Ruby"), CODE("sql", "SQL"), CODE("css", "CSS"), CODE("html", "HTML"), CODE("htm", "HTML"),
	{"zip", FK_ARCHIVE}, {"7z", FK_ARCHIVE}, {"rar", FK_ARCHIVE}, {"tar", FK_ARCHIVE}, {"gz", FK_ARCHIVE},
	{"bz2", FK_ARCHIVE}, {"xz", FK_ARCHIVE},
	{"ttf", FK_FONT}, {"otf", FK_FONT}, {"bcfnt", FK_FONT, N_("Fuente de 3DS (BCFNT)")},
	{"pdf", FK_DOC, N_("Documento PDF")},
};

static const FType *f_type(const FEnt *e)
{
	const char *x = f_ext(e->name);
	if (e->dir || !*x)
		return NULL;
	for (size_t i = 0; i < ARRAY_LEN(FTYPES); i++)
		if (!strcasecmp(x, FTYPES[i].x))
			return &FTYPES[i];
	return NULL;
}

static int f_group(const FEnt *e)
{
	const FType *t = f_type(e);
	return t ? t->k : FK_OTHER;
}

// icono y color de cada tipo, como en la web
static void f_kind(const FEnt *e, IconId *ic, u32 *col)
{
	static const u32 MK[7] = {0, 0xFF4444EF, 0xFF1673F9, 0xFF08B3EA, 0xFF5EC522, 0xFFF6823B, 0xFFF755A8};
	if (F.titles) {
		*ic = IC_GAMEPAD;
		*col = T.ok;
		return;
	}
	if (e->dir) {
		*ic = IC_FOLDER;
		*col = e->color ? MK[e->color] : T.warn;
		return;
	}
	switch (f_group(e)) {
	case FK_IMG: *ic = IC_IMAGE, *col = T.accent; break;
	case FK_VIDEO: *ic = IC_CAMERA, *col = T.accent2; break;
	case FK_AUDIO: *ic = IC_SPEAKER, *col = T.accent2; break;
	case FK_APP: *ic = IC_GEM, *col = T.ok; break;
	case FK_ROM: *ic = IC_GAMEPAD, *col = T.ok; break;
	case FK_SAVE: *ic = IC_STAR, *col = T.warn; break;
	case FK_TEXT: *ic = IC_NOTE, *col = T.text2; break;
	case FK_ARCHIVE: *ic = IC_ARCHIVE, *col = T.warn; break;
	case FK_FONT: *ic = IC_FONT, *col = T.text2; break;
	case FK_DOC: *ic = IC_FILE, *col = T.danger; break;
	default: *ic = IC_FILE, *col = T.text3; break;
	}
	if (e->color)
		*col = MK[e->color];
}

static bool f_collect(const FsxEntry *x, void *u)
{
	(void)u;
	size_t l = strlen(x->name);
	if (!x->dir && !strncmp(x->name, ".c3d_", 5) && l > 5 && !strcmp(x->name + l - 5, ".part"))
		return true; // temporales de subidas y copias
	if (x->dir && !strcmp(x->name, "trash") && !strcasecmp(F.path, "/3ds/i3DS"))
		return true; // la papelera se ve aparte
	if (F.n >= F_MAX) {
		F.truncated = true;
		return false;
	}
	FEnt *e = &F.e[F.n++];
	util_strlcpy(e->name, x->name, sizeof e->name);
	e->dir = x->dir;
	e->size = x->size;
	e->mtime = x->mtime;
	return true;
}

// grupo de cada elemento, como «Agrupar por» de Windows
static int f_grp(const FEnt *e)
{
	switch (V.f_group) {
	case 1: { // tipo
		static const u8 G[] = {[FK_OTHER] = 11, [FK_IMG] = 1, [FK_VIDEO] = 2, [FK_AUDIO] = 3, [FK_APP] = 4, [FK_ROM] = 5,
		                       [FK_SAVE] = 6, [FK_TEXT] = 7, [FK_ARCHIVE] = 8, [FK_FONT] = 9, [FK_DOC] = 10};
		return e->dir ? 0 : G[f_group(e)];
	}
	case 2: { // fecha
		if (!e->mtime)
			return 6;
		u64 now = util_unix_now() / 86400, d = e->mtime / 86400;
		u64 ago = now > d ? now - d : 0;
		return ago == 0 ? 0 : ago == 1 ? 1 : ago < 7 ? 2 : ago < 31 ? 3 : ago < 365 ? 4 : 5;
	}
	case 3: // tamaño
		return e->dir ? 0 : e->size == 0 ? 1 : e->size < (1 << 20) ? 2 : e->size < (100 << 20) ? 3 : e->size < (1 << 30) ? 4 : 5;
	case 4: // color: cada uno en su grupo y lo que no tiene, al final
		return e->color ? e->color - 1 : 6;
	}
	return 0;
}

static const char *f_grp_name(int g)
{
	static const char *const BY_TYPE[] = {N_("Carpetas"), N_("Imágenes"), N_("Vídeos"), N_("Audio"), N_("Programas de 3DS"),
	                                      N_("Juegos para emuladores"), N_("Partidas"), N_("Textos y código"),
	                                      N_("Comprimidos"), N_("Fuentes"), N_("Documentos"), N_("Otros")};
	static const char *const BY_DATE[] = {N_("Hoy"), N_("Ayer"), N_("Esta semana"), N_("Este mes"), N_("Este año"),
	                                      N_("Hace más de un año"), N_("Sin fecha")};
	static const char *const BY_SIZE[] = {N_("Carpetas"), N_("Vacíos"), N_("Pequeños (menos de 1 MB)"), N_("Medianos (hasta 100 MB)"),
	                                      N_("Grandes (hasta 1 GB)"), N_("Muy grandes (más de 1 GB)")};
	if (V.f_group == 1 && g < (int)ARRAY_LEN(BY_TYPE))
		return tr(BY_TYPE[g]);
	if (V.f_group == 2 && g < (int)ARRAY_LEN(BY_DATE))
		return tr(BY_DATE[g]);
	if (V.f_group == 3 && g < (int)ARRAY_LEN(BY_SIZE))
		return tr(BY_SIZE[g]);
	static const char *const BY_COLOR[] = {N_("Rojo"), N_("Naranja"), N_("Amarillo"), N_("Verde"), N_("Azul"), N_("Morado"), N_("Sin color")};
	if (V.f_group == 4 && g < (int)ARRAY_LEN(BY_COLOR))
		return tr(BY_COLOR[g]);
	return "";
}

// orden: grupo, carpetas primero, destacadas primero y luego lo elegido (nombre, fecha, tamaño o tipo)
static int f_cmp(const void *a, const void *b)
{
	const FEnt *x = a, *y = b;
	if (x->grp != y->grp)
		return x->grp - y->grp;
	if (x->dir != y->dir)
		return y->dir - x->dir;
	if (V.f_pin && !!x->color != !!y->color)
		return !!y->color - !!x->color;
	int r = 0;
	if (V.f_sort == 1)
		r = x->mtime < y->mtime ? -1 : x->mtime > y->mtime;
	else if (V.f_sort == 2 && !x->dir)
		r = x->size < y->size ? -1 : x->size > y->size;
	else if (V.f_sort == 3)
		r = strcasecmp(f_ext(x->name), f_ext(y->name));
	if (!r)
		r = strcasecmp(x->name, y->name);
	return V.f_desc ? -r : r;
}

#define F_COLS 4    // casillas por fila en la vista de iconos
#define F_TILE_H 76
#define F_ROW_H 36

// coloca una fila (lista) o una casilla (iconos); col lleva la columna en la fila de iconos
static void f_put(int i, float *y, int *col)
{
	if (V.f_grid) {
		float tw = (BOT_W - 12) / (float)F_COLS;
		F.v[F.nv++] = (FView){FV_ITEM, (short)i, *y, F_TILE_H, 6 + *col * tw, tw, 0};
		if (++*col == F_COLS)
			*col = 0, *y += F_TILE_H;
	} else { // (en su tarjeta, con margen a los lados)
		F.v[F.nv++] = (FView){FV_ITEM, (short)i, *y, F_ROW_H, 12, BOT_W - 24, 0};
		*y += F_ROW_H;
	}
}

static void f_endrow(float *y, int *col)
{
	if (*col)
		*col = 0, *y += F_TILE_H;
}

// filas que se dibujan: accesos rápidos, lo del usuario (por grupos si se agrupa) y, aparte, lo del sistema
static void f_build_view(void)
{
	F.nv = 0;
	float y = 0;
	int col = 0;
	if (F.search) { // búsqueda: los filtros por tipo (si hay de varios) y una fila por resultado, con su carpeta
		if (sr_nkinds() > 1) {
			F.v[F.nv++] = (FView){FV_FILTER, -1, y, 30, 0, BOT_W, 0};
			y += 30;
		}
		if (F.n) { // cuántos, en letras pequeñas sobre la tarjeta
			F.v[F.nv++] = (FView){FV_CAPS, -1, y, 20, 12, BOT_W - 24, 0};
			y += 20;
		}
		for (int i = 0; i < F.n; i++) {
			F.v[F.nv++] = (FView){FV_ITEM, (short)i, y, F_ROW_H, 12, BOT_W - 24, 0};
			y += F_ROW_H;
		}
		F.total = y + QR_PAD;
		return;
	}
	// accesos rápidos: siempre en la raíz; en las demás carpetas, solo si se sacaron tirando hacia abajo
	if (!strcmp(F.path, "/") || F.chips_on) {
		F.v[F.nv++] = (FView){FV_CHIPS, -1, y, 44, 0, BOT_W, 0};
		y += 44;
	}
	int nsys = 0, last = -1;
	bool apart = V.f_sysapart;
	if (F.n && !(V.f_group && !F.titles)) { // cuántas carpetas y archivos, en letras pequeñas sobre la tarjeta
		F.v[F.nv++] = (FView){FV_CAPS, -1, y, 20, 12, BOT_W - 24, 0};
		y += 20;
	}
	for (int i = 0; i < F.n; i++) {
		const FEnt *e = &F.e[i];
		if (e->sys && apart) {
			nsys++;
			continue;
		}
		if (V.f_group && !F.titles && e->grp != last) {
			f_endrow(&y, &col);
			if (last >= 0) // (un poco de aire entre una tarjeta y la siguiente)
				y += 8;
			last = e->grp;
			short cnt = 0;
			for (int k = i; k < F.n; k++)
				cnt += (!F.e[k].sys || !apart) && F.e[k].grp == last;
			F.v[F.nv++] = (FView){FV_GROUP, (short)last, y, 22, 0, BOT_W, cnt};
			y += 22;
		}
		if (!V.f_group || F.titles || !(F.gclosed & (1u << e->grp)))
			f_put(i, &y, &col);
	}
	f_endrow(&y, &col);
	if (nsys) {
		if (F.nv && F.v[F.nv - 1].kind == FV_ITEM)
			y += 8;
		F.v[F.nv++] = (FView){FV_SYSHDR, (short)nsys, y, 22, 0, BOT_W, 0};
		y += 22;
		if (F.sys_open)
			for (int i = 0; i < F.n; i++)
				if (F.e[i].sys)
					f_put(i, &y, &col);
		f_endrow(&y, &col);
	}
	int tn;
	if (!strcmp(F.path, "/") && (trash_size(&tn), tn)) { // en la raíz, al final: la papelera
		F.v[F.nv++] = (FView){FV_TRASH, (short)tn, y + 8, F_ROW_H, 12, BOT_W - 24, 0};
		y += 8 + F_ROW_H;
	}
	F.total = y + QR_PAD + (MS.on ? 48 : 0); // con la selección, sitio para que su barra no tape lo último
}

static void ms_end(void);

// ---- búsqueda
static int sr_kind(const FEnt *e)
{
	return e->dir ? SR_KINDS - 1 : f_group(e);
}

static bool sr_cb(const char *dir, const FsxEntry *x, void *u)
{
	(void)u;
	char full[1024];
	snprintf(full, sizeof full, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", x->name);
	state_lock();
	u8 col = (u8)mark_get(full);
	state_unlock();
	bool sys = fsx_is_system(full);
	LightLock_Lock(&SR.lock);
	int d = SR.ndirs - 1; // los resultados de una carpeta llegan juntos: casi siempre es la última
	if (d < 0 || strcmp(SR.dirs[d], dir)) {
		for (d = 0; d < SR.ndirs && strcmp(SR.dirs[d], dir); d++)
			;
		if (d == SR.ndirs) {
			if (SR.ndirs == SR_DIRS || strlen(dir) >= sizeof SR.dirs[0]) {
				LightLock_Unlock(&SR.lock);
				return SR.ndirs < SR_DIRS;
			}
			util_strlcpy(SR.dirs[SR.ndirs++], dir, sizeof SR.dirs[0]);
		}
	}
	FEnt *e = &SR.r[SR.n];
	memset(e, 0, sizeof *e);
	util_strlcpy(e->name, x->name, sizeof e->name);
	e->dir = x->dir, e->size = x->size, e->mtime = x->mtime, e->color = col, e->sys = sys, e->sdir = (u16)d;
	SR.cnt[sr_kind(e)]++;
	SR.n++;
	bool more = SR.n < SR_MAX;
	LightLock_Unlock(&SR.lock);
	return more;
}

static void sr_thread(void *arg)
{
	(void)arg;
	search_walk(SR.scope, SR.q, &SR.cancel, 0, NULL, sr_cb, NULL);
	SR.done = true;
}

static void sr_stop(void)
{
	if (!SR.thr)
		return;
	SR.cancel = true;
	threadJoin(SR.thr, U64_MAX);
	threadFree(SR.thr);
	SR.thr = NULL;
}

static void f_load(const char *path);

static void sr_start(const char *q)
{
	sr_stop();
	if (!SR.r) {
		LightLock_Init(&SR.lock);
		SR.r = malloc(sizeof(FEnt) * SR_MAX);
		SR.dirs = malloc(sizeof SR.dirs[0] * SR_DIRS);
		if (!SR.r || !SR.dirs) {
			free(SR.r), free(SR.dirs);
			SR.r = NULL, SR.dirs = NULL;
			return;
		}
	}
	if (!F.search) // se busca en la carpeta abierta (buscar otra vez desde los resultados: en la misma)
		util_strlcpy(SR.scope, F.trash || F.nosaves ? "/" : F.path, sizeof SR.scope);
	util_strlcpy(SR.q, q, sizeof SR.q);
	SR.n = SR.shown = SR.ndirs = 0;
	memset(SR.cnt, 0, sizeof SR.cnt);
	SR.kind = -1;
	SR.back[0] = 0;
	SR.cancel = SR.done = false;
	SR.running = true;
	SR.t0 = osGetTime();
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	SR.thr = threadCreate(sr_thread, NULL, 64 * 1024, prio + 2, -2, false);
	if (!SR.thr)
		SR.done = true;
	F.path[0] = 0; // para que f_load lo trate como una carpeta nueva
	f_load("@search");
}

// lo encontrado hasta ahora (con el filtro de tipo) pasa a la lista
static void sr_fill(void)
{
	F.n = 0;
	if (!SR.r)
		return;
	LightLock_Lock(&SR.lock);
	for (int i = 0; i < SR.n && F.n < F_MAX; i++)
		if (SR.kind < 0 || sr_kind(&SR.r[i]) == SR.kind)
			F.e[F.n++] = SR.r[i];
	SR.shown = SR.n;
	LightLock_Unlock(&SR.lock);
}

static int sr_nkinds(void)
{
	int k = 0;
	for (int i = 0; i < SR_KINDS; i++)
		k += SR.cnt[i] > 0;
	return k;
}

static const char *sr_kind_name(int k)
{
	static const char *const N[SR_KINDS] = {
		[FK_OTHER] = N_("Otros"), [FK_IMG] = N_("Imágenes"), [FK_VIDEO] = N_("Vídeos"), [FK_AUDIO] = N_("Audio"),
		[FK_APP] = N_("Programas"), [FK_ROM] = N_("Juegos"), [FK_SAVE] = N_("Partidas"), [FK_TEXT] = N_("Textos"),
		[FK_ARCHIVE] = N_("Comprimidos"), [FK_FONT] = N_("Fuentes"), [FK_DOC] = N_("Documentos"), [SR_KINDS - 1] = N_("Carpetas")};
	return k < 0 ? _("Todo") : tr(N[k]);
}

// abre la carpeta de un resultado con él elegido; B en ella vuelve a los resultados
static void sr_goto(int idx)
{
	const FEnt *e = &F.e[idx];
	char dir[400], nm[128];
	util_strlcpy(dir, SR.dirs[e->sdir], sizeof dir);
	util_strlcpy(nm, e->name, sizeof nm);
	SR.sel_keep = F.sel;
	f_load(dir);
	util_strlcpy(SR.back, dir, sizeof SR.back);
	for (int i = 0; i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
			F.sel = i;
			F.target = fmaxf(0, F.v[i].y - VIEW_H / 2);
		}
}

// B en la carpeta abierta desde un resultado: de vuelta a los resultados, en el mismo
static bool f_back_to_results(void)
{
	if (!SR.back[0] || !SR.r || strcmp(F.path, SR.back))
		return false;
	SR.back[0] = 0;
	f_load("@search");
	F.sel = SR.sel_keep < F.nv ? SR.sel_keep : F.nv - 1;
	if (F.sel >= 0)
		F.target = fmaxf(0, F.v[F.sel].y - VIEW_H / 2);
	return true;
}

// filtro de tipo: d = +1 el siguiente que haya, -1 el anterior (-1 es «Todo»)
static void sr_next_kind(int d)
{
	int k = SR.kind;
	do
		k = k + d < -1 ? SR_KINDS - 1 : k + d >= SR_KINDS ? -1 : k + d;
	while (k >= 0 && !SR.cnt[k]);
	SR.kind = k;
	f_load("@search");
	F.sel = F.nv > 1 && F.v[0].kind == FV_FILTER ? 1 : 0;
	F.off = F.target = 0;
}

// la fila de filtros: píldoras que se deslizan para que se vea la elegida
static void sr_filter_row(float y, bool inview)
{
	static float scroll;
	float x = 8, xs[SR_KINDS + 1], ws[SR_KINDS + 1];
	int ks[SR_KINDS + 1], n = 0;
	for (int k = -1; k < SR_KINDS; k++) {
		if (k >= 0 && !SR.cnt[k])
			continue;
		char t[64];
		snprintf(t, sizeof t, "%s %d", sr_kind_name(k), k < 0 ? SR.n : SR.cnt[k]);
		ks[n] = k, xs[n] = x, ws[n] = text_width(t, TS_SUB) + 18;
		x += ws[n++] + 6;
	}
	float want = scroll;
	for (int i = 0; i < n; i++)
		if (ks[i] == SR.kind) {
			if (xs[i] - want < 8)
				want = xs[i] - 8;
			if (xs[i] + ws[i] - want > BOT_W - 8)
				want = xs[i] + ws[i] - (BOT_W - 8);
		}
	scroll = approach(scroll, fmaxf(0, fminf(want, x - BOT_W + 2)), 18);
	for (int i = 0; i < n; i++) {
		float cx = xs[i] - scroll;
		bool on = ks[i] == SR.kind;
		char t[64];
		snprintf(t, sizeof t, "%s %d", sr_kind_name(ks[i]), ks[i] < 0 ? SR.n : SR.cnt[ks[i]]);
		bool tp = inview && touch_in(cx, y + 4, ws[i], 22);
		draw_rrect(cx, y + 4, ws[i], 22, 11, on ? T.fill : tp ? T.surface2 : T.surface);
		text_draw_center(t, cx + ws[i] / 2, y + 15 - text_lineh(TS_SUB) / 2, TS_SUB, on ? T.on_fill : T.text2);
		if (inview && tap(cx, y + 4, ws[i], 22) && !on) {
			SR.kind = ks[i];
			f_load("@search");
			F.sel = F.nv > 1 ? 1 : 0;
			F.off = F.target = 0;
			return;
		}
	}
}

static void sr_close(void)
{
	sr_stop();
	SR.back[0] = 0;
	f_load(SR.scope);
}

int g_app_now; // (para el registro del vigilante)
static char FILES_LAST[512] = "/"; // la última carpeta de Archivos
// Títulos, como una biblioteca: Juegos o Apps (o Todo) y el orden (los últimos jugados, por nombre o por tamaño)
enum { LB_GAMES, LB_APPS, LB_ALL };
enum { LS_RECENT, LS_NAME, LS_SIZE, LS_N };
static struct {
	int cat, sort;
	float seg; // dónde está la pastilla del control (se desliza al cambiar)
} LB;
// lo que se movió a mano de Juegos a Apps (o al revés): se recuerda en la SD
#define LB_CAT_FILE "/3ds/i3DS/categorias.txt"
#define LBO_MAX 256
static struct {
	u64 tid;
	u8 cat;
} LBO[LBO_MAX];
static int LBO_n = -1; // -1: sin leer todavía

static void lbo_load(void)
{
	LBO_n = 0;
	FILE *f = fopen("sdmc:" LB_CAT_FILE, "r");
	if (!f)
		return;
	char ln[64];
	while (LBO_n < LBO_MAX && fgets(ln, sizeof ln, f)) {
		unsigned long long tid;
		int c;
		if (sscanf(ln, "%llx %d", &tid, &c) == 2 && (c == 0 || c == 1))
			LBO[LBO_n].tid = tid, LBO[LBO_n++].cat = (u8)c;
	}
	fclose(f);
}

static int lb_cat_of(int i)
{
	if (LBO_n < 0)
		lbo_load();
	for (int k = 0; k < LBO_n; k++)
		if (LBO[k].tid == TI[i].tid)
			return LBO[k].cat;
	return TI[i].cat;
}

static void lb_cat_set(u64 tid, int cat)
{
	if (LBO_n < 0)
		lbo_load();
	int k = 0;
	while (k < LBO_n && LBO[k].tid != tid)
		k++;
	if (k == LBO_n && LBO_n < LBO_MAX)
		LBO_n++;
	if (k < LBO_n)
		LBO[k].tid = tid, LBO[k].cat = (u8)cat;
	fsx_mkdirs("/3ds/i3DS");
	FILE *f = fopen("sdmc:" LB_CAT_FILE, "w");
	if (!f)
		return;
	for (int j = 0; j < LBO_n; j++)
		fprintf(f, "%016llX %d\n", (unsigned long long)LBO[j].tid, LBO[j].cat);
	fclose(f);
}

// la lista de títulos se lee en su hilo (leer el nombre de cada uno lleva su tiempo): mientras, se ve la anterior
static struct {
	Thread thr;
	volatile bool done;
	bool run, again;
	TitleInfo *res;
	int n;
	bool play_ok;
} TL;
static bool TI_play_ok; // se pudo leer el registro de actividad (si no, el tiempo jugado no se muestra)

static void tl_thread(void *arg)
{
	(void)arg;
	TL.n = titles_list(&TL.res);
	TL.play_ok = TL.n > 0 && titles_playtime(TL.res, TL.n);
	TL.done = true;
}

static void tl_start(void)
{
	if (TL.run) { // ya se está leyendo: otra vez al terminar (lo de ahora puede llegar tarde)
		TL.again = true;
		return;
	}
	TL.run = true, TL.done = false, TL.res = NULL;
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	TL.thr = threadCreate(tl_thread, NULL, 32 * 1024, prio + 1, -2, false);
	if (!TL.thr)
		tl_thread(NULL);
}

static bool tl_loading(void) { return TL.run; }
static int f_cmp_size_desc(const void *a, const void *b)
{
	const FEnt *x = a, *y = b;
	return x->size < y->size ? 1 : x->size > y->size ? -1 : strcasecmp(x->name, y->name);
}
// los últimos jugados primero; los que nunca, después y por nombre
static int f_cmp_recent(const void *a, const void *b)
{
	const FEnt *x = a, *y = b;
	u32 p = x->tid < (u32)TI_n ? TI[x->tid].play_last : 0, q = y->tid < (u32)TI_n ? TI[y->tid].play_last : 0;
	return p < q ? 1 : p > q ? -1 : strcasecmp(x->name, y->name);
}

static void ti_fill(void)
{
	F.n = 0;
	F.chips_on = false;
	for (int i = 0; i < TI_n && F.n < F_MAX; i++) {
		if (LB.cat != LB_ALL && lb_cat_of(i) != LB.cat)
			continue;
		FEnt *e = &F.e[F.n++];
		memset(e, 0, sizeof *e);
		util_strlcpy(e->name, TI[i].title, sizeof e->name);
		e->size = TI[i].size + TI[i].upd_size + TI[i].dlc_size;
		e->tid = (u32)i;
		e->mtime = TI[i].tid; // (las miniaturas se guardan por nombre y fecha: dos juegos con el mismo nombre, cada uno el suyo)
	}
	if (LB.sort == LS_SIZE) // los que más ocupan, primero
		qsort(F.e, F.n, sizeof *F.e, f_cmp_size_desc);
	else if (LB.sort == LS_RECENT && TI_play_ok)
		qsort(F.e, F.n, sizeof *F.e, f_cmp_recent);
	F.err = F.missing = false;
	f_build_view();
}

static void f_load(const char *path)
{
	WHERE("leer una carpeta");
	// la pulsación (A o el dedo) que lleva a otra carpeta se queda aquí: si siguiera, abriría lo que quede debajo en la nueva
	if (strcmp(F.path, path)) {
		g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y);
		g_touch.up = false;
		U.nav_eat = true;
	}
	if (!F.e)
		F.e = malloc(sizeof(FEnt) * F_MAX);
	if (!F.e)
		return;
	bool same = !strcmp(F.path, path);
	if (!same) { // a otra carpeta: sus filas entran desde la derecha si se baja y desde la izquierda si se vuelve
		size_t ol = strlen(F.path);
		bool down = path[0] == '@' || (strlen(path) > ol && !strncmp(path, F.path, ol));
		F.push = down ? 1 : -1, F.enter = 0, F.hl_for = -1;
	}
	util_strlcpy(F.path, path, sizeof F.path);
	F.n = 0;
	F.truncated = false;
	F.nosaves = false;
	F.need_reload = false;
	F.trash = !strcmp(path, "@trash");
	F.titles = !strcmp(path, "@titles");
	if (F.titles) { // juegos y apps de la SD, por nombre: al entrar se ve lo último leído y se vuelve a leer en su hilo
		if (!same || !TI)
			tl_start();
		ti_fill();
		if (!same) {
			ms_end();
			F.sel = 0;
			F.off = F.target = 0;
		}
		if (F.sel >= F.nv)
			F.sel = F.nv - 1;
		F.info_for = -1;
		return;
	}
	F.search = !strcmp(path, "@search");
	if (F.search) { // resultados de la búsqueda, en el orden en que se encuentran
		sr_fill();
		F.err = F.missing = false;
		f_build_view();
		if (!same) {
			ms_end();
			F.sel = F.nv > 1 && F.v[0].kind == FV_FILTER ? 1 : 0;
			F.off = F.target = 0;
		}
		if (F.sel >= F.nv)
			F.sel = F.nv - 1;
		F.info_for = -1;
		return;
	}
	if (F.trash) { // la papelera: sus elementos, lo más reciente primero
		static TrashItem it[TRASH_MAX];
		int n = trash_list(it, TRASH_MAX);
		for (int i = 0; i < n && F.n < F_MAX; i++) {
			FEnt *e = &F.e[F.n++];
			memset(e, 0, sizeof *e);
			util_strlcpy(e->name, it[i].name, sizeof e->name);
			e->dir = it[i].dir, e->size = it[i].size, e->mtime = it[i].when, e->tid = it[i].id, e->color = it[i].color;
		}
		F.err = F.missing = false;
		f_build_view();
		if (!same) {
			ms_end();
			F.sel = 0;
			F.off = F.target = 0;
		}
		if (F.sel >= F.nv)
			F.sel = F.nv - 1;
		F.info_for = -1;
		return;
	}
	F.err = fsx_list(path, false, f_collect, NULL) < 0; // (sin fechas: se leen después, poco a poco)
	F.mt_next = 0, F.mt_pending = F.n > 0;
	bool d;
	u64 sz;
	F.missing = F.err && fsx_stat(path, &d, &sz) < 0;
	state_lock();
	for (int i = 0; i < F.n; i++) {
		char full[700];
		f_full(i, full, sizeof full);
		F.e[i].sys = fsx_is_system(full);
		F.e[i].color = (u8)mark_get(full);
	}
	state_unlock();
	for (int i = 0; i < F.n; i++)
		F.e[i].grp = (u8)f_grp(&F.e[i]);
	qsort(F.e, F.n, sizeof *F.e, f_cmp);
	f_build_view();
	if (!same) {
		ms_end();
		F.gclosed = 0;
		F.chips_on = false;
		F.pull = 0;
		f_build_view();
		F.sel = F.nv > 1 && F.v[0].kind == FV_CHIPS ? 1 : 0;
		F.off = F.target = 0;
	}
	if (F.sel >= F.nv)
		F.sel = F.nv - 1;
	F.info_for = -1;
}

// las fechas de la carpeta abierta, unas pocas en cada vuelta (con tope de tiempo); al tenerlas todas, si se ordena o se
// agrupa por fecha, se vuelve a ordenar sin perder lo elegido
static void f_mtime_step(void)
{
	if (!F.mt_pending)
		return;
	if (F.trash || F.search || F.titles || F.path[0] != '/') {
		F.mt_pending = false;
		return;
	}
	WHERE("leer las fechas de la carpeta");
	u64 t0 = util_ms();
	while (F.mt_next < F.n && util_ms() - t0 < 6) {
		char full[700];
		f_full(F.mt_next, full, sizeof full);
		F.e[F.mt_next].mtime = fsx_mtime(full);
		F.mt_next++;
	}
	if (F.mt_next < F.n)
		return;
	F.mt_pending = false;
	F.info_for = -1; // (la información de arriba, con su fecha)
	if (V.f_sort != 1 && V.f_group != 2)
		return;
	char keep[128] = "";
	const FView *v = F.sel >= 0 && F.sel < F.nv ? &F.v[F.sel] : NULL;
	if (v && v->kind == FV_ITEM)
		util_strlcpy(keep, F.e[v->idx].name, sizeof keep);
	for (int i = 0; i < F.n; i++)
		F.e[i].grp = (u8)f_grp(&F.e[i]);
	qsort(F.e, F.n, sizeof *F.e, f_cmp);
	f_build_view();
	for (int i = 0; keep[0] && i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, keep))
			F.sel = i;
}

static void f_reload_keep(void)
{
	char keep[128] = "", p[512];
	const FView *v = F.sel >= 0 && F.sel < F.nv ? &F.v[F.sel] : NULL;
	if (v && v->kind == FV_ITEM)
		util_strlcpy(keep, F.e[v->idx].name, sizeof keep);
	util_strlcpy(p, F.path, sizeof p);
	float off = F.target;
	f_load(p);
	F.target = fminf(off, fmaxf(0, F.total - VIEW_H));
	for (int i = 0; keep[0] && i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, keep))
			F.sel = i;
}

static void f_open_chip(int c)
{
	const char *p = CHIP_PATH[c];
	// atrás desde la categoría vuelve a donde estaba (no a la carpeta de encima)
	util_strlcpy(F.ret_to, F.trash || F.search || F.nosaves || !F.path[0] ? "/" : F.path, sizeof F.ret_to);
	F.ret_from[0] = 0; // «Inicio» es la raíz: no hay a dónde volver
	if (c == CH_TITLES) {
		util_strlcpy(F.ret_from, "@titles", sizeof F.ret_from);
		f_load("@titles");
		return;
	}
	if (c == CH_SAVES) {
		p = NULL;
		for (int i = 0; i < 3 && !p; i++) {
			bool d;
			u64 sz;
			if (fsx_stat(SAVE_DIRS[i], &d, &sz) == 0 && d)
				p = SAVE_DIRS[i];
		}
		if (!p) { // como en la web: se explica en vez de abrir una carpeta vacía
			F.nosaves = true;
			F.n = 0;
			f_build_view();
			F.sel = 0;
			F.chip = CH_SAVES;
			return;
		}
	}
	util_strlcpy(F.ret_from, p, sizeof F.ret_from);
	f_load(p);
}

// atrás desde una categoría abierta con su acceso rápido: a donde se estaba
static bool f_back_to_origin(void)
{
	if (!F.ret_from[0] || strcasecmp(F.path, F.ret_from) || !strcmp(F.ret_to, F.path))
		return false;
	char to[512], from[512];
	util_strlcpy(to, F.ret_to, sizeof to);
	util_strlcpy(from, F.ret_from, sizeof from);
	F.ret_from[0] = 0;
	f_load(to);
	return true;
}

static void dl_view_close(void);
static void f_up(void)
{
	if (U.app == AP_DL && !strcmp(F.path, DL_DIR)) {
		dl_view_close();
		return;
	}
	if (f_back_to_origin())
		return;
	if (!strcmp(F.path, "/"))
		return;
	char p[512], from[128];
	util_strlcpy(p, F.path, sizeof p);
	char *sl = strrchr(p, '/');
	util_strlcpy(from, sl + 1, sizeof from);
	if (sl == p)
		sl[1] = 0;
	else
		*sl = 0;
	f_load(p);
	// vuelve a dejar elegida la carpeta de la que se sale
	for (int i = 0; i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, from)) {
			F.sel = i;
			F.target = fmaxf(0, F.v[i].y - VIEW_H / 2);
		}
}

static bool f_on_chips(void)
{
	return F.sel >= 0 && F.sel < F.nv && F.v[F.sel].kind == FV_CHIPS;
}

static bool f_chips_shown(void)
{
	return F.nv > 0 && F.v[0].kind == FV_CHIPS;
}

// saca los accesos rápidos arriba sin perder lo elegido
static void f_show_chips(void)
{
	if (f_chips_shown())
		return;
	F.chips_on = true;
	f_build_view();
	F.sel++;
	F.off = F.target = 0;
}

static const FEnt *f_selected(void)
{
	return F.sel >= 0 && F.sel < F.nv && F.v[F.sel].kind == FV_ITEM ? &F.e[F.v[F.sel].idx] : NULL;
}

// SMDH de un .3dsx (nombre, autor e icono), si lo lleva

static bool read_3dsx(const char *path, char *title, size_t tn, char *pub, size_t pn, Texture *icon)
{
	static u16 px[48 * 48];
	if (!smdh_3dsx(path, title, tn, pub, pn, px))
		return false;
	tex_from_rgb565(icon, px, 48, 48);
	return true;
}

typedef struct {
	int n;
	u64 t0;
} CountT;
static bool count_cb(const FsxEntry *e, void *u)
{
	(void)e;
	CountT *c = u;
	return ++c->n < 100000 && ((c->n & 31) || util_ms() - c->t0 < 120); // (una carpeta enorme no traba: se dice «más de»)
}

static bool f_is_img(const FEnt *e);
static void f_type_text(const FEnt *e, char *out, size_t n);
static float f_hpill(float rx, const char *t, IconId ic, bool has_ic, u32 fg, u32 bg, bool *hit);
static bool f_is_txt(const FEnt *e);

// lee lo que hace falta para la pantalla de arriba: icono y datos del CIA o .3dsx, foto en pequeño…
static void f_info_refresh(void)
{
	WHERE("información de lo elegido");
	int idx = f_selected() ? F.v[F.sel].idx : -1;
	if (idx == F.info_for)
		return;
	F.info_for = idx;
	F.cia_ok = false;
	F.app_title[0] = F.app_pub[0] = 0;
	F.iw = F.ih = 0;
	F.dir_count = -1;
	F.preview[0] = 0;
	tex_free(&F.cia_icon);
	tex_free(&F.thumb);
	if (idx < 0)
		return;
	const FEnt *e = &F.e[idx];
	char full[700];
	f_full(idx, full, sizeof full);
	if (e->dir) {
		CountT c = {0, util_ms()};
		if (fsx_list(full, false, count_cb, &c) >= 0)
			F.dir_count = c.n, F.dir_more = util_ms() - c.t0 >= 120;
	} else if (is_cia_ext(f_ext(e->name))) {
		if (!F.cia)
			F.cia = malloc(sizeof *F.cia);
		if (F.cia && strlen(full) < sizeof F.cia->path && ins_peek(full, F.cia)) {
			F.cia_ok = true;
			if (F.cia->has_icon)
				tex_from_rgb565(&F.cia_icon, F.cia->icon, 48, 48);
		}
	} else if (!strcasecmp(f_ext(e->name), "3dsx")) {
		read_3dsx(full, F.app_title, sizeof F.app_title, F.app_pub, sizeof F.app_pub, &F.cia_icon);
	} else if (f_is_txt(e)) {
		char sd[720];
		snprintf(sd, sizeof sd, "sdmc:%s", full);
		FILE *f = fopen(sd, "rb");
		if (f) {
			size_t n = fread(F.preview, 1, sizeof F.preview - 1, f);
			fclose(f);
			F.preview[n] = 0;
			char *p = F.preview;
			if (!strncmp(p, "\xEF\xBB\xBF", 3))
				memmove(p, p + 3, strlen(p + 3) + 1);
			size_t l = strlen(p);
			if (n == sizeof F.preview - 1) { // se cortó: sin un carácter partido al final
				size_t j = l;
				while (j > 0 && l - j < 3 && ((u8)p[j - 1] & 0xC0) == 0x80)
					j--;
				if (j > 0 && (u8)p[j - 1] >= 0xC0)
					p[j - 1] = 0;
			}
			for (char *c = p; *c; c++)
				if (*c == '\t' || *c == '\r')
					*c = ' ';
			if (!util_utf8_valid(p) || memchr(p, 0, strlen(p)) != NULL)
				p[0] = 0;
		}
	} else if (f_is_img(e)) {
		u8 *px = NULL;
		int w, h;
		if (img_load_fit(full, 116, 116, &px, &w, &h, &F.iw, &F.ih) == IMG_OK)
			tex_from_rgba(&F.thumb, px, w, h);
		else
			img_size(full, &F.iw, &F.ih);
		free(px);
	}
}

static void f_menu_open(void);
static bool f_open_item(int vi);
static void zs_open(const char *path);

// mover o copiar: carpeta de destino que se está eligiendo
static struct {
	int mode;          // 0 nada, FA_MOVE o FA_COPY: eligiendo carpeta de destino
	char src[700], name[128];
	bool src_dir;
	int n;             // varios a la vez (selección múltiple): sus rutas en list
	char (*list)[512];
} FP;

static int fp_count(void)
{
	return FP.mode ? (FP.n > 1 ? FP.n : 1) : 0;
}
static void fp_clear(void)
{
	FP.mode = 0;
	FP.n = 0;
}
// pegar en la nube lo copiado (o cortado) en Archivos: se sube; el original sigue en la SD
static int fp_upload(const char *parent)
{
	int k = 0;
	if (FP.n > 1)
		for (int i = 0; i < FP.n; i++)
			k += cloud_upload(FP.list[i], parent);
	else if (FP.mode)
		k += cloud_upload(FP.src, parent);
	if (FP.mode == FA_MOVE) // (cortar de la SD a la nube no borra nada: se sube y ya)
		fp_clear();
	return k;
}


// copias en cola: se lanzan de una en una cuando termina la anterior
static struct {
	int n, i;
	char (*src)[512];
	char (*dst)[700];
} CQ;

// ---- visor (fotos y textos): pantalla completa arriba, controles abajo
enum { VW_NONE, VW_IMG, VW_TXT };
static struct {
	int kind;
	int idx;           // elemento de F.e
	Texture tex;
	int w, h, ow, oh;
	ImgResult res;
	float t;           // tiempo abierto, para el pie que se desvanece
	// texto: se ve arriba con números de línea y se edita línea a línea con el teclado
	TxtDoc doc;
	bool prot;         // en una carpeta protegida: solo lectura
	int cur, top;      // línea elegida y primera línea visible arriba
	float drag;        // arrastre en la lista de abajo
	char path[700];
	int lang;          // HL_*: colores de código según la extensión
	int *hls, hlcap;   // estado del resaltado al empezar cada línea (comentarios de varias líneas)
	int hlv;           // cuántos de esos estados son válidos (0 tras cada cambio)
	int hlpos;         // posición en el historial de cambios con la que se calcularon
	char find[128];    // lo último que se buscó
	// abierto desde la nube: el archivo se bajó a CLOUD_CACHE; al guardar, se vuelve a subir a su carpeta
	bool cloud;
	CloudItem citem;
	char cparent[64];
} VW;

static bool vw_cloud_open(void)
{
	return VW.cloud && VW.kind != VW_NONE;
}

static const char *vw_name(void)
{
	return VW.cloud ? VW.citem.name : F.e[VW.idx].name;
}
static void cl_view_step(int d); // (la nube: la foto anterior o la siguiente de su carpeta)
static void cl_view_menu(void);  // (la nube: las opciones del archivo abierto)
static void vw_menu(void)
{
	if (VW.cloud)
		cl_view_menu();
	else
		f_menu_open();
}

static bool f_is_img(const FEnt *e)
{
	return f_group(e) == FK_IMG;
}

static bool f_is_txt(const FEnt *e)
{
	return f_group(e) == FK_TEXT;
}

static bool vw_is_open(void)
{
	return VW.kind != VW_NONE;
}

static void cl_open_abort(void);
static void vw_close(void)
{
	if (VW.cloud) // (si se estaba bajando la foto siguiente, ya no se abre)
		cl_open_abort();
	tex_free(&VW.tex);
	txt_free(&VW.doc);
	VW.kind = VW_NONE;
}

static bool vw_editable(void)
{
	return VW.kind == VW_TXT && VW.doc.ro == TXT_RW && !VW.prot;
}

static bool vw_dirty(void)
{
	return VW.kind == VW_TXT && VW.doc.dirty;
}

// cerrar el visor; si hay cambios sin guardar, se pregunta antes
static void vw_try_close(void)
{
	if (vw_dirty())
		dialog_open(DLG_TXTDISCARD, _("¿Salir sin guardar?"), _("Se perderán los cambios realizados en este archivo."), _("Salir sin guardar"), true);
	else
		vw_close();
}

// abrir en el visor la foto o el texto full (name: su nombre, para saber de qué tipo es)
static bool g_vw_rise; // (abierta desde la lista: sube desde la pantalla de abajo)
static void vw_open(const char *full, const char *name)
{
	g_vw_rise = false;
	tex_free(&VW.tex);
	txt_free(&VW.doc);
	VW.t = 0;
	FEnt fe = {0};
	util_strlcpy(fe.name, name, sizeof fe.name);
	util_strlcpy(VW.path, full, sizeof VW.path);
	if (f_is_img(&fe)) {
		VW.kind = VW_IMG;
		u8 *px = NULL;
		VW.res = img_load_fit(full, 400, 240, &px, &VW.w, &VW.h, &VW.ow, &VW.oh);
		if (VW.res == IMG_OK && !tex_from_rgba(&VW.tex, px, VW.w, VW.h))
			VW.res = IMG_BAD;
		free(px);
		return;
	}
	// lo demás, como texto
	VW.kind = VW_NONE;
	VW.cur = VW.top = 0;
	VW.hlpos = 0;
	VW.drag = 0;
	util_strlcpy(VW.path, full, sizeof VW.path);
	int r = txt_load(&VW.doc, full);
	if (r != TXT_OK) {
		toast_icon(r == TXT_ERR_MEM ? _("No hay memoria suficiente para abrir este archivo") : _("No se pudo abrir este archivo"), IC_CLOSE, T.danger);
		return;
	}
	VW.kind = VW_TXT;
	VW.prot = !VW.cloud && V.protect_sys && fsx_is_system(full);
	VW.lang = hl_lang(f_ext(name));
	VW.hlv = 0;
}

static void vw_load(int idx)
{
	char full[700];
	f_full(idx, full, sizeof full);
	VW.cloud = false;
	VW.idx = idx;
	vw_open(full, F.e[idx].name);
}

// fotos de la carpeta, para pasar con ← →
static void vw_step(int d)
{
	g_vw_rise = false;
	if (VW.kind != VW_IMG)
		return;
	if (VW.cloud) {
		cl_view_step(d);
		return;
	}
	for (int k = 1; k < F.n; k++) {
		int i = (VW.idx + d * k + F.n * 4) % F.n;
		if (f_is_img(&F.e[i])) {
			vw_load(i);
			for (int v = 0; v < F.nv; v++) // la lista sigue a la foto
				if (F.v[v].kind == FV_ITEM && F.v[v].idx == i)
					F.sel = v;
			return;
		}
	}
}

// una línea lista para dibujar: tabuladores como espacios y, si es enorme, solo el principio
static void vt_line(int i, char *b, size_t n)
{
	size_t o = 0;
	for (const char *p = VW.doc.ln[i]; *p && o + 5 < n; p++) {
		if (*p == '\t') {
			memcpy(b + o, "    ", 4);
			o += 4;
		} else {
			b[o++] = *p;
		}
	}
	while (o > 0 && n > 0 && o + 5 >= n && ((u8)b[o - 1] & 0xC0) == 0x80) // sin partir un carácter
		o--;
	if (o > 0 && o + 5 >= n && (u8)b[o - 1] >= 0xC0)
		o--;
	b[o] = 0;
	if (!o)
		strcpy(b, " ");
}

#define VT_MAXROWS 16 // una línea larguísima no ocupa más que la pantalla

static float vt_gutter(void)
{
	char b[16];
	snprintf(b, sizeof b, "%d", VW.doc.n);
	return text_width(b, TS_SUB) + 16;
}

// estado del resaltado al empezar la línea i (se calcula una vez y se guarda)
static int vt_state(int i)
{
	if (VW.hlcap < VW.doc.n + 1) {
		int cap = VW.doc.n + 256, *h = realloc(VW.hls, cap * sizeof *h);
		if (!h)
			return 0;
		VW.hls = h, VW.hlcap = cap;
	}
	if (VW.hlv == 0)
		VW.hls[0] = 0, VW.hlv = 1;
	while (VW.hlv <= i) {
		int st = VW.hls[VW.hlv - 1];
		hl_line(VW.lang, VW.doc.ln[VW.hlv - 1], &st, NULL, 0);
		VW.hls[VW.hlv++] = st;
	}
	return VW.hls[i];
}

static u32 hl_color(int c)
{
	switch (c) {
	case HC_KEY: return T.accent2;
	case HC_STR: return T.ok;
	case HC_COM: return T.text3;
	case HC_NUM: return T.warn;
	case HC_TAG: return T.accent;
	case HC_ATTR: return col_lerp(T.accent, T.text, 0.35f);
	case HC_HEAD: return T.accent;
	default: return T.text;
	}
}

// una línea de código con colores; se parte por caracteres al llegar al ancho. Devuelve las filas
static int vt_code(int i, const char *b, float x, float y, float w, bool draw)
{
	static HlSpan sp[96];
	int st = vt_state(i);
	int ns = hl_line(VW.lang, b, &st, sp, 96);
	float lh = text_lineh(TS_SUB), cx = 0, rx = 0; // ancho usado en la fila y dónde empieza el trozo
	int rows = 1, row0 = 0, pl = 0;                 // inicio de la fila en b y bytes del trozo
	char piece[600];
#define VT_FLUSH(col)                                                                             \
	do {                                                                                          \
		if (pl && draw) {                                                                         \
			piece[pl] = 0;                                                                        \
			text_draw(piece, x + rx, y + (rows - 1) * lh, TS_SUB, col);                           \
		}                                                                                         \
		pl = 0;                                                                                   \
	} while (0)
	for (int k = 0; k < ns; k++) {
		const char *p = b + sp[k].start, *end = p + sp[k].len;
		u32 col = hl_color(sp[k].c);
		rx = text_width_n(b + row0, (int)(p - b) - row0, TS_SUB);
		while (p < end) {
			const char *q = p;
			u32 cp = utf8_next(&q);
			float gw = glyph_w(cp, TS_SUB);
			if (cx + gw > w && cx > 0) { // fila llena: sigue en la siguiente
				VT_FLUSH(col);
				if (rows == VT_MAXROWS)
					return rows;
				rows++, cx = 0, rx = 0, row0 = (int)(p - b);
			}
			if (pl + (q - p) >= (int)sizeof piece - 1) {
				VT_FLUSH(col);
				rx = text_width_n(b + row0, (int)(p - b) - row0, TS_SUB);
			}
			memcpy(piece + pl, p, q - p);
			pl += (int)(q - p);
			cx += gw;
			p = q;
		}
		VT_FLUSH(col);
	}
#undef VT_FLUSH
	return rows;
}

static int vt_rows(int i, float w)
{
	static char b[2400];
	vt_line(i, b, sizeof b);
	if (VW.lang)
		return vt_code(i, b, 0, 0, w, false);
	return text_wrap_lines(b, w, TS_SUB, VT_MAXROWS, 0, 0, 0, false);
}

// el texto arriba: bajo la cabecera, en una tarjeta con los números de línea a la izquierda
#define VT_CX 12.0f
#define VT_CY 26.0f
#define VT_CW (TOP_W - 24.0f)
#define VT_CH (SCR_H - VT_CY - 8.0f)
static int vt_visible(void)
{
	return (int)((VT_CH - 16) / text_lineh(TS_SUB));
}

static void vt_draw(void)
{
	draw_screen_bg(TOP_W);
	draw_header();
	float lh = text_lineh(TS_SUB), gw = vt_gutter() + 8, x = VT_CX + gw + 10, w = VT_CX + VT_CW - 14 - x;
	int vis = vt_visible();
	if (VW.cur >= VW.doc.n)
		VW.cur = VW.doc.n - 1;
	if (VW.cur < 0)
		VW.cur = 0;
	// la línea elegida siempre a la vista
	if (VW.cur < VW.top)
		VW.top = VW.cur;
	while (VW.top < VW.cur) {
		int r = 0;
		for (int i = VW.top; i <= VW.cur && r <= vis; i++)
			r += vt_rows(i, w);
		if (r <= vis)
			break;
		VW.top++;
	}
	// la tarjeta entra con un pequeño desliz al abrir
	float k = g_a11y.reduce_motion ? 1 : ease_out_cubic(fminf(1, VW.t / 0.35f)), cy = VT_CY + (1 - k) * 10;
	draw_shadow(VT_CX, cy + 3, VT_CW, VT_CH, 14, col_alpha(T.shadow, k));
	draw_surface(VT_CX, cy, VT_CW, VT_CH, 14, k);
	draw_rect(VT_CX + gw, cy + 8, 1, VT_CH - 16, col_alpha(T.divider, k));
	gfx_clip(VT_CX, cy + 4, VT_CW, VT_CH - 8);
	static char b[2400];
	static float hy = -1, hh; // el resaltado de la línea elegida se desliza
	float y = cy + 8;
	for (int i = VW.top; i < VW.doc.n && y < cy + VT_CH - 4; i++) {
		vt_line(i, b, sizeof b);
		int r = VW.lang ? vt_code(i, b, 0, 0, w, false) : text_wrap_lines(b, w, TS_SUB, VT_MAXROWS, 0, 0, 0, false);
		if (i == VW.cur) {
			float ty = y - 1, th = r * lh + 2;
			hy = hy < 0 || g_a11y.reduce_motion || fabsf(hy - ty) > 120 ? ty : approach(hy, ty, 22);
			hh = th;
		}
		y += r * lh;
	}
	if (VW.cur >= VW.top && hy >= 0) {
		draw_rrect(VT_CX + 4, hy, VT_CW - 8, hh, 6, col_alpha(T.text, (T.dark ? 0.10f : 0.055f) * k));
		draw_rrect(VT_CX + 4, hy, 3, hh, 1.5f, col_alpha(T.accent, k));
	}
	y = cy + 8;
	for (int i = VW.top; i < VW.doc.n && y < cy + VT_CH - 4; i++) {
		vt_line(i, b, sizeof b);
		int r = VW.lang ? vt_code(i, b, 0, 0, w, false) : text_wrap_lines(b, w, TS_SUB, VT_MAXROWS, 0, 0, 0, false);
		bool here = i == VW.cur;
		char num[12];
		snprintf(num, sizeof num, "%d", i + 1);
		text_draw_right(num, VT_CX + gw - 8, y, TS_SUB, col_alpha(here ? T.text : T.text3, k));
		if (VW.lang)
			vt_code(i, b, x, y, w, true);
		else
			text_wrap_lines(b, w, TS_SUB, VT_MAXROWS, x, y, col_alpha(T.text, k), true);
		y += r * lh;
	}
	gfx_clip_off();
	if (VW.doc.n > vis) { // barra de desplazamiento fina, dentro de la tarjeta
		float th = VT_CH - 20, vh = fmaxf(14, th * vis / (float)VW.doc.n);
		draw_rrect(VT_CX + VT_CW - 7, cy + 10 + (th - vh) * VW.top / (float)(VW.doc.n - 1), 3, vh, 1.5f, col_alpha(T.text3, 0.6f * k));
	}
}

static void vw_top(void)
{
	VW.t += g_dt;
	if (VW.kind == VW_IMG) {
		draw_rect(0, 0, TOP_W, SCR_H, 0xFF000000);
		if (VW.res == IMG_OK) { // al abrirla (o pasar a otra) aparece y se asienta desde un poco más grande
			float k = g_a11y.reduce_motion ? 1 : ease_out_cubic(fminf(1, VW.t / 0.3f)), s = 1.04f - 0.04f * k, dy = 0;
			if (g_vw_rise && !g_a11y.reduce_motion) { // la foto sube desde la pantalla de abajo, donde se tocó, y se asienta
				float r = ease_out_back(fminf(1, VW.t / 0.45f));
				s = 0.82f + 0.18f * r, dy = (1 - r) * 110, k = fminf(1, VW.t / 0.15f);
			}
			float w = VW.w * s, h = VW.h * s;
			draw_texture(&VW.tex, (TOP_W - w) / 2.0f, (SCR_H - h) / 2.0f + dy, w, h, k);
		} else
			text_draw_center(VW.res == IMG_TOO_BIG ? _("La imagen es demasiado grande para mostrarla en la consola") : _("No se pudo abrir la imagen"),
			                 TOP_W / 2, SCR_H / 2 - 8, TS_BODY, 0xFFAAAAAA);
		// pie con el nombre, que se desvanece a los 3 s
		float a = clampf((3.5f - VW.t) / 0.5f, 0, 1);
		if (a > 0.01f) { // en una pastilla oscura que sube un poco al aparecer
			char cap[200];
			if (VW.res == IMG_OK)
				snprintf(cap, sizeof cap, "%s  ·  %d × %d", vw_name(), VW.ow, VW.oh);
			else
				util_strlcpy(cap, vw_name(), sizeof cap);
			float in = g_a11y.reduce_motion ? 1 : ease_out_cubic(fminf(1, VW.t / 0.35f));
			float w = fminf(text_width(cap, TS_SUB) + 28, TOP_W - 24), y = SCR_H - 34 + (1 - in) * 8;
			draw_rrect(TOP_W / 2 - w / 2, y, w, 24, 12, col_alpha(0xFF000000, 0.6f * a * in));
			text_draw_center_clip(cap, TOP_W / 2, y + 12 - text_lineh(TS_SUB) / 2, w - 20, TS_SUB, col_alpha(0xFFFFFFFF, a * in));
		}
		return;
	}
	vt_draw();
}

static void vw_save(bool force);

// ¿se está escribiendo desde la web en el documento abierto?
static bool live_here(char *who, size_t n)
{
	char p[700];
	char dev[48];
	if (VW.kind != VW_TXT || !live_active(dev, sizeof dev))
		return false;
	u32 rev;
	int cur;
	bool d, ok;
	free(live_get(0xFFFFFFFF, &rev, &cur, &d, &ok, p, sizeof p)); // solo la ruta
	if (strcmp(p, VW.path))
		return false;
	if (who)
		util_strlcpy(who, dev, n);
	return true;
}

static void vw_bottom_text(void)
{
	bool ed = vw_editable();
	int n = VW.doc.n;
	float k = g_a11y.reduce_motion ? 1 : ease_out_cubic(fminf(1, VW.t / 0.35f));
	// cabecera: ‹ y el nombre (cierra); a la derecha «Guardar» (START) y el menú del archivo (⋮)
	FEnt ce = {0};
	if (VW.cloud)
		util_strlcpy(ce.name, VW.citem.name, sizeof ce.name);
	const char *nm = VW.cloud ? ce.name : F.e[VW.idx].name;
	float rx = BOT_W - 8;
	bool menu, save = false;
	rx = f_hpill(rx, NULL, IC_DOTS, false, T.text, 0, NULL);
	menu = tap(rx - 3, 0, 32, VIEW_Y);
	if (ed) {
		bool dirty = VW.doc.dirty;
		float sx = f_hpill(rx - 6, _("Guardar"), IC_CHECK, true, dirty ? T.on_fill : col_alpha(T.text3, 0.8f), dirty ? T.fill : 0, NULL);
		save = dirty && tap(sx - 3, 0, rx - 6 - sx + 6, VIEW_Y);
		rx = sx;
	}
	bool bp = touch_in(0, 0, rx - 8, VIEW_Y);
	float tw = fminf(text_width(nm, TS_TITLE), rx - 50);
	if (bp)
		draw_rrect(6, 4, tw + 36, 24, 12, T.surface);
	draw_icon(IC_CHEV_LEFT, 20, 16, 14, T.accent);
	text_draw_clip(nm, 32, 7, rx - 44, TS_TITLE, T.text);
	bool close = tap(0, 0, rx - 8, VIEW_Y);
	// estado: la línea (y «Sin guardar»), o por qué es de solo lectura, en una pastilla
	g_fa = k;
	const char *ro = VW.prot ? _("Solo lectura: carpeta protegida")
	               : VW.doc.ro == TXT_RO_BIN ? _("Solo lectura: no es un archivo de texto")
	               : VW.doc.ro == TXT_RO_ENC ? _("Solo lectura: el texto no está en UTF-8")
	               : VW.doc.ro == TXT_RO_BIG ? (VW.doc.cut ? _("Solo lectura: archivo demasiado grande (se muestra el principio)") : _("Solo lectura: archivo demasiado grande"))
	               : NULL;
	char who[48], t[128];
	if (ro)
		ui_chip(12, 34, ro, IC_LOCK, true, T.warn, col_lerp(T.bg, T.warn, 0.14f), true, k);
	else if (live_here(who, sizeof who)) { // alguien escribe desde el PC en este mismo documento
		snprintf(t, sizeof t, _("Edición en directo: %s"), who);
		ui_chip(12, 34, t, IC_GLOBE, true, T.accent, col_lerp(T.bg, T.accent, 0.14f), true, k);
	} else {
		snprintf(t, sizeof t, _("Línea %d de %d"), VW.cur + 1, n);
		f_upper(t);
		f_caps(t, 24, 38, BOT_W - 48);
		static float pop; // «Sin guardar» aparece con un pequeño fundido
		pop = !VW.doc.dirty ? 0 : g_a11y.reduce_motion ? 1 : approach(pop, 1, 10);
		if (VW.doc.dirty) {
			ui_chip(32 + text_width(t, TS_CAPS), 32, _("Sin guardar"), IC_PEN, false, T.warn, col_lerp(T.bg, T.warn, 0.14f), true, k * pop);
		}
	}
	// las líneas de alrededor, en una tarjeta: tocar una la elige; tocar la elegida la edita; arrastrar desplaza
	const float LY = 58, RH = 20;
	const int LR = ed ? 4 : 6;
	int first = VW.cur - 1;
	if (first > n - LR)
		first = n - LR;
	if (first < 0)
		first = 0;
	float cy = LY + (1 - k) * 8;
	draw_shadow(12, cy + 3, BOT_W - 24, LR * RH + 8, 12, FA(T.shadow));
	draw_surface(12, cy, BOT_W - 24, LR * RH + 8, 12, k);
	float gw = text_width("0000", TS_SUB);
	gfx_clip(12, cy, BOT_W - 24, LR * RH + 8);
	static char b[2400];
	static float hl = -1; // el resaltado se desliza de una línea a otra
	int edit = -1;
	float target = cy + 4 + (VW.cur - first) * RH;
	hl = hl < 0 || g_a11y.reduce_motion || fabsf(hl - target) > 3 * RH ? target : approach(hl, target, 22);
	f_hl(15, hl, BOT_W - 30, RH, 7, U.buttons);
	for (int j = 0; j < LR && first + j < n; j++) {
		int i = first + j;
		float y = cy + 4 + j * RH;
		char num[12];
		snprintf(num, sizeof num, "%d", i + 1);
		text_draw_right(num, 20 + gw, y + 2, TS_SUB, FA(i == VW.cur ? T.text : T.text3));
		vt_line(i, b, 400);
		text_draw_clip(b, 30 + gw, y + 2, BOT_W - 54 - gw, TS_SUB, FA(T.text));
		if (tap(12, y, BOT_W - 24, RH)) {
			if (i == VW.cur && ed)
				edit = i;
			VW.cur = i;
		}
	}
	gfx_clip_off();
	if (g_touch.held && g_touch.drag && g_touch.sy >= LY && g_touch.sy < LY + LR * RH + 8) {
		VW.drag += g_touch.y - g_touch.py;
		while (VW.drag >= RH && VW.cur > 0)
			VW.drag -= RH, VW.cur--;
		while (VW.drag <= -RH && VW.cur < n - 1)
			VW.drag += RH, VW.cur++;
	} else {
		VW.drag = 0;
	}
	// botones en tarjetas: dos filas de cinco; en la esquina, el botón de la consola que hace lo mismo
	enum { B_LINE, B_BLOCK, B_ADD, B_DEL, B_DUP, B_UNDO, B_REDO, B_UP, B_DOWN, B_FIND, B_PGUP, B_PGDN };
	const float BY = LY + LR * RH + 16, BH = ed ? 36 : 44;
	int hit = -1;
	struct {
		int id;
		IconId ic;
		const char *g, *t;
		bool on;
	} B[10];
	int nb = 0;
	if (ed) {
		B[nb++] = (typeof(B[0])){B_LINE, IC_PEN, GLYPH_A, _("Línea"), true};
		B[nb++] = (typeof(B[0])){B_BLOCK, IC_NOTE, "SEL", _("Bloque"), true};
		B[nb++] = (typeof(B[0])){B_ADD, IC_PLUS, GLYPH_X, _("Añadir"), true};
		B[nb++] = (typeof(B[0])){B_DEL, IC_TRASH, GLYPH_Y, _("Borrar"), true};
		B[nb++] = (typeof(B[0])){B_DUP, IC_DUP, NULL, _("Duplicar"), true};
		B[nb++] = (typeof(B[0])){B_UNDO, IC_UNDO, GLYPH_L, _("Deshacer"), txt_can_undo(&VW.doc)};
		B[nb++] = (typeof(B[0])){B_REDO, IC_REDO, GLYPH_R, _("Rehacer"), txt_can_redo(&VW.doc)};
		B[nb++] = (typeof(B[0])){B_UP, IC_UP, NULL, _("Subir"), VW.cur > 0};
		B[nb++] = (typeof(B[0])){B_DOWN, IC_DOWN, NULL, _("Bajar"), VW.cur < n - 1};
		B[nb++] = (typeof(B[0])){B_FIND, IC_SEARCH, NULL, _("Buscar"), true};
	} else {
		B[nb++] = (typeof(B[0])){B_PGUP, IC_UP, NULL, _("Página anterior"), true};
		B[nb++] = (typeof(B[0])){B_PGDN, IC_DOWN, NULL, _("Página siguiente"), true};
		B[nb++] = (typeof(B[0])){B_FIND, IC_SEARCH, NULL, _("Buscar"), true};
	}
	int cols = ed ? 5 : 3;
	float bw = (BOT_W - 24 - (cols - 1) * 6) / (float)cols;
	for (int j = 0; j < nb; j++) {
		int r = j / cols, c = j % cols;
		float e2 = f_stagger(fminf(1, VW.t / 0.6f), j), bx = 12 + c * (bw + 6), by = BY + r * 40 + (1 - e2) * 8;
		g_fa = e2;
		bool on = B[j].on, p = on && touch_in(bx, BY + r * 40, bw, BH), dg = B[j].id == B_DEL;
		float oa = on ? 1 : 0.45f;
		draw_shadow(bx, by + 2, bw, BH, 11, FA(col_alpha(T.shadow, 0.6f)));
		draw_surface(bx, by + (p ? 1 : 0), bw, BH, 11, g_fa);
		if (p)
			draw_rrect(bx, by + 1, bw, BH, 11, FA(col_alpha(T.text, 0.06f)));
		u32 c1 = col_alpha(dg ? T.danger : T.text, oa), c2 = col_alpha(dg ? T.danger : T.text2, oa);
		draw_icon(B[j].ic, bx + bw / 2, by + 12 + (p ? 1 : 0), 13, FA(c1));
		if (B[j].g && U.buttons) { // la insignia del botón de la consola
			float gw2 = fmaxf(14, text_width(B[j].g, 0.24f) + 6);
			draw_rrect(bx + bw - gw2 - 3, by + 3, gw2, 11, 5.5f, FA(T.surface2));
			text_draw_center(B[j].g, bx + bw - 3 - gw2 / 2, by + 8.5f - text_lineh(0.24f) / 2, 0.24f, FA(T.text2));
		}
		text_draw_center_clip(B[j].t, bx + bw / 2, by + (ed ? 23 : 27) + (p ? 1 : 0), bw - 4, 0.32f, FA(c2));
		if (on && tap(bx, BY + r * 40, bw, BH))
			hit = B[j].id;
	}
	g_fa = 1;
	// botones de la consola
	int page = vt_visible() - 1;
	if (g_krepeat & KEY_UP)
		VW.cur--;
	if (g_krepeat & KEY_DOWN)
		VW.cur++;
	if ((g_krepeat & KEY_LEFT) || hit == B_PGUP)
		VW.cur -= page, VW.top -= page;
	if ((g_krepeat & KEY_RIGHT) || hit == B_PGDN)
		VW.cur += page, VW.top += page;
	VW.cur = VW.cur < 0 ? 0 : VW.cur >= n ? n - 1 : VW.cur;
	VW.top = VW.top < 0 ? 0 : VW.top > VW.cur ? VW.cur : VW.top;
	int r = -1;
	if (ed && (hit == B_LINE || edit >= 0 || (g_kdown & KEY_A)))
		U.want_txt = 1;
	else if (ed && (hit == B_ADD || (g_kdown & KEY_X)))
		U.want_txt = 2;
	else if (ed && (hit == B_BLOCK || (g_kdown & KEY_SELECT)))
		U.want_txt = 3;
	else if (hit == B_FIND)
		U.want_txt = 4;
	else if (ed && (hit == B_DEL || (g_kdown & KEY_Y))) {
		txt_remove(&VW.doc, VW.cur);
		if (VW.cur >= VW.doc.n)
			VW.cur = VW.doc.n - 1;
	} else if (ed && hit == B_DUP) {
		if (txt_insert(&VW.doc, VW.cur + 1, VW.doc.ln[VW.cur]))
			VW.cur++;
	} else if (ed && (hit == B_UP || hit == B_DOWN)) {
		int d = hit == B_UP ? -1 : 1;
		if (txt_move(&VW.doc, VW.cur, d))
			VW.cur += d;
	} else if (ed && (hit == B_UNDO || (g_kdown & KEY_L))) {
		if ((r = txt_undo(&VW.doc)) >= 0)
			VW.cur = r < VW.doc.n ? r : VW.doc.n - 1;
	} else if (ed && (hit == B_REDO || (g_kdown & KEY_R))) {
		if ((r = txt_redo(&VW.doc)) >= 0)
			VW.cur = r < VW.doc.n ? r : VW.doc.n - 1;
	} else if (menu) {
		vw_menu();
	} else if (save || (ed && VW.doc.dirty && (g_kdown & KEY_START))) {
		vw_save(false);
	} else if (close || (g_kdown & KEY_B)) {
		vw_try_close();
	}
	if (VW.doc.pos != VW.hlpos) { // cambió el texto: los comentarios de varias líneas pueden moverse
		VW.hlpos = VW.doc.pos;
		VW.hlv = 0;
	}
}

static void vw_bottom(void)
{
	draw_screen_bg(BOT_W);
	if (VW.kind == VW_TXT) {
		vw_bottom_text();
		return;
	}
	FEnt ce = {0}; // (de la nube: su nombre y tamaño)
	if (VW.cloud)
		util_strlcpy(ce.name, VW.citem.name, sizeof ce.name), ce.size = VW.citem.size;
	const FEnt *e = VW.cloud ? &ce : &F.e[VW.idx];
	IconId ic;
	u32 col;
	f_kind(e, &ic, &col);
	float k = g_a11y.reduce_motion ? 1 : ease_out_cubic(fminf(1, VW.t / 0.35f));
	g_fa = k;
	// arriba: la foto en pequeño, qué es, el nombre y sus medidas
	const float PS = 56, px = 16, py = 40;
	if (VW.res == IMG_OK) {
		float s = fmaxf(PS / VW.w, PS / VW.h), tw = VW.w * s, th = VW.h * s;
		draw_shadow(px, py + 2, PS, PS, 12, FA(T.shadow));
		gfx_clip(px, py, PS, PS);
		draw_texture_round(&VW.tex, px + PS / 2 - tw / 2, py + PS / 2 - th / 2, tw, th, 12, k);
		gfx_clip_off();
	} else {
		draw_tile_body(px, py, PS, k);
		draw_icon(ic, px + PS / 2, py + PS / 2, PS * 0.42f, FA(col));
	}
	char cap[96], sub[64], sz[24];
	f_type_text(e, cap, sizeof cap);
	f_upper(cap);
	f_caps(cap, 86, 44, BOT_W - 100);
	text_draw_clip(e->name, 86, 57, BOT_W - 100, 0.56f, FA(T.text));
	util_fmt_size(sz, sizeof sz, e->size);
	if (VW.res == IMG_OK)
		snprintf(sub, sizeof sub, "%d × %d · %s", VW.ow, VW.oh, sz);
	else
		util_strlcpy(sub, sz, sizeof sub);
	text_draw_clip(sub, 86, 79, BOT_W - 100, TS_SUB, FA(T.text2));
	// botones grandes en tarjetas: anterior, opciones y siguiente; debajo, cerrar
	const float BY = 114, BH = 62, bw = (BOT_W - 28 - 16) / 3.0f;
	struct { const char *t; IconId ic; } B[3] = {
		{_("Anterior"), IC_CHEV_LEFT}, {_("Opciones"), IC_MENU}, {_("Siguiente"), IC_CHEV_RIGHT}};
	int hit = -1;
	for (int j = 0; j < 3; j++) {
		float e2 = f_stagger(fminf(1, VW.t / 0.5f), j), bx = 14 + j * (bw + 8), by = BY + (1 - e2) * 10;
		g_fa = e2;
		bool p = touch_in(bx, BY, bw, BH);
		draw_shadow(bx, by + 3, bw, BH, 16, FA(T.shadow));
		draw_surface(bx, by + (p ? 1 : 0), bw, BH, 16, g_fa);
		if (p)
			draw_rrect(bx, by + 1, bw, BH, 16, FA(col_alpha(T.text, 0.06f)));
		draw_icon(B[j].ic, bx + bw / 2, by + 22 + (p ? 1 : 0), 18, FA(T.text));
		text_draw_center_clip(B[j].t, bx + bw / 2, by + 38 + (p ? 1 : 0), bw - 8, TS_SUB, FA(T.text2));
		if (tap(bx, BY, bw, BH))
			hit = j;
	}
	g_fa = k;
	bool close = f_btn(14, 190, BOT_W - 28, 32, GLYPH_B, _("Cerrar"), 1, false);
	g_fa = 1;
	if (hit == 0 || (g_krepeat & KEY_LEFT))
		vw_step(-1);
	if (hit == 2 || (g_krepeat & KEY_RIGHT))
		vw_step(1);
	// deslizar el dedo para pasar de foto
	if (g_touch.up && g_touch.drag && fabsf((float)(g_touch.x - g_touch.sx)) > 50)
		vw_step(g_touch.x < g_touch.sx ? 1 : -1);
	if (hit == 1 || (g_kdown & KEY_Y)) {
		g_kdown &= ~KEY_Y;
		vw_menu();
	} else if (close || (g_kdown & KEY_B)) {
		vw_close();
	}
}

static void vw_save(bool force)
{
	bool d;
	u64 sz = 0;
	// si alguien lo cambió desde la web mientras se editaba, se avisa antes de pisarlo
	if (!force && fsx_stat(VW.path, &d, &sz) == 0 && sz != VW.doc.size) {
		dialog_open(DLG_TXTOVER, _("El archivo se modificó mientras lo editabas"),
		            _("Se modificó desde otro dispositivo. Si guardas, esos cambios se perderán."), _("Guardar de todos modos"), true);
		return;
	}
	if (txt_save(&VW.doc, VW.path) != TXT_OK) {
		toast_icon(_("No se pudo guardar"), IC_CLOSE, T.danger);
		return;
	}
	if (fsx_stat(VW.path, &d, &sz) == 0)
		VW.doc.size = sz;
	if (VW.cloud) { // de la nube: se vuelve a subir, en lugar del que había
		cloud_upload_replace(VW.path + 5 * !strncmp(VW.path, "sdmc:", 5), VW.cparent);
		toast_icon(_("Guardado. Subiendo a OneDrive…"), IC_UPLOAD, T.ok);
		return;
	}
	state_lock();
	event_add(EV_EDIT, vw_name(), G.console, sz);
	G.rev++;
	state_unlock();
	toast_icon(_("Guardado"), IC_CHECK, T.ok);
}

// un CIA no se abre de un solo toque (su tarjeta es la de instalar): el primer toque lo marca
// y el segundo, ya marcado, lo abre. Con A se abre el marcado, como siempre
static int f_tap_open(int vi)
{
	const FEnt *e = &F.e[F.v[vi].idx];
	if (vi != F.sel && !e->dir && is_cia_ext(f_ext(e->name))) {
		F.sel = vi;
		return -1;
	}
	return vi;
}

// abrir: carpeta → entra; foto o texto → visor; CIA → su tarjeta de instalar; lo demás → opciones
static bool f_open_item(int vi)
{
	F.sel = vi;
	const FEnt *e = &F.e[F.v[vi].idx];
	char full[700];
	f_full(F.v[vi].idx, full, sizeof full);
	if (e->dir) {
		if (strlen(full) < sizeof F.path)
			f_load(full);
	} else if (rd_kind(full) >= 0 && rd_kind(full) != RK_TXT) { // PDF, CBZ, EPUB y DOCX: en el Lector
		rv_open(full, U.app);
	} else if (f_is_img(e) || f_is_txt(e)) {
		vw_load(F.v[vi].idx);
		g_vw_rise = true;
	} else if (!strcasecmp(f_ext(e->name), "zip")) {
		zs_open(full);
	} else if (music_is_audio(e->name) && !F.search) { // la carpeta es la lista, en el orden en que se ve
		static char names[500][256];
		int n = 0, start = 0;
		for (int i = 0; i < F.nv && n < 500; i++)
			if (F.v[i].kind == FV_ITEM && !F.e[F.v[i].idx].dir && music_is_audio(F.e[F.v[i].idx].name)) {
				if (i == vi)
					start = n;
				util_strlcpy(names[n++], F.e[F.v[i].idx].name, sizeof names[0]);
			}
		if (!music_play(F.path, names, n, start)) {
			MusicState ms;
			music_get(&ms);
			toast_icon(!strcmp(ms.err, "no_dsp") ? _("Sin sonido: falta el firmware DSP (dspfirm.cdc)") : _("No se pudo reproducir"), IC_CLOSE, T.danger);
		}
	} else if (is_cia_ext(f_ext(e->name)) && strlen(full) < 256) {
		char err[24] = "";
		if (ins_request(full, G.console, false, err, sizeof err) < 0)
			toast_icon(!strcmp(err, "system_title") ? _("Por seguridad, no se instalan títulos del sistema") : !strcmp(err, "already") ? _("Ya está pendiente de instalación en la consola")
			                                                                                                  : _("La consola no reconoce este CIA"),
			           IC_CLOSE, T.danger);
		else
			ins_refresh(); // sale la tarjeta de instalar, con su icono y su versión
	} else {
		f_menu_open();
	}
	return true;
}

// ---- abrir lo de la nube como en Archivos: fotos y textos en el visor, música en el reproductor, páginas en el
// navegador, ZIP en su hoja y CIA instalándose. Se baja primero (a CLOUD_CACHE; un ZIP, a /Descargas, para
// extraerlo ahí) y se abre al terminar; mientras, una tarjeta con el progreso que se puede cancelar
enum { CO_NONE, CO_VIEW, CO_MUSIC, CO_HTML, CO_ZIP, CO_DOC, CO_TEXT, CO_READ };
static struct {
	int kind;          // qué se hace al terminar de bajarlo
	CloudItem it;
	char parent[64];
	u32 seen;          // open_rev ya atendido
	int mu_wait;       // música: vueltas que se espera a que empiece a sonar para enseñar el reproductor
} CO;

// bajarlo (o abrirlo en memoria) y, al llegar, abrirlo de esa forma (CO_*)
static void cl_open_as(const CloudItem *c, int k)
{
	FEnt fe = {0};
	util_strlcpy(fe.name, c->name, sizeof fe.name);
	CO.kind = k;
	CO.it = *c;
	util_strlcpy(CO.parent, cl_parent(), sizeof CO.parent);
	// sin bajarlo a la SD (en memoria): los documentos se abren en cuanto llega lo primero; las fotos, en cuanto
	// llegan enteras. Los textos (se editan y se guardan), las páginas y los ZIP, a la caché, como antes
	bool mem = k == CO_DOC || (k == CO_VIEW && f_is_img(&fe));
	if (!(mem ? cloud_open_stream(c, k == CO_VIEW) : cloud_open(c, k == CO_ZIP ? DL_DIR : CLOUD_CACHE))) {
		CO.kind = CO_NONE;
		toast_icon(_("Espera a que termine de abrirse el archivo anterior"), IC_CLOCK, T.text2);
	}
}

// la música, como en la SD: la carpeta entera es la lista, en el orden en que se ve. La primera empieza a sonar
// mientras llega y cada una de las siguientes se pide a OneDrive cuando le toca
static void cl_play_folder(int i)
{
	char (*names)[256] = malloc((size_t)(CLU.n ? CLU.n : 1) * sizeof *names);
	if (!names)
		return;
	int n = 0, start = 0;
	for (int j = 0; j < CLU.n; j++)
		if (!CLU.it[j].dir && music_is_audio(CLU.it[j].name)) {
			if (j == i)
				start = n;
			snprintf(names[n++], sizeof names[0], "od:%s/%s", CLU.it[j].id, CLU.it[j].name);
		}
	bool ok = n && music_play("", names, n, start);
	free(names);
	if (ok)
		CO.mu_wait = 300; // (el reproductor sale en cuanto empiece)
	else {
		MusicState ms;
		music_get(&ms);
		toast_icon(!strcmp(ms.err, "no_dsp") ? _("Sin sonido: falta el firmware DSP (dspfirm.cdc)") : _("No se pudo reproducir"), IC_CLOSE, T.danger);
	}
}

static void cl_open_item(int i)
{
	if (i < 0 || i >= CLU.n)
		return;
	const CloudItem *c = &CLU.it[i];
	if (c->dir) {
		cloud_list(c->id, c->name);
		return;
	}
	const char *ext = f_ext(c->name);
	if (is_cia_ext(ext)) { // se instala mientras baja, como al pedirlo desde Descargas
		cloud_download(c);
		toast_icon(_("Instalando desde OneDrive. Puedes seguir el progreso en Descargas."), IC_DOWNLOAD, T.ok);
		return;
	}
	if (music_is_audio(c->name)) {
		cl_play_folder(i);
		return;
	}
	FEnt fe = {0};
	util_strlcpy(fe.name, c->name, sizeof fe.name);
	int rk = rd_kind(c->name);
	int k = rk >= 0 && rk != RK_TXT                                                                        ? CO_DOC // (PDF, CBZ, EPUB y DOCX: en el Lector)
	        : f_is_img(&fe) || f_is_txt(&fe) || !strcasecmp(ext, "html") || !strcasecmp(ext, "htm") ? CO_VIEW // (las páginas, como texto)
	        : !strcasecmp(ext, "zip")                                                                ? CO_ZIP
	                                                                                                 : CO_NONE;
	if (k == CO_NONE) { // como en Archivos: lo que no se abre, sus opciones
		CLU.om = CLU.om_just = true, CLU.om_sel = 0, CLU.om_item = i;
		return;
	}
	cl_open_as(c, k);
}

// cuando termina de bajarse, se abre
static void cl_open_poll(void)
{
	if (CLU.info.open_rev == CO.seen)
		return;
	CO.seen = CLU.info.open_rev;
	int k = CO.kind;
	CO.kind = CO_NONE;
	if (!k)
		return;
	if (!CLU.info.open_ok) {
		char m[220];
		snprintf(m, sizeof m, _("No se pudo abrir «%s»"), CO.it.name);
		toast_icon(m, IC_CLOSE, T.danger);
		return;
	}
	const char *p = CLU.info.open_path;
	if (k == CO_VIEW || k == CO_TEXT) { // (como texto: lo que no sea una foto)
		VW.cloud = true;
		VW.citem = CO.it;
		util_strlcpy(VW.cparent, CO.parent, sizeof VW.cparent);
		VW.idx = -1;
		vw_open(p, CO.it.name);
	} else if (k == CO_HTML)
		br_open_file(p);
	else if (k == CO_ZIP)
		zs_open(p);
	else if (k == CO_DOC || k == CO_READ) // (en el Lector; al cerrarlo, de vuelta a la Nube)
		rv_open(p, U.app);
	else if (nf_is(p)) { // la música, mientras llega
		static char one[1][256];
		util_strlcpy(one[0], p, sizeof one[0]);
		if (music_play("", one, 1, 0))
			CO.mu_wait = 300;
		else
			toast_icon(_("No se pudo reproducir"), IC_CLOSE, T.danger);
	} else {
		static char one[1][256];
		char dir[700];
		util_strlcpy(dir, p, sizeof dir);
		char *sl = strrchr(dir, '/');
		util_strlcpy(one[0], sl ? sl + 1 : dir, sizeof one[0]);
		if (sl)
			*sl = 0;
		if (music_play(dir, one, 1, 0))
			CO.mu_wait = 300; // (el reproductor sale en cuanto suene)
		else
			toast_icon(_("No se pudo reproducir"), IC_CLOSE, T.danger);
	}
}

// la tarjeta de «Abriendo…», como las de Archivos: aparece con un pequeño rebote, el icono de lo que es, el nombre,
// lo que lleva en una barra metálica y «Cancelar» (también con B)
static void cl_item_icon(const CloudItem *c, IconId *ic, u32 *col);
static void cl_open_overlay(void)
{
	static float an;
	an = approach(an, CLU.info.opening ? 1 : 0, 12);
	if (an < 0.01f)
		return;
	float a = ease_out_cubic(an), k = g_a11y.reduce_motion ? a : ease_out_back(an);
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a));
	const float w = 276, h = 172, x = (BOT_W - w) / 2, y0 = (SCR_H - h) / 2;
	float sc = 0.9f + 0.1f * k, cw = w * sc, ch = h * sc, cx = BOT_W / 2 - cw / 2, y = y0 + (h - ch) / 2;
	g_fa = a;
	draw_shadow(cx, y + 3, cw, ch, 20, FA(T.shadow));
	draw_surface(cx, y, cw, ch, 20, a);
	if (sc > 0.97f) {
		y = y0;
		IconId ic;
		u32 col;
		cl_item_icon(&CO.it, &ic, &col);
		f_kicon(ic, col, BOT_W / 2 - 20, y + 16, 40, 10);
		char cap[64];
		util_strlcpy(cap, _("Abriendo desde OneDrive"), sizeof cap);
		f_upper(cap);
		text_draw_center_clip(cap, BOT_W / 2, y + 64, w - 40, TS_CAPS, FA(T.text3));
		text_draw_center_clip(CLU.info.open_name, BOT_W / 2, y + 77, w - 40, 0.56f, FA(T.text));
		u64 got = CLU.info.open_got, tot = CLU.info.open_size;
		float f = tot ? clampf((float)((double)got / tot), 0, 1) : 0;
		static float shown;
		shown = g_a11y.reduce_motion ? f : approach(shown, f, 10);
		draw_metal_bar(x + 24, y + 106, w - 48, 6, shown, a);
		char ga[24], gb[24], l[64], pc[16];
		util_fmt_size(ga, sizeof ga, got), util_fmt_size(gb, sizeof gb, tot);
		snprintf(l, sizeof l, _("%s de %s"), ga, gb);
		snprintf(pc, sizeof pc, "%d %%", (int)(f * 100 + 0.5f));
		text_draw(l, x + 24, y + 116, TS_SUB, FA(T.text3));
		text_draw_right(pc, x + w - 24, y + 116, TS_SUB, FA(T.text3));
		if (CLU.info.opening && (f_btn(x + 24, y + h - 44, w - 48, 30, GLYPH_B, _("Cancelar"), 1, U.buttons) || (g_kdown & KEY_B))) {
			cloud_open_cancel();
			CO.kind = CO_NONE;
		}
	}
	g_fa = 1;
	g_kdown = 0;
	g_touch.up = false;
}

static void cl_open_abort(void)
{
	if (CO.kind != CO_NONE) {
		CO.kind = CO_NONE;
		cloud_open_cancel();
	}
}

static int cl_index_of(const char *id)
{
	for (int i = 0; i < CLU.n; i++)
		if (!strcmp(CLU.it[i].id, id))
			return i;
	return -1;
}

static void cl_view_step(int d)
{
	int i = cl_index_of(VW.citem.id);
	if (i < 0)
		return;
	for (int k = 1; k < CLU.n; k++) {
		int j = (i + d * k + CLU.n * 4) % CLU.n;
		FEnt fe = {0};
		util_strlcpy(fe.name, CLU.it[j].name, sizeof fe.name);
		if (!CLU.it[j].dir && f_is_img(&fe)) {
			CLU.l.sel = j;
			cl_open_item(j);
			return;
		}
	}
}

static void cl_view_menu(void)
{
	int i = cl_index_of(VW.citem.id);
	if (i >= 0)
		CLU.om = CLU.om_just = true, CLU.om_sel = 0, CLU.om_item = i;
}

// ---- miniaturas para la lista y la vista de iconos: fotos e iconos de CIA y 3DSX.
// Se leen en otro hilo, de una en una, para que desplazarse no se trabe; la textura se crea aquí
#define TH_N 48  // cuántas se guardan (las menos usadas se van)
#define TH_S 56  // tamaño máximo
enum { TK_NONE, TK_IMG, TK_CIA, TK_3DSX, TK_TITLE };
static struct {
	char name[128];
	u64 mtime;
	Texture t;
	bool fail, pend;
	u32 used;
} TH[TH_N];
static char th_dir[512];
static u32 th_frame;
static struct {
	Thread thr;
	LightEvent ev;
	volatile bool quit;
	volatile int st; // 0 libre, 1 pedido, 2 listo
	char path[700];
	int kind, slot;
	bool stale;      // se cambió de carpeta mientras se leía: se tira
	u8 *rgba;
	u16 px[48 * 48];
	int w, h;
	bool ok;
} TJ;

static void th_thread(void *arg)
{
	(void)arg;
	while (!TJ.quit) {
		LightEvent_Wait(&TJ.ev);
		if (TJ.quit)
			break;
		if (TJ.st != 1)
			continue;
		TJ.ok = false;
		TJ.rgba = NULL;
		if (TJ.kind == TK_IMG) {
			int ow, oh;
			TJ.ok = img_load_fit(TJ.path, TH_S, TH_S, &TJ.rgba, &TJ.w, &TJ.h, &ow, &oh) == IMG_OK;
		} else if (TJ.kind == TK_CIA) {
			TJ.ok = ins_icon(TJ.path, TJ.px);
		} else if (TJ.kind == TK_TITLE) {
			TJ.ok = title_icon(strtoull(TJ.path + 2, NULL, 16), TJ.px);
		} else {
			char t[64], p[64];
			TJ.ok = smdh_3dsx(TJ.path, t, sizeof t, p, sizeof p, TJ.px);
		}
		TJ.st = 2;
	}
}

static void th_exit(void)
{
	if (!TJ.thr)
		return;
	TJ.quit = true;
	LightEvent_Signal(&TJ.ev);
	threadJoin(TJ.thr, 2000000000ull);
	threadFree(TJ.thr);
	TJ.thr = NULL;
	free(TJ.rgba);
	for (int i = 0; i < TH_N; i++)
		tex_free(&TH[i].t);
}

static int th_kind(const FEnt *e)
{
	if (F.titles)
		return TK_TITLE;
	if (e->dir)
		return TK_NONE;
	const char *x = f_ext(e->name);
	return f_is_img(e) ? TK_IMG : is_cia_ext(x) ? TK_CIA : !strcasecmp(x, "3dsx") ? TK_3DSX : TK_NONE;
}

// una vez por frame: recoge lo leído y, si la carpeta cambió, olvida lo de la anterior
static void th_poll(void)
{
	th_frame++;
	if (strcmp(th_dir, F.path)) {
		util_strlcpy(th_dir, F.path, sizeof th_dir);
		for (int i = 0; i < TH_N; i++) {
			tex_free(&TH[i].t);
			memset(&TH[i], 0, sizeof TH[i]);
		}
		if (TJ.st)
			TJ.stale = true;
	}
	if (TJ.st != 2)
		return;
	if (!TJ.stale && TH[TJ.slot].pend) {
		TH[TJ.slot].pend = false;
		bool ok = TJ.ok && (TJ.kind == TK_IMG ? tex_from_rgba(&TH[TJ.slot].t, TJ.rgba, TJ.w, TJ.h) : tex_from_rgb565(&TH[TJ.slot].t, TJ.px, 48, 48));
		TH[TJ.slot].fail = !ok;
	}
	free(TJ.rgba);
	TJ.rgba = NULL;
	TJ.stale = false;
	TJ.st = 0;
}

// la miniatura de un elemento a la vista; si no está, se pide y por ahora sale su icono
static const Texture *th_get(int idx)
{
	const FEnt *e = &F.e[idx];
	int kind = th_kind(e);
	if (!kind)
		return NULL;
	int lru = -1;
	for (int i = 0; i < TH_N; i++) {
		if (TH[i].name[0] && !strcmp(TH[i].name, e->name) && TH[i].mtime == e->mtime) {
			TH[i].used = th_frame;
			return TH[i].t.ok ? &TH[i].t : NULL;
		}
		if (!TH[i].pend && (lru < 0 || TH[i].used < TH[lru].used))
			lru = i;
	}
	if (TJ.st || lru < 0)
		return NULL; // ya hay una leyéndose
	if (!TJ.thr) {
		LightEvent_Init(&TJ.ev, RESET_ONESHOT);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		TJ.thr = threadCreate(th_thread, NULL, 64 * 1024, prio + 3, -2, false);
		if (!TJ.thr)
			return NULL;
	}
	tex_free(&TH[lru].t);
	util_strlcpy(TH[lru].name, e->name, sizeof TH[lru].name);
	TH[lru].mtime = e->mtime;
	TH[lru].fail = false;
	TH[lru].pend = true;
	TH[lru].used = th_frame;
	f_full(idx, TJ.path, sizeof TJ.path);
	TJ.kind = kind;
	TJ.slot = lru;
	TJ.st = 1;
	LightEvent_Signal(&TJ.ev);
	return NULL;
}

// ---- vista y orden del explorador (se guardan en la configuración)
static struct {
	bool open, just;
	float anim;
	int sel; // fila: 0 vista, 1 ordenar, 2 agrupar, 3 cerrar
} VS;

static void f_toggle(bool *gfield)
{
	state_lock();
	*gfield = !*gfield;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
	f_reload_keep();
}

static void f_set_view(int sort, int desc, int group, int grid)
{
	state_lock();
	if (sort >= 0)
		G.f_sort = (u8)sort;
	if (desc >= 0)
		G.f_desc = desc;
	if (group >= 0)
		G.f_group = (u8)group;
	if (grid >= 0)
		G.f_grid = grid;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
	f_reload_keep();
}

// fila de opciones a elegir una (como pestañas); devuelve la tocada o -1
static int segmented(float x, float y, float w, float h, const char *const *opts, int n, int cur, bool focus)
{
	draw_rrect(x, y, w, h, h / 2, T.bg);
	if (focus)
		draw_rrect_outline(x, y, w, h, h / 2, 1.5f, T.accent);
	float sw = w / n;
	int hit = -1;
	for (int k = 0; k < n; k++) {
		float sx = x + k * sw;
		if (k == cur)
			draw_rrect(sx + 2, y + 2, sw - 4, h - 4, (h - 4) / 2, T.fill);
		else if (touch_in(sx, y, sw, h))
			draw_rrect(sx + 2, y + 2, sw - 4, h - 4, (h - 4) / 2, T.surface2);
		text_draw_center_clip(opts[k], sx + sw / 2, y + (h - text_lineh(TS_SUB)) / 2, sw - 6, TS_SUB, k == cur ? T.on_fill : T.text2);
		if (tap(sx, y, sw, h))
			hit = k;
	}
	return hit;
}

// como «segmented», pero al estilo de iOS: una pista gris y la elegida en una pastilla blanca que se desliza
static int f_seg(float x, float y, float w, float h, const char *const *opts, int n, int cur, bool focus, float *pos)
{
	if (*pos < 0 || g_a11y.reduce_motion)
		*pos = cur;
	else
		*pos = approach(*pos, cur, 16);
	draw_rrect(x, y, w, h, h / 2, FA(T.dark ? T.surface2 : col_lerp(T.bg, 0xFF000000, 0.06f)));
	if (focus)
		draw_rrect_outline(x - 2, y - 2, w + 4, h + 4, h / 2 + 2, 1.5f, FA(T.accent));
	float sw = w / n, tx = x + *pos * sw + 2;
	draw_shadow(tx, y + 3, sw - 4, h - 4, (h - 4) / 2, FA(col_alpha(T.shadow, 0.5f)));
	draw_rrect(tx, y + 2, sw - 4, h - 4, (h - 4) / 2, FA(T.dark ? 0xFF4A4848 : 0xFFFFFFFF));
	if (!T.dark)
		draw_rrect_outline(tx, y + 2, sw - 4, h - 4, (h - 4) / 2, 0.75f, FA(RGBA(0, 0, 0, 18)));
	int hit = -1;
	for (int k = 0; k < n; k++) {
		float sx = x + k * sw;
		if (k != cur && touch_in(sx, y, sw, h))
			draw_rrect(sx + 2, y + 2, sw - 4, h - 4, (h - 4) / 2, FA(col_alpha(T.text, 0.06f)));
		float on = fmaxf(0, 1 - fabsf(*pos - k));
		text_draw_center_clip(opts[k], sx + sw / 2, y + (h - text_lineh(TS_SUB)) / 2, sw - 6, TS_SUB, FA(col_lerp(T.text2, T.text, on)));
		if (tap(sx, y, sw, h))
			hit = k;
	}
	return hit;
}

static void vs_draw(void)
{
	VS.anim = approach(VS.anim, VS.open ? 1 : 0, 14);
	if (VS.anim < 0.01f)
		return;
	g_sheets_now++;
	static float p_view = -1, p_sort = -1, p_group = -1, sw_a[2] = {-1, -1}, dir_r;
	float y = f_sheet_bg(VS.anim, SCR_H - 20);
	bool fresh = VS.just, live = VS.open && !fresh;
	VS.just = false;
	if (fresh)
		p_view = p_sort = p_group = sw_a[0] = sw_a[1] = -1;
	// filas para la cruceta: 0 vista, 1 ordenar, 2 agrupar, 3 y 4 los interruptores
	if (U.buttons && live) {
		if (g_krepeat & KEY_DOWN) VS.sel = (VS.sel + 1) % 5;
		if (g_krepeat & KEY_UP) VS.sel = (VS.sel + 4) % 5;
	}
	int lr = U.buttons && live ? ((g_krepeat & KEY_RIGHT) ? 1 : (g_krepeat & KEY_LEFT) ? -1 : 0) : 0;
	bool A = U.buttons && live && (g_kdown & KEY_A);
	float sa = ease_out_cubic(VS.anim);
	// cada bloque entra un poco después que el anterior
#define VS_IN(i) (g_fa = sa * f_stagger(VS.anim, i))
	VS_IN(0);
	text_draw_clip(_("Vista y orden"), 20, y + 16, 150, 0.56f, FA(T.text));
	const char *VIEW[2] = {_("Lista"), _("Iconos")};
	int hit = f_seg(BOT_W - 20 - 120, y + 14, 120, 24, VIEW, 2, V.f_grid, U.buttons && VS.sel == 0, &p_view);
	if (live && (hit >= 0 || (VS.sel == 0 && (lr || A))))
		f_set_view(-1, -1, -1, hit >= 0 ? hit : !V.f_grid);
	// ordenar por, y al lado el sentido (la flecha gira al cambiarlo)
	VS_IN(1);
	char cap[48];
	util_strlcpy(cap, _("Ordenar por"), sizeof cap);
	f_upper(cap);
	f_caps(cap, 20, y + 50, BOT_W - 40);
	const char *SORT[4] = {_("Nombre"), _("Fecha"), _("Tamaño"), _("Tipo")};
	hit = f_seg(16, y + 64, BOT_W - 32 - 40, 26, SORT, 4, V.f_sort, U.buttons && VS.sel == 1, &p_sort);
	if (live && (hit >= 0 || (VS.sel == 1 && lr)))
		f_set_view(hit >= 0 ? hit : (V.f_sort + lr + 4) % 4, -1, -1, -1);
	float dx = BOT_W - 16 - 34;
	bool dp = live && touch_in(dx, y + 64, 34, 26);
	draw_shadow(dx, y + 66, 34, 26, 13, FA(col_alpha(T.shadow, 0.5f)));
	draw_surface(dx, y + 64 + (dp ? 1 : 0), 34, 26, 13, g_fa);
	dir_r = g_a11y.reduce_motion ? V.f_desc : approach(dir_r, V.f_desc, 14);
	float s = 1 - 2 * dir_r; // de ↑ a ↓ encogiéndose y dándose la vuelta
	draw_icon(dir_r < 0.5f ? IC_UP : IC_DOWN, dx + 17, y + 77 + (dp ? 1 : 0), 12 * fmaxf(0.25f, fabsf(s)), FA(T.text));
	if (live && (tap(dx, y + 64, 34, 26) || (VS.sel == 1 && A)))
		f_set_view(-1, !V.f_desc, -1, -1);
	// agrupar por
	VS_IN(2);
	util_strlcpy(cap, _("Agrupar por"), sizeof cap);
	f_upper(cap);
	f_caps(cap, 20, y + 102, BOT_W - 40);
	const char *GROUP[5] = {_("Ninguno"), _("Tipo"), _("Fecha"), _("Tamaño"), _("Color")};
	hit = f_seg(16, y + 116, BOT_W - 32, 26, GROUP, 5, V.f_group, U.buttons && VS.sel == 2, &p_group);
	if (live && (hit >= 0 || (VS.sel == 2 && lr)))
		f_set_view(-1, -1, hit >= 0 ? hit : (V.f_group + lr + 5) % 5, -1);
	// los dos interruptores, en una tarjeta
	VS_IN(3);
	const float cx = 16, cw = BOT_W - 32, cy = y + 154;
	draw_shadow(cx, cy + 2, cw, 60, 12, FA(col_alpha(T.shadow, 0.6f)));
	draw_surface(cx, cy, cw, 60, 12, g_fa);
	const char *SWL[2] = {_("Separar sistema"), _("Destacados primero")};
	bool on[2] = {V.f_sysapart, V.f_pin};
	for (int j = 0; j < 2; j++) {
		float ry = cy + j * 30;
		if (j)
			draw_rect(cx + 12, ry, cw - 24, 1, FA(T.divider));
		bool me = U.buttons && VS.sel == 3 + j;
		if ((live && touch_in(cx, ry, cw, 30)) || me)
			f_hl(cx + 3, ry + 2, cw - 6, 26, 8, me);
		text_draw_clip(SWL[j], cx + 12, ry + (30 - text_lineh(TS_BODY)) / 2, cw - 70, TS_BODY, FA(T.text));
		sw_a[j] = sw_a[j] < 0 || g_a11y.reduce_motion ? on[j] : approach(sw_a[j], on[j], 14);
		toggle(cx + cw - 48, ry + 5, sw_a[j]);
		if (live && (tap(cx, ry, cw, 30) || (me && (A || lr))))
			f_toggle(j ? &G.f_pin : &G.f_sysapart);
	}
#undef VS_IN
	g_fa = 1;
	if (live && ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy < y)))
		VS.open = false;
	if (live) {
		g_kdown &= ~(KEY_A | KEY_B);
		g_touch.up = false;
	}
}

// menú pequeño que sale del botón «+» de arriba: carpeta o documento de texto, y Cerrar
static struct {
	bool open, just;
	float anim;
	int sel;
} PM;

// escanear un QR con la cámara (como en FBI): arriba la imagen; abajo lo leído y qué hacer con ello
#define QRS_URLS 8
static struct {
	bool open, inner;
	int st;              // 0 buscando, 1 leído
	char text[1024];
	char url[QRS_URLS][1024];
	int nurl;
	u16 *px;
	u32 seen;
	Texture tex;
	float flash;
	char dest[512];
	bool ox;             // leyendo el código de otra 3DS (Conectar): lo leído va a la otra 3DS, no a Descargas
} QRS;

static bool qrs_is_open(void)
{
	return QRS.open;
}

// dónde se guarda lo que se descarga: la carpeta abierta en Archivos; desde la raíz o desde
// otra pestaña, la raíz, y los .cia (o las releases de GitHub) en /cias
// adónde va lo que se descarga: siempre a la carpeta de descargas (la que enseña la app Descargas)
static const char *dl_dest_dir(const char *url)
{
	(void)url;
	fsx_mkdirs(DL_DIR);
	return DL_DIR;
}

// de un enlace: el nombre del archivo (lo de después de la última barra, sin «?…») y el servidor
static void url_parts(const char *u, char *nm, size_t nn, char *host, size_t hn)
{
	char path[1024];
	snprintf(path, sizeof path, "%.*s", (int)strcspn(u, "?#"), u);
	const char *hs = strstr(path, "://");
	hs = hs ? hs + 3 : path;
	snprintf(host, hn, "%.*s", (int)strcspn(hs, "/"), hs);
	const char *b = strrchr(hs, '/');
	util_strlcpy(nm, b && b[1] ? b + 1 : host, nn);
}

// una píldora llena a la derecha de la cabecera («+ Añadir», «Para luego»); true si se pulsó (nav: también con la cruceta)
static bool hdr_pill_fill(const char *t, IconId ic, bool nav)
{
	float w = text_width(t, TS_SUB) + 34, x = BOT_W - 8 - w;
	draw_rrect(x, 5, w, 22, 11, touch_in(x, 0, w, VIEW_Y) ? col_lerp(T.fill, T.bg, 0.25f) : T.fill);
	draw_icon(ic, x + 13, 16, 10, T.on_fill);
	text_draw(t, x + 23, 16 - text_lineh(TS_SUB) / 2, TS_SUB, T.on_fill);
	return !g_dialog.open && (nav ? hdr_hit(x, 5, w, 22) : tap(x, 0, w, VIEW_Y));
}

static void hi_show_later(void);

static void qrs_open(void)
{
	WHERE("abrir el escáner de QR");
	if (!QRS.px)
		QRS.px = malloc(QRCAM_W * QRCAM_H * 2);
	if (!QRS.px)
		return;
	memset(QRS.px, 0, QRCAM_W * QRCAM_H * 2);
	QRS.seen = 0;
	QRS.st = 0;
	QRS.flash = 0;
	QRS.open = true;
	qrcam_start(QRS.inner);
}

static void qrs_close(void)
{
	qrcam_stop();
	tex_free(&QRS.tex);
	free(QRS.px);
	QRS.px = NULL;
	QRS.open = false;
	QRS.ox = false;
}

// lo leído: los enlaces que traiga (separados por espacios o líneas)
static void qrs_parse(const char *t)
{
	util_strlcpy(QRS.text, t, sizeof QRS.text);
	QRS.nurl = 0;
	const char *p = t;
	while (*p && QRS.nurl < QRS_URLS) {
		while (*p && (unsigned char)*p <= ' ')
			p++;
		const char *e = p;
		while (*e && (unsigned char)*e > ' ')
			e++;
		char u[1024];
		snprintf(u, sizeof u, "%.*s", (int)(e - p), p);
		if (dl_url_ok(u))
			util_strlcpy(QRS.url[QRS.nurl++], u, sizeof QRS.url[0]);
		p = e;
	}
	// dónde se guarda: la carpeta abierta; desde la raíz, los .cia van a /cias
	bool cia = false;
	for (int i = 0; i < QRS.nurl; i++) {
		size_t l = strcspn(QRS.url[i], "?#");
		cia |= (l > 4 && !strncasecmp(QRS.url[i] + l - 4, ".cia", 4)) || strstr(QRS.url[i], "github.com/");
	}
	const char *dir = U.tab != TAB_FILES || F.trash || F.search || F.titles || F.nosaves || F.missing ? "/" : F.path;
	(void)dir, (void)cia;
	util_strlcpy(QRS.dest, dl_dest_dir(""), sizeof QRS.dest);
}

static bool qrs_cia(void)
{
	for (int i = 0; i < QRS.nurl; i++) {
		size_t l = strcspn(QRS.url[i], "?#");
		if ((l > 4 && !strncasecmp(QRS.url[i] + l - 4, ".cia", 4)) || strstr(QRS.url[i], "github.com/"))
			return true;
	}
	return false;
}

static void qrs_download(bool install)
{
	int ok = 0;
	for (int i = 0; i < QRS.nurl; i++)
		ok += dl_add(QRS.url[i], QRS.dest, "", install ? DLA_INSTALL | DLA_STREAM : DLA_NONE, G.console, NULL) == 0; // pedido aquí: se instala mientras baja
	char m[120];
	snprintf(m, sizeof m, ok == 1 ? _("Descargando en Descargas (/Downloads)") : _("Descargando %d enlaces en Descargas (/Downloads)"), ok);
	toast_icon(ok ? m : _("El enlace no es válido"), ok ? IC_GLOBE : IC_CLOSE, ok ? T.accent : T.danger);
	qrs_close();
}

// pantalla de arriba: la cámara a pantalla completa, con el recuadro redondeado donde poner el código (verde al leerlo)
static void qr_top(void)
{
	if (QRS.px && qrcam_frame(QRS.px, &QRS.seen))
		tex_from_rgb565(&QRS.tex, QRS.px, QRCAM_W, QRCAM_H);
	draw_rect(0, 0, TOP_W, SCR_H, 0xFF000000);
	if (QRS.tex.ok)
		draw_texture(&QRS.tex, 0, 0, TOP_W, SCR_H, 1);
	Result err;
	int cs = qrcam_state(&err);
	const float S = 170, x0 = (TOP_W - S) / 2, y0 = (SCR_H - S) / 2 - 8;
	u32 dim = col_alpha(0xFF000000, 0.45f);
	draw_rect(0, 0, TOP_W, y0, dim);
	draw_rect(0, y0 + S, TOP_W, SCR_H - y0 - S, dim);
	draw_rect(0, y0, x0, S, dim);
	draw_rect(x0 + S, y0, TOP_W - x0 - S, S, dim);
	QRS.flash = approach(QRS.flash, QRS.st == 1 ? 1 : 0, 8);
	draw_rrect_outline(x0, y0, S, S, 20, 2 + QRS.flash, col_lerp(0xFFFFFFFF, T.ok, QRS.flash));
	const char *msg = cs == QRC_FAIL ? _("No se pudo abrir la cámara") : cs == QRC_STARTING ? _("Abriendo la cámara…")
	                : QRS.st == 1 ? _("Código leído") : QRS.ox ? _("Apunta a su código") : _("Apunta la cámara al código QR");
	bool ok = QRS.st == 1;
	float mw = text_width(msg, TS_BODY) + 30 + (ok ? 14 : 0), mx = TOP_W / 2 - mw / 2;
	draw_rrect(mx, SCR_H - 34, mw, 24, 12, col_alpha(0xFF000000, 0.6f));
	if (ok)
		draw_icon(IC_CHECK, mx + 18, SCR_H - 22, 10, T.ok);
	text_draw(msg, mx + 15 + (ok ? 14 : 0), SCR_H - 22 - text_lineh(TS_BODY) / 2, TS_BODY, ok ? T.ok : cs == QRC_FAIL ? T.danger : 0xFFFFFFFF);
}

static bool lb_btn(float x, float y, float w, float h, const char *glyph, const char *label, u32 fg, u32 bg);
static IconId hi_icon(const char *name, const char **kind);
// abajo: buscando (su ficha y cómo usarlo; X cambia de cámara) o, ya leído, qué archivo es, adónde va y qué hacer
static void qrs_draw(void)
{
	if (!QRS.open)
		return;
	if (QRS.ox) {
		ox_qr_bottom();
		return;
	}
	if (QRS.st == 0) {
		char t[1024];
		if (qrcam_take(t, sizeof t)) {
			qrs_parse(t);
			QRS.st = 1;
		}
	}
	draw_screen_bg(BOT_W);
	// cabecera: ‹ Código QR (tocándola o con B se cierra)
	const char *ttl = _("Código QR");
	if (touch_in(0, 0, 170, VIEW_Y))
		draw_rrect(6, 4, text_width(ttl, TS_TITLE) + 36, 24, 12, T.surface);
	draw_icon(IC_CHEV_LEFT, 20, 16, 14, T.accent);
	text_draw(ttl, 32, 7, TS_TITLE, T.text);
	if (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B)) {
		qrs_close();
		g_kdown = 0;
		return;
	}
	// leído: «Para luego» a la derecha (o R) lo guarda en Enlaces sin descargarlo
	if (QRS.st == 1 && QRS.nurl && (hdr_pill_fill(_("Para luego"), IC_CLOCK, false) || (g_kdown & KEY_R))) {
		int ok = 0;
		for (int i = 0; i < QRS.nurl; i++) {
			char nm[256], host[64];
			url_parts(QRS.url[i], nm, sizeof nm, host, sizeof host);
			ok += hist_later(QRS.url[i], nm, host);
		}
		qrs_close();
		g_kdown = 0;
		g_touch.up = false;
		if (U.app == AP_HIST)
			hi_show_later();
		char m[96];
		if (ok > 1)
			snprintf(m, sizeof m, _("%d enlaces guardados para luego"), ok);
		else
			util_strlcpy(m, ok ? (U.app == AP_HIST ? _("Guardado para luego") : _("Guardado para luego en Enlaces")) : _("Ese enlace ya está en Enlaces"), sizeof m);
		toast_icon(m, ok ? IC_CLOCK : IC_LINK, ok ? T.text : T.text2);
		return;
	}
	if (QRS.st == 0) {
		Result err;
		int cs = qrcam_state(&err);
		ui_tile(NULL, IC_QR, BOT_W / 2 - 30, 52, 60, 1);
		if (cs == QRC_FAIL) {
			char e[160];
			snprintf(e, sizeof e, _("No se pudo abrir la cámara (error %08lX). Ciérrala en otras aplicaciones y vuelve a intentarlo."), (unsigned long)err);
			text_draw_center(_("No se pudo abrir la cámara"), BOT_W / 2, 124, TS_TITLE, T.danger);
			wrap_center(e, BOT_W / 2, 146, BOT_W - 40, TS_SUB, 3, T.text2);
		} else {
			text_draw_center(cs == QRC_STARTING ? _("Abriendo la cámara…") : _("Buscando un código…"), BOT_W / 2, 124, TS_TITLE, T.text);
			wrap_center(_("Compatible con cualquier código QR que contenga un enlace, como los de FBI. Los archivos .cia se instalan durante la descarga."),
			            BOT_W / 2, 146, BOT_W - 48, TS_SUB, 3, T.text2);
		}
		if (lb_btn(BOT_W / 2 - 90, SCR_H - 44, 180, 34, GLYPH_X, QRS.inner ? _("Cámara exterior") : _("Cámara interior"), T.text, T.surface2) ||
		    (g_kdown & KEY_X)) {
			QRS.inner = !QRS.inner;
			qrcam_start(QRS.inner);
		}
		g_kdown = 0;
		g_touch.up = false;
		return;
	}
	// leído: el archivo (por el primer enlace), de dónde viene y adónde va
	float y = VIEW_Y + 2;
	bool cia = qrs_cia();
	const float CX = 12, CW = BOT_W - 24, h = 64;
	if (QRS.nurl) {
		text_draw(QRS.nurl == 1 ? _("ENLACE LEÍDO") : _("ENLACES LEÍDOS"), 24, y + 1.5f, TS_CAPS, T.text3);
		y += 14;
		const char *u = QRS.url[0];
		char path[1024], host[64] = "", nm[256], sub[200];
		snprintf(path, sizeof path, "%.*s", (int)strcspn(u, "?#"), u);
		const char *hs = strstr(path, "://");
		hs = hs ? hs + 3 : path;
		snprintf(host, sizeof host, "%.*s", (int)strcspn(hs, "/"), hs);
		const char *b = strrchr(hs, '/');
		util_strlcpy(nm, b && b[1] ? b + 1 : host, sizeof nm);
		IconId ic = strstr(u, "github.com/") && !strchr(nm, '.') ? IC_GAMEPAD : hi_icon(nm, NULL);
		if (QRS.nurl > 1)
			snprintf(sub, sizeof sub, _("%s · y %d más"), host, QRS.nurl - 1);
		else if (cia)
			snprintf(sub, sizeof sub, "%s · %s", host, _("se instala durante la descarga"));
		else
			util_strlcpy(sub, host, sizeof sub);
		draw_shadow(CX, y + 3, CW, h, 14, T.shadow);
		draw_surface(CX, y, CW, h, 14, 1);
		ui_tile(NULL, ic, CX + 10, y + 8, 28, 1);
		text_draw_clip(nm, 58, y + 6, CX + CW - 12 - 58, TS_BODY, T.text);
		text_draw_clip(sub, 58, y + 23, CX + CW - 12 - 58, TS_SUB, T.text3);
		draw_rect(CX + 10, y + 44, CW - 20, 1, col_alpha(T.divider, 0.7f));
		draw_icon(IC_FOLDER, CX + 17, y + 54, 10, T.text3);
		char d[600];
		snprintf(d, sizeof d, _("Se guardará en %s"), QRS.dest);
		text_draw_clip(d, CX + 28, y + 54 - text_lineh(TS_SUB) / 2, CW - 40, TS_SUB, T.text2);
	} else { // un código sin enlaces: lo que dice
		text_draw(_("TEXTO LEÍDO"), 24, y + 1.5f, TS_CAPS, T.text3);
		y += 14;
		draw_shadow(CX, y + 3, CW, h, 14, T.shadow);
		draw_surface(CX, y, CW, h, 14, 1);
		text_wrap_lines(QRS.text, CW - 24, TS_SUB, 3, CX + 12, y + 8, T.text, true);
		text_draw_center(_("El código no contiene ningún enlace"), BOT_W / 2, y + h + 6, TS_SUB, T.text3);
	}
	y += h + 14 + (QRS.nurl ? 0 : 14);
	// qué hacer: A descargar (e instalar), X solo descargar, Y escanear otro
	int act = -1;
	const float hw = (BOT_W - 32 - 10) / 2;
	if (QRS.nurl) {
		if (lb_btn(16, y, BOT_W - 32, 34, GLYPH_A, cia ? _("Descargar e instalar") : _("Descargar"), T.on_fill, T.fill) || (g_kdown & KEY_A))
			act = 0;
		y += 42;
		if (cia && (lb_btn(16, y, hw, 32, GLYPH_X, _("Solo descargar"), T.text, T.surface2) || (g_kdown & KEY_X)))
			act = 1;
		if (lb_btn(cia ? 16 + hw + 10 : 16, y, cia ? hw : BOT_W - 32, 32, GLYPH_Y, _("Escanear otro"), T.text, T.surface2) || (g_kdown & KEY_Y))
			act = 2;
		text_draw_center(_("Pulsa R para guardarlo también para luego"), BOT_W / 2, y + 32 + 8, TS_SUB, T.text3);
	} else if (lb_btn(16, y, BOT_W - 32, 34, GLYPH_Y, _("Escanear otro"), T.on_fill, T.fill) || (g_kdown & (KEY_A | KEY_Y)))
		act = 2;
	g_kdown = 0;
	g_touch.up = false;
	if (act == 0)
		qrs_download(cia);
	else if (act == 1)
		qrs_download(false);
	else if (act == 2)
		QRS.st = 0;
}

static void f_new_menu(void)
{
	PM.open = true;
	PM.just = true;
	PM.sel = 0;
}

static void pm_draw(void)
{
	PM.anim = approach(PM.anim, PM.open ? 1 : 0, 16);
	if (PM.anim < 0.01f)
		return;
	float a = ease_out_cubic(PM.anim), k = g_a11y.reduce_motion ? a : ease_out_back(PM.anim);
	draw_rect(0, VIEW_Y, BOT_W, SCR_H - VIEW_Y, col_alpha(T.dim, a * 0.6f));
	enum { N = 2 };
	static const IconId IC[N] = {IC_FOLDER, IC_NOTE};
	const char *L[N] = {_("Carpeta nueva"), _("Documento de texto")};
	char where[160];
	const char *nm = strrchr(F.path, '/');
	snprintf(where, sizeof where, _("En «%s»"), nm && nm[1] ? nm + 1 : "SD");
	const char *S[N] = {where, _("Archivo .txt vacío")};
	// sale del «+»: baja un poco desde arriba a la derecha y se asienta con un rebote
	const float W = 220, RH = 44, x = BOT_W - 8 - W, H = N * RH + 8;
	float y = 32 - (1 - k) * 10;
	g_fa = a;
	draw_shadow(x, y + 4, W, H, 16, FA(T.shadow));
	draw_surface(x, y, W, H, 16, a);
	bool fresh = PM.just, live = PM.open && !fresh;
	PM.just = false;
	if (U.buttons && live && (g_krepeat & (KEY_DOWN | KEY_UP)))
		PM.sel = (PM.sel + 1) % N;
	int run = -1;
	for (int i = 0; i < N; i++) {
		float ry = y + 4 + i * RH, e = f_stagger(PM.anim, i);
		g_fa = a * e;
		if (i)
			draw_rect(x + 50, ry, W - 60, 1, FA(T.divider));
		bool me = U.buttons && PM.sel == i;
		if ((live && touch_in(x + 4, ry, W - 8, RH)) || me)
			f_hl(x + 4, ry + 2, W - 8, RH - 4, 10, me);
		float dx = (1 - e) * 8;
		ui_tile(NULL, IC[i], x + 12 + dx, ry + 7, 30, g_fa);
		text_draw_clip(L[i], x + 52 + dx, ry + 6, W - 62, TS_BODY, FA(T.text));
		text_draw_clip(S[i], x + 52 + dx, ry + 23, W - 62, TS_SUB, FA(T.text3));
		if (live && (tap(x + 4, ry, W - 8, RH) || (me && (g_kdown & KEY_A))))
			run = i;
	}
	g_fa = 1;
	if (!live)
		return; // el toque que lo abrió no cuenta
	if ((g_kdown & (KEY_B | KEY_X)) || (g_touch.up && !g_touch.drag && !(g_touch.sx >= x && g_touch.sx < x + W && g_touch.sy >= y && g_touch.sy < y + H)))
		PM.open = false;
	else if (run == 0)
		PM.open = false, U.want_fnew = true;
	else if (run == 1)
		PM.open = false, U.want_tnew = true;
	g_kdown &= ~(KEY_A | KEY_B | KEY_X);
	g_touch.up = false;
}

static bool ms_has(const char *nm)
{
	for (int i = 0; i < MS.n; i++)
		if (!strcmp(MS.nm[i], nm))
			return true;
	return false;
}

static void ms_toggle(const char *nm)
{
	for (int i = 0; i < MS.n; i++)
		if (!strcmp(MS.nm[i], nm)) {
			memcpy(MS.nm[i], MS.nm[--MS.n], sizeof MS.nm[0]);
			return;
		}
	if (!MS.nm && !(MS.nm = malloc(F_MAX * sizeof *MS.nm)))
		return;
	if (MS.n < F_MAX)
		util_strlcpy(MS.nm[MS.n++], nm, sizeof MS.nm[0]);
}

static void ms_start(const char *first)
{
	MS.on = true;
	MS.n = 0;
	if (first)
		ms_toggle(first);
}

static void ms_end(void)
{
	MS.on = false;
	MS.n = 0;
}

// todo o nada: si ya está todo elegido, se desmarca
static void ms_all(void)
{
	if (MS.n >= F.n) {
		MS.n = 0;
		return;
	}
	for (int i = 0; i < F.n; i++)
		if (!ms_has(F.e[i].name))
			ms_toggle(F.e[i].name);
}

static u64 ms_size(int *ndir)
{
	u64 t = 0;
	*ndir = 0;
	for (int i = 0; i < F.n; i++)
		if (ms_has(F.e[i].name)) {
			t += F.e[i].dir ? 0 : F.e[i].size;
			*ndir += F.e[i].dir;
		}
	return t;
}

static int ms_cias(void)
{
	int n = 0;
	for (int i = 0; i < F.n; i++)
		n += !F.e[i].dir && ms_has(F.e[i].name) && is_cia_ext(f_ext(F.e[i].name));
	return n;
}

// ¿hay algo protegido entre lo elegido? (no se mueve ni se borra)
static bool ms_locked(void)
{
	for (int i = 0; i < F.n; i++)
		if (F.e[i].sys && V.protect_sys && ms_has(F.e[i].name))
			return true;
	return false;
}

static void ms_copy_move(int mode)
{
	if (!MS.n)
		return;
	free(FP.list);
	FP.list = malloc(MS.n * sizeof *FP.list);
	if (!FP.list)
		return;
	FP.n = 0;
	FP.src_dir = false;
	for (int i = 0; i < F.n; i++)
		if (ms_has(F.e[i].name)) {
			f_full(i, FP.list[FP.n], sizeof FP.list[0]);
			FP.src_dir |= F.e[i].dir;
			if (!FP.n)
				util_strlcpy(FP.src, FP.list[0], sizeof FP.src), util_strlcpy(FP.name, F.e[i].name, sizeof FP.name);
			FP.n++;
		}
	FP.mode = mode;
	CC.mode = CC.n = 0; // (un solo portapapeles: lo copiado en la nube se sustituye)
	ms_end();
	toast_icon(_("Copiado al portapapeles. Abre otra carpeta y pulsa X para pegar."), IC_DUP, T.accent);
}

static void ms_install(void)
{
	int n = 0;
	for (int i = 0; i < F.n; i++) {
		if (F.e[i].dir || !ms_has(F.e[i].name) || !is_cia_ext(f_ext(F.e[i].name)))
			continue;
		char full[700], err[24] = "";
		f_full(i, full, sizeof full);
		int id = strlen(full) < 256 ? ins_request(full, G.console, false, err, sizeof err) : -1;
		if (id >= 0) {
			ins_decide(id, INS_ACCEPT); // Cloud3DS y bajar de versión se quedan guardados, como siempre
			n++;
		}
	}
	char msg[64];
	snprintf(msg, sizeof msg, _("Instalando %d CIA…"), n);
	toast_icon(n ? msg : _("La consola no reconoce este CIA"), n ? IC_DOWNLOAD : IC_CLOSE, n ? T.ok : T.danger);
	ms_end();
}

static void ms_color(int c)
{
	state_lock();
	for (int i = 0; i < F.n; i++)
		if (ms_has(F.e[i].name)) {
			char full[700];
			f_full(i, full, sizeof full);
			mark_set(full, c);
		}
	G.rev++;
	state_unlock();
	ms_end();
	f_reload_keep();
}

static void ms_ask_delete(void)
{
	if (!MS.n)
		return;
	if (ms_locked()) {
		toast_icon(_("La selección incluye carpetas protegidas"), IC_LOCK, T.warn);
		return;
	}
	char msg[200];
	if (MS.n == 1)
		snprintf(msg, sizeof msg, _("1 elemento irá a la papelera. Podrás recuperarlo durante %d días."), TRASH_DAYS);
	else
		snprintf(msg, sizeof msg, _("%d elementos irán a la papelera. Podrás recuperarlos durante %d días."), MS.n, TRASH_DAYS);
	dialog_open(DLG_FDELMULTI, _("¿Eliminar?"), msg, _("Eliminar"), true);
	dialog_icon(IC_TRASH);
}

// menú de acciones de la selección (Y) y colores para destacar varios a la vez
static struct {
	bool open, just;
	float anim;
	int sel;
} MA, MC;

static void sx_open(void);
static void ms_do(int act)
{
	if (act == FA_SEND) {
		sx_open();
		return;
	}
	if (act == FA_COPY || act == FA_MOVE)
		ms_copy_move(act);
	else if (act == FA_COLORS)
		MC.open = MC.just = true, MC.sel = 0;
	else if (act == FA_DELETE)
		ms_ask_delete();
	else if (act == FA_INSTALL)
		ms_install();
	else if (act == FA_ZIP)
		zq_set(F.path, MS.nm, MS.n);
}

// una hoja se puede bajar arrastrándola desde arriba; si se suelta lejos, se cierra (una hoja abierta a la vez)
static struct {
	const void *who;
	bool on;
	float off;
} SDRAG;

// arrastrar la hoja: devuelve cuánto baja ahora (y si se soltó lo bastante abajo, *close)
static float sheet_drag(const void *who, float y, float grab_h, bool *close)
{
	if (SDRAG.who != who)
		SDRAG.who = who, SDRAG.on = false, SDRAG.off = 0;
	if (g_touch.down && g_touch.sy >= y && g_touch.sy < y + grab_h)
		SDRAG.on = true;
	if (SDRAG.on && g_touch.held)
		SDRAG.off = fmaxf(0, g_touch.y - g_touch.sy);
	else {
		if (SDRAG.on && SDRAG.off > 44)
			*close = true;
		SDRAG.on = false;
		SDRAG.off = g_a11y.reduce_motion ? 0 : approach(SDRAG.off, 0, 18);
	}
	return SDRAG.off;
}

// el resaltado de la fila elegida se desliza como un líquido: el borde que va delante corre más que el de detrás
static struct {
	const void *who;
	Spring t, b;
	float a;
} SHL;

static void sheet_hl(const void *who, int hi, float rx, float y0, float rw, float RH, bool ring)
{
	if (SHL.who != who) {
		SHL.who = who, SHL.a = 0;
		spring_set(&SHL.t, hi * RH), spring_set(&SHL.b, hi * RH + RH);
	}
	SHL.a = approach(SHL.a, hi >= 0 ? 1 : 0, 20);
	if (hi >= 0) {
		if (SHL.a < 0.05f)
			spring_set(&SHL.t, hi * RH), spring_set(&SHL.b, hi * RH + RH);
		bool down = hi * RH > SHL.t.x;
		spring_step(&SHL.t, hi * RH, down ? 0.36f : 0.22f, 0.86f);
		spring_step(&SHL.b, hi * RH + RH, down ? 0.22f : 0.36f, 0.86f);
	}
	if (SHL.a < 0.01f)
		return;
	float t = y0 + SHL.t.x + 1, h = SHL.b.x - SHL.t.x - 2;
	if (h < 4)
		return;
	draw_rrect(rx, t, rw, h, 10, col_alpha(T.surface2, SHL.a));
	if (ring)
		draw_rrect_outline(rx, t, rw, h, 10, 1.5f, col_alpha(T.accent, SHL.a));
}

// hoja de abajo con una lista de opciones y «Cerrar» al final; devuelve la elegida o -1.
// Sube con un pequeño rebote, sus filas entran una tras otra y se baja arrastrándola
static int sheet_list(bool *open, bool *just, float *anim, int *sel, const char *title, const IconId *ic, const char *const *lab,
                      const u32 *col, int n)
{
	*anim = approach(*anim, *open ? 1 : 0, 16);
	if (*anim < 0.01f)
		return -1;
	g_sheets_now++;
	float a = ease_out_cubic(*anim), rise = g_a11y.reduce_motion ? 1 : *open ? ease_out_back(*anim) : a;
	// como el menú de un archivo: el título y «Cerrar» arriba, y una fila por acción con su icono
	const float X = 6, W = BOT_W - 12, PAD = 10, HH = 34, RH = n >= 6 ? 28 : 32;
	float h = PAD + HH + n * RH + PAD, y0 = SCR_H - h - 6;
	bool dclose = false;
	float drag = *open ? sheet_drag(anim, y0, PAD + HH, &dclose) : SDRAG.who == anim ? SDRAG.off : 0;
	float y = y0 + (1 - rise) * (h + 12) + drag;
	gfx_sheet_note(a * (1 - fminf(1, drag / h)));
	gfx_view_unshrink();
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a * (1 - fminf(1, drag / h))));
	draw_shadow(X, y + 3, W, h, 18, col_alpha(T.shadow, a));
	draw_surface(X, y, W, h, 18, 1);
	draw_rrect(X + W / 2 - 16, y + 4, 32, 4, 2, col_alpha(T.text3, 0.45f)); // (el asa)
	if (!*open)
		return -1;
	bool fresh = *just;
	*just = false;
	char cl[48];
	snprintf(cl, sizeof cl, "%s %s", GLYPH_B, _("Cerrar"));
	float cw = text_width(cl, TS_SUB) + 18, cx = X + W - PAD - cw, hy = y + PAD;
	draw_rrect(cx, hy + 7, cw, 20, 10, touch_in(cx, hy + 2, cw, 30) ? T.divider : T.surface2);
	text_draw_center(cl, cx + cw / 2, hy + 17 - text_lineh(TS_SUB) / 2, TS_SUB, T.text2);
	text_draw_clip(title, X + PAD + 6, hy + 17 - text_lineh(TS_BODY) / 2, cx - 10 - (X + PAD + 6), TS_BODY, T.text);
	if (*sel >= n)
		*sel = 0;
	if (U.buttons && !fresh && n) {
		if (g_krepeat & KEY_DOWN) *sel = (*sel + 1) % n;
		if (g_krepeat & KEY_UP) *sel = (*sel + n - 1) % n;
	}
	int run = -1;
	bool close = !fresh && tap(cx, hy + 2, cw, 30);
	float rx = X + PAD, rw = W - 2 * PAD;
	int hi = U.buttons ? *sel : -1;
	for (int i = 0; i < n && !SDRAG.on; i++)
		if (touch_in(rx, hy + HH + i * RH, rw, RH))
			hi = i;
	sheet_hl(anim, hi, rx, hy + HH, rw, RH, U.buttons && hi == *sel);
	for (int i = 0; i < n; i++) {
		// (una tras otra al abrirse)
		float k = g_a11y.reduce_motion ? 1 : clampf((*anim - 0.25f - i * 0.05f) / 0.35f, 0, 1);
		float ry = hy + HH + i * RH + (1 - ease_out_cubic(k)) * 10;
		bool tinted = col[i] != T.text && col[i] != T.text2;
		float ts = RH - 8;
		draw_rrect(rx + 6, ry + 4, ts, ts, 8, col_alpha(tinted ? col_alpha(col[i], 0.16f) : T.surface2, k));
		draw_icon(ic[i], rx + 6 + ts / 2, ry + RH / 2, 13, col_alpha(tinted ? col[i] : T.text2, k));
		text_draw_clip(lab[i], rx + 14 + ts, ry + (RH - text_lineh(0.44f)) / 2, rw - ts - 22, 0.44f, col_alpha(tinted ? col[i] : T.text, k));
		if (!fresh && !SDRAG.off && (tap(rx, ry, rw, RH) || (U.buttons && *sel == i && (g_kdown & KEY_A))))
			run = i;
	}
	if (!fresh && (close || dclose || (g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y))) // con Y se abren casi todas: Y también las cierra
		*open = false, run = -1;
	else if (run >= 0)
		*open = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
	g_touch.up = false;
	return run;
}

// las hojas de Archivos: suben con un pequeño rebote, arriba el título (o el icono y el nombre de lo que es)
// y las opciones en una tarjeta agrupada que entran una tras otra. Devuelve la elegida o -1
static int f_sheet_list(bool *open, bool *just, float *anim, int *sel, const FEnt *head, const Texture *thumb, const char *title,
                        const char *sub, const IconId *ic, const char *const *lab, const u32 *col, int n)
{
	*anim = approach(*anim, *open ? 1 : 0, 14);
	if (*anim < 0.01f)
		return -1;
	g_sheets_now++;
	float RH = n >= 6 ? 29 : 34, top = head ? 60 : 44, bot = 16;
	if (top + n * RH + bot > SCR_H - 8) { // muchas opciones: más juntas, para que quepan todas
		top -= head ? 8 : 4, bot = 12;
		RH = fmaxf(22, floorf((SCR_H - 8 - top - bot) / n));
	}
	bool dclose = false;
	g_sheet_off = *open ? sheet_drag(anim, SCR_H - (top + n * RH + bot), top, &dclose) : SDRAG.who == anim ? SDRAG.off : 0;
	float y = f_sheet_bg(*anim, top + n * RH + bot);
	g_sheet_off = 0;
	bool fresh = *just, live = *open && !fresh && !SDRAG.off;
	*just = false;
	g_fa = ease_out_cubic(*anim);
	if (head) {
		IconId hic;
		u32 hcol;
		f_kind(head, &hic, &hcol);
		f_sheet_head(18, y + 18, hic, hcol, thumb, title, sub, BOT_W - 36);
	} else {
		float rw = sub && *sub ? text_width(sub, TS_SUB) + 12 : 0;
		text_draw_clip(title, 20, y + 16, BOT_W - 40 - rw, 0.56f, FA(T.text));
		if (rw)
			text_draw_right(sub, BOT_W - 20, y + 20, TS_SUB, FA(T.text3));
	}
	if (*sel >= n)
		*sel = 0;
	if (U.buttons && live && n) {
		if (g_krepeat & KEY_DOWN) *sel = (*sel + 1) % n;
		if (g_krepeat & KEY_UP) *sel = (*sel + n - 1) % n;
	}
	int run = f_opts(14, y + top, BOT_W - 28, RH, n, ic, lab, col, NULL, *sel, live, *anim);
	g_fa = 1;
	if (dclose)
		*open = false;
	if (!live)
		return -1;
	if (U.buttons && n && (g_kdown & KEY_A))
		run = *sel;
	if (dclose || (g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y)) // con Y se abren casi todas: Y también las cierra
		*open = false, run = -1;
	else if (run >= 0)
		*open = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
	g_touch.up = false;
	return run;
}

// un FEnt de paso con solo el nombre, para sacar el icono y el color de su tipo
static const FEnt *f_fake(const char *name, bool dir)
{
	static FEnt e;
	memset(&e, 0, sizeof e);
	util_strlcpy(e.name, name, sizeof e.name);
	e.dir = dir;
	return &e;
}

// la miniatura del elemento elegido, si es él
static const Texture *f_sel_thumb(const char *name)
{
	const FEnt *e = f_selected();
	if (!e || strcmp(e->name, name))
		return NULL;
	return th_get(F.v[F.sel].idx);
}

// ---- la Nube, con el estilo de Archivos
// con el estilo de Archivos: piezas suyas que están más abajo
static void cl_item_icon(const CloudItem *c, IconId *ic, u32 *col); // (más abajo: con los tipos de Archivos)
static void cl_options(void);
static const FEnt *f_fake(const char *name, bool dir);
static void f_type_text(const FEnt *e, char *out, size_t n);
static bool f_is_img(const FEnt *e);
static bool f_is_txt(const FEnt *e);
static void f_top_cols(float y, const char *const *k, const char *const *v, const u32 *c, int n, float a);
static void f_sd_bar(float a);
static float f_hpill(float rx, const char *t, IconId ic, bool has_ic, u32 fg, u32 bg, bool *hit);
static void f_cap_bar(const char *label, int count, bool *go, bool *cancel);
static float g_pbar;

// la fecha de OneDrive («2026-11-03T18:42:10Z») como en Archivos: «Hoy 14:30», «Ayer», «14 dic»
static bool cl_when(const char *iso, char *out, size_t n)
{
	int Y, M, D, h, m, s = 0;
	out[0] = 0;
	if (!iso || sscanf(iso, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &s) < 5 || M < 1 || M > 12)
		return false;
	int y = Y - (M <= 2), era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned)(y - era * 400), doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
	long days = era * 146097L + (long)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
	util_fmt_when(out, n, (u64)(days * 86400LL + h * 3600 + m * 60 + s));
	return true;
}

static bool cl_is_app(const CloudItem *c)
{
	const char *aid = cloud_app_folder_id(); // (la de la app, por su id: aunque se le cambie el nombre)
	return c->dir && (aid[0] ? !strcmp(c->id, aid) : (!strcmp(c->name, "i3DS") || !strcmp(c->name, "Cloud3DS")));
}

// la baldosa grande de arriba, con el icono de su tipo
static void cl_tile(IconId ic, u32 col, float x, float y, float s, float a)
{
	draw_tile_body(x, y, s, a);
	draw_icon(ic, x + s / 2, y + s / 2, s * 0.42f, col_alpha(col, a));
}

// la inicial de la cuenta en un círculo
static void cl_avatar(float cx, float cy, float r, float a)
{
	const CloudInfo *ci = &CLU.info;
	draw_circle(cx, cy, r, col_alpha(T.fill, a));
	char ini[8] = "?";
	const char *src = ci->name[0] ? ci->name : ci->email;
	if (src[0])
		snprintf(ini, sizeof ini, "%.*s", utf8_len((u8)src[0]), src);
	float sc = r < 16 ? TS_BODY : 0.62f;
	text_draw_center(ini, cx, cy - text_lineh(sc) / 2, sc, col_alpha(T.on_fill, a));
}

// lo libre de la cuenta: «820 GB libres de 1 TB»
static bool cl_free_text(char *out, size_t n)
{
	const CloudInfo *ci = &CLU.info;
	if (!ci->total)
		return false;
	char fr[24], tot[24];
	util_fmt_size(fr, sizeof fr, ci->total > ci->used ? ci->total - ci->used : 0);
	util_fmt_size(tot, sizeof tot, ci->total);
	snprintf(out, n, _("%s libres de %s"), fr, tot);
	return true;
}

static float cl_used(void)
{
	const CloudInfo *ci = &CLU.info;
	return ci->total ? clampf((float)((double)ci->used / ci->total), 0, 1) : 0;
}

// abajo, la tarjeta de la cuenta (donde en Archivos va la de la SD): su inicial, ONEDRIVE · correo, lo libre y la barra
static void cl_acc_card(float a)
{
	const CloudInfo *ci = &CLU.info;
	const float x = CARD_X, h = 40, y = SCR_H - 8 - h, w = CARD_W;
	draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, y, w, h, 14, a);
	cl_avatar(x + 24, y + h / 2, 11, a);
	char cap[24] = "OneDrive", fr[64] = "", em[200];
	f_upper(cap);
	text_draw(cap, x + 44, y + 7, TS_CAPS, col_alpha(T.text3, a));
	float rx = x + w - 14, lx = x + 44 + text_width(cap, TS_CAPS) + 6, rw = 0;
	if (cl_free_text(fr, sizeof fr)) {
		text_draw_right(fr, rx, y + 5, TS_SUB, col_alpha(T.text2, a));
		rw = text_width(fr, TS_SUB) + 10;
	}
	snprintf(em, sizeof em, "· %s", ci->email[0] ? ci->email : ci->name);
	g_clip_ell = true;
	text_draw_clip(em, lx, y + 5, rx - rw - lx, TS_SUB, col_alpha(T.text2, a));
	g_clip_ell = false;
	static float shown = -1; // la barra se llena al aparecer
	float used = cl_used();
	shown = shown < 0 || g_a11y.reduce_motion ? used : approach(shown, used, 6);
	draw_metal_bar(x + 44, y + 25, w - 58, 5, shown, a);
}

// qué pasa al pulsar A en lo elegido (y en la nube, lo que no se baja)
static const char *cl_on_a(const CloudItem *c)
{
	if (c->dir)
		return _("Se abre aquí");
	const char *ext = f_ext(c->name);
	if (is_cia_ext(ext))
		return _("Se instala durante la descarga");
	if (music_is_audio(c->name))
		return _("Reproduce la carpeta completa");
	const FEnt *fe = f_fake(c->name, false);
	int rk = rd_kind(c->name);
	if (f_is_img(fe))
		return _("Se visualiza sin descargarla a la SD");
	if (rk >= 0 && rk != RK_TXT)
		return _("Se abre sin descargarlo a la SD");
	if (f_is_txt(fe) || !strcasecmp(ext, "zip") || !strcasecmp(ext, "html") || !strcasecmp(ext, "htm"))
		return _("Se descarga y se abre");
	return _("Muestra sus opciones");
}

// arriba, lo elegido: como en Archivos (su baldosa, qué es, el nombre, dónde y sus datos), sin miniatura. Entra con
// un pequeño desliz cada vez que cambia
static void cl_item_top(const CloudItem *c, float a)
{
	if (strcmp(CLU.top_id, c->id))
		util_strlcpy(CLU.top_id, c->id, sizeof CLU.top_id), CLU.top_k = 0;
	CLU.top_k = g_a11y.reduce_motion ? 1 : approach(CLU.top_k, 1, 10);
	float k = ease_out_cubic(CLU.top_k), ox = (1 - k) * 12;
	a *= 0.25f + 0.75f * k;
	IconId ic;
	u32 col;
	cl_item_icon(c, &ic, &col);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	cl_tile(ic, col, px, py, PS, a);
	float tx = px + PS + 20 + ox, tw = TOP_W - 26 - tx, y = py + 4;
	char v[160];
	f_type_text(f_fake(c->name, c->dir), v, sizeof v);
	f_upper(v);
	text_draw_clip(v, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(c->name, tx, y, tw, 0.72f, col_alpha(T.text, a)); // si no cabe, se desplaza
	y += text_lineh(0.72f) + 1;
	text_draw_clip(_("En OneDrive"), tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	float cx = tx;
	char sz[24], when[32];
	if (!c->dir) {
		util_fmt_size(sz, sizeof sz, c->size);
		cx += ui_chip(cx, y, sz, IC_FILE, true, T.text2, 0, true, a) + 6;
	}
	if (cl_when(c->mtime, when, sizeof when) && cx + ui_chip(0, 0, when, IC_CLOCK, true, 0, 0, false, a) <= TOP_W - 26)
		ui_chip(cx, y, when, IC_CLOCK, true, T.text2, 0, true, a);
	// debajo, en columnas: lo que tiene y qué hace A
	const char *ck[2], *cv[2];
	const u32 cc[2] = {T.text, T.text};
	char k0[48], k1[48], v0[64];
	int nc = 0;
	if (c->dir) {
		snprintf(v0, sizeof v0, c->children == 1 ? _("1 elemento") : _("%d elementos"), c->children);
		util_strlcpy(k0, _("Contenido"), sizeof k0);
		f_upper(k0);
		ck[nc] = k0, cv[nc++] = v0;
	}
	util_strlcpy(k1, _("Al pulsar A"), sizeof k1);
	f_upper(k1);
	ck[nc] = k1, cv[nc++] = cl_on_a(c);
	f_top_cols(BODY_Y + 118, ck, cv, cc, nc, a);
	if (U.buttons) { // con la cruceta, qué hacen los botones
		char hint[96];
		snprintf(hint, sizeof hint, "%s %s   %s %s", GLYPH_A, is_cia_ext(f_ext(c->name)) ? _("Instalar") : _("Abrir"), GLYPH_Y, _("Opciones"));
		text_draw_right(hint, TOP_W - 26, BODY_Y + 100, TS_SUB, col_alpha(T.text3, a));
	}
}

// arriba, eligiendo varios: los primeros, uno encima de otro, cuántos y cuánto ocupan
static void cl_ms_top(float a)
{
	int pick[3], np = 0, mn = 0;
	u64 tot = 0;
	for (int i = 0; i < CLU.n; i++)
		if (CLU.mark[i]) {
			mn++, tot += CLU.it[i].size;
			if (np < 3)
				pick[np++] = i;
		}
	static int last_n;
	static float pop = 1; // cada vez que se elige otro, el montón da un pequeño salto
	if (mn != last_n)
		last_n = mn, pop = 0;
	pop = g_a11y.reduce_motion ? 1 : approach(pop, 1, 9);
	float ps = 0.92f + 0.08f * ease_out_back(pop);
	const float S = 84;
	if (!np)
		ui_tile(NULL, IC_CHECK, 26, BODY_Y + 18, S, a * 0.6f);
	for (int j = np - 1; j >= 0; j--) {
		IconId ic;
		u32 col;
		cl_item_icon(&CLU.it[pick[j]], &ic, &col);
		float s = S * (j ? 1 : ps), x = 26 + j * 18 + (S - s) / 2, y = BODY_Y + 12 + (2 - j) * 6 + (S - s) / 2;
		cl_tile(ic, col, x, y, s, a);
	}
	const float tx = 150, tw = TOP_W - 26 - tx;
	float y = BODY_Y + 14;
	char cap[64], t[64], sz[24], sub[96];
	util_strlcpy(cap, _("Seleccionar varios"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	snprintf(t, sizeof t, mn == 1 ? _("1 seleccionado") : _("%d seleccionados"), mn);
	text_draw_clip(t, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 1;
	util_fmt_size(sz, sizeof sz, tot);
	snprintf(sub, sizeof sub, _("%s en total"), sz);
	snprintf(sub + strlen(sub), sizeof sub - strlen(sub), " · %s", _("En OneDrive"));
	text_draw_clip(mn ? sub : _("Toca un elemento o pulsa A para seleccionarlo"), tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	float cx = tx; // sus nombres, en pastillas
	for (int j = 0; j < np; j++) {
		const CloudItem *c = &CLU.it[pick[j]];
		IconId ic;
		u32 col;
		cl_item_icon(c, &ic, &col);
		char nm[24];
		util_strlcpy(nm, c->name, sizeof nm);
		if (strlen(c->name) >= sizeof nm)
			strcpy(nm + sizeof nm - 4, "…");
		float w = ui_chip(0, 0, nm, ic, true, 0, 0, false, a);
		if (cx + w > TOP_W - 26)
			break;
		cx += ui_chip(cx, y, nm, ic, true, T.text2, 0, true, a) + 6;
	}
	if (mn > np && np) {
		char more[16];
		snprintf(more, sizeof more, "+%d", mn - np);
		if (cx + ui_chip(0, 0, more, IC_PLUS, false, 0, 0, false, a) <= TOP_W - 26)
			ui_chip(cx, y, more, IC_PLUS, false, T.text2, 0, true, a);
	}
	if (U.buttons) {
		char hint[128];
		snprintf(hint, sizeof hint, "%s %s   %s %s   %s %s", GLYPH_A, _("Seleccionar"), GLYPH_Y, _("Acciones"), GLYPH_B, _("Salir"));
		text_draw_right(hint, TOP_W - 26, y + 30, TS_SUB, col_alpha(T.text3, a));
	}
}

// «Hace 12 min» desde la última copia que salió bien
static void cl_ago(char *out, size_t n, u64 at)
{
	if (!at) {
		util_strlcpy(out, _("Todavía no"), n);
		return;
	}
	u64 now = util_ms(), m = now > at ? (now - at) / 60000 : 0;
	if (m < 1)
		util_strlcpy(out, _("Hace un momento"), n);
	else if (m < 60)
		snprintf(out, n, _("Hace %d min"), (int)m);
	else
		snprintf(out, n, _("Hace %d h"), (int)(m / 60));
}

// arriba, con «Copia en la nube» abierta: el estado (como iCloud) en la baldosa con su insignia y lo pendiente
static void cl_backups_top(void)
{
	const CloudInfo *ci = &CLU.info;
	bool err = ci->sync_fail || !strcmp(ci->err, "backup"), on = ci->caps || ci->saves;
	bool busy = ci->syncing || ci->caps_queue > 0 || ci->saves_queue > 0 || ci->sync_left > 0;
	static float in = 0; // entra con un pequeño desliz
	in = g_a11y.reduce_motion ? 1 : approach(in, 1, 9);
	float k = ease_out_cubic(in), a = 0.25f + 0.75f * k, ox = (1 - k) * 12;
	const float PS = 100, px = 26, py = BODY_Y + 6;
	cl_tile(ci->syncing ? IC_UPLOAD : IC_CLOUD, T.text, px, py, PS, a);
	// la insignia de la esquina: ✓ al día, girando mientras sube, ! si algo falló
	float bx = px + PS - 4, by = py + PS - 4;
	u32 bc = err ? T.danger : ci->syncing ? T.accent : on ? T.ok : T.text3;
	draw_circle(bx, by, 14, col_alpha(T.bg, a));
	draw_circle(bx, by, 12 * (g_a11y.reduce_motion ? 1 : 0.6f + 0.4f * ease_out_back(in)), col_alpha(bc, a));
	if (ci->syncing && !err)
		draw_arc(bx, by, 6.5f, 2, g_time * 6, g_time * 6 + 4.2f, col_alpha(0xFFFFFFFF, a));
	else if (err)
		text_draw_center("!", bx, by - text_lineh(TS_BODY) / 2, TS_BODY, col_alpha(0xFFFFFFFF, a));
	else
		draw_icon(on ? IC_CHECK : IC_CLOSE, bx, by, 12, col_alpha(0xFFFFFFFF, a));
	float tx = px + PS + 20 + ox, tw = TOP_W - 26 - tx, y = py + 4;
	char cap[48];
	util_strlcpy(cap, _("Copia en la nube"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	const char *t1 = err ? _("La última subida no terminó") : ci->syncing ? _("Subiendo a OneDrive") : on ? _("Todo está al día") : _("Copia automática desactivada");
	text_draw_clip(t1, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 2;
	char sub[220];
	if (err)
		util_strlcpy(sub, _("Se volverá a intentar. Comprueba el Wi-Fi y el espacio de OneDrive."), sizeof sub);
	else if (ci->syncing && ci->sync_name[0])
		util_strlcpy(sub, ci->sync_name, sizeof sub);
	else if (ci->saves && !ci->caps && !ci->saves_found && !ci->saves_queue)
		util_strlcpy(sub, _("No hay copias de Checkpoint ni de JKSM en la tarjeta SD. Cuando crees una con esas apps, se subirá automáticamente."), sizeof sub);
	else if (ci->caps && ci->saves)
		util_strlcpy(sub, _("Las capturas nuevas y las copias de tus partidas se suben automáticamente a la carpeta i3DS de OneDrive."), sizeof sub);
	else if (ci->caps)
		util_strlcpy(sub, _("Cada captura nueva que hagas desde el menú de Rosalina se sube a /i3DS/Capturas."), sizeof sub);
	else if (ci->saves)
		util_strlcpy(sub, _("Las copias de partidas de Checkpoint y JKSM se suben automáticamente a /i3DS/Partidas."), sizeof sub);
	else
		util_strlcpy(sub, _("Actívala abajo para guardar tus capturas y tus partidas en OneDrive."), sizeof sub);
	int nl = text_wrap_lines(sub, tw, TS_SUB, 3, tx, y, col_alpha(T.text2, a), true);
	y += nl * text_lineh(TS_SUB) + 6;
	if (on && !busy && !err && y + 20 <= BODY_Y + 112) { // lo que se copia solo, en pastillas verdes
		float cx = tx;
		u32 tint = col_lerp(T.bg, T.ok, 0.14f);
		if (ci->caps)
			cx += ui_chip(cx, y, _("Capturas"), IC_CAMERA, true, T.ok, tint, true, a) + 6;
		if (ci->saves)
			ui_chip(cx, y, _("Partidas"), IC_GAMEPAD, true, T.ok, tint, true, a);
	}
	// debajo: lo pendiente (mientras sube) o, si no, cuándo fue la última y dónde va
	if (busy) {
		const float x = 26, w = TOP_W - 52, cy = BODY_Y + 116, h = 44;
		draw_shadow(x, cy + 3, w, h, 14, col_alpha(T.shadow, a));
		draw_surface(x, cy, w, h, 14, a);
		int ne = 0;
		for (int r = 0; r < 3 && ne < 2; r++) {
			char l[80];
			const char *l2;
			IconId ic;
			if (r == 0 && ci->caps_queue > 0) {
				snprintf(l, sizeof l, ci->caps_queue == 1 ? _("1 captura nueva") : _("%d capturas nuevas"), ci->caps_queue);
				l2 = _("A /i3DS/Capturas"), ic = IC_CAMERA;
			} else if (r == 1 && ci->saves_queue > 0) {
				snprintf(l, sizeof l, ci->saves_queue == 1 ? _("1 archivo de partidas") : _("%d archivos de partidas"), ci->saves_queue);
				l2 = _("A /i3DS/Partidas"), ic = IC_GAMEPAD;
			} else if (r == 2 && ci->sync_left > 0) {
				snprintf(l, sizeof l, ci->sync_left == 1 ? _("1 subida en cola") : _("%d subidas en cola"), ci->sync_left);
				l2 = _("Sigue usando la app"), ic = IC_UPLOAD;
			} else
				continue;
			float ex = x + 14 + ne * (w / 2), ew = w / 2 - 20;
			float ek = f_stagger(in, ne + 1);
			cl_tile(ic, T.text, ex, cy + 8, 28, a * ek);
			g_clip_ell = true;
			text_draw_clip(l, ex + 36, cy + 6, ew - 36, TS_BODY, col_alpha(T.text, a * ek));
			text_draw_clip(l2, ex + 36, cy + 22, ew - 36, TS_SUB, col_alpha(T.text3, a * ek));
			g_clip_ell = false;
			if (ne)
				draw_rect(x + w / 2, cy + 8, 1, h - 16, col_alpha(T.divider, a));
			ne++;
		}
	} else {
		char k0[48], k1[48], k2[48], v0[48], v1[48];
		util_strlcpy(k0, _("Última copia"), sizeof k0), f_upper(k0);
		util_strlcpy(k1, _("Pendiente"), sizeof k1), f_upper(k1);
		util_strlcpy(k2, _("Carpeta"), sizeof k2), f_upper(k2);
		cl_ago(v0, sizeof v0, ci->sync_at);
		util_strlcpy(v1, _("Nada"), sizeof v1);
		const char *ck[3] = {k0, k1, k2}, *cv[3] = {v0, v1, "/i3DS"};
		const u32 cc[3] = {T.text, T.text, T.text};
		f_top_cols(BODY_Y + 118, ck, cv, cc, 3, a);
	}
	cl_acc_card(1);
	toast_draw_top();
}

static void cl_top(void)
{
	draw_header();
	cl_refresh();
	g_body_y = CARD_Y; // (como las demás aplicaciones: sin la tira del servidor, la pantalla de arriba entera)
	const CloudInfo *ci = &CLU.info;
	if (CLU.bk && ci->st == CLS_ON) {
		cl_backups_top();
		return;
	}
	if (ci->st == CLS_CODE) { // a la izquierda el QR, en grande; a la derecha, el código para escribir
		const float QS = 150, qx = 26, qy = BODY_Y + 6;
		draw_shadow(qx, qy + 3, QS, QS, 12, T.shadow);
		draw_qr(ci->verify, qx, qy, QS, 1);
		const float tx = qx + QS + 20, tw = TOP_W - 26 - tx;
		float y = BODY_Y + 8;
		char cap[64];
		util_strlcpy(cap, _("Conecta tu OneDrive"), sizeof cap);
		f_upper(cap);
		text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
		y += 13;
		text_draw_clip(_("Escanea el código"), tx, y, tw, 0.62f, T.text);
		y += text_lineh(0.62f) + 2;
		text_wrap_lines(_("Con la cámara del móvil, y entra con tu cuenta de Microsoft."), tw, TS_SUB, 2, tx, y, T.text2, true);
		y = BODY_Y + 78;
		util_strlcpy(cap, _("Escribe este código"), sizeof cap);
		f_upper(cap);
		text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
		y += 13;
		const float bw = fminf(150, tw), bh = 32;
		draw_rrect_vgrad(tx, y, bw, bh, 10, 0xFFFFFFFF, col_hex(0xEFEFF4));
		draw_rrect_outline(tx, y, bw, bh, 10, 1, RGBA(0, 0, 0, 26));
		text_draw_center_clip(ci->user_code, tx + bw / 2, y + (bh - text_lineh(0.72f)) / 2, bw - 12, 0.72f, col_hex(0x1F1F1F));
		y += bh + 7;
		util_strlcpy(cap, _("O en el PC"), sizeof cap);
		f_upper(cap);
		text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
		y += 12;
		const char *v = strstr(ci->verify, "://");
		text_draw_clip(v ? v + 3 : ci->verify, tx, y, tw, TS_BODY, T.text);
		// abajo: la espera y cuándo caduca
		float wy = SCR_H - 8 - 18;
		draw_arc(qx + 5, wy + text_lineh(TS_SUB) / 2, 5, 1.6f, g_time * 6, g_time * 6 + 4.2f, T.accent);
		u64 now = util_ms();
		int mins = ci->code_until > now ? (int)((ci->code_until - now) / 60000) + 1 : 0;
		char w[64];
		snprintf(w, sizeof w, _("Caduca en %d min"), mins);
		text_draw_right(w, TOP_W - 26, wy, TS_SUB, T.text3);
		text_draw_clip(_("Esperando a que lo aceptes en el móvil"), qx + 16, wy, TOP_W - 26 - text_width(w, TS_SUB) - 12 - qx - 16, TS_SUB, T.text3);
		toast_draw_top();
		return;
	}
	if (ci->st == CLS_ON) {
		if (CLU.ms)
			cl_ms_top(1);
		else {
			const CloudItem *c = CLU.n && CLU.l.sel < CLU.n ? &CLU.it[CLU.l.sel] : NULL;
			if (c)
				cl_item_top(c, 1);
			else { // nada elegido: la carpeta y cómo está
				CLU.top_id[0] = 0;
				const float PS = 100, px = 26, py = BODY_Y + 6, tx = px + PS + 20, tw = TOP_W - 26 - tx;
				ui_tile(NULL, IC_CLOUD, px, py, PS, 1);
				if (CLU.loading)
					draw_arc(px + PS / 2, py + PS / 2, PS / 2 + 4, 2.5f, g_time * 6, g_time * 6 + 4.2f, T.text3);
				char cap[24] = "OneDrive";
				f_upper(cap);
				text_draw(cap, tx, py + 4, TS_CAPS, T.text3);
				text_draw_clip(cloud_depth() > 1 ? cloud_folder_name() : "OneDrive", tx, py + 17, tw, 0.72f, T.text);
				text_wrap_lines(CLU.loading ? _("Cargando…") : ci->err[0] ? cl_err_text(ci->err) : _("Carpeta vacía"), tw, TS_BODY, 3, tx,
				                py + 18 + text_lineh(0.72f), ci->err[0] && !CLU.loading ? T.danger : T.text2, true);
			}
		}
		cl_acc_card(1);
		toast_draw_top();
		return;
	}
	// sin conectar (o sin configurar): qué es, cómo se conecta y, abajo, la SD
	bool cfg = ci->st != CLS_NOCFG;
	const float PS = 100, px = 26, py = BODY_Y + 6, tx = px + PS + 20, tw = TOP_W - 26 - tx;
	ui_tile(NULL, IC_CLOUD, px, py, PS, 1);
	char cap[24];
	util_strlcpy(cap, _("Nube"), sizeof cap);
	f_upper(cap);
	float y = py + 4;
	text_draw_clip(cap, tx, y, tw, TS_CAPS, T.text3);
	y += 13;
	text_draw_clip(cfg ? _("Conecta tu OneDrive") : _("Nube sin configurar"), tx, y, tw, 0.72f, T.text);
	y += text_lineh(0.72f) + 2;
	int nl = text_wrap_lines(cfg ? _("Tus archivos de OneDrive en la consola, con subida automática de tus capturas.")
	                             : _("Esta versión de prueba aún no tiene configurada la conexión con Microsoft."),
	                         tw, TS_SUB, 3, tx, y, T.text2, true);
	y += nl * text_lineh(TS_SUB) + 8;
	if (cfg) {
		float cx = tx;
		cx += ui_chip(cx, y, _("QR y código"), IC_QR, true, T.text2, 0, true, 1) + 6;
		ui_chip(cx, y, _("Sin contraseñas"), IC_LOCK, true, T.text2, 0, true, 1);
		// debajo, una tarjeta con el escudo: es una sola vez (o lo que falló)
		const float x = 26, w = TOP_W - 52, cy = BODY_Y + 118, h = 36;
		draw_shadow(x, cy + 3, w, h, 14, T.shadow);
		draw_surface(x, cy, w, h, 14, 1);
		bool e = ci->err[0];
		draw_icon(e ? IC_INFO : IC_SHIELD, x + 18, cy + h / 2, 13, e ? T.danger : T.text2);
		const char *ft = e ? cl_err_text(ci->err) : _("Solo es necesario una vez: el permiso se guarda y se renueva automáticamente.");
		int fl = text_wrap_lines(ft, w - 46, TS_SUB, 2, 0, 0, 0, false);
		text_wrap_lines(ft, w - 46, TS_SUB, 2, x + 34, cy + (h - fl * text_lineh(TS_SUB)) / 2, e ? T.danger : T.text2, true);
	}
	f_sd_bar(1);
	toast_draw_top();
}

// abajo: la copia en la nube (capturas y partidas solas, subir ahora) y desconectar, en tarjetas como en Ajustes
static bool cl_backups_bottom(void)
{
	const CloudInfo *ci = &CLU.info;
	tab_header(_("Copia en la nube"), true);
	bool back = tap(0, 0, 200, VIEW_Y) || (g_kdown & KEY_B);
	const int N = 4;
	if (g_krepeat & KEY_DOWN)
		CLU.bk_sel = CLU.bk_sel < N - 1 ? CLU.bk_sel + 1 : CLU.bk_sel;
	if ((g_krepeat & KEY_UP) && !(CLU.bk_sel == 0 && hdr_enter()))
		CLU.bk_sel = CLU.bk_sel > 0 ? CLU.bk_sel - 1 : 0;
	CLU.enter = fminf(1, CLU.enter + g_dt / 0.5f);
	char cap[64];
	util_strlcpy(cap, _("Subida automática a OneDrive"), sizeof cap);
	f_upper(cap);
	g_fa = f_stagger(CLU.enter, 0);
	f_caps(cap, 24, VIEW_Y + 4, BOT_W - 48);
	const float X = 12, W = BOT_W - 24;
	// las rectángulos de cada fila: dos con interruptor en una tarjeta y, aparte, «Subir ahora» y «Desconectar»
	const float RY[4] = {VIEW_Y + 18, VIEW_Y + 62, VIEW_Y + 114, VIEW_Y + 162}, RH[4] = {44, 44, 40, 40};
	f_card(X, RY[0], W, 88, 14);
	g_fa = f_stagger(CLU.enter, 2);
	f_card(X, RY[2], W, 40, 14);
	g_fa = f_stagger(CLU.enter, 3);
	f_card(X, RY[3], W, 40, 14);
	for (int i = 0; i < N; i++) {
		float k = f_stagger(CLU.enter, i), dx = (1 - k) * 20, y = RY[i], h = RH[i];
		g_fa = k;
		bool p = touch_in(X, y, W, h), foc = U.buttons && CLU.bk_sel == i && !g_dialog.open;
		if (i == 1)
			draw_rect(X + 44, y, W - 48, 1, FA(T.divider));
		if (p || foc)
			f_hl(X + 3, y + 2, W - 6, h - 4, 10, foc);
		bool tg = i < 2, dng = i == 3;
		static const IconId ic[4] = {IC_CAMERA, IC_GAMEPAD, IC_UPLOAD, IC_LOGOUT};
		if (dng)
			f_kicon(ic[i], T.danger, X + 10 + dx, y + (h - 28) / 2, 28, 8);
		else {
			draw_tile_body(X + 10 + dx, y + (h - 28) / 2, 28, g_fa);
			draw_icon(ic[i], X + 24 + dx, y + h / 2, 14, FA(T.text));
		}
		const char *t = i == 0 ? _("Las capturas nuevas") : i == 1 ? _("Las partidas") : i == 2 ? _("Subir ahora") : _("Desconectar OneDrive");
		char sb[200];
		if (i == 0)
			util_strlcpy(sb, ci->caps ? _("Al instante, en /i3DS/Capturas") : _("Desactivado"), sizeof sb);
		else if (i == 1)
			util_strlcpy(sb, ci->saves ? _("Checkpoint y JKSM, en /i3DS/Partidas") : _("Desactivado"), sizeof sb);
		else if (i == 2)
			util_strlcpy(sb, _("Sube los elementos pendientes"), sizeof sb);
		else
			util_strlcpy(sb, ci->email[0] ? ci->email : ci->name, sizeof sb);
		float tx = X + 48 + dx, tw = W - 48 - (tg ? 56 : 30);
		float ty = y + (h - text_lineh(TS_BODY) - text_lineh(TS_SUB)) / 2;
		text_draw_clip(t, tx, ty, tw, TS_BODY, FA(dng ? T.danger : T.text));
		g_clip_ell = true;
		text_draw_clip(sb, tx, ty + text_lineh(TS_BODY), tw, TS_SUB, FA(T.text3));
		g_clip_ell = false;
		if (tg) {
			static float an[2] = {-1, -1}; // el interruptor se desliza al cambiar
			bool on = i == 0 ? ci->caps : ci->saves;
			an[i] = an[i] < 0 || g_a11y.reduce_motion ? (on ? 1 : 0) : approach(an[i], on ? 1 : 0, 14);
			toggle(X + W - 48, y + (h - 20) / 2, an[i]);
		} else if (!dng)
			draw_icon(IC_CHEV_RIGHT, X + W - 16, y + h / 2, 10, FA(T.text3));
		bool go = !g_dialog.open && tap(X, y, W, h);
		if (go)
			CLU.bk_sel = i;
		go = go || (foc && (g_kdown & KEY_A));
		if (!go)
			continue;
		if (i == 0) {
			cloud_set_caps(!ci->caps);
			CLU.info.caps = !ci->caps;
		} else if (i == 1) {
			bool on = !ci->saves;
			cloud_set_saves(on);
			CLU.info.saves = on;
			if (on)
				toast_icon(_("Copia de partidas activada"), IC_GAMEPAD, T.ok);
		} else if (i == 2) {
			cloud_backup_now();
			toast_icon(_("Subiendo los elementos pendientes a OneDrive"), IC_UPLOAD, T.ok);
		} else {
			dialog_open(DLG_CLOUT, _("¿Desconectar OneDrive?"), _("i3DS dejará de tener acceso a tu OneDrive. Tus archivos permanecerán en la nube."), _("Desconectar"),
			            true);
			dialog_icon(IC_LOGOUT);
		}
	}
	g_fa = 1;
	if (back)
		CLU.bk = false, CLU.enter = 0, CLU.push = -1;
	return back;
}

// cuando no hay nada en la carpeta: su icono en una baldosa (que aparece con un pequeño rebote), qué pasa y más
static void cl_empty(IconId ic, const char *title, const char *text, float y)
{
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(CLU.enter * 1.6f, 0, 1)), a = clampf(CLU.enter * 2.5f, 0, 1);
	float s = 64 * (0.7f + 0.3f * k);
	draw_tile_body(BOT_W / 2 - s / 2, y + 32 - s / 2, s, a);
	draw_icon(ic, BOT_W / 2, y + 32, s * 0.46f, col_alpha(T.text, a));
	text_draw_center_clip(title, BOT_W / 2, y + 74, BOT_W - 40, 0.56f, col_alpha(T.text, a));
	if (text && *text)
		wrap_center(text, BOT_W / 2, y + 100, BOT_W - 50, TS_SUB, 3, col_alpha(T.text2, a));
}

// la carpeta de OneDrive, como la lista de Archivos: cuántas hay en letras pequeñas y las filas en una tarjeta, que
// llegan una tras otra; el resaltado se desliza hasta la elegida
static void cl_list(bool clip, bool *close)
{
	const CloudInfo *ci = &CLU.info;
	const char *fname = cloud_folder_name();
	bool sub = cloud_depth() > 1;
	int mn = 0;
	u64 msz = 0;
	for (int i = 0; i < CLU.n && CLU.ms; i++)
		if (CLU.mark[i])
			mn++, msz += CLU.it[i].size;
	// la cabecera: atrás, la carpeta y, a la derecha, «+» y las opciones de la cuenta; eligiendo, ✕, cuántos y ⋮
	if (CLU.ms) {
		char mt[48];
		snprintf(mt, sizeof mt, mn == 1 ? _("1 seleccionado") : _("%d seleccionados"), mn);
		bool xp = touch_in(0, 0, 150, VIEW_Y);
		draw_rrect(6, 5, 26, 22, 11, col_alpha(T.accent, xp ? 0.35f : 0.18f)); // ✕ para salir, como el botón de atrás
		draw_icon(IC_CLOSE, 19, 16, 10, T.accent);
		text_draw_clip(mt, 40, 7, 180, TS_TITLE, T.text);
		bool h_dots;
		f_hpill(BOT_W - 8, NULL, IC_DOTS, true, T.on_fill, T.fill, &h_dots);
		if ((h_dots || (g_kdown & KEY_Y)) && mn)
			CLU.mo = CLU.mo_just = true, CLU.mo_sel = 0;
		else if (tap(0, 0, 150, VIEW_Y) || (g_kdown & KEY_B))
			CLU.ms = false;
		g_kdown &= ~(KEY_B | KEY_Y | KEY_X);
	} else {
		tab_header_w(sub ? fname : "OneDrive", true, 150);
		bool h_new, h_acc;
		f_hpill(BOT_W - 8 - 26 - 6, NULL, IC_PLUS, true, T.text, 0, &h_new); // (de izquierda a derecha, para la cruceta)
		f_hpill(BOT_W - 8, NULL, IC_DOTS, true, T.text, 0, &h_acc);
		if (h_acc)
			CLU.hm = CLU.hm_just = true, CLU.hm_sel = 0;
		else if (h_new || (!clip && (g_kdown & KEY_X)))
			CLU.want_mkdir = true;
		else if (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B)) {
			if (sub)
				cloud_up();
			else
				*close = true;
		}
	}
	// la entrada: al cambiar de carpeta (desde el lado por el que se va) y cuando acaba de cargar
	const char *fid = cloud_folder_id();
	int depth = cloud_depth();
	if (strcmp(CLU.folder, fid) || CLU.was_loading != CLU.loading) {
		if (strcmp(CLU.folder, fid))
			CLU.push = depth >= CLU.depth ? 1 : -1, CLU.hl_for = -1;
		util_strlcpy(CLU.folder, fid, sizeof CLU.folder);
		CLU.depth = depth;
		CLU.was_loading = CLU.loading;
		CLU.enter = 0;
	}
	CLU.enter = fminf(1, CLU.enter + g_dt / 0.5f);
	// el desplazamiento: las filas empiezan debajo de las letras pequeñas
	const float RH = 36, TOP = 20, X = 12, W = BOT_W - 24;
	static float ys[400];
	for (int i = 0; i < CLU.n; i++)
		ys[i] = TOP + i * RH;
	g_list_bar = clip ? 56 : 0;
	list_update_v(&CLU.l, CLU.n, ys, RH, TOP + CLU.n * RH + 8, 0);
	g_list_bar = 0;
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float k0 = f_stagger(CLU.enter, 0), dx0 = CLU.push * (1 - k0) * 28;
	float y0 = VIEW_Y - CLU.l.off;
	// cuántas hay
	char cap[96];
	if (CLU.ms) {
		char sz[24];
		util_fmt_size(sz, sizeof sz, msz);
		snprintf(cap, sizeof cap, _("%s en total"), sz);
	} else if (!CLU.n && CLU.loading)
		util_strlcpy(cap, _("Cargando…"), sizeof cap);
	else {
		int nd = 0, nf = 0;
		for (int i = 0; i < CLU.n; i++)
			CLU.it[i].dir ? nd++ : nf++;
		char a[48] = "", b[48] = "";
		if (nd)
			snprintf(a, sizeof a, nd == 1 ? _("1 carpeta") : _("%d carpetas"), nd);
		if (nf)
			snprintf(b, sizeof b, nf == 1 ? _("1 archivo") : _("%d archivos"), nf);
		snprintf(cap, sizeof cap, "%s%s%s", a, nd && nf ? " · " : "", b);
	}
	f_upper(cap);
	g_fa = k0;
	if (cap[0])
		f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
	g_fa = 1;
	if (!CLU.n) {
		if (CLU.loading) { // filas grises mientras llega
			float sa = 0.55f + 0.45f * (g_a11y.reduce_motion ? 1 : 0.5f + 0.5f * sinf(g_time * 4));
			g_fa = k0;
			f_card(X + dx0, y0 + TOP, W, 5 * RH, 14);
			static const float W1[5] = {150, 110, 170, 130, 90}, W2[5] = {80, 60, 90, 70, 50};
			for (int i = 0; i < 5; i++) {
				float ry = y0 + TOP + i * RH, fa = (1 - i * 0.16f) * sa * k0;
				u32 c = T.text3;
				if (i)
					draw_rect(X + 42, ry, W - 46, 1, FA(T.divider));
				draw_rrect(X + 10 + dx0, ry + 6, 24, 24, 6, col_alpha(c, 0.22f * fa));
				draw_rrect(X + 42 + dx0, ry + 8, W1[i], 9, 4.5f, col_alpha(c, 0.28f * fa));
				draw_rrect(X + 42 + dx0, ry + 22, W2[i], 7, 3.5f, col_alpha(c, 0.18f * fa));
			}
			g_fa = 1;
		} else
			cl_empty(IC_CLOUD, ci->err[0] ? _("No se pudo cargar") : _("Carpeta vacía"),
			         ci->err[0] ? cl_err_text(ci->err) : _("Copia un elemento en Archivos y pégalo aquí con X, o crea una carpeta con «+»."), VIEW_Y + 10);
	} else {
		g_fa = k0;
		f_card(X + dx0, y0 + TOP, W, CLU.n * RH, 14);
		// el resaltado de la elegida, que se desliza hasta ella
		if (!CLU.ms) {
			float ty = TOP + CLU.l.sel * RH;
			if (CLU.hl_for < 0 || g_a11y.reduce_motion)
				CLU.hl_y = ty, CLU.hl_for = 1;
			CLU.hl_y = approach(CLU.hl_y, ty, 26);
			f_hl(X + 4 + dx0, y0 + CLU.hl_y + 2, W - 8, RH - 4, 9, U.buttons);
		}
		g_fa = 1;
	}
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
	if (clip && g_touch.sy >= VIEW_Y + VIEW_H - QR_PAD - 50) // la cápsula de abajo tapa las filas de debajo
		inview = false;
	int open = -1, menu = -1, msel = -1, vis = 0;
	for (int i = 0; i < CLU.n; i++) {
		float y = y0 + TOP + i * RH;
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const CloudItem *c = &CLU.it[i];
		float ek = f_stagger(CLU.enter, ++vis), dx = CLU.push * (1 - ek) * 28, x = X + dx;
		g_fa = ek;
		bool selected = CLU.l.sel == i && !CLU.ms;
		if (i)
			draw_rect(x + 42, y, W - 46, 1, FA(T.divider));
		if (inview && touch_in(X, y, W, RH) && !selected)
			f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
		float ix = x + 10;
		if (CLU.ms) { // eligiendo: su casilla delante del icono
			f_check(x + 18, y + RH / 2, CLU.mark[i]);
			ix = x + 32;
		}
		IconId ic;
		u32 col;
		cl_item_icon(c, &ic, &col);
		f_kicon(ic, col, ix, y + 6, 24, 6);
		char sb[96], when[32];
		cl_when(c->mtime, when, sizeof when);
		if (c->dir)
			snprintf(sb, sizeof sb, c->children == 1 ? _("1 elemento") : _("%d elementos"), c->children);
		else
			util_fmt_size(sb, sizeof sb, c->size);
		if (when[0])
			snprintf(sb + strlen(sb), sizeof sb - strlen(sb), " · %s", when);
		bool dots = selected, mp = inview && touch_in(x + W - 36, y, 36, RH);
		float tx = ix + 32, tw = x + W - tx - (dots || c->dir ? 40 : 12);
		g_clip_ell = !selected; // solo la elegida se desplaza si no cabe
		text_draw_clip(c->name, tx, y + 3, tw, TS_BODY, FA(T.text));
		text_draw_clip(sb, tx, y + 19, tw, TS_SUB, FA(T.text3));
		g_clip_ell = false;
		if (dots) { // ⋮ en la elegida (lo mismo que Y); en las carpetas, «›»
			draw_circle(x + W - 23, y + RH / 2, 11, FA(mp ? T.divider : T.surface2));
			draw_icon(IC_DOTS, x + W - 23, y + RH / 2, 12, FA(T.text));
		} else if (c->dir && !CLU.ms)
			draw_icon(IC_CHEV_RIGHT, x + W - 16, y + RH / 2, 10, FA(T.text3));
		float rw = dots ? W - 36 : W; // donde no hay ⋮, toda la fila abre
		if (CLU.ms && inview && !g_touch.long_fired && tap(X, y, W, RH))
			CLU.mark[i] = !CLU.mark[i], CLU.l.sel = i;
		else if (dots && inview && tap(X + W - 36, y, 36, RH))
			menu = i;
		else if (!CLU.ms && inview && long_press(X, y, rw, RH))
			msel = i; // pulsación larga: a elegir varios, empezando por este
		else if (!CLU.ms && inview && tap(X, y, rw, RH)) {
			if (!selected && !c->dir && is_cia_ext(f_ext(c->name)))
				CLU.l.sel = i; // (un CIA se instala: primero se elige, como en Archivos)
			else
				open = i;
		}
	}
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && CLU.n && !g_dialog.open && (g_kdown & KEY_A)) {
		if (CLU.ms)
			CLU.mark[CLU.l.sel] = !CLU.mark[CLU.l.sel];
		else
			open = CLU.l.sel;
	}
	if (msel >= 0) {
		memset(CLU.mark, 0, sizeof CLU.mark);
		CLU.mark[msel] = true;
		CLU.ms = true, CLU.l.sel = msel;
		util_strlcpy(CLU.ms_folder, cloud_folder_id(), sizeof CLU.ms_folder);
	} else if (menu >= 0)
		CLU.om = CLU.om_just = true, CLU.om_sel = 0, CLU.om_item = menu;
	else if (open >= 0) {
		CLU.l.sel = open;
		cl_open_item(open);
	}
	if ((g_kdown & KEY_Y) && CLU.n && !CLU.om && !CLU.ms)
		CLU.om = CLU.om_just = true, CLU.om_sel = 0, CLU.om_item = CLU.l.sel;
	// lo copiado (en la nube o en Archivos): la cápsula de abajo, como en Archivos
	if (!clip) {
		g_pbar = 0; // (la próxima vez vuelve a subir)
		return;
	}
	int cn = CC.mode ? CC.n : fp_count();
	bool go, cancel;
	f_cap_bar(CC.mode == CC_CUT ? _("Mover aquí") : CC.mode ? _("Pegar aquí") : _("Subir aquí"), cn, &go, &cancel);
	if (cancel) {
		CC.mode = CC.n = 0;
		fp_clear();
	} else if (go) {
		const char *par = cl_parent();
		if (CC.mode) {
			for (int k = 0; k < CC.n; k++)
				CC.mode == CC_CUT ? cloud_move(&CC.it[k], par) : cloud_copy(&CC.it[k], par);
			toast_icon(CC.mode == CC_CUT ? _("Moviendo a esta carpeta") : _("Copiando en esta carpeta. OneDrive puede tardar unos segundos."), IC_DUP, T.accent);
			if (CC.mode == CC_CUT) // lo cortado ya no está donde estaba; lo copiado se puede volver a pegar
				CC.mode = CC.n = 0;
		} else {
			int k = fp_upload(par);
			char m[96];
			snprintf(m, sizeof m, k == 1 ? _("Subiendo a OneDrive. Puedes seguir el progreso en Móvil y PC > Actividad.") : _("Subiendo %d elementos a OneDrive"), k);
			toast_icon(m, IC_UPLOAD, T.ok);
		}
	}
}

static void cl_bottom(void)
{
	cl_refresh();
	const CloudInfo *ci = &CLU.info;
	bool sheet = CLU.om || CLU.hm || CLU.mo || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	bool close = false;
	if (ci->st != CLS_ON)
		CLU.bk = false;
	if (ci->st == CLS_ON && CLU.bk)
		cl_backups_bottom();
	else if (ci->st == CLS_ON) {
		if (CLU.ms && strcmp(CLU.ms_folder, cloud_folder_id()))
			CLU.ms = false; // (otra carpeta: la selección era de la anterior)
		cl_list(!CLU.ms && (CC.mode || fp_count()), &close);
	} else if (ci->st == CLS_CODE) { // los pasos, en el móvil
		tab_header(_("Conectar OneDrive"), true);
		CLU.enter = fminf(1, CLU.enter + g_dt / 0.5f);
		char cap[48];
		util_strlcpy(cap, _("En el móvil"), sizeof cap);
		f_upper(cap);
		g_fa = f_stagger(CLU.enter, 0);
		f_caps(cap, 24, VIEW_Y + 4, BOT_W - 48);
		const float X = 12, W = BOT_W - 24, Y = VIEW_Y + 20, RH = 46;
		f_card(X, Y, W, 3 * RH, 14);
		char s3[96];
		snprintf(s3, sizeof s3, _("Escribe el código %s y pulsa «Permitir»"), ci->user_code);
		const char *st[3] = {_("Escanea el QR de arriba con el móvil"), _("Inicia sesión con tu cuenta de Microsoft (Outlook, Hotmail, Xbox…)"), s3};
		for (int i = 0; i < 3; i++) {
			float k = f_stagger(CLU.enter, i + 1), dx = (1 - k) * 20, ry = Y + i * RH;
			g_fa = k;
			if (i)
				draw_rect(X + 40, ry, W - 48, 1, FA(T.divider));
			char n[4];
			snprintf(n, sizeof n, "%d", i + 1);
			float cx = X + 22 + dx, cy = ry + RH / 2;
			if (!i) { // el primero, relleno: es lo que toca ahora
				draw_circle(cx, cy, 12, FA(T.fill));
				text_draw_center(n, cx, cy - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.on_fill));
			} else {
				draw_ring(cx, cy, 11.4f, 1.3f, FA(T.text3));
				text_draw_center(n, cx, cy - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.text2));
			}
			int nl = text_wrap_lines(st[i], W - 56, TS_BODY, 2, 0, 0, 0, false);
			text_wrap_lines(st[i], W - 56, TS_BODY, 2, X + 44 + dx, cy - nl * text_lineh(TS_BODY) / 2, FA(T.text), true);
		}
		g_fa = f_stagger(CLU.enter, 4);
		if (f_btn(60, Y + 3 * RH + 8, BOT_W - 120, 32, GLYPH_B, _("Cancelar"), 1, U.buttons) || tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B))
			cloud_cancel(), CLU.enter = 0;
		g_fa = 1;
	} else { // sin conectar: la baldosa, qué es y «Conectar»
		tab_header(_("Nube"), true);
		bool cfg = ci->st != CLS_NOCFG;
		CLU.enter = fminf(1, CLU.enter + g_dt / 0.5f);
		float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(CLU.enter * 1.6f, 0, 1)), a = clampf(CLU.enter * 2.5f, 0, 1);
		float s = 64 * (0.7f + 0.3f * k), cy = VIEW_Y + 42;
		draw_tile_body(BOT_W / 2 - s / 2, cy - s / 2, s, a);
		draw_icon(IC_CLOUD, BOT_W / 2, cy, s * 0.46f, col_alpha(T.text, a));
		text_draw_center_clip(cfg ? _("Conecta tu OneDrive") : _("Nube sin configurar"), BOT_W / 2, VIEW_Y + 86, BOT_W - 40, 0.56f, col_alpha(T.text, a));
		wrap_center(cfg ? _("Con tu cuenta de Microsoft, desde el móvil: un QR y un código de verificación.") : _("Falta el ID de la app de Microsoft en esta versión de prueba."),
		            BOT_W / 2, VIEW_Y + 110, 260, TS_SUB, 2, col_alpha(T.text2, a));
		if (cfg) {
			bool busy = ci->busy;
			g_fa = f_stagger(CLU.enter, 3);
			bool hit = f_btn(60, VIEW_Y + 158, BOT_W - 120, 34, busy ? NULL : GLYPH_A, busy ? _("Solicitando el código…") : _("Conectar"), busy ? 1 : 0, U.buttons);
			g_fa = 1;
			if (!busy && (hit || (g_kdown & KEY_A)))
				cloud_connect(), CLU.enter = 0;
		}
		if (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B))
			close = true;
	}
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	cl_options();
	if (close)
		CLU.open = false;
	g_kdown = 0;
	g_touch.up = false;
}

// el icono y el color de cada elemento de la nube: los mismos tipos que en Archivos (la carpeta de la app, la nube)
static void cl_item_icon(const CloudItem *c, IconId *ic, u32 *col)
{
	if (cl_is_app(c)) {
		*ic = IC_CLOUD, *col = T.accent;
		return;
	}
	bool tt = F.titles; // (f_kind, con la vista de títulos de Archivos, lo daría todo por juego)
	F.titles = false;
	f_kind(f_fake(c->name, c->dir), ic, col);
	F.titles = tt;
}

// las hojas de la nube, con la cabecera de Archivos (su icono y su nombre)
static int cl_sheet(bool *open, bool *just, float *anim, int *sel, const CloudItem *c, const char *title, const char *sub, const IconId *ic,
                    const char *const *lab, const u32 *col, int n)
{
	bool tt = F.titles;
	F.titles = false;
	FEnt head;
	if (c) {
		head = *f_fake(c->name, c->dir);
		if (cl_is_app(c)) // (la cabecera: la carpeta de la app, con su nube, como en la lista)
			head.dir = false;
	}
	int r = f_sheet_list(open, just, anim, sel, c && !cl_is_app(c) ? &head : NULL, NULL, title, sub, ic, lab, col, n);
	F.titles = tt;
	return r;
}

// las opciones de la cuenta: su inicial, el correo, lo libre con su barra y, debajo, qué se puede hacer
static int cl_acc_sheet(void)
{
	CLU.hm_anim = approach(CLU.hm_anim, CLU.hm ? 1 : 0, 14);
	if (CLU.hm_anim < 0.01f)
		return -1;
	g_sheets_now++;
	static const IconId hic[3] = {IC_SHIELD, IC_REFRESH, IC_LOGOUT};
	const char *hlab[3] = {_("Copia en la nube"), _("Actualizar"), _("Desconectar OneDrive")};
	const u32 hcol[3] = {T.text, T.text, T.danger};
	const float RH = 32, top = 66;
	float y = f_sheet_bg(CLU.hm_anim, top + 3 * RH + 16);
	bool live = CLU.hm && !CLU.hm_just;
	CLU.hm_just = false;
	g_fa = ease_out_cubic(CLU.hm_anim);
	const CloudInfo *ci = &CLU.info;
	cl_avatar(33, y + 33, 15, g_fa);
	text_draw_clip(ci->email[0] ? ci->email : ci->name[0] ? ci->name : "OneDrive", 58, y + 17, BOT_W - 78, TS_BODY, FA(T.text));
	char fr[64];
	if (cl_free_text(fr, sizeof fr))
		text_draw_clip(fr, 58, y + 33, BOT_W - 78, TS_SUB, FA(T.text3));
	draw_metal_bar(58, y + 50, BOT_W - 80, 4, cl_used() * g_fa, g_fa);
	if (CLU.hm_sel >= 3)
		CLU.hm_sel = 0;
	if (U.buttons && live) {
		if (g_krepeat & KEY_DOWN) CLU.hm_sel = (CLU.hm_sel + 1) % 3;
		if (g_krepeat & KEY_UP) CLU.hm_sel = (CLU.hm_sel + 2) % 3;
	}
	int run = f_opts(14, y + top, BOT_W - 28, RH, 3, hic, hlab, hcol, NULL, CLU.hm_sel, live, CLU.hm_anim);
	g_fa = 1;
	if (!live)
		return -1;
	if (U.buttons && (g_kdown & KEY_A))
		run = CLU.hm_sel;
	if ((g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y))
		CLU.hm = false, run = -1;
	else if (run >= 0)
		CLU.hm = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
	g_touch.up = false;
	return run;
}

static void cl_options(void)
{
	// opciones de un elemento: abrirlo como en Archivos (en el Lector, como texto), bajarlo y gestionarlo
	const CloudItem *c = CLU.om_item >= 0 && CLU.om_item < CLU.n ? &CLU.it[CLU.om_item] : NULL;
	if (!c && CLU.om)
		CLU.om = false;
	IconId ic[9] = {0};
	const char *lab[9] = {0};
	u32 col[9] = {0};
	int act[9] = {0}, n = 0;
	char sub[96] = "";
	if (c) {
		const FEnt *fe = f_fake(c->name, c->dir);
		bool img = f_is_img(fe), txt = f_is_txt(fe), html = !strcasecmp(f_ext(c->name), "html") || !strcasecmp(f_ext(c->name), "htm");
		bool vw = VW.cloud && VW.kind; // (desde el visor: lo que ya está abierto no se vuelve a abrir)
		if (c->dir)
			ic[n] = IC_FOLDER, lab[n] = _("Abrir"), col[n] = T.text, act[n++] = 0;
		if (!c->dir && !strcasecmp(f_ext(c->name), "txt") && !vw) // un texto, también para leerlo como un libro
			ic[n] = IC_BOOK, lab[n] = _("Abrir en Libros"), col[n] = T.text, act[n++] = 7;
		if (!c->dir && !img && (!txt || html) && !vw) // cualquier archivo se puede mirar como texto
			ic[n] = IC_NOTE, lab[n] = _("Abrir como texto"), col[n] = T.text, act[n++] = 8;
		ic[n] = IC_DOWNLOAD, lab[n] = _("Descargar a la SD"), col[n] = T.ok, act[n++] = 1;
		ic[n] = IC_DUP, lab[n] = _("Copiar"), col[n] = T.text, act[n++] = 3;
		ic[n] = IC_FOLDER, lab[n] = _("Cortar"), col[n] = T.text, act[n++] = 4;
		ic[n] = IC_PEN, lab[n] = _("Cambiar el nombre"), col[n] = T.text, act[n++] = 5;
		if (!vw)
			ic[n] = IC_CHECK, lab[n] = _("Seleccionar varios"), col[n] = T.text, act[n++] = 6;
		ic[n] = IC_TRASH, lab[n] = _("Eliminar"), col[n] = T.danger, act[n++] = 2;
		if (c->dir)
			snprintf(sub, sizeof sub, c->children == 1 ? _("1 elemento") : _("%d elementos"), c->children);
		else
			util_fmt_size(sub, sizeof sub, c->size);
		snprintf(sub + strlen(sub), sizeof sub - strlen(sub), " · %s", _("En OneDrive"));
	}
	int r = cl_sheet(&CLU.om, &CLU.om_just, &CLU.om_anim, &CLU.om_sel, c, c ? c->name : "", sub, ic, lab, col, n);
	if (r >= 0 && c) {
		if (act[r] == 0)
			cloud_list(c->id, c->name);
		else if (act[r] == 7)
			cl_open_as(c, CO_READ);
		else if (act[r] == 8)
			cl_open_as(c, CO_TEXT);
		else if (act[r] == 1) {
			if (c->dir)
				cloud_download_to(c, DL_DIR);
			else
				cloud_download(c); // (un .cia, a /cias, y se instala mientras baja)
			toast_icon(c->dir ? _("Descargando la carpeta en Descargas (/Downloads)") : _("Descargando en Descargas (/Downloads)"), IC_DOWNLOAD, T.ok);
		} else if (act[r] == 3 || act[r] == 4) {
			fp_clear(); // un solo portapapeles: lo de Archivos se sustituye
			CC.mode = act[r] == 3 ? CC_COPY : CC_CUT;
			CC.n = 1;
			CC.it[0] = *c;
			toast_icon(act[r] == 3 ? _("Copiado. Pulsa X en otra carpeta de la Nube o en Archivos para pegarlo.") : _("Cortado. Pulsa X en otra carpeta de la Nube para pegarlo."),
			           IC_DUP, T.accent2);
		} else if (act[r] == 5)
			CLU.want_ren = CLU.om_item + 1;
		else if (act[r] == 6) {
			memset(CLU.mark, 0, sizeof CLU.mark);
			CLU.mark[CLU.om_item] = true;
			CLU.ms = true;
			util_strlcpy(CLU.ms_folder, cloud_folder_id(), sizeof CLU.ms_folder);
		} else {
			char msg[260];
			snprintf(msg, sizeof msg, _("«%s» irá a la papelera de tu OneDrive. Podrás recuperarlo desde la web de OneDrive."), c->name);
			U.dlg_arg = CLU.om_item;
			dialog_open(DLG_CLDEL, _("¿Eliminar de OneDrive?"), msg, _("Eliminar"), true);
			dialog_icon(IC_TRASH);
		}
	}
	// opciones de lo seleccionado
	{
		int mn = 0;
		u64 msz = 0;
		for (int i = 0; i < CLU.n; i++)
			if (CLU.ms && CLU.mark[i])
				mn++, msz += CLU.it[i].size;
		static const IconId mic[4] = {IC_DOWNLOAD, IC_DUP, IC_FOLDER, IC_TRASH};
		const char *mlab[4] = {_("Descargar a la SD"), _("Copiar"), _("Cortar"), _("Eliminar")};
		const u32 mcol[4] = {T.ok, T.text, T.text, T.danger};
		char mt[48], ms[24];
		snprintf(mt, sizeof mt, mn == 1 ? _("1 seleccionado") : _("%d seleccionados"), mn);
		util_fmt_size(ms, sizeof ms, msz);
		int mr = cl_sheet(&CLU.mo, &CLU.mo_just, &CLU.mo_anim, &CLU.mo_sel, NULL, mt, ms, mic, mlab, mcol, 4);
		if (mr >= 0 && mn) {
			if (mr == 0) {
				for (int i = 0; i < CLU.n; i++)
					if (CLU.mark[i])
						cloud_download_to(&CLU.it[i], DL_DIR);
				toast_icon(_("Descargando en Descargas (/Downloads)"), IC_DOWNLOAD, T.ok);
				CLU.ms = false;
			} else if (mr == 1 || mr == 2) {
				fp_clear();
				CC.mode = mr == 1 ? CC_COPY : CC_CUT;
				CC.n = 0;
				for (int i = 0; i < CLU.n && CC.n < (int)(sizeof CC.it / sizeof CC.it[0]); i++)
					if (CLU.mark[i])
						CC.it[CC.n++] = CLU.it[i];
				toast_icon(mr == 1 ? _("Copiado. Pulsa X en otra carpeta de la Nube o en Archivos para pegarlo.") : _("Cortado. Pulsa X en otra carpeta de la Nube para pegarlo."), IC_DUP,
				           T.accent2);
				CLU.ms = false;
			} else {
				char msg[200];
				snprintf(msg, sizeof msg, mn == 1 ? _("1 elemento irá a la papelera de tu OneDrive. Podrás recuperarlo desde la web de OneDrive.")
				                                  : _("%d elementos irán a la papelera de tu OneDrive. Podrás recuperarlos desde la web de OneDrive."),
				         mn);
				dialog_open(DLG_CLDELN, _("¿Eliminar de OneDrive?"), msg, _("Eliminar"), true);
				dialog_icon(IC_TRASH);
			}
		}
	}
	// opciones de la cuenta
	int hr = cl_acc_sheet();
	if (hr == 0)
		CLU.bk = true, CLU.bk_sel = 0, CLU.enter = 0;
	else if (hr == 1)
		cloud_list(cloud_folder_id(), cloud_folder_name());
	else if (hr == 2) {
		dialog_open(DLG_CLOUT, _("¿Desconectar OneDrive?"), _("i3DS dejará de tener acceso a tu OneDrive. Tus archivos permanecerán en la nube."), _("Desconectar"), true);
		dialog_icon(IC_LOGOUT);
	}
}

static void ma_draw(void)
{
	int acts[8], n = 0;
	IconId ic[8];
	const char *lab[8];
	u32 col[8];
	bool lock = ms_locked();
	if (MS.n) {
		acts[n] = FA_COPY, ic[n] = IC_DUP, lab[n] = _("Copiar"), col[n++] = T.text;
		if (!lock)
			acts[n] = FA_MOVE, ic[n] = IC_FOLDER, lab[n] = _("Cortar"), col[n++] = T.text;
		acts[n] = FA_SEND, ic[n] = IC_3DS, lab[n] = _("Enviar a otra 3DS"), col[n++] = T.accent;
		acts[n] = FA_COLORS, ic[n] = IC_STAR, lab[n] = _("Destacar"), col[n++] = T.text;
		if (!lock)
			acts[n] = FA_DELETE, ic[n] = IC_TRASH, lab[n] = _("Eliminar"), col[n++] = T.danger;
		acts[n] = FA_ZIP, ic[n] = IC_ARCHIVE, lab[n] = _("Comprimir en ZIP"), col[n++] = T.text;
		if (ms_cias())
			acts[n] = FA_INSTALL, ic[n] = IC_DOWNLOAD, lab[n] = _("Instalar"), col[n++] = T.ok;
	}
	char t[48], sz[24];
	snprintf(t, sizeof t, MS.n == 1 ? _("1 seleccionado") : _("%d seleccionados"), MS.n);
	int nd;
	util_fmt_size(sz, sizeof sz, ms_size(&nd));
	int r = f_sheet_list(&MA.open, &MA.just, &MA.anim, &MA.sel, NULL, NULL, t, sz, ic, lab, col, n);
	if (r >= 0)
		ms_do(acts[r]);
}

static void mc_draw(void)
{
	static const u32 MK[7] = {0, 0xFF4444EF, 0xFF1673F9, 0xFF08B3EA, 0xFF5EC522, 0xFFF6823B, 0xFFF755A8};
	MC.anim = approach(MC.anim, MC.open ? 1 : 0, 14);
	if (MC.anim < 0.01f)
		return;
	g_sheets_now++;
	float y = f_sheet_bg(MC.anim, 150);
	bool fresh = MC.just, live = MC.open && !fresh;
	MC.just = false;
	g_fa = ease_out_cubic(MC.anim);
	text_draw_clip(_("Destacar con un color"), 20, y + 16, BOT_W - 40, 0.56f, FA(T.text));
	char t[48];
	snprintf(t, sizeof t, MS.n == 1 ? _("1 seleccionado") : _("%d seleccionados"), MS.n);
	text_draw_clip(t, 20, y + 38, BOT_W - 40, TS_SUB, FA(T.text3));
	// los siete en una tarjeta; el elegido, con un aro
	const float cx0 = 14, cw = BOT_W - 28, cy = y + 62;
	draw_shadow(cx0, cy + 2, cw, 52, 14, FA(col_alpha(T.shadow, 0.6f)));
	draw_surface(cx0, cy, cw, 52, 14, g_fa);
	if (U.buttons && live && (g_krepeat & (KEY_LEFT | KEY_RIGHT)))
		MC.sel = (MC.sel + ((g_krepeat & KEY_RIGHT) ? 1 : 6)) % 7;
	static float ring_x = -1;
	int pick = -1;
	const float step = (cw - 44) / 6;
	for (int k = 0; k < 7; k++) {
		float dx = cx0 + 22 + k * step, dcy = cy + 26;
		float pk = f_stagger(MC.anim, k), r = 11 * (g_a11y.reduce_motion ? 1 : ease_out_back(pk));
		bool pr = live && touch_in(dx - step / 2, cy, step, 52);
		if (pr)
			r *= 0.9f;
		if (r > 0.5f) {
			draw_circle(dx, dcy, r, FA(k ? MK[k] : T.surface2));
			if (!k)
				draw_line(dx - r * 0.45f, dcy + r * 0.45f, dx + r * 0.45f, dcy - r * 0.45f, 1.4f, FA(T.text3));
		}
		if (live && (tap(dx - step / 2, cy, step, 52) || (U.buttons && MC.sel == k && (g_kdown & KEY_A))))
			pick = k;
	}
	if (U.buttons) { // el aro se desliza hasta el que toca
		float tx = cx0 + 22 + MC.sel * step;
		ring_x = (ring_x < 0 || g_a11y.reduce_motion || fresh) ? tx : approach(ring_x, tx, 18);
		draw_ring(ring_x, cy + 26, 15, 1.8f, FA(T.text));
	}
	text_draw_center(_("Sin color"), cx0 + 22, cy + 58, 0.32f, FA(T.text3));
	g_fa = 1;
	if (!live)
		return;
	if (pick >= 0) {
		MC.open = false;
		ms_color(pick);
	} else if ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy < y)) {
		MC.open = false;
	}
	g_kdown &= ~(KEY_A | KEY_B);
	g_touch.up = false;
}

// MD5 y SHA-256 del archivo elegido: la hoja de abajo (comparar, guardar) y los valores arriba
static struct {
	bool open, just, want_cmp;
	float anim;
	int sel, cmp; // cmp: lo que dio «Comparar» (HCHK_*)
	char path[512];
	u32 seen;     // para avisar una vez cuando termina con la hoja cerrada
} HS;
static HashJob HJ; // copia por frame

static void hs_draw(void)
{
	const char *nm = strrchr(HS.path, '/');
	static const IconId ic[2] = {IC_CHECK, IC_DOWNLOAD};
	const char *lab[2] = {_("Comparar con un valor"), _("Guardar .sha256 junto al archivo")};
	bool done = HJ.st == HASH_DONE && !strcmp(HJ.path, HS.path);
	const u32 col[2] = {done ? T.text : T.text3, done ? T.text : T.text3};
	const char *bn = nm ? nm + 1 : HS.path;
	int r = f_sheet_list(&HS.open, &HS.just, &HS.anim, &HS.sel, f_fake(bn, false), f_sel_thumb(bn), bn,
	                     done ? _("MD5 y SHA-256 listos") : _("MD5 y SHA-256"), ic, lab, col, 2);
	if (r >= 0 && !done) {
		toast_icon(_("El cálculo aún no ha terminado"), IC_CLOCK, T.text2);
		HS.open = true; // la hoja sigue abierta
	} else if (r == 0) {
		HS.open = true, HS.want_cmp = true; // el teclado, fuera del dibujo
	} else if (r == 1) {
		if (hash_save_sha256(&HJ) == 0) {
			toast_icon(_("Guardado junto al archivo como .sha256"), IC_CHECK, T.ok);
			F.need_reload = true;
		} else
			toast_icon(_("No se pudo guardar"), IC_CLOSE, T.danger);
	}
}

// pantalla de arriba: el archivo, el progreso y luego los dos valores y si coinciden
static void f_type_text(const FEnt *e, char *out, size_t n);
static void f_top_cols(float y, const char *const *k, const char *const *v, const u32 *c, int n, float a);

static void hash_top(float a)
{
	bool mine = !strcmp(HJ.path, HS.path);
	const char *nm = strrchr(HS.path, '/');
	nm = nm ? nm + 1 : HS.path;
	IconId ic;
	u32 col;
	f_kind(f_fake(nm, false), &ic, &col);
	char cap[48], sz[24];
	util_strlcpy(cap, _("MD5 y SHA-256"), sizeof cap);
	f_upper(cap);
	util_fmt_size(sz, sizeof sz, mine ? HJ.size : 0);
	static float shown;
	if (!mine || HJ.st == HASH_RUN || HJ.st == HASH_ERR) { // calculando: el archivo en grande y la barra que avanza
		float f = mine && HJ.size ? (float)HJ.done / HJ.size : 0;
		shown = g_a11y.reduce_motion ? f : approach(shown, f, 8);
		const float PS = 100, px = 26, py = BODY_Y + 6;
		draw_tile_body(px, py, PS, a);
		draw_icon(ic, px + PS / 2, py + PS / 2, PS * 0.42f, col_alpha(col, a));
		float tx = px + PS + 20, tw = TOP_W - 26 - tx, y = py + 4;
		text_draw_clip(cap, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
		y += 13;
		text_draw_clip(nm, tx, y, tw, 0.72f, col_alpha(T.text, a));
		y += text_lineh(0.72f) + 1;
		char t[64];
		bool err = mine && HJ.st == HASH_ERR;
		if (err)
			util_strlcpy(t, _("No se pudo leer el archivo"), sizeof t);
		else
			snprintf(t, sizeof t, _("Calculando… %d %%"), (int)(f * 100));
		text_draw_clip(t, tx, y, tw, TS_BODY, col_alpha(err ? T.danger : T.text2, a));
		y += text_lineh(TS_BODY) + 8;
		if (mine)
			ui_chip(tx, y, sz, IC_FILE, true, T.text2, 0, true, a);
		if (err)
			return;
		const float cy = BODY_Y + 118, cw = TOP_W - 52;
		draw_shadow(26, cy + 3, cw, 36, 14, col_alpha(T.shadow, a));
		draw_surface(26, cy, cw, 36, 14, a);
		char p[16];
		snprintf(p, sizeof p, "%d %%", (int)(f * 100));
		float pw = text_width(p, TS_SUB);
		text_draw_clip(_("Puedes seguir usando la consola mientras se calcula."), 40, cy + 5, cw - 28 - pw - 10, TS_SUB, col_alpha(T.text2, a));
		text_draw_right(p, 26 + cw - 14, cy + 5, TS_SUB, col_alpha(T.text, a));
		draw_metal_bar(40, cy + 24, cw - 28, 5, shown, a);
		return;
	}
	shown = 0;
	// listo: el archivo en pequeño, si coincide y los valores en una tarjeta
	static float in; // los valores aparecen con un pequeño desliz
	static u32 for_job;
	u32 job = (u32)HJ.size ^ (u32)strlen(HJ.path) ^ (u32)(HS.cmp * 31);
	if (for_job != job)
		for_job = job, in = 0;
	in = g_a11y.reduce_motion ? 1 : approach(in, 1, 8);
	float k = ease_out_cubic(in);
	const float px = 26, py = BODY_Y + 6, PS = 56;
	draw_tile_body(px, py, PS, a);
	draw_icon(ic, px + PS / 2, py + PS / 2, PS * 0.42f, col_alpha(col, a));
	float tx = px + PS + 14, tw = TOP_W - 26 - tx;
	text_draw_clip(cap, tx, py + 2, tw, TS_CAPS, col_alpha(T.text3, a));
	text_draw_clip(nm, tx, py + 15, tw - text_width(sz, TS_SUB) - 10, 0.62f, col_alpha(T.text, a));
	int chk = HS.cmp != HCHK_NONE ? HS.cmp : HJ.check; // lo que dice «Comparar» manda; si no, el .md5/.sha256 de al lado
	if (chk != HCHK_NONE) {
		char t[200];
		if (HS.cmp != HCHK_NONE)
			util_strlcpy(t, chk == HCHK_OK ? _("Coincide con el valor introducido") : _("No coincide con el valor introducido"), sizeof t);
		else
			snprintf(t, sizeof t, chk == HCHK_OK ? _("Coincide con %s") : _("No coincide con %s"), HJ.check_file);
		u32 c = chk == HCHK_OK ? T.ok : T.danger;
		float s = g_a11y.reduce_motion ? 1 : ease_out_back(in);
		ui_chip(tx, py + 38 + (1 - s) * 6, t, chk == HCHK_OK ? IC_CHECK : IC_CLOSE, true, c, col_lerp(T.bg, c, 0.14f), true, a * k);
	} else
		ui_chip(tx, py + 38, sz, IC_FILE, true, T.text2, 0, true, a);
	const float cy = BODY_Y + 76 + (1 - k) * 8, cw = TOP_W - 52, VX = 110;
	float ca = a * k;
	draw_shadow(26, cy + 3, cw, 78, 14, col_alpha(T.shadow, ca));
	draw_surface(26, cy, cw, 78, 14, ca);
	text_draw("MD5", 40, cy + 9, TS_CAPS, col_alpha(T.text3, ca));
	text_draw_clip(HJ.md5, VX, cy + 7, 26 + cw - 14 - VX, TS_SUB, col_alpha(T.text, ca));
	draw_rect(40, cy + 27, cw - 28, 1, col_alpha(T.divider, ca));
	text_draw("SHA-256", 40, cy + 37, TS_CAPS, col_alpha(T.text3, ca));
	char h1[33], h2[33];
	memcpy(h1, HJ.sha, 32), h1[32] = 0;
	memcpy(h2, HJ.sha + 32, 32), h2[32] = 0;
	text_draw_clip(h1, VX, cy + 35, 26 + cw - 14 - VX, TS_SUB, col_alpha(T.text, ca));
	text_draw_clip(h2, VX, cy + 52, 26 + cw - 14 - VX, TS_SUB, col_alpha(T.text, ca));
}


// un .zip abierto: lo que trae (primer nivel) y extraer aquí o en una carpeta nueva
#define ZS_TOP 64
static struct {
	bool open, just;
	float anim, off;
	char path[700];
	ZipDir z;
	char (*names)[256];
	int cnt[ZS_TOP], n;
	u64 sizes[ZS_TOP];
	bool dirs[ZS_TOP];
} ZS;

static void zs_open(const char *path)
{
	zip_dir_free(&ZS.z);
	int r = zip_read_dir(path, &ZS.z);
	if (r != ZIP_OK) {
		toast_icon(zip_err_text(r), IC_CLOSE, T.danger);
		return;
	}
	if (!ZS.names)
		ZS.names = malloc(ZS_TOP * sizeof *ZS.names);
	if (!ZS.names)
		return;
	ZS.n = zip_top_level(&ZS.z, ZS.names, ZS.cnt, ZS.sizes, ZS.dirs, ZS_TOP);
	util_strlcpy(ZS.path, path, sizeof ZS.path);
	ZS.off = 0;
	ZS.open = ZS.just = true;
}

static void zs_extract(bool new_dir)
{
	int r = zipjob_extract(ZS.path, new_dir, G.console);
	if (r != ZIP_OK)
		toast_icon(zip_err_text(r), IC_CLOSE, T.danger);
	else {
		toast_icon(_("Extrayendo…"), IC_ARCHIVE, T.warn);
		ZS.open = false;
	}
}

static void zs_draw(void)
{
	ZS.anim = approach(ZS.anim, ZS.open ? 1 : 0, 12);
	if (ZS.anim < 0.01f)
		return;
	g_sheets_now++;
	// entra como una carpeta más: desde la derecha, sobre la lista
	float a = ease_out_cubic(ZS.anim), dx = g_a11y.reduce_motion ? 0 : (1 - a) * 40;
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a * 0.5f));
	draw_rect(dx, 0, BOT_W, SCR_H, col_alpha(T.bg, a));
	bool fresh = ZS.just, live = ZS.open && !fresh;
	ZS.just = false;
	g_fa = a;
	const char *nm = strrchr(ZS.path, '/');
	nm = nm ? nm + 1 : ZS.path;
	// cabecera: ‹ y el nombre del ZIP (tocándola o con B se cierra)
	bool bp = live && touch_in(0, 0, 200, VIEW_Y);
	float tw = fminf(text_width(nm, TS_TITLE), BOT_W - 60);
	if (bp)
		draw_rrect(dx + 6, 4, tw + 36, 24, 12, FA(T.surface));
	draw_icon(IC_CHEV_LEFT, dx + 20, 16, 14, FA(T.accent));
	text_draw_clip(nm, dx + 32, 7, BOT_W - 60, TS_TITLE, FA(T.text));
	char c[48];
	snprintf(c, sizeof c, ZS.z.nfiles + ZS.z.ndirs == 1 ? _("1 elemento") : _("%d elementos"), ZS.z.nfiles + ZS.z.ndirs);
	f_upper(c);
	f_caps(c, dx + 24, 36, BOT_W - 48);
	// lo de primer nivel, en una tarjeta, entrando uno tras otro
	const float RH = 36, LY = 52, BY = SCR_H - 10 - 34, LH = BY - 14 - LY;
	if (live && g_touch.held && g_touch.drag && g_touch.sy >= LY && g_touch.sy < LY + LH)
		ZS.off -= g_touch.y - g_touch.py;
	if (live && U.buttons && (g_krepeat & (KEY_UP | KEY_DOWN)))
		ZS.off += (g_krepeat & KEY_DOWN) ? RH : -RH;
	ZS.off = clampf(ZS.off, 0, fmaxf(0, ZS.n * RH + 6 - LH));
	gfx_clip(0, LY - 4, BOT_W, LH + 4);
	if (ZS.n) {
		float top = LY - ZS.off;
		draw_shadow(dx + 12, fmaxf(top, LY - 20) + 3, BOT_W - 24, ZS.n * RH, 14, FA(T.shadow));
		draw_surface(dx + 12, top, BOT_W - 24, ZS.n * RH, 14, g_fa);
	}
	for (int i = 0; i < ZS.n; i++) {
		float ry = LY + i * RH - ZS.off;
		if (ry + RH < LY - 4 || ry > LY + LH)
			continue;
		float k = f_stagger(ZS.anim, i), rx = dx + 12 + (1 - k) * 18;
		g_fa = a * k;
		if (i)
			draw_rect(dx + 12 + 42, ry, BOT_W - 24 - 46, 1, FA(T.divider));
		IconId ic;
		u32 col;
		f_kind(f_fake(ZS.names[i], ZS.dirs[i]), &ic, &col);
		f_kicon(ic, col, rx + 10, ry + 6, 24, 6);
		char sub[48], sz[24];
		util_fmt_size(sz, sizeof sz, ZS.sizes[i]);
		if (ZS.dirs[i])
			snprintf(sub, sizeof sub, ZS.cnt[i] == 1 ? _("1 archivo · %s") : _("%d archivos · %s"), ZS.cnt[i], sz);
		else
			util_strlcpy(sub, sz, sizeof sub);
		text_draw_clip(ZS.names[i], rx + 42, ry + 4, BOT_W - 24 - 42 - 30, TS_BODY, FA(T.text));
		text_draw_clip(sub, rx + 42, ry + 20, BOT_W - 24 - 42 - 30, TS_SUB, FA(T.text3));
		if (ZS.dirs[i])
			draw_icon(IC_CHEV_RIGHT, dx + BOT_W - 12 - 16, ry + 18, 10, FA(T.text3));
	}
	g_fa = a;
	gfx_clip_off();
	// abajo, sobre el fondo: extraer aquí (A) o en una carpeta nueva (X)
	draw_rect(dx, BY - 14, BOT_W, SCR_H - BY + 14, FA(T.bg));
	bool can = !ZS.z.encrypted && !ZS.z.unsupported;
	float bw = (BOT_W - 28 - 8) / 2.0f, bk = g_a11y.reduce_motion ? 1 : ease_out_back(fminf(1, ZS.anim * 1.1f)), by = BY + (1 - bk) * 30;
	int act = -1;
	if (can) {
		if (f_btn(dx + 14, by, bw, 32, GLYPH_A, _("Extraer aquí"), 0, false) && live)
			act = 0;
		if (f_btn(dx + 14 + bw + 8, by, bw, 32, GLYPH_X, _("En carpeta nueva"), 1, false) && live)
			act = 1;
	} else {
		const char *why = ZS.z.encrypted ? _("Protegido con contraseña: no se puede extraer") : _("Formato de compresión no compatible");
		text_draw_center_clip(why, dx + BOT_W / 2, by + 16 - text_lineh(TS_SUB) / 2, BOT_W - 28, TS_SUB, FA(T.danger));
	}
	g_fa = 1;
	if (!live)
		return;
	if (can && (act == 0 || (g_kdown & KEY_A)))
		zs_extract(false);
	else if (can && (act == 1 || (g_kdown & KEY_X)))
		zs_extract(true);
	else if ((g_kdown & KEY_B) || tap(0, 0, 200, VIEW_Y))
		ZS.open = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_X);
	g_touch.up = false;
}

// pantalla de arriba con un ZIP abierto: qué trae, cuánto ocupa al extraerlo y si cabe
static void zip_top(float a)
{
	const char *nm = strrchr(ZS.path, '/');
	nm = nm ? nm + 1 : ZS.path;
	const FEnt *fe = f_fake(nm, false);
	IconId ic;
	u32 col;
	f_kind(fe, &ic, &col);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(fminf(1, ZS.anim * 1.1f)), s = PS * (0.85f + 0.15f * k);
	draw_tile_body(px + (PS - s) / 2, py + (PS - s) / 2, s, a);
	draw_icon(ic, px + PS / 2, py + PS / 2, s * 0.42f, col_alpha(col, a));
	float tx = px + PS + 20, tw = TOP_W - 26 - tx, y = py + 4;
	char v[160], dir[700];
	f_type_text(fe, v, sizeof v);
	f_upper(v);
	text_draw_clip(v, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(nm, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 1;
	util_strlcpy(dir, ZS.path, sizeof dir);
	char *sl = strrchr(dir, '/');
	if (sl)
		*(sl == dir ? sl + 1 : sl) = 0;
	text_draw_clip(dir, tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	snprintf(v, sizeof v, _("%d carpetas, %d archivos"), ZS.z.ndirs, ZS.z.nfiles);
	ui_chip(tx, y, v, IC_FOLDER, true, T.text2, 0, true, a);
	// debajo: comprimido, al extraer y si cabe
	char s1[24], s2[24], s3[48], k0[32], k1[32], k2[32];
	util_fmt_size(s1, sizeof s1, ZS.z.csize);
	util_fmt_size(s2, sizeof s2, ZS.z.usize);
	util_strlcpy(k0, _("Comprimido"), sizeof k0), f_upper(k0);
	util_strlcpy(k1, _("Al extraer"), sizeof k1), f_upper(k1);
	u32 c3 = T.ok;
	if (ZS.z.encrypted || ZS.z.unsupported) {
		util_strlcpy(k2, _("Aviso"), sizeof k2);
		util_strlcpy(s3, ZS.z.encrypted ? _("Protegido con contraseña: no se puede extraer") : _("Formato de compresión no compatible"), sizeof s3);
		c3 = T.danger;
	} else {
		util_strlcpy(k2, _("Espacio"), sizeof k2);
		u64 fr = 0, tot = 0;
		sd_space(&fr, &tot);
		if (fr > ZS.z.usize + 1024 * 1024)
			util_strlcpy(s3, _("Hay espacio"), sizeof s3);
		else {
			char m[24];
			util_fmt_size(m, sizeof m, ZS.z.usize - fr);
			snprintf(s3, sizeof s3, _("Falta %s"), m);
			c3 = T.danger;
		}
	}
	f_upper(k2);
	const char *ck[3] = {k0, k1, k2}, *cv[3] = {s1, s2, s3};
	const u32 cc[3] = {T.text, T.text, c3};
	f_top_cols(BODY_Y + 118, ck, cv, cc, 3, a);
	if (U.buttons) {
		char hint[96];
		snprintf(hint, sizeof hint, "%s %s   %s %s", GLYPH_A, _("Extraer aquí"), GLYPH_X, _("En carpeta nueva"));
		text_draw_right(hint, TOP_W - 26, fminf(y + 26, BODY_Y + 102), TS_SUB, col_alpha(T.text3, a));
	}
}

// un título instalado: hacer copia de la partida, restaurar una o desinstalarlo
static struct {
	bool open, just;
	float anim;
	int sel;
	u64 icon_tid;   // de qué título es el icono de arriba
	Texture icon;
	int copies;     // copias de su partida (se cuentan al elegirlo)
	u64 last;
	u64 info_tid;
	s64 ext;        // cuánto ocupan sus datos extra (-1: no tiene)
	u32 c1, c2;     // los colores de su icono (el fondo de arriba se tiñe con ellos)
	// «Restaurar una copia»: sus copias, de la más nueva a la más vieja
	bool rs_open, rs_just;
	float rs_anim;
	int rs_sel, rs_n;
	char rs_dir[512];
	char rs_name[6][32];
	char rs_lab[6][40];
	char rs_pick[600];
} TT;

// lo de cada título que cuesta leer (icono, copias de la partida y datos extra) se lee en su hilo y se guarda: moverse
// por la lista nunca espera a la SD; mientras llega, la pantalla de arriba enseña lo que ya sabe
#define TW_N 16
typedef struct {
	u64  tid;
	bool icon;
	u16  px[48 * 48];
	int  copies;
	u64  last;
	s64  ext;
} TwEnt;
static struct {
	Thread thr;
	LightEvent ev;
	LightLock lk;
	volatile bool quit;
	bool init, has_want;
	TitleInfo want;
	u32 gen;
	TwEnt e[TW_N];
	int next;
} TW;

static void tw_thread(void *arg)
{
	(void)arg;
	static TwEnt r;
	while (!TW.quit) {
		LightEvent_Wait(&TW.ev);
		for (;;) {
			LightLock_Lock(&TW.lk);
			bool has = TW.has_want;
			TitleInfo t = TW.want;
			u32 gen = TW.gen;
			TW.has_want = false;
			LightLock_Unlock(&TW.lk);
			if (!has || TW.quit)
				break;
			r.tid = t.tid;
			r.icon = title_icon(t.tid, r.px);
			r.copies = save_backups_count(&t, &r.last);
			r.ext = extdata_size(&t);
			LightLock_Lock(&TW.lk);
			if (gen == TW.gen) { // (si se olvidó todo mientras se leía, esto ya no vale)
				int k = 0;
				while (k < TW_N && TW.e[k].tid != r.tid)
					k++;
				if (k == TW_N)
					k = TW.next, TW.next = (TW.next + 1) % TW_N;
				TW.e[k] = r;
			}
			LightLock_Unlock(&TW.lk);
		}
	}
}

// lo leído de un título; si aún no está, se pide (lo último pedido es lo siguiente que se lee) y devuelve false
static bool tw_get(const TitleInfo *t, TwEnt *out, bool with_px)
{
	if (!TW.init) {
		TW.init = true;
		LightEvent_Init(&TW.ev, RESET_ONESHOT);
		LightLock_Init(&TW.lk);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		TW.thr = threadCreate(tw_thread, NULL, 64 * 1024, prio + 1, -2, false);
	}
	if (!TW.thr) { // sin hilo: como antes, aquí mismo
		out->tid = t->tid;
		out->icon = with_px && title_icon(t->tid, out->px);
		out->copies = save_backups_count(t, &out->last);
		out->ext = extdata_size(t);
		return true;
	}
	bool ok = false;
	LightLock_Lock(&TW.lk);
	for (int k = 0; k < TW_N; k++)
		if (TW.e[k].tid == t->tid) {
			if (with_px)
				*out = TW.e[k];
			else
				out->tid = t->tid, out->icon = TW.e[k].icon, out->copies = TW.e[k].copies, out->last = TW.e[k].last, out->ext = TW.e[k].ext;
			ok = true;
			break;
		}
	bool ask = !ok && (!TW.has_want || TW.want.tid != t->tid);
	if (ask)
		TW.want = *t, TW.has_want = true;
	LightLock_Unlock(&TW.lk);
	if (ask)
		LightEvent_Signal(&TW.ev);
	return ok;
}

// algo cambió (copia nueva, desinstalado, datos extra borrados): se vuelve a leer
static void tw_forget(void)
{
	if (TW.init)
		LightLock_Lock(&TW.lk);
	TW.gen++;
	for (int k = 0; k < TW_N; k++)
		TW.e[k].tid = 0;
	if (TW.init)
		LightLock_Unlock(&TW.lk);
	TT.info_tid = 0;
}

static void tw_exit(void)
{
	if (!TW.thr)
		return;
	TW.quit = true;
	LightEvent_Signal(&TW.ev);
	threadJoin(TW.thr, 3000000000ull);
	threadFree(TW.thr);
	TW.thr = NULL;
}

// pasa al título elegido lo que ya se haya leído de él; ¿está todo?
static bool tt_sync(const TitleInfo *t)
{
	if (!t)
		return false;
	if (TT.info_tid == t->tid && TT.icon_tid == t->tid)
		return true;
	static TwEnt r;
	bool need_px = TT.icon_tid != t->tid;
	if (!tw_get(t, &r, need_px))
		return false;
	if (need_px) {
		TT.icon_tid = t->tid;
		if (r.icon)
			tex_from_rgb565(&TT.icon, r.px, 48, 48);
		else
			tex_free(&TT.icon);
		tt_colors(r.icon ? r.px : NULL);
	}
	TT.info_tid = t->tid, TT.copies = r.copies, TT.last = r.last, TT.ext = r.ext;
	return true;
}

// los dos colores que más se ven en el icono (arriba y abajo), con más peso lo que tiene color: como el arte de Steam
static void tt_colors(const u16 *px)
{
	TT.c1 = TT.c2 = T.accent;
	if (!px)
		return;
	for (int half = 0; half < 2; half++) {
		float r = 0, g = 0, b = 0, w = 0;
		for (int y = half * 24; y < half * 24 + 24; y++)
			for (int x = 0; x < 48; x++) {
				u16 p = px[y * 48 + x];
				float pr = ((p >> 11) & 31) / 31.0f, pg = ((p >> 5) & 63) / 63.0f, pb = (p & 31) / 31.0f;
				float mx = fmaxf(pr, fmaxf(pg, pb)), mn = fminf(pr, fminf(pg, pb)), k = (mx - mn) * (mx - mn) + 0.002f;
				r += pr * k, g += pg * k, b += pb * k, w += k;
			}
		r /= w, g /= w, b /= w;
		float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
		if (mx - mn < 0.08f) // casi gris: el de acento
			continue;
		float boost = 0.85f / fmaxf(mx, 0.01f); // con luz, sin pasarse
		u32 c = C2D_Color32((u8)fminf(255, r * boost * 255), (u8)fminf(255, g * boost * 255), (u8)fminf(255, b * boost * 255), 255);
		if (half == 0)
			TT.c1 = TT.c2 = c;
		else
			TT.c2 = c;
	}
}

static const TitleInfo *tt_selected(void)
{
	const FEnt *e = f_selected();
	return F.titles && e && e->tid < (u32)TI_n ? &TI[e->tid] : NULL;
}

static void tt_backup(const TitleInfo *t)
{
	char out[600];
	int r = save_backup(t, out, sizeof out);
	if (r == 0) {
		state_lock();
		event_add(EV_CREATE, t->title, G.console, 0);
		state_unlock();
		toast_icon(_("Copia de seguridad guardada (formato de Checkpoint)"), IC_CHECK, T.ok);
		tw_forget(); // que se vuelvan a contar
	} else
		toast_icon(r == -1 ? _("Este juego todavía no tiene datos guardados") : _("No se pudo crear la copia de seguridad"), IC_CLOSE, r == -1 ? T.warn : T.danger);
}

/* las copias de un juego son carpetas AAAAMMDD-HHMMSS (como Checkpoint): se ordenan por el nombre */
static bool rs_cb(const FsxEntry *e, void *u)
{
	(void)u;
	int y, mo, d, h, mi, se;
	if (!e->dir || sscanf(e->name, "%4d%2d%2d-%2d%2d%2d", &y, &mo, &d, &h, &mi, &se) != 6)
		return true;
	int at = TT.rs_n < 6 ? TT.rs_n++ : 6;
	if (at == 6) { // ya hay 6: entra solo si es más nueva que la más vieja
		if (strcmp(e->name, TT.rs_name[5]) <= 0)
			return true;
		at = 5;
	}
	while (at > 0 && strcmp(e->name, TT.rs_name[at - 1]) > 0) {
		memcpy(TT.rs_name[at], TT.rs_name[at - 1], sizeof TT.rs_name[0]);
		at--;
	}
	util_strlcpy(TT.rs_name[at], e->name, sizeof TT.rs_name[0]);
	return true;
}

static void f_fmt_date(char *out, size_t n, u64 t);

static bool tt_restore_list(const TitleInfo *t)
{
	save_dir(t, TT.rs_dir, sizeof TT.rs_dir);
	TT.rs_n = 0;
	fsx_list(TT.rs_dir, false, rs_cb, NULL);
	for (int i = 0; i < TT.rs_n; i++) {
		struct tm tm = {0};
		sscanf(TT.rs_name[i], "%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec);
		tm.tm_year -= 1900, tm.tm_mon -= 1;
		f_fmt_date(TT.rs_lab[i], sizeof TT.rs_lab[i], (u64)mktime(&tm));
	}
	return TT.rs_n > 0;
}

static void tt_restore(const TitleInfo *t)
{
	int r = save_restore(t, TT.rs_pick);
	if (r == 0) {
		toast_icon(_("Copia restaurada: el juego ya tiene ese progreso"), IC_CHECK, T.ok);
		tw_forget();
	} else
		toast_icon(r == -1 ? _("Abre el juego una vez y vuelve a intentarlo") : r == -4 ? _("Esa copia está vacía") : _("No se pudo restaurar la copia"), IC_CLOSE,
		           r == -1 || r == -4 ? T.warn : T.danger);
}

static void tt_draw(void)
{
	const TitleInfo *t = tt_selected();
	if (!t && (TT.open || TT.rs_open))
		TT.open = TT.rs_open = false;
	bool rdy = tt_sync(t); // cuántas copias tiene y sus datos extra (la pantalla de arriba usa lo mismo)
	// «Restaurar una copia» solo si las hay; liberar espacio, por partes; Cloud3DS no se desinstala a sí mismo
	IconId ic[7];
	const char *lab[7];
	u32 col[7];
	int act[7], n = 0;
	static char l_upd[80], l_dlc[80], l_ext[80];
	bool self = t && title_is_self(t->tid);
	int tcat = t ? lb_cat_of((int)(t - TI)) : 0;
	ic[n] = IC_GRID, lab[n] = tcat == LB_APPS ? _("Mover a Juegos") : _("Mover a Apps"), col[n] = T.text, act[n++] = 6;
	ic[n] = IC_DOWNLOAD, lab[n] = _("Hacer copia de seguridad"), col[n] = T.ok, act[n++] = 0;
	if (rdy && TT.copies > 0)
		ic[n] = IC_CLOCK, lab[n] = _("Restaurar una copia"), col[n] = T.text, act[n++] = 1;
	if (t && !self && t->upd_size) {
		char z[24];
		util_fmt_size(z, sizeof z, t->upd_size);
		snprintf(l_upd, sizeof l_upd, _("Desinstalar la actualización (%s)"), z);
		ic[n] = IC_UNDO, lab[n] = l_upd, col[n] = T.warn, act[n++] = 3;
	}
	if (t && !self && t->dlc > 0) {
		char z[24];
		util_fmt_size(z, sizeof z, t->dlc_size);
		snprintf(l_dlc, sizeof l_dlc, _("Desinstalar los DLC (%s)"), z);
		ic[n] = IC_GEM, lab[n] = l_dlc, col[n] = T.warn, act[n++] = 4;
	}
	if (rdy && !self && TT.ext > 0) {
		char z[24];
		util_fmt_size(z, sizeof z, (u64)TT.ext);
		snprintf(l_ext, sizeof l_ext, _("Borrar los datos extra (%s)"), z);
		ic[n] = IC_ARCHIVE, lab[n] = l_ext, col[n] = T.warn, act[n++] = 5;
	}
	if (t && !self)
		ic[n] = IC_TRASH, lab[n] = _("Desinstalar"), col[n] = T.danger, act[n++] = 2;
	// la segunda hoja: de qué fecha
	{
		IconId ric[6];
		const char *rlab[6];
		u32 rcol[6];
		for (int i = 0; i < TT.rs_n; i++)
			ric[i] = IC_CLOCK, rlab[i] = TT.rs_lab[i], rcol[i] = T.text;
		int rr = sheet_list(&TT.rs_open, &TT.rs_just, &TT.rs_anim, &TT.rs_sel, _("Restaurar una copia"), ric, rlab, rcol, TT.rs_n);
		if (rr >= 0 && t && rr < TT.rs_n) {
			snprintf(TT.rs_pick, sizeof TT.rs_pick, "%s/%s", TT.rs_dir, TT.rs_name[rr]);
			char msg[360];
			snprintf(msg, sizeof msg, _("El progreso actual de «%s» se sustituirá por el de la copia del %s. Si quieres conservarlo, crea antes una copia de seguridad."), t->title,
			         TT.rs_lab[rr]);
			U.dlg_arg = (int)(t - TI);
			dialog_open(DLG_RESTORE, _("¿Restaurar esta copia?"), msg, _("Restaurar"), true);
			return;
		}
	}
	int r = sheet_list(&TT.open, &TT.just, &TT.anim, &TT.sel, t ? t->title : "", ic, lab, col, n);
	if (r < 0 || !t)
		return;
	r = act[r];
	U.dlg_arg = (int)(t - TI);
	if (r == 6) { // a la otra categoría (se recuerda); en la lista se sigue viendo el de al lado
		u64 tid = t->tid;
		int to = tcat == LB_APPS ? LB_GAMES : LB_APPS;
		lb_cat_set(tid, to);
		char m[120];
		snprintf(m, sizeof m, to == LB_APPS ? _("«%s» ahora está en Apps") : _("«%s» ahora está en Juegos"), t->title);
		toast_icon(m, IC_CHECK, T.ok);
		if (LB.cat != LB_ALL) {
			int keep = F.sel;
			ti_fill();
			F.sel = keep < F.nv ? keep : F.nv - 1;
			if (F.sel < 0)
				F.sel = 0;
		}
		return;
	}
	if (r == 3 || r == 4) {
		char msg[300], sz[24];
		util_fmt_size(sz, sizeof sz, r == 3 ? t->upd_size : t->dlc_size);
		snprintf(msg, sizeof msg, r == 3 ? _("Se liberarán %s. El juego seguirá instalado, sin la actualización; podrás volver a instalarla.")
		                                 : _("Se liberarán %s. El juego seguirá instalado, sin sus contenidos descargables; podrás volver a instalarlos."), sz);
		dialog_open(r == 3 ? DLG_UNUPD : DLG_UNDLC, r == 3 ? _("¿Desinstalar la actualización?") : _("¿Desinstalar los DLC?"), msg, _("Desinstalar"), true);
		return;
	}
	if (r == 5) {
		char msg[320], sz[24];
		util_fmt_size(sz, sizeof sz, (u64)TT.ext);
		snprintf(msg, sizeof msg, _("Se liberarán %s. Antes se creará una copia en /3ds/Checkpoint/extdata (se puede restaurar con Checkpoint); si la copia falla, no se elimina nada. La partida no se modifica."), sz);
		dialog_open(DLG_EXTDEL, _("¿Borrar los datos extra?"), msg, _("Copiar y borrar"), true);
		return;
	}
	if (r == 0)
		tt_backup(t);
	else if (r == 1) {
		if (!tt_restore_list(t))
			toast_icon(_("Este juego no tiene copias de seguridad"), IC_INFO, T.text2);
		else
			TT.rs_open = TT.rs_just = true, TT.rs_sel = 0;
	} else {
		char msg[300], sz[24];
		util_fmt_size(sz, sizeof sz, t->size + t->upd_size + t->dlc_size);
		snprintf(msg, sizeof msg, _("Se eliminarán el juego, su actualización, sus DLC y su partida (%s). Si quieres conservar la partida, crea antes una copia de seguridad."), sz);
		U.dlg_arg = (int)(t - TI);
		dialog_open(DLG_UNINSTALL, _("¿Desinstalar?"), msg, _("Desinstalar"), true);
	}
}


static void ver_text(u16 v, char *out, size_t n)
{
	snprintf(out, n, "%u.%u.%u", v >> 10, (v >> 4) & 0x3F, v & 0xF);
}

// pantalla de arriba con un título elegido: icono, nombre, versión, tamaño, DLC, copias e ID
static void titles_top(float a)
{
	const TitleInfo *t = tt_selected();
	float y0 = BODY_Y, h = BODY_B - y0;
	const float X = CARD_X + 14, W = CARD_W - 28;
	if (!t) { // nada elegido: en qué se va el espacio de la SD
		draw_shadow(CARD_X, y0 + 3, CARD_W, h, 16, col_alpha(T.shadow, a));
		draw_surface(CARD_X, y0, CARD_W, h, 16, a);
		u64 g = 0, up = 0, dl = 0, fr = 0, tot = 0;
		for (int i = 0; i < TI_n; i++)
			g += TI[i].size, up += TI[i].upd_size, dl += TI[i].dlc_size;
		sd_space(&fr, &tot);
		float y = y0 + 14;
		text_draw(_("Espacio en la tarjeta SD"), X, y, TS_TITLE, col_alpha(T.text, a));
		y += text_lineh(TS_TITLE) + 10;
		const u64 v4[4] = {g, up, dl, tot > fr + g + up + dl ? tot - fr - g - up - dl : 0};
		const u32 c4[4] = {T.warn, T.accent, T.accent2, T.text3};
		const char *n4[4] = {_("Juegos y aplicaciones"), _("Actualizaciones"), _("DLC"), _("Otros archivos")};
		float bx = X, bw = W, acc = 0;
		draw_rrect(bx, y, bw, 10, 5, col_alpha(T.surface2, a));
		for (int k = 0; k < 4 && tot; k++) {
			float w = bw * (float)((double)v4[k] / tot);
			if (w >= 1)
				draw_rect(bx + acc, y, w, 10, col_alpha(c4[k], a));
			acc += w;
		}
		y += 22;
		for (int k = 0; k < 4; k++) {
			char z[24];
			util_fmt_size(z, sizeof z, v4[k]);
			draw_circle(X + 5, y + 7, 4, col_alpha(c4[k], a));
			text_draw(n4[k], X + 16, y, TS_SUB, col_alpha(T.text2, a));
			text_draw_right(z, X + W, y, TS_SUB, col_alpha(T.text, a));
			y += 18;
		}
		char z[24], z2[24], f2[64];
		util_fmt_size(z, sizeof z, fr), util_fmt_size(z2, sizeof z2, tot);
		snprintf(f2, sizeof f2, _("%s libres de %s"), z, z2);
		text_draw(f2, X + 16, y + 2, TS_SUB, col_alpha(T.ok, a));
		text_draw_right(_("Elige un título para gestionarlo"), X + W, y0 + h - 22, TS_SUB, col_alpha(T.text3, a));
		return;
	}
	// uno elegido, como su página en Steam: solo información (arriba no se toca; Jugar y Opciones están abajo)
	(void)X, (void)W, (void)h;
	bool rdy = tt_sync(t);
	// el fondo, teñido con los colores del icono y que se funde con el de la app
	float ga = (T.dark ? 0.34f : 0.26f) * a;
	draw_halo_col(96, 70, 190, col_alpha(TT.c1, ga));
	draw_halo_col(250, 40, 150, col_alpha(TT.c2, ga * 0.7f));
	draw_grad_v(0, 90, TOP_W, 110, col_alpha(T.bg, 0), col_alpha(T.bg, a));
	draw_rect(0, 200, TOP_W, SCR_H - 200, col_alpha(T.bg, a));
	const float S = 84, x = 26, y = y0 + 2, tx = x + S + 20, tw = TOP_W - 18 - tx;
	ui_tile(rdy && TT.icon.ok ? &TT.icon : NULL, IC_GAMEPAD, x, y, S, a);
	// JUEGO · EDITOR, el nombre, la versión y lo que tiene (DLC, copias)
	char caps[120], up[72], v[160], b1[40], b2[40];
	int k = 0;
	for (const char *p = t->pub; *p && k < (int)sizeof up - 1; p++)
		up[k++] = (*p >= 'a' && *p <= 'z') ? *p - 32 : *p;
	up[k] = 0;
	const char *kind = lb_cat_of((int)(t - TI)) == LB_APPS ? _("APP") : _("JUEGO");
	if (up[0])
		snprintf(caps, sizeof caps, "%s · %s", kind, up);
	else
		util_strlcpy(caps, kind, sizeof caps);
	text_draw_clip(caps, tx, y + 2, tw, TS_CAPS, col_alpha(T.text3, a));
	g_clip_ell = true;
	text_draw_clip(t->title, tx, y + 15, tw, 0.72f, col_alpha(T.text, a));
	g_clip_ell = false;
	ver_text(t->has_upd ? t->upd_version : t->version, b1, sizeof b1);
	snprintf(v, sizeof v, t->has_upd ? _("Versión %s · actualizada") : _("Versión %s"), b1);
	text_draw_clip(v, tx, y + 43, tw, TS_BODY, col_alpha(T.text2, a));
	float cx = tx;
	if (t->dlc) {
		snprintf(b1, sizeof b1, "%d DLC", t->dlc);
		cx += ui_chip(cx, y + 66, b1, IC_GEM, true, T.text, 0, true, a) + 6;
	}
	if (rdy && TT.copies) {
		snprintf(b2, sizeof b2, TT.copies == 1 ? _("1 copia de la partida") : _("%d copias de la partida"), TT.copies);
		if (cx + ui_chip(0, 0, b2, IC_DUP, true, 0, 0, false, a) <= TOP_W - 18)
			ui_chip(cx, y + 66, b2, IC_DUP, true, T.text, 0, true, a);
	}
	// TIEMPO DE JUEGO | ÚLTIMA VEZ | TAMAÑO
	const float sy = 134, sh = 48, sx = 26, sw = TOP_W - 52, cw = sw / 3;
	draw_shadow(sx, sy + 3, sw, sh, 14, col_alpha(T.shadow, a));
	draw_surface(sx, sy, sw, sh, 14, a);
	char c0[40], c1[40], c2[40];
	if (!TI_play_ok)
		util_strlcpy(c0, "—", sizeof c0), util_strlcpy(c1, "—", sizeof c1);
	else if (!t->play_last && !t->play_min)
		util_strlcpy(c0, _("Sin jugar"), sizeof c0), util_strlcpy(c1, "—", sizeof c1);
	else {
		fmt_play(c0, sizeof c0, t->play_min);
		fmt_last(c1, sizeof c1, t->play_last);
	}
	util_fmt_size(c2, sizeof c2, t->size + t->upd_size + t->dlc_size);
	const char *ck[3] = {_("TIEMPO DE JUEGO"), _("ÚLTIMA VEZ"), _("TAMAÑO")};
	const char *cv[3] = {c0, c1, c2};
	for (int i = 0; i < 3; i++) {
		float mx = sx + i * cw + cw / 2;
		text_draw_center_clip(ck[i], mx, sy + 9, cw - 12, TS_CAPS, col_alpha(T.text3, a));
		text_draw_center_clip(cv[i], mx, sy + 21, cw - 12, 0.52f, col_alpha(T.text, a));
		if (i)
			draw_rect(sx + i * cw, sy + 10, 1, 28, col_alpha(T.divider, a));
	}
	// esta semana, de lunes a domingo, en barritas (como la actividad de Steam)
	const float by = 196;
	text_draw(_("ESTA SEMANA"), sx, by + 2, TS_CAPS, col_alpha(T.text3, a));
	if (!TI_play_ok) {
		text_draw(_("Sin el registro de actividad"), sx, by + 14, TS_BODY, col_alpha(T.text3, a));
		return;
	}
	u32 wk = 0, top = 1;
	for (int i = 0; i < 7; i++)
		wk += t->week[i], top = t->week[i] > top ? t->week[i] : top;
	if (wk)
		fmt_play(b1, sizeof b1, wk);
	else
		util_strlcpy(b1, _("Nada todavía"), sizeof b1);
	text_draw(b1, sx, by + 14, TS_BODY, col_alpha(wk ? T.text : T.text3, a));
	time_t now = time(NULL);
	struct tm tm;
	gmtime_r(&now, &tm);
	int today = (tm.tm_wday + 6) % 7;
	const char *dl[7] = {_("L"), _("M"), _("X"), _("J"), _("V"), _("S"), _("D")};
	const float gx = TOP_W - 26 - 7 * 22;
	for (int i = 0; i < 7; i++) {
		float bx = gx + i * 22 + 6, bh = 24.0f * t->week[i] / top;
		if (bh >= 3)
			draw_rrect_vgrad(bx, by + 26 - bh, 10, bh, 3, col_alpha(T.text, a), col_alpha(T.text2, a));
		else
			draw_rrect(bx, by + 24, 10, 2, 1, col_alpha(T.divider, a));
		text_draw_center(dl[i], bx + 5, by + 29, 0.32f, col_alpha(i == today ? T.text : T.text3, a));
	}
}

// papelera: recuperar o borrar del todo el elemento elegido
static struct {
	bool open, just;
	float anim;
	int sel;
} TS;

static void trash_do_restore(int idx)
{
	TrashItem t;
	char dst[700];
	if (!trash_get(F.e[idx].tid, &t) || trash_restore(t.id, dst, sizeof dst) < 0) {
		toast_icon(_("No se pudo recuperar"), IC_CLOSE, T.danger);
		return;
	}
	state_lock();
	if (t.color)
		mark_set(dst, t.color);
	event_add(EV_RESTORE, t.name, G.console, 0);
	G.rev++;
	state_unlock();
	char msg[200];
	snprintf(msg, sizeof msg, _("Recuperado en %s"), dst);
	toast_icon(msg, IC_REFRESH, T.ok);
	f_reload_keep();
}

static void ts_draw(void)
{
	const FEnt *e = f_selected();
	static const IconId ic[2] = {IC_REFRESH, IC_TRASH};
	const char *lab[2] = {_("Recuperar"), _("Eliminar definitivamente")};
	const u32 col[2] = {T.ok, T.danger};
	char sub[64] = "", d[48];
	TrashItem ti;
	if (e && trash_get(e->tid, &ti)) {
		u64 now = util_unix_now(), end = ti.when + TRASH_DAYS * 86400ull;
		int days = end > now ? (int)((end - now + 86399) / 86400) : 0;
		if (days > TRASH_DAYS)
			days = TRASH_DAYS;
		snprintf(d, sizeof d, days == 1 ? _("mañana") : _("en %d días"), days);
		snprintf(sub, sizeof sub, "%s %s", _("Se elimina"), d);
	}
	int r = f_sheet_list(&TS.open, &TS.just, &TS.anim, &TS.sel, e, e ? f_sel_thumb(e->name) : NULL, e ? e->name : "", sub, ic, lab, col, 2);
	if (r == 0 && e)
		trash_do_restore(F.v[F.sel].idx);
	else if (r == 1 && e) {
		char msg[200];
		snprintf(msg, sizeof msg, _("«%s» se eliminará de la tarjeta SD. Esta acción no se puede deshacer."), e->name);
		dialog_open(DLG_TRASHDEL, _("¿Eliminar definitivamente?"), msg, _("Eliminar"), true);
		dialog_icon(IC_TRASH);
	}
}

static void ds_open_folder(const DlItem *d)
{
	char dir[512], nm[256];
	util_strlcpy(dir, d->dir, sizeof dir);
	const char *b = strrchr(d->path, '/');
	util_strlcpy(nm, b ? b + 1 : "", sizeof nm);
	U.tab = TAB_FILES;
	f_load(dir);
	for (int i = 0; i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
			F.sel = i;
			F.target = fmaxf(0, F.v[i].y - VIEW_H / 2);
		}
}

static void ds_draw(void)
{
	const DlItem *d = ds_find(DS.id);
	if (!d && DS.open)
		DS.open = false;
	int acts[6] = {0}, n = 0;
	IconId ic[6] = {0};
	const char *lab[6] = {0};
	u32 col[6] = {0};
	enum { A_PAUSE, A_RESUME, A_CANCEL, A_REMOVE, A_INSTALL, A_UNZIP, A_FOLDER, A_INSECURE, A_VIEW };
	if (d) {
		size_t l = strlen(d->name);
		bool isdir;
		u64 fsz;
		bool there = d->st == DL_DONE && d->path[0] && fsx_stat(d->path, &isdir, &fsz) == 0; // pudo borrarse (rechazar la instalación lo borra)
		bool cia = there && ((l > 4 && !strcasecmp(d->name + l - 4, ".cia")) || (l > 5 && !strcasecmp(d->name + l - 5, ".zcia"))), zip = there && l > 4 && !strcasecmp(d->name + l - 4, ".zip");
		if (d->st == DL_RUN || d->st == DL_QUEUED || d->st == DL_PAUSED) // (la pantalla de descarga, otra vez)
			acts[n] = A_VIEW, ic[n] = IC_DOWNLOAD, lab[n] = _("Ver la descarga"), col[n++] = T.accent;
		if (d->st == DL_RUN)
			acts[n] = A_PAUSE, ic[n] = IC_CLOCK, lab[n] = _("Pausar"), col[n++] = T.text;
		if (d->st == DL_PAUSED || d->st == DL_FAIL)
			acts[n] = A_RESUME, ic[n] = IC_REFRESH, lab[n] = d->st == DL_FAIL ? _("Reintentar") : _("Reanudar"), col[n++] = T.accent;
		if (d->st == DL_FAIL && !strcmp(d->err, "tls"))
			acts[n] = A_INSECURE, ic[n] = IC_SHIELD, lab[n] = _("Descargar sin verificar"), col[n++] = T.warn;
		if (d->st == DL_DONE && cia)
			acts[n] = A_INSTALL, ic[n] = IC_DOWNLOAD, lab[n] = _("Instalar"), col[n++] = T.ok;
		if (d->st == DL_DONE && zip)
			acts[n] = A_UNZIP, ic[n] = IC_ARCHIVE, lab[n] = _("Descomprimir aquí"), col[n++] = T.text;
		if (there)
			acts[n] = A_FOLDER, ic[n] = IC_FOLDER, lab[n] = _("Ver en su carpeta"), col[n++] = T.text;
		if (d->st == DL_RUN || d->st == DL_QUEUED || d->st == DL_PAUSED || d->st == DL_FAIL)
			acts[n] = A_CANCEL, ic[n] = IC_CLOSE, lab[n] = _("Cancelar la descarga"), col[n++] = T.danger;
		else
			acts[n] = A_REMOVE, ic[n] = IC_TRASH, lab[n] = _("Quitar de la lista"), col[n++] = T.text2;
	}
	int r = sheet_list(&DS.open, &DS.just, &DS.anim, &DS.sel, d ? (d->name[0] ? d->name : d->host) : "", ic, lab, col, n);
	if (r < 0 || !d)
		return;
	switch (acts[r]) {
	case A_PAUSE: dl_op(d->id, DL_PAUSE); break;
	case A_VIEW:
		DS.open = false;
		dw_show(d);
		break;
	case A_INSECURE:
		U.dlg_arg = (int)d->id;
		dialog_open(DLG_DLINSECURE, _("¿Descargar sin comprobar el certificado?"),
		            _("La consola no pudo verificar la identidad del servidor. Si continúas, no hay garantía de que el archivo no se haya modificado durante la transferencia. Continúa solo si confías en el enlace y en tu red."),
		            _("Descargar"), true);
		break;
	case A_RESUME: dl_op(d->id, DL_RESUME); break;
	case A_CANCEL: dl_op(d->id, DL_CANCEL); break;
	case A_REMOVE: dl_op(d->id, DL_REMOVE); break;
	case A_INSTALL: {
		char err[24] = "";
		if (strlen(d->path) >= 256 || ins_request(d->path, G.console, false, err, sizeof err) < 0)
			toast_icon(!strcmp(err, "already") ? _("Ya está pendiente de instalación en la consola") : _("La consola no reconoce este CIA"), IC_CLOSE, T.danger);
		else
			ins_refresh();
		break;
	}
	case A_UNZIP: {
		int zr = zipjob_extract(d->path, false, G.console);
		toast_icon(zr == ZIP_OK ? _("Extrayendo…") : zip_err_text(zr), zr == ZIP_OK ? IC_ARCHIVE : IC_CLOSE, zr == ZIP_OK ? T.warn : T.danger);
		break;
	}
	case A_FOLDER: ds_open_folder(d); break;
	}
}

// la hoja del reproductor: aleatorio, anterior, play/pausa, siguiente, repetir; parar e ir a la carpeta
static const char *const EQ_NAMES[MU_EQ_N] = {N_("Normal"), N_("Más graves"), "Rock", "Pop", N_("Electrónica"), "Hip hop", N_("Voces"), N_("Acústica"),
                                               N_("Personalizado")};
// ---- el ecualizador: lo primero, el ajuste a mano (cinco barras de -12 a +12 dB, se oye al momento). Con el dedo se
// arrastran; con la cruceta, ← → eligen la banda y ↑ ↓ suben o bajan 1 dB. Los preajustes, en una pestaña aparte
// («Preajustes», o Y): al elegir uno, las barras se deslizan a sus valores. Mover una barra lo deja en «Personalizado»
static struct {
	bool open, just, pop;
	int sel, drag, psel; // drag: la barra que se arrastra (-1 ninguna); psel: el preajuste marcado en la pestaña
	float anim, panim, v[5]; // v: lo que se dibuja (va hacia g)
	s8 g[5];
	int preset;
} EQB = {.drag = -1};

static void eq_take(int p) // (las barras pasan a las de un preajuste)
{
	music_eq_gains(p, EQB.g);
	EQB.preset = p;
}

// la curva pequeña de un preajuste (dentro de la pestaña)
static void eq_mini(int p, float x, float y, float w, float h, u32 c)
{
	s8 g[5];
	music_eq_gains(p, g);
	float px = 0, py = 0;
	for (int i = 0; i < 5; i++) {
		float cx = x + i * w / 4, cy = y + h / 2 - g[i] / 12.0f * (h / 2);
		if (i)
			draw_line(px, py, cx, cy, 1.5f, c);
		px = cx, py = cy;
	}
}

static void eq_bars(void)
{
	if (!EQB.open)
		return;
	if (EQB.just) {
		EQB.just = false, EQB.drag = -1, EQB.anim = 0, EQB.pop = false, EQB.panim = 0;
		eq_take(music_eq());
		for (int i = 0; i < 5; i++)
			EQB.v[i] = EQB.g[i];
	}
	EQB.anim = approach(EQB.anim, 1, 14);
	EQB.panim = approach(EQB.panim, EQB.pop ? 1 : 0, 18);
	static const char *const FL[5] = {"60 Hz", "230 Hz", "910 Hz", "3,6 kHz", "14 kHz"};
	float a = ease_out_cubic(EQB.anim);
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a));
	float cy0 = 8 + (1 - a) * 30;
	draw_shadow(8, cy0 + 3, BOT_W - 16, SCR_H - 16, 16, col_alpha(T.shadow, a));
	draw_surface(8, cy0, BOT_W - 16, SCR_H - 16, 16, 1);
	text_draw(_("Ecualizador"), 22, cy0 + 12, TS_TITLE, T.text);
	text_draw(_(EQ_NAMES[EQB.preset]), 22, cy0 + 14 + text_lineh(TS_TITLE), TS_SUB, T.text3);
	// arriba a la derecha: la pestaña de los preajustes y «Listo»
	const char *pl = _("Preajustes"), *ok = _("Listo");
	float okw = text_width(ok, TS_SUB) + 28, okx = BOT_W - 22 - okw, by = cy0 + 12, bh = 24;
	float pw = text_width(pl, TS_SUB) + 40, px = okx - 8 - pw;
	bool pon = EQB.pop || touch_in(px, by, pw, bh);
	draw_rrect(px, by, pw, bh, bh / 2, pon ? T.surface2 : T.bg);
	text_draw(pl, px + 14, by + bh / 2 - text_lineh(TS_SUB) / 2, TS_SUB, T.text);
	{ // (la flechita: hacia abajo, o hacia arriba con la pestaña abierta)
		float vx = px + pw - 17, vy = by + bh / 2, d = (EQB.panim * 2 - 1) * 2.5f;
		draw_line(vx - 4, vy - d, vx, vy + d, 1.5f, T.text);
		draw_line(vx, vy + d, vx + 4, vy - d, 1.5f, T.text);
	}
	draw_rrect(okx, by, okw, bh, bh / 2, T.text);
	text_draw_center(ok, okx + okw / 2, by + bh / 2 - text_lineh(TS_SUB) / 2, TS_SUB, T.surface);
	bool closing = false;
	if (tap(px, by, pw, bh) || (g_kdown & KEY_Y)) {
		EQB.pop = !EQB.pop;
		EQB.psel = EQB.preset < MU_EQ_CUSTOM ? EQB.preset : 0;
		g_touch.up = false, g_kdown &= ~KEY_Y;
	}
	if (!EQB.pop && tap(okx, by, okw, bh))
		closing = true;
	// las barras
	const float top = cy0 + 64, bot = cy0 + 180, mid = (top + bot) / 2, span = (bot - top) / 2;
	float cx[5], ky[5];
	for (int i = 0; i < 5; i++)
		cx[i] = 50 + i * 55.0f;
	if (!EQB.pop) {
		if (g_kdown & KEY_X) { // (todo a cero)
			eq_take(MU_EQ_NORMAL), music_set_eq(MU_EQ_NORMAL);
		}
		bool hand = false;
		if (U.buttons || !g_touch.held) {
			if (g_krepeat & KEY_LEFT)
				EQB.sel = (EQB.sel + 4) % 5;
			if (g_krepeat & KEY_RIGHT)
				EQB.sel = (EQB.sel + 1) % 5;
			if ((g_krepeat & KEY_UP) && EQB.g[EQB.sel] < 12)
				EQB.g[EQB.sel]++, hand = true;
			if ((g_krepeat & KEY_DOWN) && EQB.g[EQB.sel] > -12)
				EQB.g[EQB.sel]--, hand = true;
		}
		if (g_touch.down && g_touch.y >= top - 20 && g_touch.y <= bot + 20) { // (la más cercana al dedo)
			int best = 0;
			for (int i = 1; i < 5; i++)
				if (fabsf(g_touch.x - cx[i]) < fabsf(g_touch.x - cx[best]))
					best = i;
			if (fabsf(g_touch.x - cx[best]) < 28)
				EQB.drag = best, EQB.sel = best;
		}
		if (g_touch.held && EQB.drag >= 0) {
			int v = (int)lroundf((mid - g_touch.y) / span * 12);
			v = v < -12 ? -12 : v > 12 ? 12 : v;
			if (v != EQB.g[EQB.drag])
				EQB.g[EQB.drag] = (s8)v, hand = true;
			EQB.v[EQB.drag] = EQB.g[EQB.drag]; // (con el dedo, sin retraso)
		}
		if (hand) { // a mano: pasa a «Personalizado»
			music_set_eq_custom(EQB.g);
			if (EQB.preset != MU_EQ_CUSTOM)
				EQB.preset = MU_EQ_CUSTOM, music_set_eq(MU_EQ_CUSTOM);
		}
		if (g_kdown & (KEY_A | KEY_B))
			closing = true;
	}
	if (!g_touch.held)
		EQB.drag = -1;
	for (int i = 0; i < 5; i++)
		EQB.v[i] = approach(EQB.v[i], EQB.g[i], 12), ky[i] = mid - EQB.v[i] / 12.0f * span;
	// las guías: +12, 0 y -12
	static const char *const GL[3] = {"+12", "0", "-12"};
	for (int k = 0; k < 3; k++) {
		float gy = top + k * span;
		draw_rect(36, gy, BOT_W - 62, 1, k == 1 ? T.divider : col_alpha(T.divider, 0.5f));
		text_draw_right(GL[k], 32, gy - text_lineh(TS_CAPS) / 2, TS_CAPS, T.text3);
	}
	for (int i = 0; i < 5; i++) // (las pistas)
		draw_rrect(cx[i] - 3, top, 6, bot - top, 3, T.surface2);
	for (int i = 0; i < 4; i++) // (la curva que suena)
		draw_line(cx[i], ky[i], cx[i + 1], ky[i + 1], 2, col_alpha(T.text, 0.55f));
	for (int i = 0; i < 5; i++) {
		bool on = i == EQB.sel && (U.buttons || EQB.drag == i);
		float y0 = fminf(mid, ky[i]), y1 = fmaxf(mid, ky[i]);
		if (y1 - y0 > 1)
			draw_rrect(cx[i] - 3, y0, 6, y1 - y0, 3, T.text);
		float r = on ? 10 : 8;
		draw_circle(cx[i], ky[i] + 1, r + 1, col_alpha(T.shadow, 0.6f));
		draw_circle(cx[i], ky[i], r, 0xFFFFFFFF);
		draw_ring(cx[i], ky[i], r, 1.2f, col_alpha(T.text, on ? 0.9f : 0.35f));
		char db[8];
		int gv = EQB.g[i];
		snprintf(db, sizeof db, "%+d", gv);
		text_draw_center(gv ? db : "0", cx[i], top - 18, TS_SUB, on ? T.text : T.text2);
		text_draw_center(FL[i], cx[i], bot + 6, TS_CAPS, T.text3);
	}
	{ // graves, medios y agudos
		float yy = bot + 8 + text_lineh(TS_CAPS);
		text_draw_center(_("GRAVES"), (cx[0] + cx[1]) / 2, yy, TS_CAPS, T.text2);
		text_draw_center(_("MEDIOS"), cx[2], yy, TS_CAPS, T.text2);
		text_draw_center(_("AGUDOS"), (cx[3] + cx[4]) / 2, yy, TS_CAPS, T.text2);
	}
	// la pestaña abierta: los preajustes en dos columnas, cada uno con su curva
	if (EQB.panim > 0.01f) {
		float pa = ease_out_cubic(EQB.panim), ww = 196, cw = (ww - 16) / 2, ch = 30;
		float wx = px + pw - ww, wy = by + bh + 6 - (1 - pa) * 8, wh = 8 + 4 * (ch + 4) + 4;
		if (wx < 14)
			wx = 14;
		draw_shadow(wx, wy + 3, ww, wh, 14, col_alpha(T.shadow, pa));
		draw_rrect(wx, wy, ww, wh, 14, col_alpha(T.surface, pa));
		draw_rrect(wx, wy, ww, wh, 14, col_alpha(T.divider, pa * 0.25f));
		draw_rrect(wx + 1, wy + 1, ww - 2, wh - 2, 13, col_alpha(T.surface, pa));
		for (int k = 0; k < MU_EQ_CUSTOM; k++) {
			float ix = wx + 6 + (k % 2) * (cw + 4), iy = wy + 6 + (k / 2) * (ch + 4);
			bool cur = k == EQB.preset, hi = EQB.pop && (touch_in(ix, iy, cw, ch) || (U.buttons && k == EQB.psel));
			if (cur || hi)
				draw_rrect(ix, iy, cw, ch, 10, col_alpha(cur ? T.text : T.surface2, pa * (cur ? 0.09f : 1)));
			eq_mini(k, ix + 8, iy + 8, 22, ch - 16, col_alpha(cur ? T.text : T.text3, pa));
			text_draw_clip(_(EQ_NAMES[k]), ix + 36, iy + ch / 2 - text_lineh(TS_SUB) / 2, cw - 40, TS_SUB, col_alpha(cur ? T.text : T.text2, pa));
			if (EQB.pop && tap(ix, iy, cw, ch))
				EQB.psel = k, g_kdown |= KEY_A;
		}
		if (EQB.pop) {
			if (g_krepeat & KEY_LEFT)
				EQB.psel ^= 1;
			if (g_krepeat & KEY_RIGHT)
				EQB.psel ^= 1;
			if (g_krepeat & KEY_UP)
				EQB.psel = (EQB.psel + MU_EQ_CUSTOM - 2) % MU_EQ_CUSTOM;
			if (g_krepeat & KEY_DOWN)
				EQB.psel = (EQB.psel + 2) % MU_EQ_CUSTOM;
			if (g_kdown & KEY_A) { // (las barras se deslizan a las del preajuste)
				eq_take(EQB.psel), music_set_eq(EQB.psel);
				EQB.pop = false;
			} else if ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && !touch_in(wx, wy, ww, wh) && !touch_in(px, by, pw, bh)))
				EQB.pop = false;
		}
	}
	if (closing) {
		EQB.open = false;
		music_eq_save();
	}
	g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R);
	g_krepeat = 0;
	g_touch.up = false;
}

// ---- el temporizador: para la música pasado un rato (también desde Música)
static struct {
	int min;               // 0 apagado, 15, 30 o 60
	u64 end;
} SLP;

static int slp_left(void) // minutos que quedan (redondeando hacia arriba)
{
	if (!SLP.min)
		return 0;
	u64 now = util_ms();
	return now >= SLP.end ? 0 : (int)((SLP.end - now + 59999) / 60000);
}

static void slp_cycle(void)
{
	SLP.min = SLP.min == 0 ? 15 : SLP.min == 15 ? 30 : SLP.min == 30 ? 60 : 0;
	SLP.end = util_ms() + (u64)SLP.min * 60000;
	char t[64];
	if (SLP.min)
		snprintf(t, sizeof t, _("La música se detendrá en %d min"), SLP.min);
	toast_icon(SLP.min ? t : _("Temporizador apagado"), IC_CLOCK, SLP.min ? T.accent : T.text3);
}

static void slp_tick(void)
{
	if (!SLP.min || util_ms() < SLP.end)
		return;
	SLP.min = 0;
	if (music_playing()) {
		music_toggle();
		toast_icon(_("Temporizador: la música se ha detenido"), IC_CLOCK, T.text2);
	}
}

static void music_sheet(void)
{
	if (CO.mu_wait > 0 && (--CO.mu_wait, mu_on())) // recién pedida: el reproductor sale en cuanto suena
		MU.open = MU.just = true, MU.sel = 2, CO.mu_wait = 0;
	MU.anim = approach(MU.anim, MU.open ? 1 : 0, 16);
	if (MU.anim < 0.01f)
		return;
	float a = ease_out_cubic(MU.anim), h = 150, y = SCR_H - h - 6 + (1 - a) * 40;
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a));
	draw_shadow(10, y + 3, BOT_W - 20, h, 16, col_alpha(T.shadow, a));
	draw_surface(10, y, BOT_W - 20, h, 16, 1);
	if (!MU.open)
		return;
	bool fresh = MU.just || EQB.open; // (con el ecualizador abierto, la hoja no atiende)
	MU.just = false;
	if (MU.s.st == MU_OFF) { // (con un archivo que falla, sigue abierta: pasa a la siguiente)
		MU.open = false;
		return;
	}
	{ // el ecualizador: arriba a la derecha (o L)
		int eq = music_eq();
		const char *el = eq ? _(EQ_NAMES[eq]) : "EQ";
		float ew = text_width(el, TS_SUB) + 30, ex = BOT_W - 20 - ew, ey = y + 8;
		draw_rrect(ex, ey, ew, 20, 10, touch_in(ex, ey, ew, 20) ? T.surface2 : eq ? col_alpha(MU_ACC, 0.2f) : T.bg);
		for (int k = 0; k < 3; k++) // (tres barritas)
			draw_rect(ex + 9 + k * 4, ey + 14 - (k == 1 ? 8 : 5), 2.5f, k == 1 ? 8 : 5, eq ? MU_ACC : T.text2);
		text_draw(el, ex + 24, ey + 10 - text_lineh(TS_SUB) / 2, TS_SUB, eq ? MU_ACC : T.text2);
		if (!fresh && (tap(ex, ey, ew, 20) || (g_kdown & KEY_L))) {
			EQB.open = EQB.just = true, fresh = true;
			g_kdown &= ~KEY_L;
		}
	}
	float lx = 20; // SoundCloud: la radio y los comentarios, arriba a la izquierda
	if (!strncmp(MU.s.name, "sc:", 3)) {
		const char *rl = _("Radio");
		float rw = text_width(rl, TS_SUB) + 30, ry = y + 8;
		draw_rrect(lx, ry, rw, 20, 10, touch_in(lx, ry, rw, 20) ? T.surface2 : SCS.radio ? col_alpha(ST_SC, 0.22f) : T.bg);
		draw_icon(IC_SPARK, lx + 13, ry + 10, 10, SCS.radio ? ST_SC : T.text3);
		text_draw(rl, lx + 23, ry + 10 - text_lineh(TS_SUB) / 2, TS_SUB, SCS.radio ? ST_SC : T.text2);
		if (!fresh && tap(lx, ry, rw, 20)) {
			SCS.radio = !SCS.radio, scs_save();
			toast_icon(SCS.radio ? _("Radio activada: al terminar la lista, sonarán canciones similares") : _("Radio desactivada"), IC_SPARK, SCS.radio ? ST_SC : T.text2);
		}
		lx += rw + 6;
		draw_rrect(lx, ry, 26, 20, 10, touch_in(lx, ry, 26, 20) ? T.surface2 : SCS.comments ? col_alpha(MU_ACC, 0.2f) : T.bg);
		draw_icon(IC_CHAT, lx + 13, ry + 10, 11, SCS.comments ? MU_ACC : T.text3);
		if (!fresh && tap(lx, ry, 26, 20)) {
			SCS.comments = !SCS.comments, scs_save();
			toast_icon(SCS.comments ? _("Comentarios visibles arriba") : _("Comentarios ocultos"), IC_CHAT, SCS.comments ? MU_ACC : T.text2);
		}
		lx += 32;
	}
	{ // el temporizador (el mismo que en el centro de control): apagado, solo el reloj; puesto, lo que le queda
		bool on = SLP.min != 0;
		char m[16];
		snprintf(m, sizeof m, _("%d min"), slp_left());
		float tw = on ? text_width(m, TS_SUB) + 30 : 26, ry = y + 8;
		draw_rrect(lx, ry, tw, 20, 10, touch_in(lx, ry, tw, 20) ? T.surface2 : on ? col_alpha(MU_ACC, 0.2f) : T.bg);
		draw_icon(IC_CLOCK, lx + 13, ry + 10, 11, on ? MU_ACC : T.text3);
		if (on)
			text_draw(m, lx + 23, ry + 10 - text_lineh(TS_SUB) / 2, TS_SUB, MU_ACC);
		if (!fresh && tap(lx, ry, tw, 20))
			slp_cycle();
		lx += tw + 6;
	}
	{
		int eq = music_eq();
		float ex = BOT_W - 20 - (text_width(eq ? _(EQ_NAMES[eq]) : "EQ", TS_SUB) + 30);
		text_draw_center_clip(MU.s.title, (lx + ex) / 2, y + 10, ex - lx - 10, TS_BODY, T.text);
	}
	char sub[200], t1[16], t2[16];
	mu_fmt(mu_pos(), t1, sizeof t1);
	mu_fmt(MU.s.dur_ms, t2, sizeof t2);
	snprintf(sub, sizeof sub, "%d / %d · %s / %s", MU.s.idx + 1, MU.s.n, t1, MU.s.dur_ms ? t2 : "--:--");
	text_draw_center(sub, BOT_W / 2, y + 28, TS_SUB, T.text3);
	// los cinco botones
	static const IconId IC5[5] = {IC_SPARK, IC_CHEV_LEFT, IC_STOP, IC_CHEV_RIGHT, IC_REFRESH};
	float bw = 52, gx = (BOT_W - 5 * bw) / 2, by = y + 48;
	int run = -1;
	if (!fresh && U.buttons) {
		if (g_krepeat & KEY_LEFT) MU.sel = (MU.sel + 4) % 5;
		if (g_krepeat & KEY_RIGHT) MU.sel = (MU.sel + 1) % 5;
	}
	for (int i = 0; i < 5; i++) {
		float cx = gx + i * bw + bw / 2, cy = by + 20;
		bool on = (i == 0 && MU.s.shuffle) || (i == 4 && MU.s.repeat != MR_OFF);
		bool hl = touch_in(cx - 22, by, 44, 40) || (U.buttons && MU.sel == i);
		draw_circle(cx, cy, i == 2 ? 19 : 15, i == 2 ? MU_ACC : hl ? T.surface2 : T.bg);
		if (U.buttons && MU.sel == i)
			draw_ring(cx, cy, i == 2 ? 20 : 16, 1.5f, MU_ACC);
		if (i == 2)
			mu_icon(cx, cy, 17, MU.s.st == MU_PLAY, 0xFFFFFFFF);
		else
			draw_icon(IC5[i], cx, cy, 13, on ? MU_ACC : T.text2);
		if (i == 4 && MU.s.repeat == MR_ONE)
			text_draw_center("1", cx + 9, cy + 2, 0.34f, MU_ACC);
		if (!fresh && tap(cx - 22, by, 44, 40))
			run = i;
	}
	if (!fresh && U.buttons && (g_kdown & KEY_A))
		run = MU.sel;
	bool scs = !strncmp(MU.s.name, "sc:", 3); // (de SoundCloud: la lista no es una carpeta)
	const char *mode = MU.s.repeat == MR_ONE ? _("Repetir canción") : MU.s.repeat == MR_ALL ? (scs ? _("Repetir lista") : _("Repetir carpeta")) : _("Sin repetir");
	char line[160];
	snprintf(line, sizeof line, "%s · %s", MU.s.shuffle ? _("Aleatorio") : _("En orden"), mode);
	text_draw_center(line, BOT_W / 2, by + 44, TS_SUB, T.text3);
	// SoundCloud: «Me gusta» de lo que suena (con R o tocando), entre «Detener» e «Ir a SoundCloud»
	float ly = y + h - 34, lw = scs ? (BOT_W - 52) / 3 : (BOT_W - 44) / 2;
	if (scs) {
		ScTrack cur;
		bool have = sc_track(MU.s.name + 3, &cur), liked = have && scl_liked(cur.id);
		float hx = 26 + lw;
		char b3[48];
		snprintf(b3, sizeof b3, "%s %s", GLYPH_R, liked ? _("Te gusta") : _("Me gusta"));
		draw_rrect(hx, ly, lw, 26, 13, touch_in(hx, ly, lw, 26) ? T.surface2 : liked ? col_alpha(MU_ACC, 0.2f) : T.bg);
		text_draw_center_clip(b3, hx + lw / 2, ly + 13 - text_lineh(TS_SUB) / 2, lw - 8, TS_SUB, liked ? MU_ACC : T.text2);
		if (have && !fresh && (tap(hx, ly, lw, 26) || (g_kdown & KEY_R)))
			sc_toggle_like(&cur);
	}
	// parar y su carpeta
	char b1[48], b2[48];
	snprintf(b1, sizeof b1, "%s %s", GLYPH_X, _("Detener"));
	snprintf(b2, sizeof b2, "%s %s", GLYPH_Y, scs ? _("Ver artista") : _("Ir a la carpeta"));
	draw_rrect(18, ly, lw, 26, 13, touch_in(18, ly, lw, 26) ? T.surface2 : T.bg);
	float gox = scs ? 34 + lw * 2 : 26 + lw; // («Ir a…», a la derecha)
	draw_rrect(gox, ly, lw, 26, 13, touch_in(gox, ly, lw, 26) ? T.surface2 : T.bg);
	text_draw_center_clip(b1, 18 + lw / 2, ly + 13 - text_lineh(TS_SUB) / 2, lw - 8, TS_SUB, T.danger);
	text_draw_center_clip(b2, gox + lw / 2, ly + 13 - text_lineh(TS_SUB) / 2, lw - 8, TS_SUB, T.text2);
	if (!fresh && (tap(18, ly, lw, 26) || (g_kdown & KEY_X))) {
		music_stop();
		MU.open = false;
	} else if (!fresh && (tap(gox, ly, lw, 26) || (g_kdown & KEY_Y)) && scs) {
		MU.open = false;
		sc_show();
		ScTrack cur; // (su perfil: el del autor de lo que suena)
		if (sc_track(MU.s.name + 3, &cur) && cur.uid[0])
			sc_open_art(LK_ARTIST, cur.uid, cur.artist, 0, NULL);
	} else if (!fresh && (tap(gox, ly, lw, 26) || (g_kdown & KEY_Y)) && (strstr(MU.s.dir, CLOUD_CACHE) || mu_cloud())) {
		MU.open = false; // (de la nube: su carpeta es la de la nube, no la copia que se bajó)
		if (!CLU.open)
			cl_open();
	} else if (!fresh && (tap(gox, ly, lw, 26) || (g_kdown & KEY_Y))) {
		MU.open = false;
		U.tab = TAB_FILES;
		char dir[512], nm[256];
		util_strlcpy(dir, MU.s.dir, sizeof dir);
		util_strlcpy(nm, MU.s.name, sizeof nm);
		if (!dir[0]) { // (de la biblioteca: la ruta entera, en el nombre)
			util_strlcpy(dir, MU.s.name, sizeof dir);
			char *sl = strrchr(dir, '/');
			util_strlcpy(nm, sl ? sl + 1 : dir, sizeof nm);
			if (sl)
				*sl = 0;
			if (!dir[0])
				util_strlcpy(dir, "/", sizeof dir);
			hm_launch(AP_FILES); // (a Archivos, a su carpeta)
		}
		f_load(dir);
		for (int i = 0; i < F.nv; i++)
			if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm))
				F.sel = i;
	} else if (run == 0)
		music_shuffle();
	else if (run == 1)
		music_prev();
	else if (run == 2)
		music_toggle();
	else if (run == 3)
		music_next();
	else if (run == 4)
		music_repeat();
	eq_bars();
	if (!fresh && ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy < y)))
		MU.open = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y);
	g_touch.up = false;
}

// ---- Música: SoundCloud (lo primero al entrar). Inicio: la biblioteca de la consola («Me gusta» y listas propias), los
// géneros y las búsquedas recientes. Buscar (X o la lupa) da canciones, artistas y playlists. A reproduce desde la canción
// elegida la lista que se ve, o abre un artista o una lista; Y, las opciones (Me gusta, añadir a una lista, ir al
// artista, descargar). B vuelve atrás. «En la consola» lleva a la biblioteca de la SD
static struct {
	bool local;          // en la biblioteca de la SD
	int view, back;      // SV_*: lo que se ve y a dónde vuelve B desde una lista
	int lk, mine;        // la lista abierta: LK_* y cuál de las propias
	int want;            // 1: lo que llegue es una búsqueda; 2: una lista
	u32 rev;
	char q[128], list_title[128], err[32];
	int st;              // SCQ_* de lo último pedido
	ScTrack *t, *pt;     // canciones de la búsqueda y de la lista abierta
	ScList *l;
	ScArtist *a;
	int nt, nl, na, npt;
	char aid[16];        // el artista abierto
	ScArtist *fa;        // artistas que se siguen (en su vista)
	int nfa;
	ScSaved *sv;         // lista guardada: lo guardado (se ve mientras llega de SoundCloud)
	int nsv;
	bool sv_fresh;       // (ya llegó: se puede escuchar)
	List lr, lp;         // resultados y lista
	float hoff, htarget; // inicio: desplazamiento
	int hsel;
	bool om, om_just;    // opciones de una fila
	float om_anim;
	int om_sel, om_i;
	bool am, am_just;    // añadir a una lista
	float am_anim;
	int am_sel;
	ScTrack am_t;
	bool lm, lm_just;    // opciones de la lista abierta
	float lm_anim;
	int lm_sel;
	bool scerr_shown;
	ScProfile artist;    // la página del artista abierto (sus datos) y cuántas de sus canciones son las populares
	int ntop;
	float cx[SC_SECTIONS + 1], cxt[SC_SECTIONS + 1]; // inicio: desplazamiento de cada carrusel (0: tus listas)
	int dax, dcar;       // el arrastre en curso: 0 sin decidir, 1 de lado (el carrusel dcar), 2 vertical
	char list_art[256];  // la carátula de la lista abierta (para arriba)
	ScList *apl;         // las listas y álbumes del artista abierto
	int napl;
	char (*fa_art)[128]; // la foto de cada artista que se sigue
	int atab;            // la sección del perfil a la vista (0 populares, 1 canciones, 2 álbumes, 3 listas)
	int rtab;            // la búsqueda: la pestaña a la vista (0 todo, 1 canciones, 2 artistas, 3 álbumes, 4 playlists)
} SCV;

// el perfil del que se abrió un álbum o una lista: para volver a él con B sin pedirlo otra vez
static struct {
	bool valid;
	ScTrack *pt;
	ScList *apl;
	int npt, napl, ntop, atab, back;
	ScProfile prof;
	char aid[16], title[128], art[256];
	List lp;
} SCA;

static void sc_artist_save(void)
{
	if (!SCA.pt && (!(SCA.pt = malloc(sizeof *SCA.pt * SC_MAX)) || !(SCA.apl = malloc(sizeof *SCA.apl * SC_MAX))))
		return;
	memcpy(SCA.pt, SCV.pt, sizeof *SCA.pt * SCV.npt), SCA.npt = SCV.npt;
	memcpy(SCA.apl, SCV.apl, sizeof *SCA.apl * SCV.napl), SCA.napl = SCV.napl;
	SCA.ntop = SCV.ntop, SCA.atab = SCV.atab, SCA.back = SCV.back, SCA.prof = SCV.artist, SCA.lp = SCV.lp;
	util_strlcpy(SCA.aid, SCV.aid, sizeof SCA.aid);
	util_strlcpy(SCA.title, SCV.list_title, sizeof SCA.title);
	util_strlcpy(SCA.art, SCV.list_art, sizeof SCA.art);
	SCA.valid = true;
}

// B en lo que se abrió desde un perfil: el perfil, tal como estaba
static bool sc_artist_restore(void)
{
	if (!SCA.valid || SCV.lk == LK_ARTIST)
		return SCA.valid = false;
	SCA.valid = false;
	memcpy(SCV.pt, SCA.pt, sizeof *SCA.pt * SCA.npt), SCV.npt = SCA.npt;
	memcpy(SCV.apl, SCA.apl, sizeof *SCA.apl * SCA.napl), SCV.napl = SCA.napl;
	SCV.ntop = SCA.ntop, SCV.atab = SCA.atab, SCV.back = SCA.back, SCV.artist = SCA.prof, SCV.lp = SCA.lp;
	util_strlcpy(SCV.aid, SCA.aid, sizeof SCV.aid);
	util_strlcpy(SCV.list_title, SCA.title, sizeof SCV.list_title);
	util_strlcpy(SCV.list_art, SCA.art, sizeof SCV.list_art);
	SCV.view = SV_LIST, SCV.lk = LK_ARTIST, SCV.want = 0, SCV.sv_fresh = true;
	return true;
}

// ---- carátulas pequeñas (las de las filas y las tarjetas): se piden al dibujarlas y llegan solas (sc_thumb_*). Se
// guardan las 40 últimas usadas; la grande de arriba, aparte
#define TC_N 40
static struct {
	char url[256];
	Texture tex;
	u32 used, req;
	u8 st; // 0 libre, 1 pedida, 2 lista, 3 no se pudo
} TC[TC_N];
static struct {
	char url[256];
	Texture tex;
	u32 tint; // su color (para el fondo)
} HERO;
static struct {
	char url[256];
	Texture tex;
} BANNER; // la imagen de cabecera del perfil abierto
static u32 st_tint_of(const u8 *rgba, int w, int h);
static u32 tc_frame;

// la misma carátula, grande (300×300 en SoundCloud; se reduce a 160)
static void art_big(const char *url, char *out, size_t n)
{
	util_strlcpy(out, url, n);
	char *lg = strstr(out, "-large.");
	if (lg && strlen(out) + 8 < n) {
		char tail[80];
		util_strlcpy(tail, lg + 6, sizeof tail);
		snprintf(lg, n - (size_t)(lg - out), "-t300x300%s", tail);
	}
}

static void tc_pump(void)
{
	tc_frame++;
	char url[256];
	u8 *rgba;
	int w, h;
	for (int k = 0; k < 3 && sc_thumb_take(url, sizeof url, &rgba, &w, &h); k++) {
		if (!strcmp(url, BANNER.url)) {
			tex_free(&BANNER.tex);
			if (rgba)
				tex_from_rgba(&BANNER.tex, rgba, w, h);
		} else if (!strcmp(url, HERO.url)) {
			tex_free(&HERO.tex);
			if (rgba && tex_from_rgba(&HERO.tex, rgba, w, h))
				HERO.tint = st_tint_of(rgba, w, h);
		} else
			for (int i = 0; i < TC_N; i++)
				if (TC[i].st == 1 && !strcmp(TC[i].url, url)) {
					TC[i].st = rgba && tex_from_rgba(&TC[i].tex, rgba, w, h) ? 2 : 3;
					break;
				}
		free(rgba);
	}
}

static Texture *tc_get(const char *url)
{
	if (!url || !url[0] || strlen(url) >= sizeof TC[0].url)
		return NULL;
	int lru = -1;
	for (int i = 0; i < TC_N; i++) {
		if (TC[i].st && !strcmp(TC[i].url, url)) {
			TC[i].used = tc_frame;
			if (TC[i].st == 1 && tc_frame - TC[i].req > 45) // (aún sin llegar: que sea de las siguientes)
				TC[i].req = tc_frame, sc_thumb_want(url);
			return TC[i].st == 2 ? &TC[i].tex : NULL;
		}
		if (!TC[i].st)
			lru = lru >= 0 && !TC[lru].st ? lru : i;
		else if (TC[i].used != tc_frame && (lru < 0 || (TC[lru].st && TC[i].used < TC[lru].used)))
			lru = i;
	}
	if (lru < 0)
		return NULL;
	tex_free(&TC[lru].tex);
	util_strlcpy(TC[lru].url, url, sizeof TC[0].url);
	TC[lru].st = 1, TC[lru].used = TC[lru].req = tc_frame;
	sc_thumb_want(url);
	return NULL;
}

// la grande de arriba (NULL mientras llega)
static Texture *hero_get(const char *url)
{
	if (!url || !url[0])
		return NULL;
	char big[300];
	art_big(url, big, sizeof big);
	if (strlen(big) >= sizeof HERO.url)
		return NULL;
	if (strcmp(HERO.url, big)) {
		tex_free(&HERO.tex);
		HERO.tint = 0;
		util_strlcpy(HERO.url, big, sizeof HERO.url);
		sc_thumb_want(big);
	}
	return HERO.tex.ok ? &HERO.tex : NULL;
}

static Texture *banner_get(const char *url)
{
	if (!url || !url[0] || strlen(url) >= sizeof BANNER.url)
		return NULL;
	if (strcmp(BANNER.url, url)) {
		tex_free(&BANNER.tex);
		util_strlcpy(BANNER.url, url, sizeof BANNER.url);
		sc_thumb_want(url);
	}
	return BANNER.tex.ok ? &BANNER.tex : NULL;
}

// una carátula de s × s con esquinas r (r ≥ s/2: redonda, como las de los artistas). Sin ella (aún): un cuadro del
// color col con el icono. seed: para que cada una sin carátula tenga su tono
static void draw_art(const char *url, float x, float y, float s, float r, u32 col, IconId ic)
{
	Texture *t = tc_get(url);
	if (t) {
		draw_texture_round(t, x, y, s, s, r, 1);
		return;
	}
	draw_rrect(x, y, s, s, r, col_alpha(col, 0.2f));
	draw_icon(ic, x + s / 2, y + s / 2, s * 0.4f, col);
}

// un color para lo que no tiene carátula: el mismo siempre para el mismo texto
static u32 art_tone(const char *seed)
{
	(void)seed; // (todas iguales: gris, sin colores)
	return T.text3;
}

// 1234 → «1,2 K»; 392000 → «392 K»; 1500000 → «1,5 M» (con punto en inglés y japonés)
static void fmt_count(u32 n, char *out, size_t sz)
{
	const char dec = g_lang == LANG_ES ? ',' : '.', *sp = g_lang == LANG_ES ? " " : "";
	if (n < 1000)
		snprintf(out, sz, "%lu", (unsigned long)n);
	else if (n < 10000)
		snprintf(out, sz, "%lu%c%lu%sK", (unsigned long)(n / 1000), dec, (unsigned long)(n / 100 % 10), sp);
	else if (n < 1000000)
		snprintf(out, sz, "%lu%sK", (unsigned long)(n / 1000), sp);
	else if (n < 10000000)
		snprintf(out, sz, "%lu%c%lu%sM", (unsigned long)(n / 1000000), dec, (unsigned long)(n / 100000 % 10), sp);
	else
		snprintf(out, sz, "%lu%sM", (unsigned long)(n / 1000000), sp);
}

// ---- Descubrir (las selecciones de SoundCloud), lo que suena (onda y comentarios) y la radio
static struct {
	ScSection *s;
	int n;
	u32 rev;
	bool asked;
	u64 next;
} DISC;
static struct {
	ScInfo *in;
	u32 rev, track;
} INF;
static struct {
	u32 track, rev;
	char seed[24];
	bool asked;
} RAD;

// el título de una selección, en el idioma de la app (las conocidas)
static const char *disc_title(const char *t)
{
	if (!strcmp(t, "Artists to watch out for"))
		return _("Artistas emergentes");
	if (!strcmp(t, "Curated by SoundCloud"))
		return _("Seleccionadas por SoundCloud");
	if (!strcmp(t, "Trending by genre"))
		return _("Tendencias por género");
	if (!strcmp(t, "Trending Music"))
		return _("Lo más escuchado");
	return t;
}

// cada vuelta, esté donde esté la app: las carátulas que llegan, Descubrir (al entrar), lo que suena y la radio
static void sc_tick(void)
{
	tc_pump();
	scs_load();
	u64 now = util_ms();
	if (!DISC.asked && now >= DISC.next && U.app == AP_MUSIC && !SCV.local && util_ip())
		sc_discover(), DISC.asked = true;
	if (DISC.asked) {
		bool busy;
		int n;
		u32 r = sc_discover_results(NULL, &n, &busy);
		if (!busy && r != DISC.rev) {
			DISC.rev = r;
			if (!DISC.s)
				DISC.s = malloc(sizeof *DISC.s * SC_SECTIONS);
			if (DISC.s)
				sc_discover_results(DISC.s, &DISC.n, &busy);
			if (!DISC.n) // (sin red o SoundCloud no respondió: otra vez en un rato)
				DISC.asked = false, DISC.next = now + 60000;
		}
	}
	bool scs = mu_on() && !strncmp(MU.s.name, "sc:", 3) && !MU.s.loading;
	if (scs && MU.s.track != INF.track) { // (lo que suena: su onda y sus comentarios)
		INF.track = MU.s.track;
		sc_info(MU.s.name + 3);
	}
	if (!INF.in)
		INF.in = calloc(1, sizeof *INF.in);
	u32 ir = sc_info_results(NULL);
	if (INF.in && ir != INF.rev)
		INF.rev = ir, sc_info_results(INF.in);
	// la radio: con la última de la lista sonando (y sin repetir), se piden las parecidas y se añaden detrás
	if (scs && SCS.radio && MU.s.left == 0 && MU.s.repeat == MR_OFF && MU.s.track != RAD.track) {
		RAD.track = MU.s.track, RAD.asked = true;
		util_strlcpy(RAD.seed, MU.s.name + 3, sizeof RAD.seed);
		sc_radio(RAD.seed);
	}
	if (RAD.asked) {
		static ScTrack rt[SC_RADIO];
		static char names[SC_RADIO][256];
		char seed[24];
		int n;
		u32 r = sc_radio_results(rt, &n, seed, sizeof seed);
		if (r != RAD.rev) {
			RAD.rev = r;
			if (!strcmp(seed, RAD.seed)) {
				RAD.asked = false;
				for (int k = 0; k < n; k++)
					snprintf(names[k], sizeof names[0], "sc:%s", rt[k].id);
				int add = mu_on() ? music_append(names, n) : 0;
				if (add) {
					char m[120];
					snprintf(m, sizeof m, add == 1 ? _("Radio: 1 canción similar a continuación") : _("Radio: %d canciones similares a continuación"), add);
					toast_icon(m, IC_SPARK, ST_SC);
				}
			}
		}
	}
}

// lo último que se buscó y se escuchó en SoundCloud (APP_DIR/soundcloud_recientes.txt): «q\t<búsqueda>» y
// «p\t<título>\t<artista>», lo más reciente primero
#define SCH_N 6
#define SCH_FILE APP_DIR "/soundcloud_recientes.txt"
static struct {
	bool loaded;
	char q[SCH_N][96];
	int nq;
	char pt[SCH_N][96], pa[SCH_N][64];
	int np;
	u32 track; // (la canción que ya se apuntó)
} SCH;

static void sch_load(void)
{
	if (SCH.loaded)
		return;
	SCH.loaded = true;
	FILE *f = fopen(SCH_FILE, "r");
	char ln[256];
	while (f && fgets(ln, sizeof ln, f)) {
		ln[strcspn(ln, "\r\n")] = 0;
		char *t1 = strchr(ln, '\t');
		if (!t1)
			continue;
		*t1++ = 0;
		if (!strcmp(ln, "q") && SCH.nq < SCH_N && *t1)
			util_strlcpy(SCH.q[SCH.nq++], t1, sizeof SCH.q[0]);
		else if (!strcmp(ln, "p") && SCH.np < SCH_N) {
			char *t2 = strchr(t1, '\t');
			if (t2)
				*t2++ = 0;
			util_strlcpy(SCH.pt[SCH.np], t1, sizeof SCH.pt[0]);
			util_strlcpy(SCH.pa[SCH.np++], t2 ? t2 : "", sizeof SCH.pa[0]);
		}
	}
	if (f)
		fclose(f);
}

static void sch_save(void)
{
	FILE *f = fopen(SCH_FILE, "w");
	if (!f)
		return;
	for (int i = 0; i < SCH.nq; i++)
		fprintf(f, "q\t%s\n", SCH.q[i]);
	for (int i = 0; i < SCH.np; i++)
		fprintf(f, "p\t%s\t%s\n", SCH.pt[i], SCH.pa[i]);
	fclose(f);
}

// al principio de la lista (sin repetir), sin tabuladores ni saltos de línea
static void sch_clean(char *s)
{
	for (; *s; s++)
		if (*s == '\t' || *s == '\n' || *s == '\r')
			*s = ' ';
}
static void sch_add_query(const char *q)
{
	sch_load();
	char c[96];
	util_strlcpy(c, q, sizeof c);
	sch_clean(c);
	int k = 0;
	while (k < SCH.nq && strcasecmp(SCH.q[k], c))
		k++;
	if (k == SCH.nq)
		k = SCH.nq < SCH_N ? SCH.nq++ : SCH_N - 1;
	memmove(SCH.q[1], SCH.q[0], sizeof SCH.q[0] * k);
	util_strlcpy(SCH.q[0], c, sizeof SCH.q[0]);
	sch_save();
}
static void sch_add_played(const char *title, const char *artist)
{
	sch_load();
	char t[96], a[64];
	util_strlcpy(t, title, sizeof t), util_strlcpy(a, artist, sizeof a);
	sch_clean(t), sch_clean(a);
	int k = 0;
	while (k < SCH.np && strcmp(SCH.pt[k], t))
		k++;
	if (k == SCH.np)
		k = SCH.np < SCH_N ? SCH.np++ : SCH_N - 1;
	memmove(SCH.pt[1], SCH.pt[0], sizeof SCH.pt[0] * k);
	memmove(SCH.pa[1], SCH.pa[0], sizeof SCH.pa[0] * k);
	util_strlcpy(SCH.pt[0], t, sizeof SCH.pt[0]);
	util_strlcpy(SCH.pa[0], a, sizeof SCH.pa[0]);
	sch_save();
}

// ---- novedades de los artistas que se siguen: al abrir la app y cada 30 minutos (con Wi-Fi) se miran sus últimas
// canciones; lo subido desde la última vez se avisa (en la app y en las notificaciones del sistema, el sobre de HOME)
// y queda en «Novedades» hasta cerrar la app
static struct {
	ScTrack t[SC_NEW_MAX];
	int n;
	bool unseen;
	u64 next;   // cuándo mirar otra vez
	u32 rev;
	bool asked;
} SCN;

static void sc_news_notify(int n, const ScTrack *first)
{
	char title[64], msg[300];
	snprintf(title, sizeof title, "%s", _("Novedades en SoundCloud"));
	if (n == 1)
		snprintf(msg, sizeof msg, _("%s ha subido «%s». Ábrelo en i3DS > Música."), first->artist, first->title);
	else
		snprintf(msg, sizeof msg, _("%s ha subido «%s» y hay %d canciones nuevas más. Ábrelas en i3DS > Música."), first->artist, first->title, n - 1);
	toast_icon(msg, IC_SPARK, 0xFF0055FF);
	news_post(title, msg); // (y en las notificaciones del sistema)
}

static void sc_news_tick(void)
{
	u64 now = util_ms();
	if (!SCN.next)
		SCN.next = now + 20000; // (un rato después de abrir la app: que arranque la red)
	static ScFollow fl[SCL_ARTISTS_MAX];
	if (!SCN.asked && now >= SCN.next && util_ip()) {
		int n = scl_follows(fl, SCL_ARTISTS_MAX);
		SCN.next = now + 30 * 60 * 1000;
		if (n) {
			static char ids[SCL_ARTISTS_MAX][16], since[SCL_ARTISTS_MAX][24];
			for (int i = 0; i < n; i++)
				util_strlcpy(ids[i], fl[i].id, sizeof ids[0]), util_strlcpy(since[i], fl[i].seen, sizeof since[0]);
			sc_check_new((const char (*)[16])ids, (const char (*)[24])since, n);
			SCN.asked = true;
		}
	}
	if (!SCN.asked)
		return;
	static ScTrack nt[SC_NEW_MAX];
	static char latest[SCL_ARTISTS_MAX][24];
	int nn, nl;
	bool busy;
	u32 r = sc_new_results(nt, &nn, latest, &nl, &busy);
	if (busy || r == SCN.rev)
		return;
	SCN.rev = r, SCN.asked = false;
	int nf = scl_follows(fl, SCL_ARTISTS_MAX);
	for (int i = 0; i < nl && i < nf; i++) // (lo visto: no se vuelve a avisar)
		scl_set_seen(fl[i].id, latest[i]);
	if (!nn)
		return;
	for (int k = 0; k < nn; k++) { // (a «Novedades», sin repetir, lo último arriba)
		bool dup = false;
		for (int j = 0; j < SCN.n && !dup; j++)
			dup = !strcmp(SCN.t[j].id, nt[k].id);
		if (dup)
			continue;
		if (SCN.n == SC_NEW_MAX)
			SCN.n--;
		memmove(&SCN.t[1], &SCN.t[0], sizeof SCN.t[0] * SCN.n);
		SCN.t[0] = nt[k], SCN.n++;
	}
	SCN.unseen = true;
	sc_news_notify(nn, &nt[0]);
}

// ---- la búsqueda, como en Spotify. Los resultados van en un índice global: canciones [0, nt), artistas [nt, nt + na)
// y listas (álbumes y playlists) después. El resultado principal: el artista que se llama como lo buscado, si no el
// álbum, si no el primer artista verificado que lo contenga y si no la primera canción
static bool has_ci(const char *h, const char *n)
{
	size_t ln = strlen(n);
	for (; *h; h++)
		if (!strncasecmp(h, n, ln))
			return true;
	return false;
}

static int sc_top_result(void)
{
	if (!SCV.q[0])
		return -1;
	for (int k = 0; k < SCV.na; k++)
		if (!strcasecmp(SCV.a[k].name, SCV.q))
			return SCV.nt + k;
	for (int k = 0; k < SCV.nl; k++)
		if (SCV.l[k].album && !strcasecmp(SCV.l[k].title, SCV.q))
			return SCV.nt + SCV.na + k;
	for (int k = 0; k < SCV.na; k++)
		if (SCV.a[k].verified && has_ci(SCV.a[k].name, SCV.q))
			return SCV.nt + k;
	return SCV.nt ? 0 : SCV.na ? SCV.nt : SCV.nl ? SCV.nt + SCV.na : -1;
}

// lo que sale en una pestaña, en orden (map: su índice global; cap: empieza una sección, con su título encima)
#define SC_RMAX (2 * SC_MAX + SC_ARTISTS)
static int sc_rmap(int tab, short *map, bool *cap)
{
	int n = 0, top = tab == 0 ? sc_top_result() : -1;
	if (top >= 0)
		cap[n] = true, map[n++] = (short)top;
	for (int pass = 1; pass <= 4; pass++) {
		if (tab && tab != pass)
			continue;
		int a = pass == 1 ? 0 : pass == 2 ? SCV.nt : SCV.nt + SCV.na, b = pass == 1 ? SCV.nt : pass == 2 ? SCV.nt + SCV.na : SCV.nt + SCV.na + SCV.nl;
		bool first = true;
		for (int g = a; g < b && n < SC_RMAX; g++) {
			if (g == top || (pass == 3 && !SCV.l[g - a].album) || (pass == 4 && SCV.l[g - a].album))
				continue;
			cap[n] = tab == 0 && first, map[n++] = (short)g, first = false;
		}
	}
	return n;
}

// buscar (desde el teclado, un género o una búsqueda reciente)
static void sc_go(const char *q)
{
	if (strcmp(SCV.q, q)) // (otra búsqueda: a «Todo»; con la marca de verificados se queda donde estaba)
		SCV.rtab = 0;
	util_strlcpy(SCV.q, q, sizeof SCV.q);
	SCA.valid = false;
	SCV.view = SV_RESULTS, SCV.want = 1, SCV.nt = SCV.nl = SCV.na = 0;
	SCV.lr.sel = 0, SCV.lr.off = SCV.lr.target = 0;
	if (SCS.verified)
		sc_search_verified(q);
	else
		sc_search(q);
	sch_add_query(q);
}

static void sc_show(void)
{
	SCV.local = false;
	if (U.app != AP_MUSIC || hm_is_open())
		hm_launch(AP_MUSIC);
}

static bool sc_alloc(void)
{
	if (!SCV.t) {
		SCV.t = malloc(sizeof *SCV.t * SC_MAX);
		SCV.pt = malloc(sizeof *SCV.pt * SC_MAX);
		SCV.l = malloc(sizeof *SCV.l * SC_MAX);
		SCV.a = malloc(sizeof *SCV.a * SC_ARTISTS);
		SCV.sv = malloc(sizeof *SCV.sv * SCL_TRACKS);
		SCV.fa = malloc(sizeof *SCV.fa * SCL_ARTISTS_MAX);
		SCV.apl = malloc(sizeof *SCV.apl * SC_MAX);
		SCV.fa_art = malloc(sizeof *SCV.fa_art * SCL_ARTISTS_MAX);
	}
	return SCV.t && SCV.pt && SCV.l && SCV.a && SCV.sv && SCV.fa && SCV.apl && SCV.fa_art;
}

// abrir una lista: de SoundCloud, un artista, «Me gusta» o una propia (las guardadas se ven al momento y se piden de
// nuevo a SoundCloud para poder escucharlas)
static void sc_open_art(int lk, const char *id, const char *title, int mine, const char *art)
{
	if (!sc_alloc())
		return;
	util_strlcpy(SCV.list_art, art ? art : lk == LK_LIKES ? scl_list_art(SCL_LIKES) : lk == LK_MINE ? scl_list_art(mine) : "", sizeof SCV.list_art);
	if (lk == LK_ARTIST && (!id || strcmp(SCV.artist.a.id, id)))
		memset(&SCV.artist, 0, sizeof SCV.artist), SCV.ntop = 0;
	if (lk == LK_ARTIST) // (otro perfil: desde su primera sección, y ya no se vuelve al anterior)
		SCA.valid = false, SCV.atab = 0;
	SCV.back = SCV.view == SV_LIST ? SCV.back : SCV.view;
	SCV.view = SV_LIST, SCV.lk = lk, SCV.mine = mine, SCV.want = 2, SCV.npt = 0, SCV.nsv = 0, SCV.sv_fresh = false, SCV.napl = 0;
	SCV.lp.sel = 0, SCV.lp.off = SCV.lp.target = 0;
	util_strlcpy(SCV.list_title, title, sizeof SCV.list_title);
	if (lk == LK_SC)
		sc_open_list(id, title);
	else if (lk == LK_ARTIST) {
		util_strlcpy(SCV.aid, id, sizeof SCV.aid);
		sc_open_artist(id);
	} else if (lk == LK_NEW) { // (ya están: llegaron con la comprobación)
		memcpy(SCV.pt, SCN.t, sizeof SCN.t[0] * SCN.n), SCV.npt = SCN.n;
		SCV.want = 0, SCV.sv_fresh = true, SCN.unseen = false;
	} else if (lk == LK_FOLLOWS) {
		static ScFollow fl[SCL_ARTISTS_MAX];
		SCV.nfa = scl_follows(fl, SCL_ARTISTS_MAX);
		for (int i = 0; i < SCV.nfa; i++) {
			memset(&SCV.fa[i], 0, sizeof SCV.fa[i]);
			util_strlcpy(SCV.fa[i].id, fl[i].id, sizeof SCV.fa[i].id);
			util_strlcpy(SCV.fa[i].name, fl[i].name, sizeof SCV.fa[i].name);
			util_strlcpy(SCV.fa_art[i], fl[i].art, sizeof SCV.fa_art[0]);
		}
		SCV.want = 0, SCV.sv_fresh = true;
	} else {
		int list = lk == LK_LIKES ? SCL_LIKES : mine;
		SCV.nsv = scl_tracks(list, SCV.sv, SCL_TRACKS);
		static char ids[SC_IDS_LEN];
		scl_ids(list, ids, sizeof ids);
		if (ids[0])
			sc_open_ids(ids);
		else
			SCV.want = 0, SCV.sv_fresh = true;
	}
}
static void sc_open(int lk, const char *id, const char *title, int mine) { sc_open_art(lk, id, title, mine, NULL); }
static int sc_saved_list(void) { return SCV.lk == LK_LIKES ? SCL_LIKES : SCV.mine; }

// una lista guardada cambió (Me gusta, añadir o quitar): lo que se ve, al día sin volver a pedirlo
static void sc_refresh_saved(void)
{
	if (SCV.view != SV_LIST || (SCV.lk != LK_LIKES && SCV.lk != LK_MINE))
		return;
	int list = sc_saved_list();
	SCV.nsv = scl_tracks(list, SCV.sv, SCL_TRACKS);
	int k = 0; // (las que siguen en la lista, en su orden)
	static ScTrack tmp[SC_MAX];
	for (int i = 0; i < SCV.nsv; i++)
		for (int j = 0; j < SCV.npt; j++)
			if (!strcmp(SCV.pt[j].id, SCV.sv[i].id)) {
				tmp[k++] = SCV.pt[j];
				break;
			}
	memcpy(SCV.pt, tmp, sizeof tmp[0] * k), SCV.npt = k;
}

static const char *sc_err_text(const char *e)
{
	if (!strcmp(e, "offline"))
		return _("Sin conexión a Internet. Comprueba el Wi-Fi e inténtalo de nuevo.");
	if (!strcmp(e, "noid"))
		return _("No se pudo conectar con SoundCloud. Inténtalo de nuevo más tarde.");
	if (!strcmp(e, "drm"))
		return _("Esta canción está protegida (DRM) y solo puede escucharse en la app oficial de SoundCloud.");
	return _("SoundCloud no respondió. Inténtalo de nuevo.");
}

// la descarga de SoundCloud: al terminar, un aviso (se mira en cada vuelta, esté donde esté la aplicación)
static void sc_dl_tick(void)
{
	sc_tick();
	sc_news_tick();
	if (mu_on() && !MU.s.loading && !strncmp(MU.s.name, "sc:", 3) && MU.s.track != SCH.track && MU.s.title[0]) { // (lo que suena, apuntado)
		SCH.track = MU.s.track;
		sch_add_played(MU.s.title, MU.s.artist);
	}
	char t[128];
	int st = sc_download_state(t, sizeof t, NULL);
	if (st == SCD_DONE) {
		char m[200];
		snprintf(m, sizeof m, _("«%s» se guardó en /Music/SoundCloud"), t);
		toast_icon(m, IC_CHECK, T.ok);
		mlib_scan(); // (que aparezca en «En la consola»)
	} else if (st == SCD_FAIL)
		toast_icon(_("No se pudo descargar la canción"), IC_CLOSE, T.danger);
}


// lo que llegó del hilo de SoundCloud, a la lista que toca
static void sc_poll(void)
{
	if (!sc_alloc())
		return;
	static ScTrack *t;
	static ScList *l;
	static ScArtist *a;
	if (!t && (!(t = malloc(sizeof *t * SC_MAX)) || !(l = malloc(sizeof *l * SC_MAX)) || !(a = malloc(sizeof *a * SC_ARTISTS))))
		return;
	int nt, nl, na, st;
	char err[32];
	u32 r = sc_results(t, &nt, l, &nl, a, &na, &st, err, sizeof err);
	if (r == SCV.rev)
		return;
	SCV.rev = r, SCV.st = st;
	util_strlcpy(SCV.err, err, sizeof SCV.err);
	if (st == SCQ_BUSY)
		return;
	if (SCV.want == 1) {
		memcpy(SCV.t, t, sizeof *t * nt), SCV.nt = nt;
		memcpy(SCV.l, l, sizeof *l * nl), SCV.nl = nl;
		memcpy(SCV.a, a, sizeof *a * na), SCV.na = na;
	} else if (SCV.want == 2) {
		memcpy(SCV.pt, t, sizeof *t * nt), SCV.npt = nt;
		SCV.sv_fresh = true;
		if (SCV.lk == LK_LIKES || SCV.lk == LK_MINE) // (las guardadas: sus carátulas, a la biblioteca)
			scl_touch(t, nt);
		if (SCV.lk == LK_ARTIST) {
			memcpy(SCV.apl, l, sizeof *l * nl), SCV.napl = nl;
			if (!sc_artist_page(&SCV.artist, &SCV.ntop) || strcmp(SCV.artist.a.id, SCV.aid))
				memset(&SCV.artist, 0, sizeof SCV.artist), SCV.ntop = 0;
			if (SCV.artist.a.art[0] && scl_following(SCV.aid)) // (su foto, a los seguidos)
				scl_follow(SCV.aid, SCV.artist.a.name, SCV.artist.a.art, true);
		}
		if (!SCV.list_art[0] && nt && SCV.lk != LK_ARTIST)
			util_strlcpy(SCV.list_art, t[0].art, sizeof SCV.list_art);
	}
	SCV.want = 0;
}

static void sc_play(const ScTrack *trk, int n, int start, bool shuffle)
{
	static char (*names)[256];
	if (!n || (!names && !(names = malloc(sizeof *names * SC_MAX))))
		return;
	if (start >= 0 && start < n && trk[start].locked) {
		toast_icon(_("Esta canción está protegida (DRM) y solo puede escucharse en la app oficial de SoundCloud."), IC_LOCK, T.text2);
		return;
	}
	int m = 0, st = 0; // (las protegidas, fuera de la lista)
	for (int k = 0; k < n; k++) {
		if (trk[k].locked)
			continue;
		if (k == start)
			st = m;
		snprintf(names[m++], sizeof names[0], "sc:%s", trk[k].id);
	}
	if (!m) {
		toast_icon(_("Ninguna de estas canciones se puede escuchar aquí: están protegidas (DRM)."), IC_LOCK, T.text2);
		return;
	}
	n = m, start = st;
	music_set_shuffle(shuffle);
	snprintf(MU.from, sizeof MU.from, "%s", SCV.view == SV_RESULTS ? _("Búsqueda") : SCV.view == SV_LIST ? SCV.list_title : "");
	if (!music_play("", names, n, start)) {
		MusicState ms;
		music_get(&ms);
		toast_icon(!strcmp(ms.err, "no_dsp") ? _("Sin sonido: falta el firmware DSP (dspfirm.cdc)") : _("No se pudo reproducir"), IC_CLOSE, T.danger);
		return;
	}
	SCV.scerr_shown = false;
	CO.mu_wait = 300; // el reproductor, en cuanto suene
}

static void sc_toggle_like(const ScTrack *t)
{
	bool on = !scl_liked(t->id);
	int r = scl_like(t, on);
	if (on && r >= 0) {
		snprintf(g_like_id, sizeof g_like_id, "%s", t->id);
		g_like_at = g_time;
	}
	if (r < 0)
		toast_icon(_("«Me gusta» ha alcanzado el límite. Quita alguna canción para continuar."), IC_CLOSE, T.danger);
	else
		toast_icon(on ? _("Añadida a «Me gusta»") : _("Quitada de «Me gusta»"), IC_HEART, on ? MU_ACC : T.text2);
	sc_refresh_saved();
}

// ---- Música, pantalla de arriba. Sonando: la carátula de fondo, a todo lo ancho, que se funde hacia abajo con el negro;
// encima, el título grande y una onda de lado a lado que es también el progreso. Sin carátula (o sin música): una aurora
// de color sobre el negro y, sin música, un saludo según la hora y lo último que sonó
static struct {
	u32 tint;        // el color de la carátula (ABGR), o el de la fuente si no tiene
	float wave[SC_WAVE]; // la onda
} ST;

#define ST_BG 0xFF120D0B   // (casi negro azulado, en ABGR)
#define ST_MAG 0xFFA040E0  // magenta

// de RGB a HSV y vuelta (0-1): para avivar el color de la carátula y sacar su pareja
static void st_hsv(u32 c, float *h, float *s, float *v)
{
	float r = (c & 0xFF) / 255.0f, g = (c >> 8 & 0xFF) / 255.0f, b = (c >> 16 & 0xFF) / 255.0f;
	float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
	*v = mx, *s = mx > 0 ? d / mx : 0;
	if (d <= 0)
		*h = 0;
	else if (mx == r)
		*h = fmodf((g - b) / d / 6 + 1, 1);
	else if (mx == g)
		*h = (b - r) / d / 6 + 1.0f / 3;
	else
		*h = (r - g) / d / 6 + 2.0f / 3;
}
static u32 st_rgb(float h, float s, float v, float a)
{
	h = fmodf(h + 1, 1) * 6;
	int i = (int)h;
	float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
	switch (i % 6) {
	case 0: r = v, g = t, b = p; break;
	case 1: r = q, g = v, b = p; break;
	case 2: r = p, g = v, b = t; break;
	case 3: r = p, g = q, b = v; break;
	case 4: r = t, g = p, b = v; break;
	default: r = v, g = p, b = q;
	}
	return (u32)(a * 255) << 24 | (u32)(b * 255) << 16 | (u32)(g * 255) << 8 | (u32)(r * 255);
}
// otro tono del mismo color (dh: cuánto se gira el tono) con brillo v y alfa a
static u32 st_shift(u32 c, float dh, float v, float a)
{
	(void)dh; // (un solo tono: el acento, más o menos claro)
	float h, s, vv;
	st_hsv(c, &h, &s, &vv);
	return st_rgb(h, fminf(s, 0.75f), v, a);
}

// el color de una carátula: la media de sus píxeles más vivos, avivada
static u32 st_tint_of(const u8 *rgba, int w, int h)
{
	double r = 0, g = 0, b = 0, n = 0;
	for (int i = 0; i < w * h; i += 3) {
		const u8 *p = rgba + i * 4;
		int mx = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2]) : (p[1] > p[2] ? p[1] : p[2]);
		int mn = p[0] < p[1] ? (p[0] < p[2] ? p[0] : p[2]) : (p[1] < p[2] ? p[1] : p[2]);
		double wgt = 1 + (mx - mn) * 0.08; // (los vivos cuentan más que los grises)
		r += p[0] * wgt, g += p[1] * wgt, b += p[2] * wgt, n += wgt;
	}
	if (n <= 0)
		return ST_SC;
	u32 c = 0xFF000000 | (u32)(b / n) << 16 | (u32)(g / n) << 8 | (u32)(r / n);
	float hh, s, v;
	st_hsv(c, &hh, &s, &v);
	return s < 0.12f ? st_rgb(0.75f, 0.45f, 0.95f, 1) : st_rgb(hh, fmaxf(s, 0.6f), 0.95f, 1); // (gris: un violeta)
}

// la carátula de lo que suena (y su color), cuando cambia
static void mu_sync_cover(void)
{
	if (MU.cover_track == MU.s.track && MU.cover_rev == MU.s.cover_rev)
		return;
	MU.cover_track = MU.s.track, MU.cover_rev = MU.s.cover_rev;
	u8 *rgba;
	int w, h;
	u32 tr;
	bool sc = !strncmp(MU.s.name, "sc:", 3);
	if (music_cover(&rgba, &w, &h, &tr)) {
		ST.tint = st_tint_of(rgba, w, h);
		tex_from_rgba(&MU.cover, rgba, w, h);
		// la difuminada: la media de cada trozo (16 × 16) y, encima, otra pasada que mezcla cada punto con sus
		// vecinos; estirada con el filtro lineal queda como un desenfoque
		enum { BS = 16 };
		static u8 sm[BS * BS * 4], sm2[BS * BS * 4];
		for (int by = 0; by < BS; by++)
			for (int bx = 0; bx < BS; bx++) {
				int x0 = bx * w / BS, x1 = (bx + 1) * w / BS, y0 = by * h / BS, y1 = (by + 1) * h / BS;
				if (x1 <= x0)
					x1 = x0 + 1;
				if (y1 <= y0)
					y1 = y0 + 1;
				u32 acc[3] = {0}, cnt = 0;
				for (int yy = y0; yy < y1 && yy < h; yy += 2)
					for (int xx = x0; xx < x1 && xx < w; xx += 2, cnt++)
						for (int k = 0; k < 3; k++)
							acc[k] += rgba[(yy * w + xx) * 4 + k];
				u8 *o = sm + (by * BS + bx) * 4;
				for (int k = 0; k < 3; k++)
					o[k] = cnt ? (u8)(acc[k] / cnt) : 0;
				o[3] = 255;
			}
		for (int pass = 0; pass < 2; pass++) {
			for (int y = 0; y < BS; y++)
				for (int x = 0; x < BS; x++) {
					u32 acc[3] = {0}, cnt = 0;
					for (int dy = -1; dy <= 1; dy++)
						for (int dx = -1; dx <= 1; dx++) {
							int xx = x + dx, yy = y + dy;
							if (xx < 0 || yy < 0 || xx >= BS || yy >= BS)
								continue;
							for (int k = 0; k < 3; k++)
								acc[k] += sm[(yy * BS + xx) * 4 + k];
							cnt++;
						}
					u8 *o = sm2 + (y * BS + x) * 4;
					for (int k = 0; k < 3; k++)
						o[k] = (u8)(acc[k] / cnt);
					o[3] = 255;
				}
			memcpy(sm, sm2, sizeof sm);
		}
		tex_from_rgba(&MU.blur, sm, BS, BS);
		free(rgba);
	} else {
		tex_free(&MU.cover);
		tex_free(&MU.blur);
		ST.tint = sc ? ST_SC : ST_MAG;
	}
}

// el fondo: casi negro y, encima, dos luces del color (y su pareja) que se mueven despacio
static void st_aurora(float y0, u32 c)
{
	if (!c)
		c = ST_SC;
	draw_rect(0, y0, TOP_W, SCR_H - y0, ST_BG);
	float t = g_time * 0.25f;
	draw_halo_col(110 + 40 * sinf(t), y0 + 70 + 25 * cosf(t * 1.3f), 190, st_shift(c, 0, 0.7f, 0.32f));
	draw_halo_col(320 + 35 * cosf(t * 0.8f), y0 + 150 + 20 * sinf(t * 1.1f), 170, st_shift(c, 0, 0.5f, 0.22f));
	draw_grad_v(0, SCR_H - 70, TOP_W, 70, 0x00000000 | (ST_BG & 0xFFFFFF), ST_BG); // (abajo, oscuro: que se lea)
}

// un rótulo con las letras separadas (en mayúsculas, si son latinas)
static float st_label(const char *s, float x, float y, float sp, float sc, u32 c)
{
	char ch[8];
	for (const char *p = s; *p;) {
		const char *q = p;
		utf8_next(&q);
		int n = (int)(q - p);
		memcpy(ch, p, n), ch[n] = 0;
		if (n == 1)
			ch[0] = (char)toupper((unsigned char)ch[0]);
		else if (n == 2 && (u8)ch[0] == 0xC3 && (u8)ch[1] >= 0xA0 && (u8)ch[1] <= 0xBE && (u8)ch[1] != 0xB7)
			ch[1] = (char)((u8)ch[1] - 0x20); // (á é í ó ú ñ ü… en mayúscula)
		text_draw(ch, x, y, sc, c);
		x += text_width(ch, sc) + sp;
		p = q;
	}
	return x; // (dónde acaba)
}

// un hexágono relleno (el punto naranja de SoundCloud del rótulo)
static void st_hex(float cx, float cy, float r, u32 c)
{
	for (int k = 0; k < 6; k++) {
		float a0 = (k * 60 - 90) * (float)M_PI / 180, a1 = ((k + 1) * 60 - 90) * (float)M_PI / 180;
		draw_tri(cx, cy, cx + r * cosf(a0), cy + r * sinf(a0), cx + r * cosf(a1), cy + r * sinf(a1), c);
	}
}

// el avatar de quien comentó: un círculo de un tono apagado (el mismo siempre para el mismo nombre) con su inicial
static void st_avatar(const char *user, float cx, float cy, float r, float a)
{
	static const u32 TONES[6] = {0xD6A86A, 0xB0436E, 0x6EA58A, 0x8E7BC0, 0xC8706A, 0x5E8FC0};
	u32 hsh = 5381;
	for (const char *p = user; *p; p++)
		hsh = hsh * 33 + (u8)*p;
	draw_circle(cx, cy, r, col_alpha(col_hex(TONES[hsh % 6]), a));
	char ini[8] = "?";
	if (user[0]) {
		const char *q = user;
		utf8_next(&q);
		int n = (int)(q - user);
		memcpy(ini, user, n), ini[n] = 0;
		if (n == 1)
			ini[0] = (char)toupper((unsigned char)ini[0]);
	}
	float sc = r * 0.06f;
	text_draw_center(ini, cx, cy - text_lineh(sc) / 2, sc, col_alpha(0xFFFFFFFF, a));
}

#define ST_ORA0 RGBA(255, 138, 61, 255) // el naranja de la onda (de lo más claro…)
#define ST_ORA1 RGBA(255, 80, 0, 255)   // (…a lo más vivo, en lo que suena ahora)

// Sonando: de fondo, la carátula difuminada a toda la pantalla bajo un velo del color del tema (que respira despacio);
// encima, de dónde sale, el título grande, el artista y sus datos; la onda naranja con los comentarios debajo, y abajo
// el tiempo y lo que suena a continuación
static void music_stage(void)
{
	mu_sync_cover();
	bool play = MU.s.st == MU_PLAY && !MU.s.loading;
	bool sc = !strncmp(MU.s.name, "sc:", 3), liked = sc && scl_liked(MU.s.name + 3);
	float br = 0.5f + 0.5f * sinf(g_time * 0.35f); // (la respiración: muy despacio)
	draw_rect(0, 0, TOP_W, SCR_H, T.bg);
	if (MU.blur.ok) {
		float dx = 14 * sinf(g_time * 0.11f), z = 1 + 0.04f * br;
		draw_texture(&MU.blur, -60 * z + dx, -150 * z, 520 * z, 520 * z, 1);
		draw_rect(0, 0, TOP_W, SCR_H, col_alpha(T.bg, (T.dark ? 0.48f : 0.56f) + 0.05f * br));
		draw_grad_v(0, 150, TOP_W, SCR_H - 150, col_alpha(T.bg, 0), col_alpha(T.bg, T.dark ? 0.45f : 0.3f)); // (abajo: que se lea)
	} else
		draw_halo_col(TOP_W * 0.75f + 20 * sinf(g_time * 0.2f), 60, 230, col_alpha(ST.tint ? ST.tint : ST_SC, 0.16f + 0.05f * br));
	draw_header();
	ScTrack cur;
	bool have = sc && sc_track(MU.s.name + 3, &cur);
	const ScInfo *inf = sc && INF.in && !strcmp(INF.in->id, MU.s.name + 3) ? INF.in : NULL;
	const float x = 26, w = TOP_W - 52;
	// el rótulo: de dónde (y, sonando de una lista de SoundCloud, cuál), o si está en pausa o cargando
	char lab[120], from[64] = "";
	const char *src = sc ? "SoundCloud" : mu_cloud() ? "OneDrive" : _("En la consola");
	if (sc && MU.from[0]) { // (corto: el rótulo va en una línea)
		const char *q = MU.from;
		int k = 0;
		while (*q && k < 22)
			utf8_next(&q), k++;
		snprintf(from, sizeof from, "%.*s%s", (int)(q - MU.from), MU.from, *q ? "…" : "");
	}
	char dsc[96];
	snprintf(dsc, sizeof dsc, _("Desde %s"), from);
	snprintf(lab, sizeof lab, "%s%s%s", src, MU.s.loading || MU.s.st == MU_PAUSE || from[0] ? "  ·  " : "",
	         MU.s.loading ? _("Cargando") : MU.s.st == MU_PAUSE ? _("En pausa") : from[0] ? dsc : "");
	float y = 42;
	if (sc)
		st_hex(x - 7, y + 5.5f, 3.6f, ST_ORA1);
	float le = st_label(lab, x + (sc ? 2 : 0), y, 1.4f, 0.36f, T.text3);
	if (MU.s.loading)
		draw_arc(le + 10, y + 5.5f, 4.5f, 1.5f, g_time * 6, g_time * 6 + 4.2f, ST_ORA1);
	// el título (si no cabe, se desplaza para leerlo entero) y el artista, con su insignia si es verificado
	y += 11;
	static u32 tk = 0xFFFFFFFF;
	static float t0;
	if (tk != MU.s.track)
		tk = MU.s.track, t0 = g_time; // (una canción nueva: el título, desde el principio)
	text_draw_ticker(MU.s.title, x, y, w, 1.0f, T.text, g_time - t0);
	y += text_lineh(1.0f) + 3;
	if (MU.s.artist[0]) {
		if (have && cur.verified)
			text_badge(MU.s.artist, (int)strlen(MU.s.artist), x, y, w, 0.56f, T.text2);
		else
			text_draw_clip(MU.s.artist, x, y, w, 0.56f, T.text2);
	}
	// sus datos, en pastillas: reproducciones, me gusta y comentarios
	if (have && !MU.s.loading) {
		float cx = x;
		char nb[24];
		u32 cbg = T.dark ? col_alpha(T.text, 0.12f) : col_alpha(0xFFFFFFFF, 0.85f);
		if (cur.plays) {
			fmt_count(cur.plays, nb, sizeof nb);
			cx += ui_chip(cx, 115, nb, IC_SPEAKER, true, T.text, cbg, true, 1) + 6;
		}
		if (cur.likes || liked) {
			fmt_count(cur.likes, nb, sizeof nb);
			cx += ui_chip(cx, 115, nb, IC_HEART, true, liked ? MU_ACC : T.text, cbg, true, 1) + 6;
		}
		if (inf && inf->nc && SCS.comments) {
			snprintf(nb, sizeof nb, "%d", inf->nc);
			ui_chip(cx, 115, nb, IC_CHAT, true, T.text, cbg, true, 1);
		}
	}
	// la onda (también el progreso): la de verdad de la canción si es de SoundCloud; si no, una que sigue el volumen.
	// Lo escuchado, en naranja (con un brillo suave); lo que falta, apagado; y una raya fina donde va
	const int NB = SC_WAVE;
	float wx = x, ww = w, wy = 184, bw = ww / NB, f = MU.s.dur_ms ? fminf(1, (float)mu_pos() / MU.s.dur_ms) : 0;
	bool real = inf && inf->has_wave;
	float px = wx + ww * f;
	if (f > 0.01f)
		draw_halo_col(px - 30, wy, 70, col_alpha(ST_ORA1, (T.dark ? 0.22f : 0.14f) * (0.8f + 0.2f * br)));
	int nd = 0;
	for (int i = 0; i < NB; i++)
		nd += (i + 0.5f) / NB <= f;
	for (int i = 0; i < NB; i++) {
		float tgt = real ? 0.1f + 0.9f * inf->wave[i] / 255.0f
		            : play ? 0.12f + MU.s.level * (0.4f + 0.6f * fabsf(sinf(g_time * (1.7f + i * 0.21f) + i * 0.9f))) : 0.06f + 0.04f * sinf(i * 0.7f);
		ST.wave[i] = approach(ST.wave[i], fminf(1, tgt), 9);
		float hh = fmaxf(2, ST.wave[i] * 26), bx = wx + i * bw;
		bool done = i < nd;
		draw_rrect(bx + 0.7f, wy - hh / 2, bw - 1.8f, hh, 1.1f, done ? col_lerp(ST_ORA0, ST_ORA1, nd > 1 ? (float)i / (nd - 1) : 1) : col_alpha(T.text, T.dark ? 0.2f : 0.16f));
	}
	draw_rect(px - 0.75f, wy - 16, 1.5f, 32, T.text);
	if (SEEK.on || SEEK.pending) { // moviéndose por la canción: a dónde se va
		char tm[16];
		mu_fmt(mu_pos(), tm, sizeof tm);
		float sw = text_width(tm, TS_BODY) + 18, bx = clampf(px - sw / 2, 8, TOP_W - 8 - sw);
		draw_rrect(bx, wy - 44, sw, 22, 11, SEEK.on ? ST_ORA1 : col_alpha(T.text, 0.8f));
		text_draw_center(tm, bx + sw / 2, wy - 33 - text_lineh(TS_BODY) / 2, TS_BODY, SEEK.on ? 0xFFFFFFFF : T.bg);
	}
	// los comentarios: debajo de la onda, el avatar de cada uno donde se escribió (sin pisarse); y el de ahora, en un
	// globo encima de la onda que apunta a su sitio
	const ScComment *show = NULL;
	if (inf && SCS.comments && MU.s.dur_ms) {
		float last = -100;
		for (int k = 0; k < inf->nc; k++) {
			float cx = wx + ww * fminf(1, (float)inf->c[k].ms / MU.s.dur_ms);
			if (inf->c[k].ms <= mu_pos() && mu_pos() - inf->c[k].ms < 4500)
				show = &inf->c[k]; // (el último que ya pasó, unos segundos)
			if (cx - last < 14)
				continue;
			last = cx;
			st_avatar(inf->c[k].user, cx, wy + 23, 6, show == &inf->c[k] ? 1 : 0.85f);
		}
	}
	if (show && !SEEK.on && !SEEK.pending) {
		float age = (mu_pos() - show->ms) / 1000.0f, al = fminf(1, fminf(age * 4, (4.5f - age) * 2));
		char who[48];
		snprintf(who, sizeof who, "%s  ", show->user);
		float uw = text_width(who, TS_SUB), bw2 = fminf(uw + text_width(show->body, TS_SUB) + 40, TOP_W - 40);
		float cpx = wx + ww * fminf(1, (float)show->ms / MU.s.dur_ms), bx = clampf(cpx - 24, 18, TOP_W - 18 - bw2), by = wy - 41;
		u32 bg = col_alpha(T.text, 0.92f * al);
		draw_rrect(bx, by, bw2, 22, 11, bg);
		draw_tri(cpx - 4, by + 22, cpx + 4, by + 22, cpx, by + 27, bg);
		st_avatar(show->user, bx + 12, by + 11, 7, al);
		text_draw_clip(who, bx + 24, by + 11 - text_lineh(TS_SUB) / 2, bw2 - 32, TS_SUB, col_alpha(T.bg, 0.7f * al));
		text_draw_clip(show->body, bx + 24 + uw, by + 11 - text_lineh(TS_SUB) / 2, bw2 - 32 - uw, TS_SUB, col_alpha(T.bg, al));
	}
	// abajo: el tiempo, lo que suena a continuación (con su carátula) y lo que dura
	char t1[16], t2[16];
	mu_fmt(mu_pos(), t1, sizeof t1);
	mu_fmt(MU.s.dur_ms, t2, sizeof t2);
	float by = 229 - text_lineh(TS_SUB) / 2;
	text_draw(t1, wx, by, TS_SUB, T.text);
	float tw2 = 0;
	if (MU.s.dur_ms)
		text_draw_right(t2, wx + ww, by, TS_SUB, T.text3), tw2 = text_width(t2, TS_SUB);
	char nx[256], nl[300], ntitle[140] = "";
	const char *nart = NULL;
	ScTrack nt;
	if (music_next_name(nx, sizeof nx)) {
		if (!strncmp(nx, "sc:", 3)) {
			if (sc_track(nx + 3, &nt))
				snprintf(ntitle, sizeof ntitle, "%s", nt.title), nart = nt.art;
		} else { // (de la SD o de OneDrive: el nombre del archivo, sin la carpeta ni la extensión)
			const char *bn = strrchr(nx, '/');
			bn = bn ? bn + 1 : nx;
			const char *dot = strrchr(bn, '.');
			snprintf(ntitle, sizeof ntitle, "%.*s", dot && dot > bn ? (int)(dot - bn) : (int)strlen(bn), bn);
		}
	}
	float mw = ww - text_width(t1, TS_SUB) - tw2 - 36;
	if (ntitle[0]) {
		snprintf(nl, sizeof nl, _("A continuación: %s"), ntitle);
		float aw = nart ? 18 : 0, lw = fminf(text_width(nl, TS_SUB), mw - aw), lx = TOP_W / 2 - (lw + aw) / 2;
		if (nart)
			draw_art(nart, lx, 229 - 7, 14, 3, T.text3, IC_NOTE);
		text_draw_clip(nl, lx + aw, by, lw, TS_SUB, T.text2);
	} else if (inf && inf->nc && SCS.comments) {
		snprintf(nl, sizeof nl, inf->nc == 1 ? _("1 comentario") : _("%d comentarios"), inf->nc);
		text_draw_center(nl, TOP_W / 2, by, TS_SUB, T.text3);
	}
}

// sin música: el saludo según la hora, sobre la aurora; debajo, lo último que sonó (o lo que pase)
// label: el rótulo de arriba; big: lo grande (NULL: el saludo); sub: debajo
static void music_idle_stage(const char *label, const char *big, const char *sub, const char *msg, u32 mc)
{
	const float y0 = 24;
	st_aurora(y0, ST_SC);
	time_t now = time(NULL);
	struct tm *lt = localtime(&now);
	int hr = lt ? lt->tm_hour : 12;
	const char *greet = hr < 6 ? _("Buenas noches") : hr < 13 ? _("Buenos días") : hr < 20 ? _("Buenas tardes") : _("Buenas noches");
	float x = 24, y = y0 + 26;
	st_label(label, x, y, 2.2f, 0.42f, st_shift(ST_SC, 0, 1, 1));
	y += 20;
	y += text_wrap_lines(big ? big : greet, TOP_W - 48, 1.0f, 2, x, y, 0xFFFFFFFF, true) * text_lineh(1.0f);
	text_draw_clip(sub ? sub : _("¿Qué quieres escuchar hoy?"), x, y, TOP_W - 48, TS_BODY, 0xB0FFFFFF);
	y += text_lineh(TS_BODY) + 18;
	if (msg) {
		text_wrap_lines(msg, TOP_W - 48, TS_SUB, 3, x, y, mc, true);
		return;
	}
	sch_load();
	if (!SCH.np)
		return;
	st_label(_("Escuchado recientemente"), x, y, 1.6f, 0.4f, 0x80FFFFFF);
	y += 18;
	for (int i = 0; i < SCH.np && i < 3; i++, y += 22) {
		draw_circle(x + 5, y + 8, 3, st_shift(ST_SC, i * 0.08f, 1, 1));
		char l[180];
		snprintf(l, sizeof l, "%s%s%s", SCH.pt[i], SCH.pa[i][0] ? "  ·  " : "", SCH.pa[i]);
		text_draw_clip(l, x + 16, y, TOP_W - 64, TS_SUB, 0xD0FFFFFF);
	}
}

static void sc_toggle_follow(const char *id, const char *name, const char *art)
{
	bool on = !scl_following(id);
	int r = scl_follow(id, name, art, on);
	char m[160];
	if (r < 0)
		snprintf(m, sizeof m, "%s", _("Has alcanzado el máximo de artistas seguidos. Deja de seguir a alguno para continuar."));
	else
		snprintf(m, sizeof m, on ? _("Ahora sigues a %s. Te avisaremos cuando publique contenido nuevo.") : _("Ya no sigues a %s"), name);
	toast_icon(m, r < 0 ? IC_CLOSE : IC_USER, r < 0 ? T.danger : on ? 0xFF0055FF : T.text2);
	if (on && r > 0)
		SCN.next = util_ms() + 3000; // (mirar pronto: así queda apuntado lo último que tiene)
	if (SCV.view == SV_LIST && SCV.lk == LK_FOLLOWS)
		sc_open(LK_FOLLOWS, NULL, SCV.list_title, 0), SCV.back = SV_HOME;
}

// arriba, con una lista, un artista o una búsqueda abiertos: su carátula en grande (la del artista, redonda) sobre una luz
// de su color y, al lado, qué es, el nombre en grande y cuántas canciones tiene
static void sc_hero_top(const char *kind, const char *title, const char *sub, const char *art, bool round, IconId ic, u32 icol, const char *msg, u32 mc)
{
	Texture *h = hero_get(art);
	u32 c = ST_SC;
	(void)icol;
	st_aurora(24, c);
	const float S = 132, x = 24, y = 46;
	float r = round ? S / 2 : 10;
	draw_rrect(x + 2, y + 6, S - 4, S, r, 0x70000000); // (su sombra)
	if (h)
		draw_texture_round(h, x, y, S, S, r, 1);
	else {
		draw_rrect(x, y, S, S, r, st_shift(c, 0, 0.35f, 1));
		draw_halo_col(x + S / 2, y + S / 2, S * 0.55f, st_shift(c, 0, 0.9f, 0.4f));
		draw_icon(ic, x + S / 2, y + S / 2, 46, 0xE0FFFFFF);
	}
	float tx = x + S + 18, tw = TOP_W - tx - 18, ty = y + 8;
	st_label(kind, tx, ty, 2, 0.4f, st_shift(c, 0, 1, 1));
	ty += 19;
	ty += text_wrap_lines(title, tw, 0.82f, 3, tx, ty, 0xFFFFFFFF, true) * text_lineh(0.82f) + 4;
	text_wrap_lines(sub, tw, TS_SUB, 2, tx, ty, 0xB0FFFFFF, true);
	if (msg)
		text_wrap_lines(msg, TOP_W - 48, TS_SUB, 2, 24, y + S + 14, mc, true);
}

// arriba, el perfil de un artista: su imagen de cabecera (o una luz), la foto en redondo, el nombre con su insignia,
// seguidores, canciones y de dónde es, y su biografía (o, sin ella, su canción más escuchada)
static void sc_profile_top(const char *msg, u32 mc)
{
	const ScProfile *pf = &SCV.artist;
	Texture *bn = banner_get(pf->banner);
	draw_rect(0, 0, TOP_W, SCR_H, ST_BG);
	if (bn) { // (a lo ancho, recortada por los lados para que llene 400 × 112)
		float bh = 112, sw = bn->w * bh / bn->h, u = sw > TOP_W ? (1 - TOP_W / sw) / 2 : 0;
		draw_texture_part(bn, 0, 0, TOP_W, bh, u, 0, 1 - u, 1);
		draw_grad_v(0, 0, TOP_W, 34, 0x90000000, 0x00000000);
		draw_grad_v(0, 50, TOP_W, 62, ST_BG & 0x00FFFFFF, ST_BG);
	} else {
		st_aurora(0, ST_SC);
		draw_rect(0, 112, TOP_W, SCR_H - 112, ST_BG);
		draw_grad_v(0, 80, TOP_W, 32, ST_BG & 0x00FFFFFF, ST_BG);
	}
	draw_header();
	const float AV = 88, ax = 22, ay = 64;
	const char *av = pf->a.art[0] ? pf->a.art : SCV.list_art;
	Texture *h = hero_get(av);
	draw_circle(ax + AV / 2, ay + AV / 2, AV / 2 + 3, ST_BG);
	if (h)
		draw_texture_round(h, ax, ay, AV, AV, AV / 2, 1);
	else {
		draw_circle(ax + AV / 2, ay + AV / 2, AV / 2, st_shift(ST_SC, 0, 0.35f, 1));
		draw_icon(IC_USER, ax + AV / 2, ay + AV / 2, 34, 0xE0FFFFFF);
	}
	float tx = ax + AV + 16, tw = TOP_W - tx - 18, ty = 112;
	const char *name = pf->a.name[0] ? pf->a.name : SCV.list_title;
	if (pf->a.verified)
		text_badge(name, (int)strlen(name), tx, ty, tw, 0.82f, 0xFFFFFFFF);
	else
		text_draw_clip(name, tx, ty, tw, 0.82f, 0xFFFFFFFF);
	ty += text_lineh(0.82f) + 2;
	char l[200] = "";
	if (pf->a.id[0]) {
		char fc[16];
		fmt_count(pf->a.followers, fc, sizeof fc);
		snprintf(l, sizeof l, pf->a.tracks == 1 ? _("%s seguidores · 1 canción") : _("%s seguidores · %d canciones"), fc, pf->a.tracks);
		if (pf->city[0] || pf->country[0]) {
			char w[80];
			snprintf(w, sizeof w, " · %s%s%s", pf->city, pf->city[0] && pf->country[0] ? ", " : "", pf->country);
			strncat(l, w, sizeof l - strlen(l) - 1);
		}
	} else
		util_strlcpy(l, _("Cargando…"), sizeof l);
	text_draw_clip(l, tx, ty, tw, TS_SUB, 0xB0FFFFFF);
	ty += text_lineh(TS_SUB) + 4;
	if (scl_following(SCV.aid)) { // (lo sigues: una etiqueta)
		const char *fl = _("Siguiendo");
		float fw = text_width(fl, TS_SUB) + 16;
		draw_rrect(tx, ty, fw, 16, 8, col_alpha(ST_SC, 0.3f));
		text_draw(fl, tx + 8, ty + 8 - text_lineh(TS_SUB) / 2, TS_SUB, 0xFFFFFFFF);
	}
	float by = ay + AV + 14;
	if (msg)
		text_wrap_lines(msg, TOP_W - 44, TS_SUB, 3, 22, by, mc, true);
	else if (pf->bio[0])
		text_wrap_lines(pf->bio, TOP_W - 44, TS_SUB, 4, 22, by, 0xC0FFFFFF, true);
	else if (SCV.ntop && SCV.npt) {
		char pc[16], b[220];
		fmt_count(SCV.pt[0].plays, pc, sizeof pc);
		snprintf(b, sizeof b, _("Su canción más escuchada: «%s» (%s reproducciones)."), SCV.pt[0].title, pc);
		text_wrap_lines(b, TOP_W - 44, TS_SUB, 3, 22, by, 0xA0FFFFFF, true);
	}
	char hint[160];
	snprintf(hint, sizeof hint, _("L R Secciones · %s Reproducir · %s Opciones"), GLYPH_A, GLYPH_Y);
	text_draw_right(hint, TOP_W - 16, SCR_H - 18, TS_SUB, 0x80FFFFFF);
}

static void sc_top(void)
{
	if (SCV.view == SV_LIST && SCV.lk == LK_ARTIST && !SCV.local) { // (el perfil de un artista, aunque suene algo: lo que suena sigue en la barra de abajo)
		MusicState ms0;
		music_get(&ms0);
		sc_profile_top(ms0.st == MU_ERROR && !strncmp(ms0.err, "sc_", 3) ? sc_err_text(ms0.err + 3) : SCV.st == SCQ_ERR ? sc_err_text(SCV.err) : NULL, 0xFF7070FF);
		return;
	}
	if (mu_on()) {
		music_stage();
		return;
	}
	MusicState ms;
	music_get(&ms);
	const char *msg = NULL;
	u32 mc = 0xD0FFFFFF;
	if (ms.st == MU_ERROR && !strncmp(ms.err, "sc_", 3))
		msg = sc_err_text(ms.err + 3), mc = 0xFF7070FF;
	else if (SCV.st == SCQ_ERR)
		msg = sc_err_text(SCV.err), mc = 0xFF7070FF;
	char sub[200];
	bool busy = SCV.st == SCQ_BUSY && SCV.want;
	if (SCV.view == SV_HOME)
		music_idle_stage("SoundCloud", NULL, NULL, msg, mc);
	else {
		const ScTrack *first = SCV.view == SV_RESULTS ? (SCV.nt ? &SCV.t[0] : NULL) : SCV.npt ? &SCV.pt[0] : NULL;
		const char *art = SCV.list_art[0] ? SCV.list_art : first ? first->art : "";
		bool round = false;
		IconId ic = IC_LIST;
		u32 icol = ST_SC;
		int n = SCV.lk == LK_LIKES || SCV.lk == LK_MINE ? SCV.nsv : SCV.npt;
		u32 total = 0; // (lo que dura la lista)
		for (int i = 0; i < SCV.npt; i++)
			total += SCV.pt[i].dur_ms / 1000;
		char dur[48] = "";
		if (total >= 3600)
			snprintf(dur, sizeof dur, _(" · %lu h %lu min"), (unsigned long)(total / 3600), (unsigned long)(total / 60 % 60));
		else if (total >= 60)
			snprintf(dur, sizeof dur, _(" · %lu min"), (unsigned long)(total / 60));
		if (busy)
			snprintf(sub, sizeof sub, "%s", SCV.view == SV_LIST ? _("Cargando…") : _("Buscando…"));
		else if (SCV.view == SV_RESULTS) {
			int nal = 0;
			for (int k = 0; k < SCV.nl; k++)
				nal += SCV.l[k].album;
			snprintf(sub, sizeof sub, SCS.verified ? _("Solo verificados · %d canciones, %d artistas, %d álbumes") : _("%d canciones, %d artistas, %d álbumes"), SCV.nt, SCV.na, nal);
		}
		else if (SCV.lk == LK_FOLLOWS)
			snprintf(sub, sizeof sub, SCV.nfa == 1 ? _("1 artista") : _("%d artistas"), SCV.nfa);
		else if (SCV.lk == LK_ARTIST && SCV.artist.a.id[0]) {
			char fc[16];
			fmt_count(SCV.artist.a.followers, fc, sizeof fc);
			snprintf(sub, sizeof sub, SCV.artist.a.tracks == 1 ? _("%s seguidores · 1 canción") : _("%s seguidores · %d canciones"), fc, SCV.artist.a.tracks);
		} else {
			snprintf(sub, sizeof sub, n == 1 ? _("1 canción") : _("%d canciones"), n);
			strncat(sub, dur, sizeof sub - strlen(sub) - 1);
		}
		const char *rtitle = SCV.q, *rkind = _("Búsqueda");
		if (SCV.view == SV_RESULTS) {
			ic = IC_SEARCH;
			int top = busy ? -1 : sc_top_result();
			if (top >= 0 && top < SCV.nt)
				rtitle = SCV.t[top].title, art = SCV.t[top].art, rkind = _("Resultado principal · Canción");
			else if (top >= 0 && top < SCV.nt + SCV.na)
				rtitle = SCV.a[top - SCV.nt].name, art = SCV.a[top - SCV.nt].art, round = true, ic = IC_USER, rkind = _("Resultado principal · Artista");
			else if (top >= 0) {
				const ScList *p = &SCV.l[top - SCV.nt - SCV.na];
				rtitle = p->title, art = p->art, ic = IC_LIST, rkind = p->album ? _("Resultado principal · Álbum") : _("Resultado principal · Playlist");
			}
		} else if (SCV.lk == LK_ARTIST) {
			round = true, ic = IC_USER, icol = MU_ACC;
			art = SCV.artist.a.art[0] ? SCV.artist.a.art : SCV.list_art;
		} else if (SCV.lk == LK_LIKES)
			ic = IC_HEART, icol = MU_ACC;
		else if (SCV.lk == LK_NEW)
			ic = IC_SPARK;
		else if (SCV.lk == LK_FOLLOWS)
			ic = IC_USER, icol = MU_ACC, art = "";
		const char *k = SCV.view == SV_RESULTS ? rkind
		              : SCV.lk == LK_ARTIST   ? (scl_following(SCV.aid) ? _("Artista que sigues") : SCV.artist.a.verified ? _("Artista verificado") : _("Artista"))
		              : SCV.lk == LK_SC       ? _("Playlist de SoundCloud")
		              : SCV.lk == LK_LIKES    ? _("Tu biblioteca")
		              : SCV.lk == LK_NEW      ? _("De los artistas que sigues")
		              : SCV.lk == LK_FOLLOWS  ? _("Tu biblioteca")
		                                      : _("Tu lista");
		sc_hero_top(k, SCV.view == SV_LIST ? SCV.list_title : rtitle, sub, art, round, ic, icol, msg, mc);
	}
	char dt[128];
	int pct;
	if (sc_download_busy(dt, sizeof dt, &pct)) { // la descarga en curso
		char l[200];
		snprintf(l, sizeof l, _("Descargando «%s»… %d %%"), dt, pct);
		text_draw_clip(l, 24, SCR_H - 46, TOP_W - 48, TS_SUB, 0xD0FFFFFF);
		draw_rrect(24, SCR_H - 30, TOP_W - 48, 3, 1.5f, 0x30FFFFFF);
		draw_rrect(24, SCR_H - 30, fmaxf(3, (TOP_W - 48) * pct / 100.0f), 3, 1.5f, ST_SC);
	}
	char hint[160];
	snprintf(hint, sizeof hint, _("%s Buscar · %s Reproducir · %s Opciones"), GLYPH_X, GLYPH_A, GLYPH_Y);
	text_draw_right(hint, TOP_W - 16, SCR_H - 18, TS_SUB, 0x80FFFFFF);
}

// ---- inicio, como una app de música: arriba tres accesos (Me gusta, Novedades y Siguiendo); debajo, tus listas y lo que
// recomienda SoundCloud en carruseles de carátulas; luego los géneros en mosaico y las búsquedas recientes. Cada
// elemento se apunta con su rectángulo; la cruceta va al más cercano en esa dirección y los carruseles se desplazan
// solos hasta lo elegido (o con el dedo, de lado)
typedef struct {
	float x, y, w, h;
	int kind, i; // kind: 0 Me gusta, 1 una lista, 2 nueva lista, 3 género, 4 búsqueda reciente, 5 novedades, 6 siguiendo, 7 de Descubrir
	int car;     // su carrusel (-1: ninguno)
} ScItem;

#define SC_CARD 74   // las tarjetas de los carruseles: la carátula (cuadrada) y dos líneas debajo
#define SC_CARD_H (SC_CARD + 30)

static void sc_home(bool sheet)
{
	static const char *const G[][2] = {{"Lo-fi", "lofi"}, {"Chiptune", "chiptune"}, {N_("Videojuegos"), "video game music"}, {N_("Electrónica"), "electronic"},
	                                   {"Pop", "pop"},     {"Rock", "rock"},         {"Hip hop", "hip hop"},                {N_("Reguetón"), "reggaeton"},
	                                   {"Jazz", "jazz"},   {N_("Clásica"), "classical"}};
	enum { NG = sizeof G / sizeof G[0] };
	static ScItem it[3 + SCL_LISTS + 1 + SC_SECTIONS * SC_SEC_ITEMS + NG + SCH_N];
	static float lab_y[4 + SC_SECTIONS];
	static const char *lab_t[4 + SC_SECTIONS];
	static float car_y[SC_SECTIONS + 1], car_w[SC_SECTIONS + 1];
	int nlab = 0, ncar = 0;
	static ScFollow fl_[SCL_ARTISTS_MAX];
	int nfol = scl_follows(fl_, SCL_ARTISTS_MAX);
	sch_load();
	int n = 0, nl = scl_nlists();
	const float M = 12, GAP = 10;
	float y = 6; // (en el contenido; en pantalla, VIEW_Y + y − hoff)
	// los tres accesos
	float tw = (BOT_W - 2 * M - 2 * 6) / 3;
	it[n++] = (ScItem){M, y, tw, 46, 0, 0, -1};
	it[n++] = (ScItem){M + tw + 6, y, tw, 46, 5, 0, -1};
	it[n++] = (ScItem){M + 2 * (tw + 6), y, tw, 46, 6, 0, -1};
	y += 46 + 14;
	// tus listas (y «Nueva lista»)
	lab_t[nlab] = _("Tus listas"), lab_y[nlab++] = y, y += 20;
	car_y[ncar] = y;
	{
		float cx = M;
		for (int i = 0; i < nl; i++, cx += SC_CARD + GAP)
			it[n++] = (ScItem){cx - SCV.cx[ncar], y, SC_CARD, SC_CARD_H, 1, i, ncar};
		if (nl < SCL_LISTS)
			it[n++] = (ScItem){cx - SCV.cx[ncar], y, SC_CARD, SC_CARD_H, 2, 0, ncar}, cx += SC_CARD + GAP;
		car_w[ncar++] = cx - GAP + M;
	}
	y += SC_CARD_H + 10;
	// Descubrir: las selecciones de SoundCloud
	if (DISC.n && DISC.s)
		for (int sct = 0; sct < DISC.n && ncar <= SC_SECTIONS; sct++) {
			lab_t[nlab] = disc_title(DISC.s[sct].title), lab_y[nlab++] = y, y += 20;
			car_y[ncar] = y;
			float cx = M;
			for (int k = 0; k < DISC.s[sct].n; k++, cx += SC_CARD + GAP)
				it[n++] = (ScItem){cx - SCV.cx[ncar], y, SC_CARD, SC_CARD_H, 7, sct * SC_SEC_ITEMS + k, ncar};
			car_w[ncar++] = cx - GAP + M;
			y += SC_CARD_H + 10;
		}
	float disc_ph = -1; // (aún llegando: tarjetas vacías que brillan)
	if (!DISC.n) {
		lab_t[nlab] = _("Descubrir"), lab_y[nlab++] = y, y += 20;
		disc_ph = y, y += SC_CARD_H + 10;
	}
	// géneros: un mosaico de dos columnas
	lab_t[nlab] = _("Géneros"), lab_y[nlab++] = y, y += 20;
	float gw = (BOT_W - 2 * M - 8) / 2;
	for (int i = 0; i < NG; i++)
		it[n++] = (ScItem){M + (i % 2) * (gw + 8), y + (i / 2) * 40, gw, 34, 3, i, -1};
	y += (NG + 1) / 2 * 40 + 6;
	if (SCH.nq) {
		lab_t[nlab] = _("Búsquedas recientes"), lab_y[nlab++] = y, y += 20;
		for (int i = 0; i < SCH.nq; i++)
			it[n++] = (ScItem){8, y, BOT_W - 16, 28, 4, i, -1}, y += 28;
	}
	float total = y + 8 + (mu_bar_shown() ? MU_BAR_H + 6 : 0); // (al final, lo que tapa el reproductor)
	// con la cruceta: al más cercano en esa dirección; los carruseles, hasta lo elegido
	if (SCV.hsel >= n)
		SCV.hsel = n - 1;
	if (U.buttons && !sheet) {
		u32 k = g_krepeat;
		const ScItem *c = &it[SCV.hsel];
		int best = -1;
		float bd = 1e9f;
		for (int i = 0; i < n && (k & (KEY_UP | KEY_DOWN)); i++) {
			float dy = it[i].y - c->y;
			if ((k & KEY_DOWN) ? dy <= 1 : dy >= -1)
				continue;
			float ix = it[i].x + it[i].w / 2, cxm = c->x + c->w / 2;
			if (it[i].car >= 0) // (en un carrusel, lo que se ve)
				ix = clampf(ix, M, BOT_W - M);
			float d = fabsf(dy) * 4 + fabsf(ix - cxm);
			if (d < bd)
				bd = d, best = i;
		}
		if (best >= 0)
			SCV.hsel = best;
		else if ((k & KEY_UP) && hdr_enter())
			return;
		if ((k & KEY_RIGHT) && SCV.hsel + 1 < n && it[SCV.hsel + 1].y == c->y)
			SCV.hsel++;
		if ((k & KEY_LEFT) && SCV.hsel > 0 && it[SCV.hsel - 1].y == c->y)
			SCV.hsel--;
		if (k & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
			const ScItem *e = &it[SCV.hsel];
			if (e->y - 26 < SCV.htarget)
				SCV.htarget = e->y - 26;
			if (e->y + e->h + 8 > SCV.htarget + VIEW_H)
				SCV.htarget = e->y + e->h + 8 - VIEW_H;
			if (e->car >= 0) { // (la x sin desplazar: la del contenido del carrusel)
				float bx = e->x + SCV.cx[e->car];
				if (bx - SCV.cxt[e->car] < M)
					SCV.cxt[e->car] = bx - M;
				if (bx + e->w - SCV.cxt[e->car] > BOT_W - M)
					SCV.cxt[e->car] = bx + e->w - (BOT_W - M);
			}
		}
	}
	// el dedo: de lado, el carrusel que hay debajo; si no, toda la página
	if (g_touch.down)
		SCV.dax = 0, SCV.dcar = -1;
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && !sheet) {
		if (!SCV.dax) {
			float cy = g_touch.sy - VIEW_Y + SCV.hoff;
			SCV.dcar = -1;
			for (int c = 0; c < ncar; c++)
				if (cy >= car_y[c] && cy < car_y[c] + SC_CARD_H)
					SCV.dcar = c;
			SCV.dax = SCV.dcar >= 0 && fabsf(g_touch.x - g_touch.sx) > fabsf(g_touch.y - g_touch.sy) ? 1 : 2;
		}
		if (SCV.dax == 1)
			SCV.cxt[SCV.dcar] -= g_touch.x - g_touch.px, SCV.cx[SCV.dcar] = SCV.cxt[SCV.dcar];
		else
			SCV.htarget -= g_touch.y - g_touch.py, SCV.hoff = SCV.htarget;
	}
	for (int c = 0; c < ncar; c++) {
		SCV.cxt[c] = clampf(SCV.cxt[c], 0, fmaxf(0, car_w[c] - BOT_W));
		SCV.cx[c] = approach(SCV.cx[c], SCV.cxt[c], 18);
	}
	SCV.htarget = clampf(SCV.htarget, 0, fmaxf(0, total - VIEW_H));
	SCV.hoff = approach(SCV.hoff, SCV.htarget, 18);
	const float oy = VIEW_Y - SCV.hoff;
	// dibujo: los títulos de sección (grandes, como en las apps de música)
	for (int k = 0; k < nlab; k++)
		text_draw_clip(lab_t[k], M, oy + lab_y[k], BOT_W - 2 * M, 0.54f, T.text);
	if (disc_ph >= 0)
		for (int k = 0; k < 4; k++) {
			float x = M + k * (SC_CARD + GAP), yy = oy + disc_ph;
			draw_rrect(x, yy, SC_CARD, SC_CARD, 8, T.surface);
			draw_shimmer_bar(x, yy, SC_CARD, SC_CARD, g_time + k * 0.2f);
			draw_rrect(x, yy + SC_CARD + 6, SC_CARD * 0.8f, 7, 3.5f, T.surface);
			draw_rrect(x, yy + SC_CARD + 17, SC_CARD * 0.5f, 6, 3, T.surface);
		}
	int run = -1;
	bool tap_ok = !sheet && SCV.dax != 1; // (al soltar un carrusel arrastrado, no se abre nada)
	for (int i = 0; i < n; i++) {
		const ScItem *e = &it[i];
		float x = e->x, yy = oy + e->y;
		if (yy + e->h < VIEW_Y || yy > VIEW_Y + VIEW_H || x + e->w < 0 || x > BOT_W)
			continue;
		bool foc = U.buttons && SCV.hsel == i, pr = touch_in(x, yy, e->w, e->h) && g_touch.sy >= VIEW_Y && SCV.dax != 1;
		if (e->kind == 0 || e->kind == 5 || e->kind == 6) { // un acceso: degradado de su color, icono y número
			u32 c = MU_ACC;
			int cnt = e->kind == 0 ? scl_count(SCL_LIKES) : e->kind == 5 ? SCN.n : nfol;
			const char *l = e->kind == 0 ? _("Me gusta") : e->kind == 5 ? _("Novedades") : _("Siguiendo");
			draw_rrect(x, yy, e->w, e->h, 10, pr ? T.surface2 : T.surface);
			draw_icon(e->kind == 0 ? IC_HEART : e->kind == 5 ? IC_SPARK : IC_USER, x + 16, yy + 15, 13, c);
			char nb[16];
			snprintf(nb, sizeof nb, "%d", cnt);
			text_draw_right(nb, x + e->w - 10, yy + 8, TS_SUB, T.text3);
			text_draw_clip(l, x + 10, yy + e->h - 8 - text_lineh(TS_BODY), e->w - 16, TS_BODY, T.text);
			if (e->kind == 5 && SCN.unseen)
				draw_circle(x + e->w - 8, yy + 6, 4, ST_SC);
			if (foc)
				draw_rrect_outline(x - 2, yy - 2, e->w + 4, e->h + 4, 13, 2, MU_ACC);
		} else if (e->kind == 1 || e->kind == 2 || e->kind == 7) { // una tarjeta: la carátula y, debajo, su nombre
			char t1[128], t2[64] = "";
			const char *art = "";
			IconId ic = IC_LIST;
			u32 col;
			if (e->kind == 1) {
				util_strlcpy(t1, scl_list_name(e->i), sizeof t1);
				int c = scl_count(e->i);
				snprintf(t2, sizeof t2, c == 1 ? _("1 canción") : _("%d canciones"), c);
				art = scl_list_art(e->i), col = art_tone(t1);
			} else if (e->kind == 2)
				util_strlcpy(t1, _("Nueva lista"), sizeof t1), ic = IC_PLUS, col = T.text2;
			else {
				const ScList *pl = &DISC.s[e->i / SC_SEC_ITEMS].it[e->i % SC_SEC_ITEMS];
				util_strlcpy(t1, pl->title, sizeof t1);
				snprintf(t2, sizeof t2, pl->count == 1 ? _("1 canción") : _("%d canciones"), pl->count);
				art = pl->art, col = art_tone(t1);
			}
			if (e->kind == 2) {
				draw_rrect(x, yy, SC_CARD, SC_CARD, 8, pr ? T.surface2 : T.surface);
				draw_rrect_outline(x + 6, yy + 6, SC_CARD - 12, SC_CARD - 12, 6, 1.2f, col_alpha(T.text3, 0.5f));
				draw_icon(IC_PLUS, x + SC_CARD / 2, yy + SC_CARD / 2, 20, T.text2);
			} else {
				draw_shadow(x + 2, yy + 3, SC_CARD - 4, SC_CARD, 8, T.shadow);
				draw_art(art, x, yy, SC_CARD, 8, col, ic);
				if (pr)
					draw_rrect(x, yy, SC_CARD, SC_CARD, 8, 0x30000000);
			}
			if (foc)
				draw_rrect_outline(x - 3, yy - 3, SC_CARD + 6, SC_CARD + 6, 10, 2, MU_ACC);
			g_clip_ell = true;
			text_draw_clip(t1, x, yy + SC_CARD + 4, SC_CARD, TS_SUB, T.text);
			text_draw_clip(t2, x, yy + SC_CARD + 4 + text_lineh(TS_SUB), SC_CARD, 0.36f, T.text3);
			g_clip_ell = false;
		} else if (e->kind == 3) { // un género: un mosaico de color
			draw_rrect(x, yy, e->w, e->h, 9, pr ? T.surface2 : T.surface);
			draw_rrect(x + 8, yy + 9, 3, e->h - 18, 1.5f, MU_ACC);
			text_draw_clip(_(G[e->i][0]), x + 18, yy + (e->h - text_lineh(TS_BODY)) / 2, e->w - 26, TS_BODY, T.text);
			if (foc)
				draw_rrect_outline(x - 2, yy - 2, e->w + 4, e->h + 4, 11, 2, MU_ACC);
		} else { // una búsqueda reciente
			if (foc || pr)
				draw_rrect(x, yy + 1, e->w, e->h - 2, 10, T.surface);
			if (foc)
				draw_rrect_outline(x, yy + 1, e->w, e->h - 2, 10, 1.5f, MU_ACC);
			draw_icon(IC_CLOCK, x + 16, yy + e->h / 2, 12, T.text3);
			text_draw_clip(SCH.q[e->i], x + 32, yy + (e->h - text_lineh(TS_BODY)) / 2, e->w - 56, TS_BODY, T.text);
			draw_icon(IC_CHEV_RIGHT, x + e->w - 12, yy + e->h / 2, 10, T.text3);
		}
		if (tap_ok && g_touch.sy >= VIEW_Y && tap(x, yy, e->w, e->h))
			run = i, SCV.hsel = i;
	}
	if (!sheet && U.buttons && (g_kdown & KEY_A))
		run = SCV.hsel;
	if (run < 0)
		return;
	const ScItem *e = &it[run];
	if (e->kind == 5)
		sc_open(LK_NEW, NULL, _("Novedades"), 0);
	else if (e->kind == 6)
		sc_open(LK_FOLLOWS, NULL, _("Artistas que sigues"), 0);
	else if (e->kind == 0)
		sc_open(LK_LIKES, NULL, _("Me gusta"), 0);
	else if (e->kind == 1)
		sc_open(LK_MINE, NULL, scl_list_name(e->i), e->i);
	else if (e->kind == 2)
		U.want_sclist = 1, SCV.am_t.id[0] = 0; // (una lista vacía)
	else if (e->kind == 7) {
		const ScList *pl = &DISC.s[e->i / SC_SEC_ITEMS].it[e->i % SC_SEC_ITEMS];
		sc_open_art(LK_SC, pl->id, pl->title, 0, pl->art);
	} else {
		char q[96];
		util_strlcpy(q, e->kind == 3 ? G[e->i][1] : SCH.q[e->i], sizeof q);
		sc_go(q);
	}
}

static void sc_bottom(void)
{
	sc_poll();
	if (!SCV.t)
		return;
	scl_load();
	bool sheet = SCV.om || SCV.am || SCV.lm || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	// cabecera: al inicio (o atrás), las opciones de la lista, la búsqueda y «En la consola». En el perfil de un
	// artista, en lugar del nombre (que va arriba), sus secciones: populares, canciones, álbumes y listas
	bool art_pg = SCV.view == SV_LIST && SCV.lk == LK_ARTIST;
	static ScList *alb, *apls;
	if (!alb && (!(alb = malloc(sizeof *alb * SC_MAX)) || !(apls = malloc(sizeof *apls * SC_MAX))))
		return;
	int nalb = 0, napls = 0, tabs[4], ntab = 0;
	if (art_pg) {
		for (int k = 0; k < SCV.napl; k++)
			if (SCV.apl[k].album)
				alb[nalb++] = SCV.apl[k];
			else
				apls[napls++] = SCV.apl[k];
		if (SCV.ntop)
			tabs[ntab++] = 0;
		if (SCV.npt > SCV.ntop)
			tabs[ntab++] = 1;
		if (nalb)
			tabs[ntab++] = 2;
		if (napls)
			tabs[ntab++] = 3;
		int k = 0;
		while (k < ntab && tabs[k] != SCV.atab)
			k++;
		if (k == ntab && ntab)
			SCV.atab = tabs[0];
	}
	const char *cl = _("En la consola");
	bool home = SCV.view == SV_HOME;
	float cw = text_width(cl, TS_SUB) + 34, cx = art_pg ? BOT_W + 4 : BOT_W - 8 - cw; // (en el perfil, sin «En la consola»)
	float sx = home ? BOT_W - 34 : cx - 34; // (al inicio, la lupa en la esquina: «En la consola» va en el centro)
	bool mine = SCV.view == SV_LIST && (SCV.lk == LK_LIKES || SCV.lk == LK_MINE);
	float dx = sx - 30; // (⋮ de la lista)
	if (SCV.view != SV_HOME) {
		bool tabbed = art_pg && ntab > 1;
		float bw = tabbed ? 30 : fminf(170, dx - 6); // (lo que vuelve atrás: sin pisar los botones de la derecha)
		tab_header_w(tabbed ? "" : SCV.view == SV_LIST ? SCV.list_title : SCV.q, true, dx - 40);
		if (tabbed) {
			static const char *const TL[4] = {N_("Populares"), N_("Canciones"), N_("Álbumes"), N_("Listas")};
			const char *opts[4];
			int cur = 0;
			for (int k = 0; k < ntab; k++) {
				opts[k] = _(TL[tabs[k]]);
				if (tabs[k] == SCV.atab)
					cur = k;
			}
			float sw = (dx - 4 - 34) / ntab;
			int r = segmented(34, 5, sw * ntab, 22, opts, ntab, cur, false);
			for (int k = 0; k < ntab; k++)
				if (!sheet && hdr_hit(34 + k * sw, 5, sw, 22))
					r = k;
			if (!sheet && (g_kdown & (KEY_L | KEY_ZL)) && cur > 0)
				r = cur - 1;
			if (!sheet && (g_kdown & (KEY_R | KEY_ZR)) && cur < ntab - 1)
				r = cur + 1;
			if (r >= 0 && r != cur)
				SCV.atab = tabs[r], SCV.lp.sel = 0, SCV.lp.off = SCV.lp.target = 0;
		}
		if (!sheet && (tap(0, 0, bw, VIEW_Y) || (g_kdown & KEY_B))) {
			g_kdown &= ~KEY_B;
			if (SCV.view == SV_LIST && sc_artist_restore()) // (de un álbum abierto desde un perfil: al perfil)
				return;
			SCV.view = SCV.view == SV_LIST ? SCV.back : SV_HOME;
			return;
		}
	} else {
		// al inicio: SoundCloud | En la consola, en el centro (como el control segmentado de iOS)
		tab_header_w("", false, 0);
		const char *opts[2] = {"SoundCloud", cl};
		const float sgw = 180, sgx = (BOT_W - sgw) / 2, sgy = 5, sgh = 22, sgs = sgw / 2;
		draw_rrect(sgx, sgy, sgw, sgh, sgh / 2, T.dark ? T.surface2 : col_hex(0xE5E5EA));
		draw_shadow(sgx + 2, sgy + 3, sgs - 4, sgh - 4, 9, col_alpha(T.shadow, 0.6f));
		draw_rrect_vgrad(sgx + 2, sgy + 2, sgs - 4, sgh - 4, 9, T.dark ? col_hex(0x48484A) : col_hex(0xFFFFFF), T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF));
		if (touch_in(sgx + sgs, sgy, sgs, sgh))
			draw_rrect(sgx + sgs + 2, sgy + 2, sgs - 4, sgh - 4, 9, col_alpha(T.text, 0.06f));
		for (int k = 0; k < 2; k++)
			text_draw_center_clip(opts[k], sgx + k * sgs + sgs / 2, sgy + (sgh - text_lineh(TS_SUB)) / 2, sgs - 6, TS_SUB, k ? T.text2 : T.text);
		if (!sheet && hdr_hit(sgx + sgs, sgy, sgs, sgh)) {
			SCV.local = true;
			return;
		}
		if ((g_kdown & KEY_B) && !sheet) {
			hm_show();
			return;
		}
	}
	if (SCV.view == SV_RESULTS) { // solo artistas verificados (o L): se vuelve a buscar
		bool on = SCS.verified;
		draw_circle(dx + 13, 16, 12, touch_in(dx, 2, 26, 28) ? T.surface2 : on ? col_alpha(MU_ACC, 0.25f) : T.surface);
		if (on)
			draw_verified(dx + 13, 16, 7);
		else {
			draw_ring(dx + 13, 16, 6.5f, 1.4f, T.text3);
			draw_line(dx + 9.5f, 16.2f, dx + 12, 18.6f, 1.4f, T.text3);
			draw_line(dx + 12, 18.6f, dx + 16.5f, 13.6f, 1.4f, T.text3);
		}
		if (!sheet && hdr_hit(dx + 1, 4, 24, 24)) {
			SCS.verified = !SCS.verified, scs_save();
			toast_icon(SCS.verified ? _("Solo verificados") : _("Todos los resultados"), IC_CHECK, SCS.verified ? MU_ACC : T.text2);
			sc_go(SCV.q);
		}
	}
	if (SCV.view == SV_LIST) {
		draw_circle(dx + 13, 16, 12, touch_in(dx, 2, 26, 28) ? T.surface2 : T.surface);
		draw_icon(IC_DOTS, dx + 13, 16, 14, T.text2);
		if (!sheet && hdr_hit(dx + 1, 4, 24, 24))
			SCV.lm = SCV.lm_just = true, SCV.lm_sel = 0;
	}
	if (home) { // reconocer canciones: el botón rosa de la onda, junto a la lupa
		float wx = dx + 13;
		draw_circle(wx, 16, 12, touch_in(dx, 2, 26, 28) ? col_lerp(SID_ACC, 0xFF000000, 0.2f) : SID_ACC);
		sid_wave(wx, 16, 13, 0, 0xFFFFFFFF);
		if (!sheet && hdr_hit(dx + 1, 4, 24, 24)) {
			rc_open();
			return;
		}
	}
	draw_circle(sx + 13, 16, 12, touch_in(sx, 2, 26, 28) ? T.surface2 : T.surface);
	draw_icon(IC_SEARCH, sx + 13, 16, 14, T.text2);
	if (!sheet && (hdr_hit(sx + 1, 4, 24, 24) || (g_kdown & KEY_X)))
		U.want_scq = true;
	if (!art_pg && !home) {
		draw_rrect(cx, 5, cw, 22, 11, touch_in(cx, 3, cw, 26) ? T.surface2 : T.surface);
		draw_icon(IC_FOLDER, cx + 14, 16, 12, MU_ACC);
		text_draw(cl, cx + 26, 16 - text_lineh(TS_SUB) / 2, TS_SUB, T.text);
		if (!sheet && hdr_hit(cx, 5, cw, 22)) {
			SCV.local = true;
			return;
		}
	}
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	if (SCV.view == SV_HOME) {
		sc_home(sheet);
		gfx_clip_off();
		if (sheet)
			g_kdown = kd, g_krepeat = kr, g_touch = tc;
		return;
	}
	// resultados (canciones, artistas y playlists), una lista o la página de un artista (sus populares primero, luego
	// las demás canciones y sus listas y álbumes). Cada fila, con su carátula (los artistas, en redondo)
	bool res = SCV.view == SV_RESULTS;
	List *l = res ? &SCV.lr : &SCV.lp;
	const ScTrack *trk = res ? SCV.t : SCV.pt;
	bool placeholder = !res && mine && !SCV.sv_fresh; // (guardada, aún sin llegar: se ve lo guardado)
	bool fol = !res && SCV.lk == LK_FOLLOWS;
	const ScArtist *arts = fol ? SCV.fa : SCV.a; // (artistas: de la búsqueda o los que se siguen)
	const ScList *pls = res ? SCV.l : SCV.apl;
	int ntr = fol ? 0 : placeholder ? SCV.nsv : res ? SCV.nt : SCV.npt, nar = res ? SCV.na : fol ? SCV.nfa : 0,
	    npl = res ? SCV.nl : art_pg ? SCV.napl : 0, cnt = ntr + nar + npl;
	bool agrid = false; // (en el perfil: álbumes y listas en cuadrícula)
	if (art_pg && ntab) {
		if (SCV.atab == 0)
			ntr = SCV.ntop, npl = 0;
		else if (SCV.atab == 1)
			trk = SCV.pt + SCV.ntop, ntr = SCV.npt - SCV.ntop, npl = 0;
		else
			ntr = 0, pls = SCV.atab == 2 ? alb : apls, npl = SCV.atab == 2 ? nalb : napls, agrid = true;
		cnt = ntr + npl;
	}
	const float RH = 44, AS = 34;
	// la búsqueda, como en Spotify: arriba, las pestañas (L y R, o con el dedo); en «Todo», el resultado principal y
	// luego canciones, artistas, álbumes y playlists, cada sección con su título
	const float BAND = res ? 30 : 0, CAP = 18;
	static short rmap[SC_RMAX];
	static bool rcap[SC_RMAX];
	static float rys[SC_RMAX];
	int gcnt = cnt; // (los índices globales: canciones, artistas y listas)
	float rtotal = 0;
	if (res) {
		static const char *const RT[5] = {N_("Todo"), N_("Canciones"), N_("Artistas"), N_("Álbumes"), N_("Playlists")};
		float tw5[5], sum = 0, gap = 5;
		for (int k = 0; k < 5; k++)
			tw5[k] = text_width(_(RT[k]), TS_SUB), sum += tw5[k];
		float pad = fminf(20, (BOT_W - 20 - sum - 4 * gap) / 5), x = 10, by = VIEW_Y + 4, bh = 22;
		int hit = -1;
		for (int k = 0; k < 5; k++) {
			float w = tw5[k] + pad;
			bool on = k == SCV.rtab;
			draw_rrect(x, by, w, bh, bh / 2, on ? T.text : touch_in(x, by, w, bh) && !sheet ? T.surface2 : T.surface);
			text_draw_center(_(RT[k]), x + w / 2, by + bh / 2 - text_lineh(TS_SUB) / 2, TS_SUB, on ? T.bg : T.text2);
			if (!sheet && tap(x, by, w, bh))
				hit = k;
			x += w + gap;
		}
		if (!sheet && (g_kdown & (KEY_L | KEY_ZL)))
			hit = (SCV.rtab + 4) % 5;
		if (!sheet && (g_kdown & (KEY_R | KEY_ZR)))
			hit = (SCV.rtab + 1) % 5;
		if (hit >= 0 && hit != SCV.rtab)
			SCV.rtab = hit, l->sel = 0, l->off = l->target = 0;
		cnt = sc_rmap(SCV.rtab, rmap, rcap);
		for (int i = 0; i < cnt; i++) {
			if (rcap[i])
				rtotal += CAP;
			rys[i] = rtotal, rtotal += RH;
		}
		list_update_v(l, cnt, rys, RH, rtotal, BAND);
		gfx_clip(0, VIEW_Y + BAND, BOT_W, VIEW_H - BAND);
	} else if (!agrid)
		list_update(l, cnt, RH);
	else if (cnt) { // álbumes o listas del artista: tres por fila, con su carátula, año y canciones
		const int C = 3;
		const float M = 12, G = 10, CW = (BOT_W - 2 * M - (C - 1) * G) / C, CH = CW + 32;
		int rows = (cnt + C - 1) / C;
		float total = rows * (CH + 8) + 8 + (mu_bar_shown() ? MU_BAR_H + 6 : 0);
		if (U.buttons && !sheet) {
			u32 k = g_krepeat;
			if ((k & KEY_RIGHT) && l->sel + 1 < cnt)
				l->sel++;
			if ((k & KEY_LEFT) && l->sel > 0)
				l->sel--;
			if ((k & KEY_DOWN) && l->sel + C < cnt)
				l->sel += C;
			else if ((k & KEY_DOWN) && l->sel / C < rows - 1)
				l->sel = cnt - 1;
			if (k & KEY_UP) {
				if (l->sel >= C)
					l->sel -= C;
				else
					hdr_enter();
			}
			if (k & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
				float cy = 8 + (l->sel / C) * (CH + 8);
				if (cy - 8 < l->target)
					l->target = cy - 8;
				if (cy + CH + 8 > l->target + VIEW_H)
					l->target = cy + CH + 8 - VIEW_H;
			}
		}
		if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && !sheet)
			l->target -= g_touch.y - g_touch.py, l->off = l->target;
		l->target = clampf(l->target, 0, fmaxf(0, total - VIEW_H));
		l->off = approach(l->off, l->target, 18);
		int open_i = -1;
		for (int i = 0; i < cnt; i++) {
			float x = M + (i % C) * (CW + G), y = VIEW_Y + 8 + (i / C) * (CH + 8) - l->off;
			if (y + CH < VIEW_Y || y > VIEW_Y + VIEW_H)
				continue;
			const ScList *p = &pls[i];
			bool foc = U.buttons && l->sel == i, pr = touch_in(x, y, CW, CH) && g_touch.sy >= VIEW_Y && !sheet;
			draw_shadow(x + 2, y + 3, CW - 4, CW, 8, T.shadow);
			draw_art(p->art, x, y, CW, 8, T.text3, IC_LIST);
			if (pr)
				draw_rrect(x, y, CW, CW, 8, 0x30000000);
			if (foc)
				draw_rrect_outline(x - 3, y - 3, CW + 6, CW + 6, 10, 2, MU_ACC);
			g_clip_ell = !foc;
			text_draw_clip(p->title, x, y + CW + 4, CW, TS_SUB, T.text);
			char sub[48];
			snprintf(sub, sizeof sub, p->count == 1 ? _("%s · 1 canción") : _("%s · %d canciones"), p->year[0] ? p->year : (p->album ? _("Álbum") : _("Playlist")), p->count);
			text_draw_clip(sub, x, y + CW + 4 + text_lineh(TS_SUB), CW, 0.36f, T.text3);
			g_clip_ell = false;
			if (!sheet && g_touch.sy >= VIEW_Y && tap(x, y, CW, CH))
				open_i = i, l->sel = i;
		}
		if (!sheet && U.buttons && (g_kdown & KEY_A) && l->sel < cnt)
			open_i = l->sel;
		if ((g_kdown & KEY_Y) && !sheet && l->sel < cnt) // (Y: abrir también, no hay más opciones)
			open_i = l->sel;
		if (open_i >= 0) {
			sc_artist_save();
			ScList p = pls[open_i];
			sc_open_art(LK_SC, p.id, p.title, 0, p.art);
			gfx_clip_off();
			if (sheet)
				g_kdown = kd, g_krepeat = kr, g_touch = tc;
			return;
		}
	}
	if (!cnt) {
		if (SCV.st == SCQ_BUSY && SCV.want) { // cargando: el esqueleto de las filas, con un brillo que lo recorre
			for (int k = 0; k < 5; k++) {
				float yy = VIEW_Y + BAND + 6 + k * RH, ph = g_a11y.reduce_motion ? 0.5f : g_time * 0.8f - k * 0.12f;
				draw_shimmer_bar(10, yy + 4, AS, AS, ph);
				draw_shimmer_bar(10 + AS + 10, yy + 9, 150 - k * 12, 10, ph);
				draw_shimmer_bar(10 + AS + 10, yy + 25, 90 + (k % 2) * 30, 8, ph);
			}
		}
		else if (SCV.st == SCQ_ERR && !mine && SCV.lk != LK_NEW)
			empty_state(IC_CLOSE, res ? _("No se pudo buscar") : _("No se pudo cargar"), sc_err_text(SCV.err));
		else if (fol)
			empty_state(IC_USER, _("No sigues a ningún artista"), _("En la página de un artista, ⋮ > Seguir. Cuando publique contenido nuevo, i3DS te avisará."));
		else if (!res && SCV.lk == LK_NEW)
			empty_state(IC_SPARK, _("Estás al día"), _("Cuando un artista que sigues publique contenido nuevo, aparecerá aquí."));
		else if (mine)
			empty_state(SCV.lk == LK_LIKES ? IC_HEART : IC_LIST, _("Aún no hay canciones"),
			            _("Pulsa Y en una canción para marcarla con «Me gusta» o añadirla a una lista."));
		else if (res && SCS.verified)
			empty_state(IC_CHECK, _("Sin resultados verificados"), _("No hay resultados verificados para esta búsqueda. Toca el filtro de arriba para ver todos los resultados."));
		else
			empty_state(IC_SEARCH, _("Sin resultados"), _("Prueba con otras palabras."));
	}
	MusicState ms;
	music_get(&ms);
	Touch tband = g_touch;
	bool masked = res && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + BAND;
	if (masked)
		memset(&g_touch, 0, sizeof g_touch);
	int top_i = res && SCV.rtab == 0 && cnt && rcap[0] && sc_top_result() == rmap[0] ? 0 : -1; // (el resultado principal)
	for (int i = 0; i < (agrid ? 0 : cnt); i++) {
		float y = res ? VIEW_Y + BAND + rys[i] - l->off : VIEW_Y + i * RH - l->off;
		if (y + RH < VIEW_Y || y - CAP > VIEW_Y + VIEW_H)
			continue;
		int g = res ? rmap[i] : i; // (su índice global)
		if (res && rcap[i]) { // el título de la sección
			const char *ct = i == top_i ? _("RESULTADO PRINCIPAL") : g < ntr ? _("CANCIONES") : g < ntr + nar ? _("ARTISTAS") : pls[g - ntr - nar].album ? _("ÁLBUMES") : _("PLAYLISTS");
			text_draw(ct, 20, y - CAP + 4, TS_CAPS, T.text3);
		}
		if (i == top_i) // (en su tarjeta)
			draw_rrect(6, y + 1, BOT_W - 12, RH - 2, 10, col_alpha(T.text, 0.06f));
		bool was = l->sel == i;
		bool t = row(l, i, y, RH);
		char t1[160], t2[200];
		const char *art = "";
		float ar = 5;
		IconId ic = IC_SPEAKER;
		u32 col;
		bool liked = false, now = false;
		const char *lid = NULL;
		int s1 = -1, s2 = -1; // (verificado: dónde va la insignia, en el título o en la línea de debajo)
		bool lock_ = false;
		if (g < ntr) {
			const char *id, *title, *artist;
			u32 dur;
			bool prev = false;
			if (placeholder)
				id = SCV.sv[i].id, title = SCV.sv[i].title, artist = SCV.sv[i].artist, dur = SCV.sv[i].dur_ms, art = SCV.sv[i].art;
			else
				id = trk[g].id, title = trk[g].title, artist = trk[g].artist, dur = trk[g].dur_ms, prev = trk[g].preview, art = trk[g].art;
			util_strlcpy(t1, title, sizeof t1);
			char d[16], pc[16];
			mu_fmt(dur, d, sizeof d);
			if (art_pg && !placeholder) { // (en su página: populares, con sus reproducciones; las demás, con el año)
				fmt_count(trk[i].plays, pc, sizeof pc);
				if (SCV.atab == 0 && ntab)
					snprintf(t2, sizeof t2, _("%d · %s reproducciones · %s"), i + 1, pc, d);
				else
					snprintf(t2, sizeof t2, "%.4s · %s", trk[i].created, d);
			} else {
				snprintf(t2, sizeof t2, "%s%s%s", artist, artist[0] ? " · " : "", d);
				if (!placeholder && trk[g].verified && artist[0])
					s2 = (int)strlen(artist);
			}
			if (prev)
				strncat(t2, _(" · Fragmento de 30 s"), sizeof t2 - strlen(t2) - 1);
			if (!placeholder && trk[g].locked) // (con DRM: se ve, pero no se puede escuchar)
				snprintf(t2, sizeof t2, "%s", _("Protegida: solo en la app oficial de SoundCloud")), s2 = -1, lock_ = true;
			now = mu_on() && !strncmp(ms.name, "sc:", 3) && !strcmp(ms.name + 3, id);
			liked = scl_liked(id);
			lid = id;
			col = art_tone(artist);
		} else if (g < ntr + nar) {
			const ScArtist *a = &arts[g - ntr];
			util_strlcpy(t1, a->name, sizeof t1);
			char fc[16];
			fmt_count(a->followers, fc, sizeof fc);
			if (fol)
				util_strlcpy(t2, _("Artista · Siguiendo"), sizeof t2);
			else
				snprintf(t2, sizeof t2, a->tracks == 1 ? _("Artista · %s seguidores · 1 canción") : _("Artista · %s seguidores · %d canciones"), fc, a->tracks);
			if (!fol && scl_following(a->id))
				strncat(t2, _(" · Siguiendo"), sizeof t2 - strlen(t2) - 1);
			art = fol ? SCV.fa_art[g - ntr] : a->art, ar = AS / 2, ic = IC_USER, col = art_tone(a->name);
			if (!fol && a->verified)
				s1 = (int)strlen(t1);
		} else {
			const ScList *p = &pls[g - ntr - nar];
			util_strlcpy(t1, p->title, sizeof t1);
			const char *kind = p->album ? _("Álbum") : _("Playlist");
			if (art_pg)
				snprintf(t2, sizeof t2, p->count == 1 ? _("%s · 1 canción") : _("%s · %d canciones"), kind, p->count);
			else {
				snprintf(t2, sizeof t2, p->count == 1 ? _("%s · %s · 1 canción") : _("%s · %s · %d canciones"), kind, p->user, p->count);
				const char *u = strstr(t2, p->user);
				if (p->verified && u && p->user[0])
					s2 = (int)(u - t2 + strlen(p->user));
			}
			art = p->art, ic = IC_LIST, col = art_tone(p->title);
		}
		float ax = 14, ay = y + (RH - AS) / 2;
		draw_art(art, ax, ay, AS, ar, col, ic);
		if (now) { // lo que suena: la carátula, oscurecida, con tres barras que bailan
			draw_rrect(ax, ay, AS, AS, ar, 0x90000000);
			bool pl = ms.st == MU_PLAY && !ms.loading;
			for (int k = 0; k < 3; k++) {
				float hh = pl ? 6 + 9 * fabsf(sinf(g_time * (4.1f + k * 1.3f) + k * 1.7f)) : 4;
				draw_rrect(ax + AS / 2 - 8 + k * 6, ay + AS / 2 + 8 - hh, 4, hh, 1.5f, ST_SC);
			}
		}
		float tx = ax + AS + 10, tw = BOT_W - tx - (liked ? 50 : 36);
		g_clip_ell = l->sel != i;
		if (lock_)
			draw_rrect(ax, ay, AS, AS, ar, 0x80000000), draw_icon(IC_LOCK, ax + AS / 2, ay + AS / 2, 13, 0xD0FFFFFF);
		if (s1 >= 0)
			text_badge(t1, s1, tx, y + 7, tw, TS_BODY, now ? ST_SC : T.text);
		else
			text_draw_clip(t1, tx, y + 7, tw, TS_BODY, now ? ST_SC : lock_ ? T.text3 : T.text);
		if (s2 >= 0)
			text_badge(t2, s2, tx, y + 25, tw, TS_SUB, T.text3);
		else
			text_draw_clip(t2, tx, y + 25, tw, TS_SUB, T.text3);
		g_clip_ell = false;
		if (!was && l->sel != i + 1 && i + 1 < cnt && !(res && rcap[i + 1]) && i != top_i) // (una línea fina entre filas, desde el texto)
			draw_rect(tx, y + RH - 0.5f, BOT_W - tx - 10, 1, col_alpha(T.text3, 0.18f));
		if (liked)
			like_heart(lid, BOT_W - 48, y + RH / 2, 11, MU_ACC);
		if (l->sel == i) {
			draw_circle(BOT_W - 24, y + RH / 2, 11, col_alpha(MU_ACC, 0.3f));
			draw_icon(IC_DOTS, BOT_W - 24, y + RH / 2, 14, MU_ACC);
		}
		bool open = (t && was) || activate(l, i);
		if (t && was && g_touch.px > BOT_W - 44)
			SCV.om = SCV.om_just = true, SCV.om_sel = 0, SCV.om_i = g;
		else if (open) {
			if (g < ntr) {
				if (placeholder)
					toast_icon(_("Cargando la lista…"), IC_CLOCK, T.text2);
				else
					sc_play(trk, ntr, g, false);
			} else if (g < ntr + nar)
				sc_open_art(LK_ARTIST, arts[g - ntr].id, arts[g - ntr].name, 0, fol ? SCV.fa_art[g - ntr] : arts[g - ntr].art);
			else
				sc_open_art(LK_SC, pls[g - ntr - nar].id, pls[g - ntr - nar].title, 0, pls[g - ntr - nar].art);
		}
	}
	if (masked)
		g_touch = tband;
	gfx_clip_off();
	if ((g_kdown & KEY_Y) && cnt && !SCV.om && !agrid)
		SCV.om = SCV.om_just = true, SCV.om_sel = 0, SCV.om_i = res && l->sel < cnt ? rmap[l->sel] : l->sel;
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	// opciones de una fila
	{
		enum { A_PLAY, A_SHUF, A_LIKE, A_ADD, A_REMOVE, A_ARTIST, A_DL, A_OPEN, A_FOLLOW };
		IconId ic[8];
		const char *lab[8];
		u32 col[8];
		int act[8], n = 0;
		char title[160] = "";
		int i = SCV.om_i;
		const ScTrack *st_ = i >= 0 && i < ntr && !placeholder ? &trk[i] : NULL;
		if (st_) {
			util_strlcpy(title, st_->title, sizeof title);
			bool lk = scl_liked(st_->id);
			ic[n] = IC_SPEAKER, lab[n] = _("Reproducir"), col[n] = MU_ACC, act[n++] = A_PLAY;
			ic[n] = IC_SPARK, lab[n] = _("Reproducir en aleatorio"), col[n] = T.text, act[n++] = A_SHUF;
			ic[n] = IC_HEART, lab[n] = lk ? _("Quitar de «Me gusta»") : _("Me gusta"), col[n] = lk ? T.text : MU_ACC, act[n++] = A_LIKE;
			ic[n] = IC_PLUS, lab[n] = _("Añadir a una lista…"), col[n] = T.text, act[n++] = A_ADD;
			if (!res && SCV.lk == LK_MINE)
				ic[n] = IC_CLOSE, lab[n] = _("Quitar de esta lista"), col[n] = T.text, act[n++] = A_REMOVE;
			if (st_->uid[0] && !(SCV.view == SV_LIST && SCV.lk == LK_ARTIST))
				ic[n] = IC_USER, lab[n] = _("Ir al artista"), col[n] = T.text, act[n++] = A_ARTIST;
			if (st_->downloadable)
				ic[n] = IC_DOWNLOAD, lab[n] = _("Descargar a la SD"), col[n] = T.text, act[n++] = A_DL;
		} else if (i >= ntr && i < gcnt) {
			util_strlcpy(title, i < ntr + nar ? arts[i - ntr].name : pls[i - ntr - nar].title, sizeof title);
			ic[n] = i < ntr + nar ? IC_USER : IC_LIST, lab[n] = _("Abrir"), col[n] = MU_ACC, act[n++] = A_OPEN;
			if (i < ntr + nar) {
				bool f = scl_following(arts[i - ntr].id);
				ic[n] = f ? IC_CLOSE : IC_SPARK, lab[n] = f ? _("Dejar de seguir") : _("Seguir (avisar de nuevas publicaciones)"), col[n] = T.text, act[n++] = A_FOLLOW;
			}
		}
		if (!n)
			SCV.om = false;
		int r = sheet_list(&SCV.om, &SCV.om_just, &SCV.om_anim, &SCV.om_sel, title, ic, lab, col, n);
		if (r >= 0) {
			int a = act[r];
			if (a == A_PLAY || a == A_SHUF)
				sc_play(trk, ntr, i, a == A_SHUF);
			else if (a == A_LIKE)
				sc_toggle_like(st_);
			else if (a == A_ADD)
				SCV.am_t = *st_, SCV.am = SCV.am_just = true, SCV.am_sel = 0;
			else if (a == A_REMOVE) {
				scl_remove(SCV.mine, st_->id);
				toast_icon(_("Quitada de la lista"), IC_CHECK, T.text2);
				sc_refresh_saved();
			} else if (a == A_ARTIST)
				sc_open(LK_ARTIST, st_->uid, st_->artist, 0);
			else if (a == A_DL) {
				int e = sc_download(st_->id);
				if (e == 0)
					toast_icon(_("Descargando en /Music/SoundCloud…"), IC_DOWNLOAD, MU_ACC);
				else
					toast_icon(e == 1 ? _("Espera a que termine la descarga en curso") : _("No se pudo descargar"), IC_CLOSE, T.danger);
			} else if (a == A_FOLLOW)
				sc_toggle_follow(arts[i - ntr].id, arts[i - ntr].name, arts[i - ntr].art);
			else if (a == A_OPEN) {
				if (i < ntr + nar)
					sc_open_art(LK_ARTIST, arts[i - ntr].id, arts[i - ntr].name, 0, arts[i - ntr].art);
				else
					sc_open_art(LK_SC, pls[i - ntr - nar].id, pls[i - ntr - nar].title, 0, pls[i - ntr - nar].art);
			}
		}
	}
	// añadir a una lista: las propias y «Nueva lista…»
	{
		IconId ic[SCL_LISTS + 1];
		const char *lab[SCL_LISTS + 1];
		u32 col[SCL_LISTS + 1];
		int n = 0, nl = scl_nlists();
		for (int k = 0; k < nl; k++)
			ic[n] = scl_has(k, SCV.am_t.id) ? IC_CHECK : IC_LIST, lab[n] = scl_list_name(k), col[n++] = T.text;
		if (nl < SCL_LISTS)
			ic[n] = IC_PLUS, lab[n] = _("Nueva lista…"), col[n++] = MU_ACC;
		int r = sheet_list(&SCV.am, &SCV.am_just, &SCV.am_anim, &SCV.am_sel, _("Añadir a una lista"), ic, lab, col, n);
		if (r >= 0 && r < nl) {
			int e = scl_add(r, &SCV.am_t);
			char m[160];
			snprintf(m, sizeof m, e > 0 ? _("Añadida a «%s»") : e == 0 ? _("Ya estaba en «%s»") : _("«%s» está llena"), scl_list_name(r));
			toast_icon(m, e > 0 ? IC_CHECK : IC_INFO, e > 0 ? T.ok : T.text2);
			sc_refresh_saved();
		} else if (r >= 0)
			U.want_sclist = 1; // (se crea y se añade, tras el teclado)
	}
	// opciones de la lista abierta
	{
		enum { L_PLAY, L_SHUF, L_REN, L_DEL, L_FOLLOW };
		IconId ic[5];
		const char *lab[5];
		u32 col[5];
		int act[5], n = 0;
		if (SCV.view == SV_LIST && SCV.lk == LK_ARTIST) {
			bool f = scl_following(SCV.aid);
			ic[n] = f ? IC_CLOSE : IC_SPARK, lab[n] = f ? _("Dejar de seguir") : _("Seguir (avisar de nuevas publicaciones)"), col[n] = f ? T.text : 0xFF0055FF, act[n++] = L_FOLLOW;
		}
		if (SCV.view == SV_LIST && SCV.npt) {
			ic[n] = IC_SPEAKER, lab[n] = _("Reproducir todo"), col[n] = MU_ACC, act[n++] = L_PLAY;
			ic[n] = IC_SPARK, lab[n] = _("Reproducir en aleatorio"), col[n] = T.text, act[n++] = L_SHUF;
		}
		if (SCV.view == SV_LIST && SCV.lk == LK_MINE) {
			ic[n] = IC_EDIT, lab[n] = _("Cambiar el nombre"), col[n] = T.text, act[n++] = L_REN;
			ic[n] = IC_TRASH, lab[n] = _("Eliminar la lista"), col[n] = T.danger, act[n++] = L_DEL;
		}
		if (!n)
			SCV.lm = false;
		int r = sheet_list(&SCV.lm, &SCV.lm_just, &SCV.lm_anim, &SCV.lm_sel, SCV.list_title, ic, lab, col, n);
		if (r >= 0) {
			int a = act[r];
			if (a == L_PLAY || a == L_SHUF)
				sc_play(SCV.pt, SCV.npt, 0, a == L_SHUF);
			else if (a == L_REN)
				U.want_sclist = 2;
			else if (a == L_FOLLOW)
				sc_toggle_follow(SCV.aid, SCV.list_title, SCV.artist.a.art);
			else if (a == L_DEL) {
				char msg[200];
				snprintf(msg, sizeof msg, _("Se eliminará la lista «%s». Las canciones siguen en SoundCloud."), SCV.list_title);
				dialog_open(DLG_SCDEL, _("¿Eliminar la lista?"), msg, _("Eliminar"), true);
			}
		}
	}
}

// ---- Música: la biblioteca (mlib) por canciones, artistas, álbumes y lo que no tiene etiquetas. A reproduce desde ahí
// la lista que se ve; Y, las opciones (ocultar, eliminar, ir a la carpeta); ⋮ en la cabecera, buscar de nuevo, dónde
// buscar y ver las ocultas. Todo lo de ocultar o borrar es opcional: la biblioteca solo lo apunta
enum { MLT_SONGS, MLT_ARTISTS, MLT_ALBUMS, MLT_NOTAG };
static struct {
	bool init;
	int tab, level;       // level 0: la lista de la pestaña; 1: los álbumes de un artista; 2: las canciones de un álbum
	char artist[64], album[64];
	List l[3];
	u32 rev, built;       // de qué biblioteca y de qué vista son las listas
	MSong *lib;           // copia de la biblioteca
	int nlib, nnotag, nhidden;
	int *ix, n;           // las canciones a la vista (índices de lib)
	char (*grp)[64];      // artistas o álbumes a la vista
	char (*gsub)[64];     // (de cada álbum: su artista)
	int *gcnt, ng;
	int *gfirst;          // (de cada grupo, una de sus canciones: su carátula)
	bool show_hidden;
	bool om, om_just;     // opciones de una canción o de un grupo
	float om_anim;
	int om_sel, om_i;     // om_i: fila de la lista
	bool hm, hm_just;     // opciones de la cabecera
	float hm_anim;
	int hm_sel;
	char del_path[256];   // (lo que se va a eliminar)
} ML;

static const char *ml_title(const MSong *m, char *buf, size_t n)
{
	if (m->title[0])
		return m->title;
	const char *b = strrchr(m->path, '/');
	util_strlcpy(buf, b ? b + 1 : m->path, n);
	char *dot = strrchr(buf, '.');
	if (dot)
		*dot = 0;
	return buf;
}

static const MSong *ML_SORT; // (para qsort)
static int ml_cmp_title(const void *a, const void *b)
{
	char x[96], y[96];
	return strcasecmp(ml_title(&ML_SORT[*(const int *)a], x, sizeof x), ml_title(&ML_SORT[*(const int *)b], y, sizeof y));
}
static int ml_cmp_track(const void *a, const void *b)
{
	const MSong *x = &ML_SORT[*(const int *)a], *y = &ML_SORT[*(const int *)b];
	if (x->track != y->track)
		return (x->track ? x->track : 9999) - (y->track ? y->track : 9999);
	return ml_cmp_title(a, b);
}

static bool ml_grouping(void) // ¿la lista que se ve es de grupos (artistas o álbumes)?
{
	return (ML.tab == MLT_ARTISTS && ML.level <= 1) || (ML.tab == MLT_ALBUMS && ML.level == 0);
}

// rehace la vista: de la biblioteca (si cambió), las canciones o los grupos que tocan
static void ml_build(void)
{
	u32 r = mlib_rev();
	if (!ML.lib) {
		ML.lib = malloc(sizeof(MSong) * MLIB_MAX);
		ML.ix = malloc(sizeof(int) * MLIB_MAX);
		ML.grp = malloc(sizeof *ML.grp * MLIB_MAX);
		ML.gsub = malloc(sizeof *ML.gsub * MLIB_MAX);
		ML.gcnt = malloc(sizeof(int) * MLIB_MAX);
		ML.gfirst = malloc(sizeof(int) * MLIB_MAX);
		if (!ML.lib || !ML.ix || !ML.grp || !ML.gsub || !ML.gcnt || !ML.gfirst)
			return;
		ML.rev = r - 1;
	}
	u32 key = (u32)ML.tab * 7919u + (u32)ML.level * 31u + (ML.show_hidden ? 1u : 0u) + (u32)strlen(ML.artist) * 131u + (u32)strlen(ML.album) * 977u;
	if (r == ML.rev && key == ML.built)
		return;
	if (r != ML.rev) {
		const MSong *src;
		int n = mlib_lock(&src);
		memcpy(ML.lib, src, sizeof(MSong) * n);
		mlib_unlock();
		ML.nlib = n, ML.rev = r;
		ML.nnotag = ML.nhidden = 0;
		for (int i = 0; i < n; i++)
			ML.nnotag += ML.lib[i].notag && !ML.lib[i].hidden, ML.nhidden += ML.lib[i].hidden;
		if (ML.tab == MLT_NOTAG && !ML.nnotag)
			ML.tab = MLT_SONGS, ML.level = 0;
	}
	ML.built = key;
	ML.n = ML.ng = 0;
	const char *art_unknown = _("Artista desconocido"), *alb_unknown = _("Álbum desconocido");
	for (int i = 0; i < ML.nlib; i++) {
		const MSong *m = &ML.lib[i];
		if (m->hidden && !ML.show_hidden)
			continue;
		const char *ar = m->artist[0] ? m->artist : art_unknown, *al = m->album[0] ? m->album : alb_unknown;
		bool group = false;
		const char *gname = NULL, *gsub = "";
		switch (ML.tab) {
		case MLT_SONGS: ML.ix[ML.n++] = i; break;
		case MLT_NOTAG:
			if (m->notag)
				ML.ix[ML.n++] = i;
			break;
		case MLT_ARTISTS:
			if (m->notag)
				break;
			if (ML.level == 0)
				group = true, gname = ar;
			else if (strcmp(ar, ML.artist))
				break;
			else if (ML.level == 1)
				group = true, gname = al;
			else if (!ML.album[0] || !strcmp(al, ML.album)) // (album vacío: todas las del artista)
				ML.ix[ML.n++] = i;
			break;
		case MLT_ALBUMS:
			if (m->notag)
				break;
			if (ML.level == 0)
				group = true, gname = al, gsub = ar;
			else if (!strcmp(al, ML.album))
				ML.ix[ML.n++] = i;
			break;
		}
		if (group) {
			int g = 0;
			while (g < ML.ng && strcmp(ML.grp[g], gname))
				g++;
			if (g == ML.ng && ML.ng < MLIB_MAX) {
				util_strlcpy(ML.grp[g], gname, sizeof ML.grp[0]);
				util_strlcpy(ML.gsub[g], gsub, sizeof ML.gsub[0]);
				ML.gcnt[g] = 0, ML.gfirst[g] = i;
				ML.ng++;
			}
			if (g < ML.ng) {
				ML.gcnt[g]++;
				const MSong *f0 = &ML.lib[ML.gfirst[g]]; // (su carátula: la de la primera pista)
				if (m->track && (!f0->track || m->track < f0->track))
					ML.gfirst[g] = i;
			}
		}
	}
	ML_SORT = ML.lib;
	qsort(ML.ix, ML.n, sizeof *ML.ix, ML.level == 2 ? ml_cmp_track : ml_cmp_title);
	// los grupos, por nombre (los «desconocidos», al final); con sus contadores y subtítulos a la par
	for (int a = 1; a < ML.ng; a++)
		for (int b = a; b > 0; b--) {
			bool ua = !strcmp(ML.grp[b - 1], art_unknown) || !strcmp(ML.grp[b - 1], alb_unknown);
			bool ub = !strcmp(ML.grp[b], art_unknown) || !strcmp(ML.grp[b], alb_unknown);
			if (ua == ub ? strcasecmp(ML.grp[b - 1], ML.grp[b]) <= 0 : ub)
				break;
			char t[64], u[64];
			memcpy(t, ML.grp[b], 64), memcpy(ML.grp[b], ML.grp[b - 1], 64), memcpy(ML.grp[b - 1], t, 64);
			memcpy(u, ML.gsub[b], 64), memcpy(ML.gsub[b], ML.gsub[b - 1], 64), memcpy(ML.gsub[b - 1], u, 64);
			int c = ML.gcnt[b];
			ML.gcnt[b] = ML.gcnt[b - 1], ML.gcnt[b - 1] = c;
			c = ML.gfirst[b], ML.gfirst[b] = ML.gfirst[b - 1], ML.gfirst[b - 1] = c;
		}
	List *l = &ML.l[ML.level];
	int cnt = ml_grouping() ? ML.ng + (ML.tab == MLT_ARTISTS && ML.level == 1) : ML.n;
	if (l->sel >= cnt)
		l->sel = cnt ? cnt - 1 : 0;
}

// reproducir las canciones a la vista, empezando por start (aleatorio: en otro orden)
static void ml_play(int start, bool shuffle)
{
	static char (*names)[256];
	if (!names && !(names = malloc(sizeof *names * MLIB_MAX)))
		return;
	if (!ML.n)
		return;
	for (int k = 0; k < ML.n; k++)
		util_strlcpy(names[k], ML.lib[ML.ix[k]].path, sizeof names[0]);
	music_set_shuffle(shuffle); // (antes de empezar: la elegida suena la primera)
	if (!music_play("", names, ML.n, start)) {
		MusicState ms;
		music_get(&ms);
		toast_icon(!strcmp(ms.err, "no_dsp") ? _("Sin sonido: falta el firmware DSP (dspfirm.cdc)") : _("No se pudo reproducir"), IC_CLOSE, T.danger);
		return;
	}
	CO.mu_wait = 300; // el reproductor, en cuanto suene
}

// las canciones de un grupo (artista o álbum) a la vista, para reproducirlas sin entrar
static void ml_enter(int i, bool play, bool shuffle)
{
	if (ML.tab == MLT_ARTISTS && ML.level == 0)
		util_strlcpy(ML.artist, ML.grp[i], sizeof ML.artist), ML.album[0] = 0, ML.level = 1;
	else if (ML.tab == MLT_ARTISTS && ML.level == 1) {
		if (i == 0) // «Todas las canciones»
			ML.album[0] = 0;
		else
			util_strlcpy(ML.album, ML.grp[i - 1], sizeof ML.album);
		ML.level = 2;
	} else if (ML.tab == MLT_ALBUMS && ML.level == 0)
		util_strlcpy(ML.album, ML.grp[i], sizeof ML.album), ML.level = 2;
	ML.l[ML.level].sel = 0, ML.l[ML.level].off = ML.l[ML.level].target = 0;
	ml_build();
	if (play) { // (sin quedarse dentro)
		ml_play(0, shuffle);
		ML.level = ML.tab == MLT_ARTISTS && ML.level == 2 && i == 0 ? 1 : ML.level - (ML.tab == MLT_ALBUMS ? 2 : 1);
		if (ML.level < 0)
			ML.level = 0;
		ml_build();
	}
}

// ------------------------------------------------------------ Música → Reconocer canciones
// Con el botón de la onda de la cabecera de Música: escucha con el micrófono y, si la encuentra, enseña la canción
// arriba (con su carátula); se guarda en «Reconocidas» con Guardar. La lista va debajo, la más reciente primero.

static struct {
	bool open;
	float in;
	List l;
	bool om, om_just;
	float om_anim;
	int om_sel, om_row;
	Texture th[8];      // las carátulas pequeñas de la lista (las últimas usadas)
	char th_name[8][16];
	u32 th_use[8], tick;
	bool th_loaded;     // (una por vuelta, como mucho)
	Texture big;
	u32 big_rev;
} SNG;

static void rc_open(void)
{
	SNG.open = true, SNG.in = 0;
	SNG.l.sel = 0, SNG.l.off = SNG.l.target = 0;
}

static void rc_close(void)
{
	SNG.open = false;
	if (sid_state() == SID_LISTEN)
		sid_cancel();
	else
		sid_ack();
}

// la carátula pequeña de una fila (del archivo guardado; NULL si no hay o aún no se ha cargado)
static Texture *rc_thumb(const char *name)
{
	if (!name[0])
		return NULL;
	SNG.tick++;
	int old = 0;
	for (int k = 0; k < 8; k++) {
		if (SNG.th[k].ok && !strcmp(SNG.th_name[k], name)) {
			SNG.th_use[k] = SNG.tick;
			return &SNG.th[k];
		}
		if (SNG.th_use[k] < SNG.th_use[old])
			old = k;
	}
	if (SNG.th_loaded)
		return NULL;
	SNG.th_loaded = true;
	char p[96];
	snprintf(p, sizeof p, APP_DIR "/reconocidas/%s", name);
	u8 *rgba = NULL;
	int w, h, ow, oh;
	util_strlcpy(SNG.th_name[old], name, sizeof SNG.th_name[old]);
	SNG.th_use[old] = SNG.tick;
	if (img_load_fit(p, 64, 64, &rgba, &w, &h, &ow, &oh) == IMG_OK && rgba)
		tex_from_rgba(&SNG.th[old], rgba, w, h);
	else if (SNG.th[old].ok)
		tex_free(&SNG.th[old]);
	free(rgba);
	return SNG.th[old].ok ? &SNG.th[old] : NULL;
}

// la carátula de la última reconocida (en grande, arriba)
static Texture *rc_big(void)
{
	const u8 *rgba;
	int w = 0, h = 0;
	if (!sid_last(NULL, &rgba, &w, &h) || !rgba)
		return NULL;
	if (SNG.big_rev != sid_rev() || !SNG.big.ok) {
		SNG.big_rev = sid_rev();
		tex_from_rgba(&SNG.big, rgba, w, h);
	}
	return SNG.big.ok ? &SNG.big : NULL;
}

static void rc_listen(void)
{
	if (!util_ip()) {
		toast_icon(_("Conéctate a internet para reconocer canciones."), IC_WIFI_OFF, T.warn);
		return;
	}
	sid_ack();
	sid_start(false);
}

// el círculo rosa con la onda (escuchando: late y salen ondas)
static void rc_disc(float cx, float cy, float r, bool on, float a)
{
	if (on && !g_a11y.reduce_motion)
		for (int k = 0; k < 3; k++) {
			float ph = fmodf(util_ms() / 1600.0f + k / 3.0f, 1);
			draw_ring(cx, cy, r + ph * r * 0.9f, 2, col_alpha(SID_ACC, a * (1 - ph) * 0.5f));
		}
	float k = on && !g_a11y.reduce_motion ? 1 + 0.04f * sinf(util_ms() / 160.0f) : 1;
	draw_glow_disc(cx, cy, r * k, col_lerp(SID_ACC, 0xFFFFFFFF, 0.18f), SID_ACC, a);
	sid_wave(cx, cy, r * 0.95f, on ? fmaxf(0.15f, sid_level()) : 0, col_alpha(0xFFFFFFFF, a));
}

static void rc_top(void)
{
	draw_screen_bg(TOP_W);
	draw_halo_col(TOP_W / 2, 110, 170, col_alpha(SID_ACC, 0.22f));
	draw_header();
	int st = sid_state();
	SidSong so;
	if (st == SID_LISTEN) {
		float lv = sid_level(), t = (float)(util_ms() % 100000) / 1000.0f;
		const int N = 27;
		const float W = 300, bw = 5, gap = (W - bw) / (N - 1), x0 = TOP_W / 2 - W / 2, cy = 104;
		for (int k = 0; k < N; k++) {
			float e = 1 - fabsf(k - (N - 1) / 2.0f) / ((N - 1) / 2.0f) * 0.6f, h = 8;
			if (!g_a11y.reduce_motion)
				h = 8 + 70 * e * fminf(1, lv * (0.3f + 0.7f * fabsf(sinf(t * 4.7f + k * 0.8f) * cosf(t * 1.9f + k * 0.35f))));
			draw_rrect(x0 + k * gap, cy - h / 2, bw, h, bw / 2, col_alpha(k % 2 ? SID_ACC : T.text, 0.9f));
		}
		text_draw_center(_("Escuchando…"), TOP_W / 2, 160, TS_TITLE, T.text);
		text_draw_center(_("Acerca la consola al altavoz."), TOP_W / 2, 184, TS_SUB, T.text2);
		draw_rrect(x0, 206, W, 3, 1.5f, col_alpha(T.text3, 0.3f));
		draw_rrect(x0, 206, fmaxf(3, W * sid_progress()), 3, 1.5f, SID_ACC);
	} else if (st == SID_DONE && sid_last(&so, NULL, NULL, NULL)) {
		Texture *tx = rc_big();
		const float CS = 150, cx = 36, cy = 44;
		draw_shadow(cx, cy + 4, CS, CS, 14, T.shadow);
		if (tx)
			draw_texture_round(tx, cx, cy, CS, CS, 14, 1);
		else {
			draw_rrect(cx, cy, CS, CS, 14, T.surface2);
			sid_wave(cx + CS / 2, cy + CS / 2, 60, 0, SID_ACC);
		}
		float x = cx + CS + 20, w = TOP_W - x - 24, y = cy + 6;
		text_draw_clip(_("RECONOCIDA"), x, y, w, TS_CAPS, SID_ACC);
		y += 18;
		y += wrap_left(so.title, x, y, w, TS_TITLE, 3, T.text) * text_lineh(TS_TITLE) + 4;
		text_draw_clip(so.artist, x, y, w, TS_BODY, T.text2);
		y += text_lineh(TS_BODY) + 8;
		if (so.album[0])
			text_draw_clip(so.album, x, y, w, TS_SUB, T.text3), y += text_lineh(TS_SUB) + 2;
		if (so.year[0])
			text_draw_clip(so.year, x, y, w, TS_SUB, T.text3);
	} else {
		rc_disc(TOP_W / 2, 92, 42, false, 1);
		text_draw_center(_("Reconocer canciones"), TOP_W / 2, 146, TS_TITLE, T.text);
		const char *m = st == SID_NONE ? _("No se encontró ninguna coincidencia. Acerca la consola al altavoz e inténtalo de nuevo.")
		                : st == SID_NOMIC ? _("No se pudo usar el micrófono de la consola.")
		                : st == SID_NONET ? _("El servicio de reconocimiento no respondió. Comprueba la conexión a internet.")
		                                  : _("Identifica la canción que suena cerca con el micrófono de la consola. Necesita conexión a internet.");
		wrap_center(m, TOP_W / 2, 172, TOP_W - 80, TS_SUB, 3, st == SID_IDLE ? T.text2 : T.warn);
	}
	char hint[160];
	if (st == SID_DONE)
		snprintf(hint, sizeof hint, sid_saved() ? _("%s Escuchar otra") : _("%s Guardar · %s Escuchar otra"), sid_saved() ? GLYPH_X : GLYPH_Y, GLYPH_X);
	else
		snprintf(hint, sizeof hint, st == SID_LISTEN ? _("%s Cancelar · %s Volver") : _("%s Reconocer · %s Volver"), GLYPH_X, GLYPH_B);
	text_draw_right(hint, TOP_W - 16, SCR_H - 18, TS_SUB, T.text3);
}

static void rc_bottom(void)
{
	int st = sid_state();
	bool sheet = SNG.om || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	SNG.th_loaded = false;
	SNG.in = approach(SNG.in, 1, g_a11y.reduce_motion ? 40 : 10);
	tab_header_w(_("Reconocer canciones"), true, 220);
	if (!sheet && (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B))) {
		g_kdown &= ~KEY_B;
		rc_close();
		return;
	}
	const float BAND = 100, by = VIEW_Y;
	// arriba, lo que se hace ahora
	if (st == SID_DONE) {
		SidSong so;
		sid_last(&so, NULL, NULL, NULL);
		Texture *tx = rc_big();
		draw_surface(12, by + 6, BOT_W - 24, 88, 14, 1);
		if (tx)
			draw_texture_round(tx, 22, by + 14, 34, 34, 7, 1);
		else
			draw_rrect(22, by + 14, 34, 34, 7, T.surface2), sid_wave(39, by + 31, 16, 0, SID_ACC);
		text_draw_clip(so.title, 66, by + 14, BOT_W - 66 - 22, TS_BODY, T.text);
		text_draw_clip(so.artist, 66, by + 32, BOT_W - 66 - 22, TS_SUB, T.text2);
		const float bw = (BOT_W - 24 - 20 - 8) / 2, bx = 22, bty = by + 58;
		if (sid_saved()) {
			draw_rrect(bx, bty, bw, 28, 14, col_alpha(RGBA(52, 199, 89, 255), 0.16f));
			draw_icon(IC_CHECK, bx + 20, bty + 14, 12, RGBA(52, 199, 89, 255));
			text_draw_clip(_("Guardada"), bx + 32, bty + 14 - text_lineh(TS_SUB) / 2, bw - 40, TS_SUB, T.text);
		} else if ((f_btn(bx, bty, bw, 28, NULL, _("Guardar"), 0, false) || (g_kdown & KEY_Y)) && !sheet) {
			if (sid_save_last())
				toast_icon(_("Guardada en Reconocidas"), IC_CHECK, T.ok);
		}
		if ((f_btn(bx + bw + 8, bty, bw, 28, NULL, _("Escuchar otra"), 1, false) || (g_kdown & KEY_X)) && !sheet)
			rc_listen();
	} else {
		bool on = st == SID_LISTEN;
		float cx = BOT_W / 2, cy = by + 38;
		rc_disc(cx, cy, 27, on, 1);
		const char *lb = on ? _("Escuchando… Toca para cancelar") : st == SID_NONE ? _("Sin coincidencias. Toca para volver a intentarlo")
		                 : st == SID_IDLE ? _("Toca para reconocer una canción") : _("No se pudo reconocer. Toca para volver a intentarlo");
		text_draw_center_clip(lb, cx, by + 74, BOT_W - 30, TS_SUB, on ? SID_ACC : T.text2);
		if (!sheet && (tap(cx - 40, cy - 34, 80, 68) || (g_kdown & KEY_X))) {
			if (on)
				sid_cancel();
			else
				rc_listen();
		}
	}
	// debajo, las reconocidas
	int n = sid_count();
	static float ys[SID_MAX];
	const float RH = 40, top = by + BAND;
	for (int i = 0; i < n; i++)
		ys[i] = i * RH;
	f_caps(_("RECONOCIDAS"), 16, top, BOT_W - 32);
	gfx_clip(0, top + 16, BOT_W, SCR_H - top - 16);
	if (!n)
		text_draw_center_clip(_("Las canciones que guardes aparecerán aquí."), BOT_W / 2, top + 34, BOT_W - 40, TS_SUB, T.text3);
	else {
		// (la lista se desplaza bajo lo de arriba)
		Touch save = g_touch;
		if (g_touch.sy < top)
			memset(&g_touch, 0, sizeof g_touch);
		list_update_v(&SNG.l, n, ys, RH, n * RH, BAND + 16);
		g_touch = save;
		for (int i = 0; i < n; i++) {
			float y = top + 16 + ys[i] - SNG.l.off;
			if (y + RH < top + 16 || y > SCR_H)
				continue;
			SidSong so;
			if (!sid_get(i, &so))
				continue;
			bool sel = U.buttons && SNG.l.sel == i && !sheet;
			if (sel || touch_in(0, y, BOT_W, RH))
				draw_rrect(8, y + 1, BOT_W - 16, RH - 2, 10, sel ? col_alpha(T.accent, 0.15f) : T.surface);
			Texture *tx = rc_thumb(so.cover);
			if (tx)
				draw_texture_round(tx, 16, y + 5, 30, 30, 6, 1);
			else
				draw_rrect(16, y + 5, 30, 30, 6, T.surface2), sid_wave(31, y + 20, 14, 0, SID_ACC);
			char when[32], sub[160];
			util_fmt_when(when, sizeof when, so.at);
			if (so.artist[0])
				snprintf(sub, sizeof sub, "%s · %s", so.artist, when);
			else
				util_strlcpy(sub, when, sizeof sub);
			text_draw_clip(so.title, 56, y + 5, BOT_W - 56 - 16, TS_BODY, T.text);
			text_draw_clip(sub, 56, y + 22, BOT_W - 56 - 16, TS_SUB, T.text2);
			if (!sheet && g_touch.sy >= top + 16 && tap(0, y, BOT_W, RH))
				SNG.l.sel = i, SNG.om = SNG.om_just = true, SNG.om_sel = 0, SNG.om_row = i;
		}
		if (!sheet && U.buttons && (g_kdown & KEY_A))
			SNG.om = SNG.om_just = true, SNG.om_sel = 0, SNG.om_row = SNG.l.sel;
	}
	gfx_clip_off();
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	if (SNG.om) {
		SidSong so;
		if (!sid_get(SNG.om_row, &so)) {
			SNG.om = false;
			return;
		}
		const IconId ic[2] = {IC_SEARCH, IC_TRASH};
		const char *lab[2] = {_("Buscar en SoundCloud"), _("Quitar de la lista")};
		const u32 col[2] = {T.text, T.danger};
		int r = sheet_list(&SNG.om, &SNG.om_just, &SNG.om_anim, &SNG.om_sel, so.title, ic, lab, col, 2);
		if (r == 0) {
			char q[200];
			snprintf(q, sizeof q, "%s %s", so.title, so.artist);
			SNG.open = false;
			SCV.local = false;
			sc_go(q);
		} else if (r == 1) {
			sid_remove(SNG.om_row);
			toast_icon(_("Se quitó de Reconocidas"), IC_TRASH, T.text2);
		}
	}
}

static void ml_top(void)
{
	if (SNG.open) {
		rc_top();
		return;
	}
	if (!SCV.local) {
		sc_top();
		return;
	}
	if (mu_on()) { // sonando: el escenario
		music_stage();
		return;
	}
	int na = 0, nb = 0;
	{ // (artistas y álbumes distintos)
		static u32 seen = 0xFFFFFFFF;
		static int ca, cb;
		if (seen != ML.rev) {
			seen = ML.rev, ca = cb = 0;
			for (int i = 0; i < ML.nlib; i++) {
				const MSong *m = &ML.lib[i];
				if (m->hidden || m->notag)
					continue;
				bool na1 = true, nb1 = true;
				for (int k = 0; k < i && (na1 || nb1); k++) {
					const MSong *o = &ML.lib[k];
					if (o->hidden || o->notag)
						continue;
					if (!strcmp(o->artist, m->artist))
						na1 = false;
					if (!strcmp(o->album, m->album))
						nb1 = false;
				}
				ca += na1, cb += nb1;
			}
		}
		na = ca, nb = cb;
	}
	// como en SoundCloud: dentro de un artista o un álbum, su carátula en grande; en la lista, la biblioteca
	char sub[200], msg[220] = "", art[300] = "";
	const char *kind, *title;
	bool round = false;
	IconId ic = IC_SPEAKER;
	if (ML.level > 0 && ML.n) {
		snprintf(art, sizeof art, "file:%s#big", ML.lib[ML.ix[0]].path);
		bool alb = ML.level == 2 && ML.album[0];
		kind = alb ? _("Álbum") : _("Artista"), title = alb ? ML.album : ML.artist;
		round = !alb, ic = alb ? IC_STAR : IC_USER;
		if (alb && ML.lib[ML.ix[0]].artist[0])
			snprintf(sub, sizeof sub, ML.n == 1 ? _("%s · 1 canción") : _("%s · %d canciones"), ML.lib[ML.ix[0]].artist, ML.n);
		else
			snprintf(sub, sizeof sub, ML.n == 1 ? _("1 canción") : _("%d canciones"), ML.n);
	} else {
		kind = _("En la consola"), title = _("Biblioteca de música");
		snprintf(sub, sizeof sub, _("%d canciones · %d artistas · %d álbumes"), ML.nlib - ML.nhidden, na, nb);
		int found;
		if (mlib_scanning(&found))
			snprintf(msg, sizeof msg, _("Buscando música en la SD… %d"), found);
		else if (ML.nnotag)
			snprintf(msg, sizeof msg, _("%d canciones no tienen etiquetas (título, artista o álbum). Aparecen en «Sin datos», donde puedes ocultarlas o eliminarlas."), ML.nnotag);
		else
			snprintf(msg, sizeof msg, "%s", _("Las canciones se agrupan por artista y álbum según sus etiquetas."));
	}
	sc_hero_top(kind, title, sub, art, round, ic, MU_ACC, msg[0] ? msg : NULL, 0xB0FFFFFF);
	char hint[160];
	snprintf(hint, sizeof hint, _("%s Reproducir · %s Opciones · L R Pestañas"), GLYPH_A, GLYPH_Y);
	text_draw_right(hint, TOP_W - 16, SCR_H - 18, TS_SUB, 0x80FFFFFF);
}

static void ml_bottom(void)
{
	if (SNG.open) {
		rc_bottom();
		return;
	}
	if (!SCV.local) {
		sc_bottom();
		return;
	}
	if (!ML.init) {
		ML.init = true;
		mlib_init();
	}
	ml_build();
	if (!ML.lib)
		return;
	bool sheet = ML.om || ML.hm || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	// cabecera: en la lista, las pestañas; dentro de un artista o un álbum, atrás y su nombre
	if (ML.level == 0) { // (‹: a SoundCloud)
		tab_header_w("", true, 0);
		const char *opts[4] = {_("Canciones"), _("Artistas"), _("Álbumes"), _("Sin datos")};
		int nt = ML.nnotag ? 4 : 3;
		float sw = (BOT_W - 40 - 36) / nt;
		int r = segmented(40, 5, sw * nt, 22, opts, nt, ML.tab, false);
		for (int k = 0; k < nt; k++)
			if (hdr_hit(40 + k * sw, 5, sw, 22))
				r = k;
		if ((g_kdown & (KEY_L | KEY_ZL)) && ML.tab > 0)
			r = ML.tab - 1;
		if ((g_kdown & (KEY_R | KEY_ZR)) && ML.tab < nt - 1)
			r = ML.tab + 1;
		if (r >= 0 && r != ML.tab)
			ML.tab = r, ML.l[0].sel = 0, ML.l[0].off = ML.l[0].target = 0;
		if (!g_dialog.open && !sheet && (tap(0, 0, 34, VIEW_Y) || (g_kdown & KEY_B))) {
			SCV.local = false;
			g_kdown &= ~KEY_B;
			return;
		}
	} else {
		tab_header_w(ML.level == 2 && ML.album[0] ? ML.album : ML.artist, true, 230);
		if (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B))
			ML.level = ML.tab == MLT_ARTISTS ? ML.level - 1 : 0;
	}
	float hx = BOT_W - 24, hy = 16;
	draw_circle(hx, hy, 12, touch_in(hx - 14, hy - 14, 28, 28) ? T.surface2 : T.surface);
	draw_icon(IC_DOTS, hx, hy, 14, T.text2);
	if (hdr_hit(hx - 13, hy - 13, 26, 26))
		ML.hm = ML.hm_just = true, ML.hm_sel = 0;
	ml_build();
	List *l = &ML.l[ML.level];
	bool grp = ml_grouping();
	bool all_row = ML.tab == MLT_ARTISTS && ML.level == 1; // «Todas las canciones» del artista, la primera
	int cnt = grp ? ML.ng + all_row : ML.n;
	const float RH = 44, AS = 34;
	bool grid = ML.tab == MLT_ALBUMS && ML.level == 0; // (los álbumes: en cuadrícula, con su carátula)
	if (!grid)
		list_update(l, cnt, RH);
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	MusicState ms_;
	music_get(&ms_);
	if (grid && cnt) { // tres por fila; la cruceta se mueve por la cuadrícula
		const int C = 3;
		const float M = 12, G = 10, CW = (BOT_W - 2 * M - (C - 1) * G) / C, CH = CW + 32;
		int rows = (cnt + C - 1) / C;
		float total = rows * (CH + 8) + 8 + (mu_bar_shown() ? MU_BAR_H + 6 : 0);
		if (U.buttons && !sheet && !g_dialog.open) {
			u32 k = g_krepeat;
			if ((k & KEY_RIGHT) && l->sel + 1 < cnt)
				l->sel++;
			if ((k & KEY_LEFT) && l->sel > 0)
				l->sel--;
			if ((k & KEY_DOWN) && l->sel + C < cnt)
				l->sel += C;
			else if ((k & KEY_DOWN) && l->sel / C < rows - 1)
				l->sel = cnt - 1;
			if (k & KEY_UP) {
				if (l->sel >= C)
					l->sel -= C;
				else
					hdr_enter();
			}
			if (k & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
				float cy = 8 + (l->sel / C) * (CH + 8);
				if (cy - 8 < l->target)
					l->target = cy - 8;
				if (cy + CH + 8 > l->target + VIEW_H)
					l->target = cy + CH + 8 - VIEW_H;
			}
		}
		if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && !sheet)
			l->target -= g_touch.y - g_touch.py, l->off = l->target;
		l->target = clampf(l->target, 0, fmaxf(0, total - VIEW_H));
		l->off = approach(l->off, l->target, 18);
		for (int i = 0; i < cnt; i++) {
			float x = M + (i % C) * (CW + G), y = VIEW_Y + 8 + (i / C) * (CH + 8) - l->off;
			if (y + CH < VIEW_Y || y > VIEW_Y + VIEW_H)
				continue;
			const MSong *m0 = &ML.lib[ML.gfirst[i]];
			char au[300];
			snprintf(au, sizeof au, "file:%s", m0->path);
			bool foc = U.buttons && l->sel == i, pr = touch_in(x, y, CW, CH) && g_touch.sy >= VIEW_Y;
			draw_shadow(x + 2, y + 3, CW - 4, CW, 8, T.shadow);
			draw_art(au, x, y, CW, 8, T.text3, IC_SPEAKER);
			if (pr)
				draw_rrect(x, y, CW, CW, 8, 0x30000000);
			if (foc)
				draw_rrect_outline(x - 3, y - 3, CW + 6, CW + 6, 10, 2, MU_ACC);
			g_clip_ell = !foc;
			text_draw_clip(ML.grp[i], x, y + CW + 4, CW, TS_SUB, T.text);
			char sub[96];
			snprintf(sub, sizeof sub, "%s", ML.gsub[i][0] ? ML.gsub[i] : "");
			text_draw_clip(sub, x, y + CW + 4 + text_lineh(TS_SUB), CW, 0.36f, T.text3);
			g_clip_ell = false;
			if (!sheet && !g_dialog.open && g_touch.sy >= VIEW_Y && tap(x, y, CW, CH)) {
				l->sel = i;
				ml_enter(i, false, false);
				break;
			}
		}
		if (!sheet && U.buttons && !g_dialog.open && (g_kdown & KEY_A) && l->sel < cnt)
			ml_enter(l->sel, false, false);
	}
	if (!cnt) {
		int found;
		bool sc = mlib_scanning(&found);
		empty_state(IC_SPEAKER, sc ? _("Buscando música…") : _("No hay música"),
		            sc ? _("Se analiza toda la tarjeta SD. La primera vez puede tardar unos minutos.") : _("Copia canciones MP3, OGG o WAV a la SD (por ejemplo, a /Music) y aparecerán aquí."));
	}
	for (int i = 0; i < (grid ? 0 : cnt); i++) { // (en cuadrícula, ya están)
		float y = VIEW_Y + i * RH - l->off;
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		bool was = l->sel == i;
		bool t = row(l, i, y, RH);
		if (!U.buttons && l->sel == i)
			draw_rrect(6, y + 1, BOT_W - 12, RH - 2, 10, T.surface);
		char t1[128], t2[160], au[300] = "";
		float ar = 5;
		bool now = false;
		IconId ic = IC_SPEAKER;
		u32 col = MU_ACC;
		bool dim = false;
		if (grp && all_row && i == 0) {
			util_strlcpy(t1, _("Todas las canciones"), sizeof t1);
			int c = 0;
			for (int g = 0; g < ML.ng; g++)
				c += ML.gcnt[g];
			snprintf(t2, sizeof t2, c == 1 ? _("1 canción") : _("%d canciones"), c);
			ic = IC_LIST, col = MU_ACC;
		} else if (grp) {
			int g = i - all_row;
			util_strlcpy(t1, ML.grp[g], sizeof t1);
			if (ML.tab == MLT_ALBUMS && ML.gsub[g][0])
				snprintf(t2, sizeof t2, ML.gcnt[g] == 1 ? _("%s · 1 canción") : _("%s · %d canciones"), ML.gsub[g], ML.gcnt[g]);
			else
				snprintf(t2, sizeof t2, ML.gcnt[g] == 1 ? _("1 canción") : _("%d canciones"), ML.gcnt[g]);
			ic = ML.tab == MLT_ARTISTS && ML.level == 0 ? IC_USER : IC_STAR, col = T.text3;
			snprintf(au, sizeof au, "file:%s", ML.lib[ML.gfirst[g]].path);
			if (ML.tab == MLT_ARTISTS && ML.level == 0)
				ar = AS / 2;
		} else {
			const MSong *m = &ML.lib[ML.ix[i]];
			char tb[128];
			util_strlcpy(t1, ml_title(m, tb, sizeof tb), sizeof t1);
			if (m->notag) {
				util_strlcpy(t2, m->path, sizeof t2);
				char *sl = strrchr(t2, '/');
				if (sl && sl != t2)
					*sl = 0;
			} else if (ML.level == 2 && m->track)
				snprintf(t2, sizeof t2, "%d · %s", m->track, m->artist[0] ? m->artist : _("Artista desconocido"));
			else
				snprintf(t2, sizeof t2, "%s%s%s", m->artist, m->artist[0] && m->album[0] ? " · " : "", m->album);
			dim = m->hidden;
			col = T.text3;
			snprintf(au, sizeof au, "file:%s", m->path);
			now = mu_on() && !ms_.dir[0] && !strcmp(ms_.name, m->path);
		}
		float ax = 14, ay = y + (RH - AS) / 2;
		if (au[0])
			draw_art(au, ax, ay, AS, ar, col, ic);
		else {
			draw_rrect(ax, ay, AS, AS, 6, col_alpha(MU_ACC, 0.16f));
			draw_icon(ic, ax + AS / 2, ay + AS / 2, 15, MU_ACC);
		}
		if (now) { // lo que suena: la carátula, oscurecida, con tres barras que bailan
			draw_rrect(ax, ay, AS, AS, ar, 0x90000000);
			for (int k = 0; k < 3; k++) {
				float hh = ms_.st == MU_PLAY ? 6 + 9 * fabsf(sinf(g_time * (4.1f + k * 1.3f) + k * 1.7f)) : 4;
				draw_rrect(ax + AS / 2 - 8 + k * 6, ay + AS / 2 + 8 - hh, 4, hh, 1.5f, MU_ACC);
			}
		}
		float tx = ax + AS + 10, tw = BOT_W - tx - 36;
		g_clip_ell = l->sel != i;
		text_draw_clip(t1, tx, y + 7, tw, TS_BODY, dim ? T.text3 : now ? MU_ACC : T.text);
		if (dim) {
			char t3[200];
			snprintf(t3, sizeof t3, "%s · %s", _("Oculta"), t2);
			util_strlcpy(t2, t3, sizeof t2);
		}
		text_draw_clip(t2, tx, y + 25, tw, TS_SUB, T.text3);
		g_clip_ell = false;
		if (!was && l->sel != i + 1 && i + 1 < cnt)
			draw_rect(tx, y + RH - 0.5f, BOT_W - tx - 10, 1, col_alpha(T.text3, 0.18f));
		if (l->sel == i) {
			draw_circle(BOT_W - 24, y + RH / 2, 11, col_alpha(MU_ACC, 0.3f));
			draw_icon(IC_DOTS, BOT_W - 24, y + RH / 2, 14, MU_ACC);
		}
		bool open = (t && was) || activate(l, i);
		if (t && was && g_touch.px > BOT_W - 44)
			ML.om = ML.om_just = true, ML.om_sel = 0, ML.om_i = i;
		else if (open) {
			if (grp && all_row && i == 0)
				ml_enter(0, false, false);
			else if (grp)
				ml_enter(i, false, false);
			else
				ml_play(i, false);
		}
	}
	gfx_clip_off();
	if ((g_kdown & KEY_Y) && cnt && !ML.om)
		ML.om = ML.om_just = true, ML.om_sel = 0, ML.om_i = l->sel;
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	// opciones de lo elegido
	{
		IconId ic[6];
		const char *lab[6];
		u32 col[6];
		int act[6], n = 0;
		char title[128] = "";
		const MSong *m = !grp && ML.om_i >= 0 && ML.om_i < ML.n ? &ML.lib[ML.ix[ML.om_i]] : NULL;
		if (grp) {
			util_strlcpy(title, all_row && ML.om_i == 0 ? _("Todas las canciones") : ML.om_i - all_row >= 0 && ML.om_i - all_row < ML.ng ? ML.grp[ML.om_i - all_row] : "", sizeof title);
			ic[n] = IC_SPEAKER, lab[n] = _("Reproducir"), col[n] = MU_ACC, act[n++] = 0;
			ic[n] = IC_SPARK, lab[n] = _("Reproducir en aleatorio"), col[n] = T.text, act[n++] = 1;
			ic[n] = IC_FOLDER, lab[n] = _("Abrir"), col[n] = T.text, act[n++] = 2;
		} else if (m) {
			char tb[128];
			util_strlcpy(title, ml_title(m, tb, sizeof tb), sizeof title);
			ic[n] = IC_SPEAKER, lab[n] = _("Reproducir"), col[n] = MU_ACC, act[n++] = 3;
			ic[n] = IC_SPARK, lab[n] = _("Reproducir en aleatorio"), col[n] = T.text, act[n++] = 4;
			ic[n] = m->hidden ? IC_CHECK : IC_CLOSE, lab[n] = m->hidden ? _("Volver a mostrar") : _("Ocultar de la biblioteca"), col[n] = T.text, act[n++] = 5;
			ic[n] = IC_FOLDER, lab[n] = _("Ir a la carpeta"), col[n] = T.text, act[n++] = 6;
			ic[n] = IC_TRASH, lab[n] = _("Eliminar (a la papelera)"), col[n] = T.danger, act[n++] = 7;
		}
		if (!n)
			ML.om = false;
		int r = sheet_list(&ML.om, &ML.om_just, &ML.om_anim, &ML.om_sel, title, ic, lab, col, n);
		if (r >= 0) {
			int a = act[r];
			if (a <= 2)
				ml_enter(all_row ? ML.om_i : ML.om_i, a != 2, a == 1);
			else if (m && (a == 3 || a == 4)) {
				ml_play(ML.om_i, a == 4);
			} else if (m && a == 5) {
				mlib_hide(m->path, !m->hidden);
				toast_icon(m->hidden ? _("La canción vuelve a mostrarse en la biblioteca") : _("Canción oculta. Puedes mostrarla con «Mostrar ocultas»."), IC_CHECK, T.text2);
			} else if (m && a == 6) {
				char dir[256];
				util_strlcpy(dir, m->path, sizeof dir);
				char *sl = strrchr(dir, '/');
				if (sl)
					*sl = 0;
				hm_launch(AP_FILES);
				f_load(dir[0] ? dir : "/");
			} else if (m && a == 7) {
				util_strlcpy(ML.del_path, m->path, sizeof ML.del_path);
				char msg[300], tb[96];
				snprintf(msg, sizeof msg, _("«%s» se moverá a la papelera de la SD. Podrás recuperarla durante unos días."), ml_title(m, tb, sizeof tb));
				dialog_open(DLG_MLDEL, _("¿Eliminar la canción?"), msg, _("Eliminar"), true);
			}
		}
	}
	// opciones de la cabecera: buscar otra vez, dónde, las ocultas y lo que no tiene datos
	{
		IconId ic[6];
		const char *lab[6];
		u32 col[6];
		int act[6], n = 0;
		ic[n] = IC_REFRESH, lab[n] = _("Volver a buscar música"), col[n] = T.text, act[n++] = 0;
		ic[n] = IC_FOLDER, lab[n] = mlib_where() == MLS_ALL ? _("Buscar solo en /Music") : _("Buscar en toda la SD"), col[n] = T.text, act[n++] = 1;
		ic[n] = ML.show_hidden ? IC_CLOSE : IC_CHECK, lab[n] = ML.show_hidden ? _("No mostrar ocultas") : _("Mostrar ocultas"), col[n] = T.text, act[n++] = 2;
		if (ML.tab == MLT_NOTAG && ML.n) {
			ic[n] = IC_CLOSE, lab[n] = _("Ocultar todas las canciones sin datos"), col[n] = T.text, act[n++] = 3;
			ic[n] = IC_TRASH, lab[n] = _("Eliminar todas las canciones sin datos"), col[n] = T.danger, act[n++] = 4;
		}
		int r = sheet_list(&ML.hm, &ML.hm_just, &ML.hm_anim, &ML.hm_sel, _("Música"), ic, lab, col, n);
		if (r >= 0) {
			int a = act[r];
			if (a == 0) {
				mlib_scan();
				toast_icon(_("Buscando música en la SD…"), IC_REFRESH, MU_ACC);
			} else if (a == 1) {
				mlib_set_where(mlib_where() == MLS_ALL ? MLS_MUSIC : MLS_ALL);
				toast_icon(mlib_where() == MLS_ALL ? _("Buscando en toda la SD…") : _("Buscando solo en las carpetas de música…"), IC_REFRESH, MU_ACC);
			} else if (a == 2)
				ML.show_hidden = !ML.show_hidden, ML.built = 0xFFFFFFFF;
			else if (a == 3) {
				for (int k = 0; k < ML.n; k++)
					mlib_hide(ML.lib[ML.ix[k]].path, true);
				toast_icon(_("Canciones ocultadas. Puedes volver a mostrarlas desde ⋮."), IC_CHECK, T.text2);
			} else if (a == 4) {
				char msg[200];
				snprintf(msg, sizeof msg, _("Las %d canciones sin datos se moverán a la papelera de la SD. Podrás recuperarlas durante unos días."), ML.n);
				ML.del_path[0] = 0;
				dialog_open(DLG_MLDEL, _("¿Eliminar las canciones sin datos?"), msg, _("Eliminar"), true);
			}
		}
	}
}

// copias en cola: una por frame como mucho, cuando la anterior terminó
static void cq_tick(void)
{
	if (CQ.i >= CQ.n)
		return;
	int st, err;
	u64 d, t;
	ops_job(&st, &err, &d, &t);
	if (st == OPS_RUNNING)
		return;
	int r = ops_copy_start(CQ.src[CQ.i], CQ.dst[CQ.i], G.console);
	if (r != OPS_BUSY)
		CQ.i++;
	if (CQ.i >= CQ.n) {
		free(CQ.src), free(CQ.dst);
		CQ.src = NULL, CQ.dst = NULL;
		CQ.n = CQ.i = 0;
	}
}

static const char *ap_name(int i);
// ¿en la carpeta con la que se abrió la aplicación? (Archivos: la raíz de la SD)
static bool f_app_root(void) { return !strcmp(F.path, U.app_root[0] ? U.app_root : "/"); }
// ---- Títulos como una biblioteca (como Steam): Juegos | Apps, cuánto se ha jugado y Jugar
static void fmt_play(char *out, size_t n, u32 min)
{
	if (min < 60)
		snprintf(out, n, _("%u min"), (unsigned)min);
	else if (min % 60 == 0)
		snprintf(out, n, _("%u h"), (unsigned)(min / 60));
	else
		snprintf(out, n, _("%u h %02u min"), (unsigned)(min / 60), (unsigned)(min % 60));
}

static void fmt_last(char *out, size_t n, u32 when)
{
	long d = (long)(time(NULL) / 86400) - (long)(when / 86400);
	if (d <= 0)
		util_strlcpy(out, _("Hoy"), n);
	else if (d == 1)
		util_strlcpy(out, _("Ayer"), n);
	else if (d < 7)
		snprintf(out, n, _("Hace %d días"), (int)d);
	else
		util_fmt_when(out, n, when);
}

// elige en la lista el que tiene ese ID (o el primero)
static void lb_select_tid(u64 tid)
{
	F.sel = 0;
	for (int i = 0; i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && F.e[F.v[i].idx].tid < (u32)TI_n && TI[F.e[F.v[i].idx].tid].tid == tid) {
			F.sel = i;
			break;
		}
	while (F.sel < F.nv - 1 && F.v[F.sel].kind != FV_ITEM)
		F.sel++;
}

static void lb_set_cat(int c)
{
	if (c == LB.cat)
		return;
	LB.cat = c;
	ti_fill();
	lb_select_tid(0);
	F.off = F.target = 0;
	sfx_play(SFX_MOVE);
}

// Jugar: i3DS se cierra y el sistema abre el juego (al salir de él se vuelve al menú HOME)
static void lb_play(const TitleInfo *t)
{
	if (title_is_self(t->tid))
		toast_icon(_("Ya estás en i3DS"), IC_INFO, T.text2);
	else if (envIsHomebrew())
		toast_icon(_("Para abrir juegos desde aquí, i3DS tiene que estar instalada como CIA"), IC_INFO, T.warn);
	else if (xfer_active() || dl_active() || ins_busy() || upd_busy())
		toast_icon(_("Espera a que termine la operación en curso"), IC_INFO, T.warn);
	else {
		util_log("jugar a %016llX", (unsigned long long)t->tid);
		aptSetChainloader(t->tid, MEDIATYPE_SD);
		U.quit = true;
	}
}

static bool lb_btn(float x, float y, float w, float h, const char *glyph, const char *label, u32 fg, u32 bg)
{
	bool p = touch_in(x, y, w, h);
	draw_button_body(x, y, w, h, 12, bg, p, 1);
	if (!(((bg >> 24) & 0xFF) > 200))
		draw_rrect_outline(x, y, w, h, 12, 1, col_alpha(fg, 0.28f));
	char t[96];
	snprintf(t, sizeof t, "%s %s", glyph, label);
	text_draw_center_clip(t, x + w / 2, y + (h - text_lineh(TS_BODY)) / 2, w - 12, TS_BODY, fg);
	return !g_dialog.open && tap(x, y, w, h);
}

static void lb_body(void)
{
	int ng = 0, na = 0;
	for (int i = 0; i < TI_n; i++)
		lb_cat_of(i) == LB_APPS ? na++ : ng++;
	// Juegos | Apps, como el control segmentado de iOS; «Todo», discreto a la derecha (L y R pasan de uno a otro)
	const float SX = 12, SY = VIEW_Y + 2, SW = 228, SH = 26, cw = SW / 2;
	LB.seg = approach(LB.seg, LB.cat == LB_APPS ? 1 : 0, g_a11y.reduce_motion ? 60 : 16);
	draw_rrect(SX, SY, SW, SH, SH / 2, T.dark ? T.surface2 : col_hex(0xE5E5EA));
	if (LB.cat != LB_ALL) {
		float px = SX + 2 + LB.seg * cw;
		draw_shadow(px, SY + 3, cw - 4, SH - 4, 11, col_alpha(T.shadow, 0.6f));
		draw_rrect_vgrad(px, SY + 2, cw - 4, SH - 4, 11, T.dark ? col_hex(0x48484A) : col_hex(0xFFFFFF), T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF));
	}
	const char *sl[2] = {_("Juegos"), _("Apps")};
	const int sc[2] = {ng, na};
	for (int k = 0; k < 2; k++) {
		char nb[12];
		snprintf(nb, sizeof nb, "%d", sc[k]);
		float lw = text_width(sl[k], TS_SUB), nw = text_width(nb, TS_CAPS), tx = SX + k * cw + cw / 2 - (lw + 5 + nw) / 2;
		text_draw(sl[k], tx, SY + SH / 2 - text_lineh(TS_SUB) / 2, TS_SUB, LB.cat == k ? T.text : T.text2);
		text_draw(nb, tx + lw + 5, SY + SH / 2 - text_lineh(TS_CAPS) / 2 + 0.5f, TS_CAPS, T.text3);
		if (!g_dialog.open && tap(SX + k * cw, SY - 3, cw, SH + 6))
			lb_set_cat(k);
	}
	char all[40];
	snprintf(all, sizeof all, _("Todo · %d"), TI_n);
	float aw = text_width(all, TS_SUB), ax = BOT_W - 24 - aw;
	u32 acol = LB.cat == LB_ALL ? MU_ACC : T.text3;
	text_draw(all, ax, SY + SH / 2 - text_lineh(TS_SUB) / 2, TS_SUB, acol);
	draw_icon(IC_CHEV_RIGHT, BOT_W - 18, SY + SH / 2, 9, acol);
	if (!g_dialog.open && tap(ax - 8, SY - 3, BOT_W - ax + 8, SH + 6))
		lb_set_cat(LB_ALL);
	if (U.buttons && !g_dialog.open && (g_kdown & (KEY_L | KEY_R))) {
		lb_set_cat((LB.cat + ((g_kdown & KEY_R) ? 1 : 2)) % 3);
		g_kdown &= ~(KEY_L | KEY_R);
	}
	// las filas: las de F.v (el elegido es F.sel, el mismo que usan la pantalla de arriba y las Opciones)
	static short rows[F_MAX];
	int n = 0, cur = -1;
	for (int i = 0; i < F.nv && n < F_MAX; i++)
		if (F.v[i].kind == FV_ITEM) {
			if (i == F.sel)
				cur = n;
			rows[n++] = (short)i;
		}
	if (n && cur < 0)
		cur = 0, F.sel = rows[0];
	const float Y0 = VIEW_Y + 36, BY = SCR_H - 46, RH = 40, CX = 12, CW = BOT_W - 24, vh = BY - 6 - Y0;
	if (!n) {
		if (tl_loading())
			text_draw_center(_("Leyendo los títulos instalados…"), BOT_W / 2, Y0 + 50, TS_BODY, T.text3);
		else if (LB.cat == LB_ALL || !TI_n)
			empty_state(IC_GAMEPAD, _("No hay juegos ni apps instalados en la SD"), _("Lo que instales aparecerá aquí."));
		else
			empty_state(IC_GAMEPAD, LB.cat == LB_APPS ? _("Aquí no hay apps") : _("Aquí no hay juegos"),
			            _("Puedes mover un título a esta categoría desde sus Opciones."));
		return;
	}
	// desplazamiento: con el dedo, o siguiendo al elegido
	float total = n * RH, max = fmaxf(0, total + 6 - vh);
	if (g_touch.held && g_touch.drag && g_touch.sy >= Y0 && g_touch.sy < BY) {
		F.target -= g_touch.y - g_touch.py;
		F.off = F.target;
	}
	if (U.buttons && !g_dialog.open) {
		int was = cur;
		if (g_krepeat & KEY_DOWN)
			cur = cur + 1 < n ? cur + 1 : cur;
		if ((g_krepeat & KEY_UP) && !(cur == 0 && hdr_enter()))
			cur = cur > 0 ? cur - 1 : 0;
		if (cur != was) {
			F.sel = rows[cur];
			if (cur * RH < F.target)
				F.target = cur * RH;
			if ((cur + 1) * RH + 6 > F.target + vh)
				F.target = (cur + 1) * RH + 6 - vh;
		}
	}
	F.target = clampf(F.target, 0, max);
	F.off = approach(F.off, F.target, 18);
	gfx_clip(0, Y0 - 4, BOT_W, BY - (Y0 - 4));
	bool inview = g_touch.sy >= Y0 && g_touch.sy < BY;
	float ty = Y0 - F.off;
	draw_shadow(CX, ty + 3, CW, total, 14, T.shadow);
	draw_surface(CX, ty, CW, total, 14, 1);
	bool opts = false;
	for (int r = 0; r < n; r++) {
		float y = ty + r * RH;
		if (y + RH < Y0 - 4 || y > BY)
			continue;
		int idx = F.v[rows[r]].idx;
		const FEnt *e = &F.e[idx];
		const TitleInfo *t = e->tid < (u32)TI_n ? &TI[e->tid] : NULL;
		bool press = inview && touch_in(CX, y, CW, RH), on = r == cur;
		if (press || on)
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (on)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 1.5f, U.buttons ? T.accent : col_alpha(T.text, 0.25f));
		if (r && !on && !press && r - 1 != cur)
			draw_rect(58, y, CX + CW - 58, 1, col_alpha(T.divider, 0.7f));
		Texture *tx = (Texture *)th_get(idx);
		ui_tile(tx, IC_GAMEPAD, CX + 10, y + (RH - 28) / 2, 28, 1);
		char sub[96], a1[40], a2[40];
		if (!t)
			sub[0] = 0;
		else if (!TI_play_ok)
			util_fmt_size(sub, sizeof sub, t->size + t->upd_size + t->dlc_size);
		else if (!t->play_last && !t->play_min)
			util_strlcpy(sub, _("Sin jugar todavía"), sizeof sub);
		else {
			fmt_play(a1, sizeof a1, t->play_min);
			fmt_last(a2, sizeof a2, t->play_last);
			snprintf(sub, sizeof sub, "%s · %s", a1, a2);
		}
		g_clip_ell = !on;
		text_draw_clip(e->name, 58, y + 4, CX + CW - 30 - 58, TS_BODY, T.text);
		text_draw_clip(sub, 58, y + 21, CX + CW - 30 - 58, TS_SUB, T.text3);
		g_clip_ell = false;
		draw_icon(IC_CHEV_RIGHT, CX + CW - 14, y + RH / 2, 11, T.text3);
		if (inview && !g_dialog.open && tap(CX, y, CW, RH)) { // tocar elige; tocar el elegido, sus Opciones
			if (on)
				opts = true;
			else
				cur = r, F.sel = rows[r];
		}
	}
	gfx_clip_off();
	// al pie, siempre a mano: Jugar (A) y Opciones (X) del elegido
	draw_grad_v(0, BY - 16, BOT_W, 16, col_alpha(T.bg, 0), T.bg);
	draw_rect(0, BY, BOT_W, SCR_H - BY, T.bg);
	draw_rect(0, BY - 1, BOT_W, 1, col_alpha(T.divider, 0.8f));
	const float bw = (BOT_W - 32 - 10) / 2;
	bool play = lb_btn(16, BY + 4, bw, 36, GLYPH_A, _("Jugar"), T.on_fill, T.fill);
	opts |= lb_btn(16 + bw + 10, BY + 4, bw, 36, GLYPH_X, _("Opciones"), T.text, T.surface2);
	if (U.buttons && !g_dialog.open) {
		play |= (g_kdown & KEY_A) != 0;
		opts |= (g_kdown & KEY_X) != 0;
		g_kdown &= ~(KEY_A | KEY_X);
	}
	const TitleInfo *t = tt_selected();
	if (t && play)
		lb_play(t);
	else if (t && opts)
		TT.open = TT.just = true, TT.sel = 0;
}

// una píldora de la cabecera (con su icono, su texto o los dos) que acaba en rx; devuelve su x y, en hit, si se pulsó
static float s_spin_t = -10, s_spin_x; // (el botón de actualizar que se tocó: da una vuelta)
static float f_hpill(float rx, const char *t, IconId ic, bool has_ic, u32 fg, u32 bg, bool *hit)
{
	bool txt = t && *t;
	float w = txt ? text_width(t, TS_SUB) + (has_ic ? 30 : 20) : 26, x = rx - w;
	bool p = touch_in(x - 3, 0, w + 6, VIEW_Y);
	u32 b = bg ? bg : T.dark ? T.surface2 : 0xFFFFFFFF;
	draw_rrect(x, 5, w, 22, 11, p ? col_lerp(b, T.text, 0.12f) : b);
	if (!bg && !T.dark)
		draw_rrect_outline(x, 5, w, 22, 11, 1, RGBA(0, 0, 0, 30));
	if (txt) {
		if (has_ic)
			draw_icon(ic, x + 12, 16, 10, fg);
		text_draw(t, x + (has_ic ? 21 : 10), 16 - text_lineh(TS_SUB) / 2, TS_SUB, fg);
	} else if (ic == IC_REFRESH && g_time - s_spin_t < 0.9f && fabsf(s_spin_x - x) < 1) // (al tocarlo, una vuelta)
		draw_icon_rot(ic, x + 13, 16, 11, fg, 2 * (float)M_PI * ease_out_cubic((g_time - s_spin_t) / 0.9f));
	else
		draw_icon(ic, x + 13, 16, 11, fg);
	if (hit) {
		*hit = !g_dialog.open && hdr_hit(x, 5, w, 22);
		if (*hit && ic == IC_REFRESH)
			s_spin_t = g_time, s_spin_x = x;
	}
	return x;
}

// cuando no hay nada que enseñar: su icono en una baldosa (que aparece con un pequeño rebote), qué pasa y debajo, más
static void f_empty(IconId ic, const char *title, const char *text, float y)
{
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(F.enter * 1.6f, 0, 1)), a = clampf(F.enter * 2.5f, 0, 1);
	float s = 64 * (0.7f + 0.3f * k);
	draw_tile_body(BOT_W / 2 - s / 2, y + 32 - s / 2, s, a);
	draw_icon(ic, BOT_W / 2, y + 32, s * 0.46f, col_alpha(T.text, a));
	text_draw_center_clip(title, BOT_W / 2, y + 74, BOT_W - 40, 0.56f, col_alpha(T.text, a));
	if (text && *text)
		wrap_center(text, BOT_W / 2, y + 100, BOT_W - 50, TS_SUB, 3, col_alpha(T.text2, a));
}

static float g_msbar; // la barra de la selección: sube al empezar a elegir

// lo que dice encima de la tarjeta: cuántos hay (resultados, elementos de la papelera o carpetas y archivos)
static void f_caps_text(char *t, size_t n)
{
	if (F.search)
		snprintf(t, n, SR.n >= SR_MAX ? _("%d o más") : SR.n == 1 ? _("1 resultado") : _("%d resultados"), SR.n);
	else if (F.trash) {
		u64 sz = 0;
		for (int i = 0; i < F.n; i++)
			sz += F.e[i].size;
		char s[24], c[64], k[64];
		util_fmt_size(s, sizeof s, sz);
		if (F.n == 1)
			snprintf(c, sizeof c, _("1 elemento · %s"), s);
		else
			snprintf(c, sizeof c, _("%d elementos · %s"), F.n, s);
		snprintf(k, sizeof k, _("Se conservan %d días"), TRASH_DAYS);
		snprintf(t, n, "%s · %s", c, k);
	} else {
		int nd = 0, nf = 0;
		for (int i = 0; i < F.n; i++)
			F.e[i].dir ? nd++ : nf++;
		char a[48] = "", b[48] = "";
		if (nd)
			snprintf(a, sizeof a, nd == 1 ? _("1 carpeta") : _("%d carpetas"), nd);
		if (nf)
			snprintf(b, sizeof b, nf == 1 ? _("1 archivo") : _("%d archivos"), nf);
		snprintf(t, n, "%s%s%s", a, nd && nf ? " · " : "", b);
	}
	f_upper(t);
}

static void tab_files(void)
{
	if (!F.e)
		f_load("/");
	if (F.need_reload)
		f_reload_keep();
	f_mtime_step();
	// cabecera: atrás, la carpeta actual y, a la derecha, «nueva carpeta»
	bool root = f_app_root() && U.app != AP_DL; // (en lo descargado, la flecha vuelve a las tarjetas)
	const char *nm = F.trash ? _("Papelera") : F.titles ? ap_name(AP_TITLES) : F.nosaves ? _("Partidas") : f_app_root() && U.app == AP_DL ? _("Archivos descargados") : root && U.app == AP_MUSIC ? ap_name(U.app) : !strcmp(F.path, "/") ? "SD" : strrchr(F.path, '/') + 1;
	char sq[160];
	if (F.search) {
		snprintf(sq, sizeof sq, "«%s»", SR.q);
		nm = sq;
		if (SR.shown != SR.n || (SR.done && SR.running)) { // llegaron más resultados: a la lista, sin perder el elegido
			SR.running = !SR.done;
			int keep = F.sel;
			float off = F.target;
			f_load("@search");
			F.sel = keep < F.nv ? keep : F.nv - 1;
			F.target = off;
		}
	}
	bool grid = V.f_grid && !F.search; // los resultados, siempre en lista: cada uno dice su carpeta
	th_poll();
	if (MS.on) { // selección múltiple: ✕ para salir, cuántos van y «Todo»
		char t[48];
		snprintf(t, sizeof t, MS.n == 1 ? _("1 seleccionado") : _("%d seleccionados"), MS.n);
		bool xp = touch_in(0, 0, 150, VIEW_Y);
		draw_rrect(6, 5, 26, 22, 11, col_alpha(T.accent, xp ? 0.35f : 0.18f)); // ✕ para salir, como el botón de atrás
		draw_icon(IC_CLOSE, 19, 16, 10, T.accent);
		text_draw_clip(t, 40, 7, 180, TS_TITLE, T.text);
		const char *all = MS.n >= F.n && F.n ? _("Ninguno") : _("Todo");
		bool ah;
		f_hpill(BOT_W - 8, all, IC_CHECK, false, T.text, 0, &ah);
		if (!g_dialog.open && (ah || (U.buttons && (g_kdown & KEY_X))))
			ms_all();
		if (!g_dialog.open && (tap(0, 0, 150, VIEW_Y) || (U.buttons && (g_kdown & KEY_B)))) {
			ms_end();
			g_kdown &= ~KEY_B;
		}
		g_kdown &= ~KEY_X;
	} else if (F.search) { // búsqueda: atrás a donde se buscó y, a la derecha, cuántos van
		tab_header_w(nm, true, 170);
		char c[48];
		if (!SR.done)
			snprintf(c, sizeof c, "%s", _("Buscando…"));
		else
			snprintf(c, sizeof c, SR.n >= SR_MAX ? _("%d o más") : SR.n == 1 ? _("1 resultado") : _("%d resultados"), SR.n);
		float px = f_hpill(BOT_W - 8, c, IC_SEARCH, false, T.text2, 0, NULL);
		if (!SR.done) // un punto que gira mientras se busca
			draw_circle(px - 12 + 5 * cosf(osGetTime() / 120.0f), 16 + 5 * sinf(osGetTime() / 120.0f), 2.5f, T.text2);
		if (!g_dialog.open && (tap(0, 0, 170, VIEW_Y) || (U.buttons && (g_kdown & KEY_B)))) {
			sr_close();
			g_kdown &= ~KEY_B;
			return;
		}
	} else if (F.titles) { // la biblioteca: atrás (o al inicio) y, a la derecha, el orden
		tab_header_w(_("Biblioteca"), !root, 150);
		// el orden: los últimos jugados, por nombre o por tamaño (tocándolo o con Y)
		const char *ORD[LS_N] = {_("Recientes"), _("Por nombre"), _("Por tamaño")};
		const char *ord = ORD[LB.sort == LS_RECENT && !TI_play_ok && !tl_loading() ? LS_NAME : LB.sort];
		float ow = text_width(ord, TS_SUB) + 32, ox = BOT_W - 8 - ow;
		draw_rrect(ox, 5, ow, 22, 11, touch_in(ox, 0, ow, VIEW_Y) ? T.surface2 : T.dark ? T.surface2 : 0xFFFFFFFF);
		if (!T.dark)
			draw_rrect_outline(ox, 5, ow, 22, 11, 1, RGBA(0, 0, 0, 30));
		draw_icon(IC_SORT, ox + 12, 16, 10, T.text);
		text_draw(ord, ox + 21, 16 - text_lineh(TS_SUB) / 2, TS_SUB, T.text);
		if (!g_dialog.open && (hdr_hit(ox, 5, ow, 22) || (U.buttons && (g_kdown & KEY_Y) && !TT.open && !TT.rs_open))) {
			LB.sort = (LB.sort + 1) % LS_N;
			if (LB.sort == LS_RECENT && !TI_play_ok) // sin el registro de actividad no hay «Recientes»
				LB.sort = LS_NAME;
			g_kdown &= ~KEY_Y;
			const TitleInfo *k = tt_selected();
			u64 keep = k ? k->tid : 0;
			ti_fill();
			lb_select_tid(keep);
			return;
		}
		if (root && !g_dialog.open && U.buttons && (g_kdown & KEY_B)) { // abierta desde el inicio: B, al inicio
			hm_show();
			return;
		}
		if (!root && !g_dialog.open && (tap(0, 0, 150, VIEW_Y) || (U.buttons && (g_kdown & KEY_B)))) {
			if (!f_back_to_origin())
				f_load("/");
			g_kdown &= ~KEY_B;
			return;
		}
		lb_body();
		return;
	} else if (U.app == AP_DL && f_app_root()) { // lo descargado: por días, con Instalar y Opciones al pie
		dlv_body();
		return;
	} else if (F.trash) { // papelera: atrás a la raíz y «Vaciar»
		tab_header(nm, !root);
		if (F.n) {
			bool vh;
			f_hpill(BOT_W - 8, _("Vaciar"), IC_TRASH, false, T.danger, col_lerp(T.bg, T.danger, 0.14f), &vh);
			if (vh) {
				dialog_open(DLG_TRASHEMPTY, _("¿Vaciar la papelera?"), _("Todo el contenido de la papelera se eliminará de forma permanente."), _("Vaciar"), true);
				dialog_icon(IC_TRASH);
			}
		}
		if (root && !g_dialog.open && U.buttons && (g_kdown & KEY_B)) {
			hm_show();
			return;
		}
		if (!root && !g_dialog.open && (tap(0, 0, 150, VIEW_Y) || (U.buttons && (g_kdown & KEY_B)))) {
			f_load("/");
			g_kdown &= ~KEY_B;
			return;
		}
	} else {
		tab_header_w(nm, !root || F.nosaves, 150);
	}
	// a la derecha, en píldoras como en el resto de i3DS: buscar, ordenar y agrupar, lista o iconos, y «+»
	if (!F.missing && !F.nosaves && !MS.on && !F.trash && !F.search && !F.titles) {
		bool h_find, h_sort, h_grid, h_new;
		float px = f_hpill(BOT_W - 8, NULL, IC_PLUS, true, T.text, 0, &h_new);
		px = f_hpill(px - 6, NULL, V.f_grid ? IC_LIST : IC_GRID, true, T.text, 0, &h_grid);
		px = f_hpill(px - 6, NULL, IC_SORT, true, T.text, 0, &h_sort);
		f_hpill(px - 6, NULL, IC_SEARCH, true, T.text, 0, &h_find);
		if (!g_dialog.open && h_find) {
			U.want_search = true;
			return;
		}
		if (!g_dialog.open && (h_new || (U.buttons && !FP.mode && !CC.mode && (g_kdown & KEY_X)))) {
			f_new_menu();
			return;
		}
		if (!g_dialog.open && h_grid) {
			f_set_view(-1, -1, -1, !V.f_grid);
			return;
		}
		// también con Y en los accesos rápidos
		if (!g_dialog.open && (h_sort || (U.buttons && f_on_chips() && (g_kdown & KEY_Y)))) {
			VS.open = VS.just = true;
			VS.sel = 0;
			return;
		}
	}
	if ((!root || F.nosaves) && !MS.on && !F.trash && !F.search && !F.titles && !g_dialog.open && tap(0, 0, 170, VIEW_Y)) {
		if (F.nosaves)
			f_reload_keep();
		else if (!f_back_to_results())
			f_up();
		return;
	}
	// desplazamiento con el dedo o siguiendo la selección (con lo copiado, la barra de pegar tapa el final)
	float barh = FP.mode || CC.mode ? 56 : 0, max = fmaxf(0, F.total + barh - VIEW_H);
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H) {
		float dy = g_touch.y - g_touch.py;
		if (!f_chips_shown() && F.target <= 0 && (dy > 0 || F.pull > 0)) {
			F.pull = fmaxf(0, F.pull + dy); // arriba del todo y tirando: se estira
		} else {
			F.target -= dy;
			F.off = F.target;
		}
	} else if (F.pull > 0) {
		if (F.pull >= 40)
			f_show_chips();
		F.pull = 0;
	}
	// con la cruceta: ↑ en los accesos rápidos va a la cabecera; ↑ en lo primero los saca (y donde no hay, a la cabecera)
	if (F.sel >= 0 && F.sel + 1 < F.nv && F.v[F.sel].kind == FV_CAPS) // (las letras de encima de la tarjeta no se eligen)
		F.sel++;
	int top = F.nv && F.v[0].kind == FV_CAPS ? 1 : 0;
	if (U.buttons && !g_dialog.open && F.sel <= top && (g_krepeat & KEY_UP)) {
		if (f_on_chips())
			hdr_enter();
		else if (!f_chips_shown()) {
			f_show_chips();
			if (f_chips_shown())
				F.sel = 0;
			else
				hdr_enter();
		} else
			hdr_enter();
		g_krepeat &= ~KEY_UP;
	}
	if (U.buttons && !g_dialog.open && (g_krepeat & (KEY_UP | KEY_DOWN))) {
		int d = (g_krepeat & KEY_DOWN) ? 1 : -1;
		const FView *c = &F.v[F.sel];
		if (grid && c->kind == FV_ITEM) { // iconos: la casilla de la fila de arriba o de abajo más cerca en x
			int best = -1;
			for (int k = F.sel + d; k >= 0 && k < F.nv; k += d) {
				const FView *o = &F.v[k];
				if (o->y == c->y)
					continue;
				if (best >= 0 && o->y != F.v[best].y)
					break;
				if (o->kind != FV_ITEM) {
					if (best < 0)
						best = k;
					break;
				}
				if (best < 0 || fabsf(o->x - c->x) < fabsf(F.v[best].x - c->x))
					best = k;
			}
			F.sel = best >= 0 ? best : F.sel;
		} else {
			F.sel += d;
			while (F.sel > 0 && F.sel < F.nv - 1 && F.v[F.sel].kind == FV_CAPS)
				F.sel += d;
		}
		F.sel = F.sel < 0 ? 0 : F.sel >= F.nv ? F.nv - 1 : F.sel;
		if (F.v[F.sel].kind == FV_CAPS && F.sel + 1 < F.nv)
			F.sel++;
		const FView *v = &F.v[F.sel];
		float vy = F.sel > 0 && (F.v[F.sel - 1].kind == FV_CAPS || F.v[F.sel - 1].kind == FV_GROUP) ? F.v[F.sel - 1].y : v->y; // (con sus letras de encima)
		if (vy < F.target)
			F.target = vy;
		if (v->y + v->h > F.target + VIEW_H - barh)
			F.target = v->y + v->h - VIEW_H + barh;
	}
	if (U.buttons && !g_dialog.open && f_on_chips() && (g_krepeat & (KEY_LEFT | KEY_RIGHT)))
		F.chip = (F.chip + ((g_krepeat & KEY_RIGHT) ? 1 : CH_SHOWN - 1)) % CH_SHOWN;
	if (U.buttons && !g_dialog.open && F.search && (g_krepeat & (KEY_LEFT | KEY_RIGHT)) && sr_nkinds() > 1)
		sr_next_kind((g_krepeat & KEY_RIGHT) ? 1 : -1);
	if (U.buttons && !g_dialog.open && grid && F.sel >= 0 && F.v[F.sel].kind == FV_ITEM && (g_krepeat & (KEY_LEFT | KEY_RIGHT))) {
		int k = F.sel + ((g_krepeat & KEY_RIGHT) ? 1 : -1);
		if (k >= 0 && k < F.nv && F.v[k].kind == FV_ITEM && F.v[k].y == F.v[F.sel].y)
			F.sel = k;
	}
	F.target = clampf(F.target, 0, max);
	F.off = approach(F.off, F.target, 18);

	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
	if (MS.on && g_touch.sy >= VIEW_Y + VIEW_H - QR_PAD - 46) // la barra de la selección tapa las filas de debajo
		inview = false;
	int open = -1, menu = -1, pick = -1, msel = -1; // fila que se abre, cuyo menú se pide, que se marca o con la que empieza la selección
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float po = fminf(F.pull, 70) * 0.6f; // lo que baja la lista al tirar
	if (po > 1) {
		float a = clampf(F.pull / 40, 0, 1);
		draw_icon(F.pull >= 40 ? IC_UP : IC_DOWN, BOT_W / 2 - text_width(_("Accesos rápidos"), TS_SUB) / 2 - 12, VIEW_Y + po / 2, 11, col_alpha(MU_ACC, a));
		text_draw_center(_("Accesos rápidos"), BOT_W / 2, VIEW_Y + po / 2 - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(MU_ACC, a));
	}
	// las tarjetas de las filas y, encima, el resaltado de la elegida, que se desliza hasta ella
	F.enter = fminf(1, F.enter + g_dt / 0.5f);
	if (F.push && F.enter < 1 && !g_a11y.reduce_motion) // (la carpeta de antes se oscurece mientras entra la nueva)
		draw_rect(0, VIEW_Y, BOT_W, VIEW_H, col_alpha(T.dim, 0.6f * (1 - ease_out_cubic(clampf(F.enter * 2.2f, 0, 1)))));
	{
		float k0 = f_stagger(F.enter, 0), dx0 = F.push * (1 - k0) * 28;
		g_fa = k0;
		bool list = !grid || F.search;
		int sel_run = -1;
		for (int i = 0; list && i < F.nv; i++) {
			if (F.v[i].kind != FV_ITEM || (i > 0 && F.v[i - 1].kind == FV_ITEM))
				continue;
			int j = i;
			while (j + 1 < F.nv && F.v[j + 1].kind == FV_ITEM)
				j++;
			const FView *a = &F.v[i];
			f_card(a->x + dx0, VIEW_Y + a->y - F.off + po, a->w, F.v[j].y + F.v[j].h - a->y, 14);
			if (F.sel >= i && F.sel <= j)
				sel_run = i;
		}
		if (sel_run >= 0 && (U.buttons || f_selected())) {
			const FView *v = &F.v[F.sel];
			if (F.hl_for != sel_run || g_a11y.reduce_motion)
				F.hl_y = v->y, F.hl_for = sel_run;
			F.hl_y = approach(F.hl_y, v->y, 26);
			f_hl(v->x + 4 + dx0, VIEW_Y + F.hl_y - F.off + po + 2, v->w - 8, v->h - 4, 9, U.buttons);
		} else
			F.hl_for = -1;
		g_fa = 1;
	}
	int vis = 0; // filas que se ven: la entrada va de una en una
	for (int i = 0; i < F.nv; i++) {
		const FView *v = &F.v[i];
		float y = VIEW_Y + v->y - F.off + po;
		if (y + v->h < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		if (v->kind == FV_CHIPS) {
			float cw = (BOT_W - 12) / (float)CH_SHOWN;
			for (int c = 0; c < CH_SHOWN; c++) {
				float cx = 6 + c * cw;
				bool here = c == CH_SAVES ? (F.nosaves || strstr(F.path, "/Checkpoint/saves") || !strncasecmp(F.path, "/JKSV", 5))
				                          : !F.nosaves && !strcasecmp(F.path, CHIP_PATH[c]);
				bool hl = here || (U.buttons && f_on_chips() && F.chip == c) || (inview && touch_in(cx, y + 2, cw, 40));
				if (hl)
					draw_rrect(cx + 2, y + 3, cw - 4, 38, 10, here ? col_alpha(MU_ACC, 0.18f) : T.surface);
				draw_icon(chip_icon(c), cx + cw / 2, y + 15, 16, here ? MU_ACC : T.text2);
				// el nombre entero: si no cabe, un poco más pequeño (nunca cortado)
				float sc = 0.32f, lw = text_width(chip_name(c), sc);
				if (lw > cw - 4)
					sc *= (cw - 4) / lw, lw = cw - 4;
				text_draw(chip_name(c), cx + (cw - lw) / 2, y + 26 + (text_lineh(0.32f) - text_lineh(sc)) / 2, sc, here ? MU_ACC : T.text3);
				if (inview && tap(cx, y + 2, cw, 40))
					f_open_chip(c);
			}
			if (U.buttons && f_on_chips() && !g_dialog.open && (g_kdown & KEY_A))
				f_open_chip(F.chip);
			continue;
		}
		// la entrada: cada fila llega un poco después que la anterior, desde el lado por el que se va
		float ek = f_stagger(F.enter, vis++), dx = F.push * (1 - ek) * 28;
		g_fa = ek;
		bool pressed = inview && touch_in(6, y, BOT_W - 12, v->h);
		bool selected = i == F.sel && (U.buttons || f_selected());
		if (v->kind == FV_CAPS) { // cuántos hay, en letras pequeñas sobre la tarjeta
			char t[160];
			f_caps_text(t, sizeof t);
			f_caps(t, v->x + 12 + dx, y + 6, v->w - 24);
			continue;
		}
		if (v->kind == FV_GROUP) { // «Agrupar por»: su nombre y cuántos, en letras pequeñas; se pliega tocándolo (o con A)
			bool closed = F.gclosed & (1u << v->idx);
			if (pressed || (U.buttons && selected))
				f_hl(10 + dx, y + 1, BOT_W - 20, v->h - 2, 8, U.buttons && selected);
			static const u32 MKC[6] = {0xFF4444EF, 0xFF1673F9, 0xFF08B3EA, 0xFF5EC522, 0xFFF6823B, 0xFFF755A8};
			float tx = 24 + dx;
			if (V.f_group == 4 && v->idx < 6) // por color: su punto delante
				draw_circle(tx + 3, y + v->h / 2, 3.5f, FA(MKC[v->idx])), tx += 11;
			char t[96];
			snprintf(t, sizeof t, "%s  ·  %d", f_grp_name(v->idx), v->n);
			f_upper(t);
			f_caps(t, tx, y + (v->h - text_lineh(TS_CAPS)) / 2, BOT_W - 60 - tx);
			draw_icon(closed ? IC_CHEV_RIGHT : IC_CHEV_DOWN, BOT_W - 20 + dx, y + v->h / 2, 10, FA(T.text3));
			if ((inview && tap(6, y, BOT_W - 12, v->h)) || (U.buttons && selected && (g_kdown & KEY_A) && !g_dialog.open)) {
				F.gclosed ^= 1u << v->idx;
				f_build_view();
			}
			continue;
		}
		if (v->kind == FV_FILTER) { // tipos de lo encontrado: Todo, Imágenes, Carpetas…
			sr_filter_row(y, inview);
			continue;
		}
		if (v->kind == FV_TRASH) { // la papelera, en su tarjeta
			float x = v->x + dx, w = v->w;
			f_card(x, y, w, v->h, 14);
			if ((inview && touch_in(x, y, w, v->h)) || (U.buttons && i == F.sel))
				f_hl(x + 4, y + 2, w - 8, v->h - 4, 9, U.buttons && i == F.sel);
			draw_rrect(x + 10, y + 6, 24, 24, 6, FA(T.surface2));
			draw_icon(IC_TRASH, x + 22, y + 18, 13, FA(T.text2));
			int tc;
			char sz[24], sub[96];
			util_fmt_size(sz, sizeof sz, trash_size(&tc));
			if (tc == 1)
				snprintf(sub, sizeof sub, _("1 elemento · %s"), sz);
			else
				snprintf(sub, sizeof sub, _("%d elementos · %s"), tc, sz);
			text_draw(_("Papelera"), x + 42, y + 3, TS_BODY, FA(T.text));
			text_draw_clip(sub, x + 42, y + 19, w - 80, TS_SUB, FA(T.text3));
			draw_icon(IC_CHEV_RIGHT, x + w - 16, y + v->h / 2, 10, FA(T.text3));
			if ((inview && tap(x, y, w, v->h)) || (U.buttons && i == F.sel && (g_kdown & KEY_A) && !g_dialog.open)) {
				g_fa = 1;
				f_load("@trash");
				return;
			}
			continue;
		}
		if (v->kind == FV_SYSHDR) {
			if (pressed || (U.buttons && selected))
				f_hl(10 + dx, y + 1, BOT_W - 20, v->h - 2, 8, U.buttons && selected);
			char t[96];
			snprintf(t, sizeof t, "%s  ·  %d", _("CARPETAS DEL SISTEMA"), v->idx);
			f_caps(t, 24 + dx, y + (v->h - text_lineh(TS_CAPS)) / 2, BOT_W - 60);
			draw_icon(F.sys_open ? IC_CHEV_DOWN : IC_CHEV_RIGHT, BOT_W - 20 + dx, y + v->h / 2, 10, FA(T.text3));
			if ((inview && tap(6, y, BOT_W - 12, v->h)) || (U.buttons && selected && (g_kdown & KEY_A) && !g_dialog.open)) {
				F.sys_open = !F.sys_open;
				f_build_view();
			}
			continue;
		}
		const FEnt *e = &F.e[v->idx];
		IconId ic;
		u32 col;
		f_kind(e, &ic, &col);
		g_clip_ell = !selected; // solo el marcado se desplaza si no cabe
		const Texture *thumb = th_get(v->idx);
		if (grid) { // casilla: icono o miniatura grande y el nombre debajo
			float gx = v->x + dx;
			bool tp = inview && touch_in(v->x, y, v->w, v->h);
			if (tp || selected)
				f_hl(gx + 2, y + 2, v->w - 4, v->h - 4, 12, U.buttons && selected);
			float cx = gx + v->w / 2, cy = y + 30;
			if (thumb) {
				float k = fminf(52.0f / thumb->w, 52.0f / thumb->h), tw = thumb->w * k, th = thumb->h * k;
				draw_shadow(cx - tw / 2, cy - th / 2 + 2, tw, th, 6, FA(col_alpha(T.shadow, 0.6f)));
				draw_texture_round((Texture *)thumb, cx - tw / 2, cy - th / 2, tw, th, 6, g_fa);
			} else
				f_kicon(ic, col, cx - 22, cy - 22, 44, 12);
			if (e->color)
				draw_circle(gx + 10, y + 9, 4, FA(col));
			if (MS.on) { // casilla para elegir, arriba a la izquierda
				bool pk = ms_has(e->name);
				f_check(gx + 13, y + 13, pk);
				if (pk)
					draw_rrect_outline(gx + 2, y + 2, v->w - 4, v->h - 4, 12, 1.5f, FA(T.accent));
			}
			if (e->sys && V.protect_sys && !MS.on) {
				draw_circle(cx + 20, cy + 18, 7, FA(T.surface));
				draw_icon(IC_LOCK, cx + 20, cy + 18, 10, FA(T.warn));
			}
			// el nombre y, a su derecha en la marcada, ⋮ para las opciones (lo mismo que Y)
			float ddx = gx + v->w - 10, ddy = y + 58 + text_lineh(TS_SUB) / 2;
			text_draw_center_clip(e->name, cx - 6, y + 58, v->w - 22, TS_SUB, FA(T.text));
			bool tdots = !MS.on && selected; // ⋮ solo en la casilla marcada
			if (tdots) {
				draw_circle(ddx, ddy, 8, FA(T.surface2));
				draw_icon(IC_DOTS, ddx, ddy, 11, FA(T.text));
			}
			if (MS.on && inview && !g_touch.long_fired && tap(v->x, y, v->w, v->h))
				pick = i;
			else if (tdots && inview && tap(ddx - 10, y + 44, 20, v->h - 44))
				menu = i;
			else if (!MS.on && inview && long_press(v->x, y, v->w, v->h))
				msel = i;
			else if (!MS.on && inview && tap(v->x, y, v->w, v->h))
				open = f_tap_open(i);
			continue;
		}
		// una fila de la tarjeta: el icono de su tipo (o la foto), el nombre y debajo su tamaño y fecha;
		// en la marcada, a la derecha, «⋮» para las opciones (se comprueba antes que la fila)
		float x = v->x + dx, w = v->w, mx = x + w - 36;
		bool mp = inview && touch_in(mx, y, 36, v->h);
		if (i > 0 && F.v[i - 1].kind == FV_ITEM)
			draw_rect(x + 42, y, w - 46, 1, FA(T.divider));
		if (pressed && !selected)
			f_hl(x + 4, y + 2, w - 8, v->h - 4, 9, false);
		float ix = x + 10;
		if (MS.on) { // casilla para elegir, delante del icono
			f_check(x + 18, y + v->h / 2, ms_has(e->name));
			ix = x + 32;
		}
		if (thumb) { // la foto o el icono del programa, en pequeño
			float k = fminf(24.0f / thumb->w, 24.0f / thumb->h), tw = thumb->w * k, th = thumb->h * k;
			draw_texture_round((Texture *)thumb, ix + 12 - tw / 2, y + 18 - th / 2, tw, th, 5, g_fa);
		} else
			f_kicon(ic, col, ix, y + 6, 24, 6);
		if (e->sys && V.protect_sys && !MS.on) {
			draw_circle(ix + 21, y + 26, 6, FA(T.surface));
			draw_icon(IC_LOCK, ix + 21, y + 26, 8, FA(T.warn));
		}
		char sub[64], when[24] = "", sz[24];
		if (e->mtime)
			util_fmt_when(when, sizeof when, e->mtime);
		if (e->dir)
			snprintf(sub, sizeof sub, "%s%s%s", _("Carpeta"), when[0] ? " · " : "", when);
		else {
			util_fmt_size(sz, sizeof sz, e->size);
			snprintf(sub, sizeof sub, "%s%s%s", sz, when[0] ? " · " : "", when);
		}
		// ⋮ solo en la fila marcada; en las carpetas, «›»
		bool dots = !MS.on && selected;
		float tx = ix + 32, tw = x + w - tx - (dots || e->dir ? 40 : 12);
		if (e->color) { // destacada: un punto de su color delante del nombre
			draw_circle(tx + 3, y + 3 + text_lineh(TS_BODY) / 2, 3.5f, FA(col));
			text_draw_clip(e->name, tx + 10, y + 3, tw - 10, TS_BODY, FA(T.text));
		} else
			text_draw_clip(e->name, tx, y + 3, tw, TS_BODY, FA(T.text));
		if (F.search) { // la carpeta donde está y luego lo de siempre
			const char *dn = SR.dirs[e->sdir];
			float dw = fminf(text_width(dn, TS_SUB), tw * 0.65f);
			text_draw_clip(dn, tx, y + 19, dw, TS_SUB, FA(T.text2));
			char rest[80];
			snprintf(rest, sizeof rest, " · %s", sub);
			text_draw_clip(rest, tx + dw, y + 19, tw - dw, TS_SUB, FA(T.text3));
		} else
			text_draw_clip(sub, tx, y + 19, tw, TS_SUB, FA(T.text3));
		if (dots) {
			draw_circle(x + w - 23, y + v->h / 2, 11, FA(mp ? T.divider : T.surface2));
			draw_icon(IC_DOTS, x + w - 23, y + v->h / 2, 12, FA(T.text));
		} else if (e->dir && !MS.on)
			draw_icon(IC_CHEV_RIGHT, x + w - 16, y + v->h / 2, 10, FA(T.text3));
		float rw = dots ? w - 36 : w; // donde no hay ⋮, toda la fila abre
		if (MS.on && inview && !g_touch.long_fired && tap(v->x, y, w, v->h))
			pick = i;
		else if (dots && inview && tap(v->x + w - 36, y, 36, v->h))
			menu = i;
		else if (!MS.on && inview && long_press(v->x, y, rw, v->h))
			msel = i; // pulsación larga: a elegir varios, empezando por este
		else if (!MS.on && inview && tap(v->x, y, rw, v->h))
			open = f_tap_open(i);
	}
	g_fa = 1;
	gfx_clip_off();
	g_clip_ell = false;
	float my = VIEW_Y + (f_chips_shown() ? 44 : 0) - F.off;

	if (F.missing) {
		// acceso rápido a una carpeta que aún no existe: se ofrece crearla, como en la web
		f_empty(IC_FOLDER, _("Esta carpeta aún no existe"), F.path, my + 6);
		char t[64];
		snprintf(t, sizeof t, "%s", _("Crear carpeta"));
		if (f_btn(BOT_W / 2 - 80, my + 150, 160, 32, GLYPH_A, t, 0, U.buttons) || (U.buttons && (g_kdown & KEY_A))) {
			if (fsx_mkdirs(F.path) == 0) {
				state_lock();
				event_add(EV_MKDIR, strrchr(F.path, '/') + 1, G.console, 0);
				state_unlock();
			}
			f_reload_keep();
		}
	} else if (F.nosaves) {
		f_empty(IC_STAR, _("Partidas"), _("Las partidas de los juegos se guardan cifradas dentro de «Nintendo 3DS». Crea una copia con Checkpoint o JKSM y aparecerá aquí."), my + 6);
	} else if (F.search && F.n == 0) {
		if (!SR.done)
			f_empty(IC_SEARCH, _("Buscando…"), "", my + 6);
		else {
			char t[200];
			snprintf(t, sizeof t, _("No se encontró nada con «%s»"), SR.q);
			f_empty(IC_SEARCH, t, _("La búsqueda incluye esta carpeta y todas sus subcarpetas."), my + 6);
		}
	} else if (F.titles && F.n == 0 && tl_loading()) {
		f_empty(IC_GAMEPAD, _("Leyendo los títulos instalados…"), "", my + 6);
	} else if (F.titles && F.n == 0) {
		f_empty(IC_GAMEPAD, _("No hay juegos ni apps instalados en la SD"), "", my + 6);
	} else if (F.trash && F.n == 0) {
		char t[96];
		snprintf(t, sizeof t, _("Los elementos eliminados se conservan %d días"), TRASH_DAYS);
		f_empty(IC_TRASH, _("La papelera está vacía"), t, my + 6);
	} else if (!F.err && F.n == 0 && U.app == AP_DL && f_app_root()) {
		f_empty(IC_DOWNLOAD, _("Aún no hay descargas"), _("Aquí se guarda lo que descargues desde un enlace, un código QR o la Nube."), my + 6);
	} else if (F.err || F.n == 0) {
		f_empty(F.err ? IC_INFO : IC_FOLDER, F.err ? _("No se pudo abrir esta carpeta") : _("Carpeta vacía"), "", my + 6);
	}
	if (U.buttons && !g_dialog.open && F.sel >= 0 && F.v[F.sel].kind == FV_ITEM) {
		if ((g_kdown & KEY_A) && MS.on)
			pick = F.sel;
		else if (g_kdown & KEY_A)
			open = F.sel;
		else if ((g_kdown & KEY_Y) && !MS.on)
			menu = F.sel;
	}
	if (MS.on && U.buttons && !g_dialog.open && (g_kdown & KEY_Y))
		MA.open = MA.just = true, MA.sel = 0;
	if (F.search) { // un resultado: se abre en su carpeta (B vuelve aquí); X solo lleva a ella
		if (msel >= 0)
			menu = msel;
		bool go = U.buttons && !g_dialog.open && (g_kdown & KEY_X) && f_selected();
		int i = menu >= 0 ? menu : open >= 0 ? open : go ? F.sel : -1;
		if (i >= 0) {
			F.sel = i;
			const FEnt *e = &F.e[F.v[i].idx];
			if (e->dir && open >= 0) { // una carpeta: se entra en ella
				char full[700];
				f_full(F.v[i].idx, full, sizeof full);
				SR.sel_keep = i;
				f_load(full);
				util_strlcpy(SR.back, full, sizeof SR.back);
				return;
			}
			sr_goto(F.v[i].idx);
			if (menu >= 0)
				f_menu_open();
			else if (open >= 0 && f_selected())
				f_open_item(F.v[F.sel].idx);
		}
		return;
	}
	if (F.titles) { // un título: sus opciones (copia de la partida, sus copias, desinstalar)
		int i = menu >= 0 ? menu : open >= 0 ? open : msel;
		if (i >= 0) {
			F.sel = i;
			TT.open = TT.just = true, TT.sel = 0;
		}
		return;
	}
	if (F.trash) {
		if (open >= 0 && U.buttons && (g_kdown & KEY_A))
			trash_do_restore(F.v[open].idx);
		else if (open >= 0 || menu >= 0) {
			F.sel = open >= 0 ? open : menu;
			TS.open = TS.just = true, TS.sel = 0;
		}
		return;
	}
	if (pick >= 0) {
		F.sel = pick;
		ms_toggle(F.e[F.v[pick].idx].name);
	}
	if (msel >= 0 && F.trash)
		menu = msel, msel = -1;
	if (msel >= 0) {
		F.sel = msel;
		ms_start(F.e[F.v[msel].idx].name);
		f_build_view();
	}
	if (MS.on) { // barra de acciones de la selección, sobre el botón del QR
		bool any = MS.n > 0, cia = ms_cias() > 0;
		struct {
			IconId ic;
			const char *t;
			int act;
			bool on;
		} B[5] = {{IC_DUP, _("Copiar"), FA_COPY, any},
		          {IC_FOLDER, _("Cortar"), FA_MOVE, any && !ms_locked()},
		          {IC_STAR, _("Destacar"), FA_COLORS, any},
		          {IC_TRASH, _("Borrar"), FA_DELETE, any && !ms_locked()},
		          {IC_DOWNLOAD, _("Instalar"), FA_INSTALL, cia}};
		int nb = cia ? 5 : 4;
		// una cápsula oscura (clara en el tema oscuro) que sube al empezar a elegir
		g_msbar = g_a11y.reduce_motion ? 1 : approach(g_msbar, 1, 12);
		float kk = ease_out_back(g_msbar);
		float by = VIEW_Y + VIEW_H - QR_PAD - 46 + (1 - kk) * 60, bw = (BOT_W - 20) / (float)nb;
		draw_shadow(10, by + 3, BOT_W - 20, 44, 22, T.shadow);
		draw_button_body(10, by, BOT_W - 20, 44, 22, T.fill, false, 1);
		u32 red = T.dark ? T.danger : col_hex(0xFF6961), green = T.dark ? T.ok : col_hex(0x30D158);
		for (int k = 0; k < nb; k++) {
			float bx = 10 + k * bw;
			u32 c = !B[k].on ? col_alpha(T.on_fill, 0.35f) : B[k].act == FA_DELETE ? red : B[k].act == FA_INSTALL ? green : T.on_fill;
			if (B[k].on && touch_in(bx, by, bw, 44))
				draw_rrect(bx + 3, by + 3, bw - 6, 38, 19, col_alpha(T.on_fill, 0.14f));
			draw_icon(B[k].ic, bx + bw / 2, by + 15, 14, c);
			text_draw_center_clip(B[k].t, bx + bw / 2, by + 26, bw - 4, 0.34f, c);
			if (B[k].on && !g_dialog.open && tap(bx, by, bw, 42)) {
				ms_do(B[k].act);
				g_touch.up = false; // el mismo toque no sigue a «Copiar aquí», que está en el mismo sitio
			}
		}
	} else
		g_msbar = 0;
	if (!MS.on && U.buttons && !g_dialog.open && (g_kdown & KEY_B)) {
		if (F.nosaves)
			f_reload_keep();
		else if (f_app_root() && !F.search && U.app == AP_DL) // lo descargado: a las tarjetas de Descargas
			dl_view_close();
		else if (f_app_root() && !F.search) // en la carpeta de la aplicación: al inicio
			hm_show();
		else if (!f_back_to_results())
			f_up();
	}
	if (menu >= 0) {
		F.sel = menu;
		f_menu_open();
	} else if (open >= 0 && !MS.on) {
		f_open_item(open);
	}
}

// ---- menú de un archivo o carpeta
static struct {
	bool open;
	float anim;
	int idx;     // elemento de F.e
	int acts[12], n, sel, color;
	char name[128]; // de qué es: si la lista se vuelve a leer con el menú abierto, se busca otra vez por el nombre
	bool just;   // se acaba de abrir: el toque o el botón que lo abrió no cuenta
} FM;

static void f_menu_open(void)
{
	const FEnt *e = f_selected();
	if (!e)
		return;
	FM.idx = F.v[F.sel].idx;
	util_strlcpy(FM.name, e->name, sizeof FM.name);
	FM.n = 0;
	bool locked = e->sys && V.protect_sys;
	if (!e->dir && is_cia_ext(f_ext(e->name)))
		FM.acts[FM.n++] = FA_INSTALL;
	if (!e->dir && !strcasecmp(f_ext(e->name), "txt") && !vw_is_open()) // un texto, también para leerlo como un libro
		FM.acts[FM.n++] = FA_READ;
	bool html = !strcasecmp(f_ext(e->name), "html") || !strcasecmp(f_ext(e->name), "htm");
	if (!e->dir && !f_is_img(e) && (!f_is_txt(e) || html) && !vw_is_open()) // cualquier archivo se puede mirar como texto (y un .html, editar)
		FM.acts[FM.n++] = FA_ASTEXT;
	if (!locked && !e->dir && (f_is_txt(e) || !*f_ext(e->name))) // txt → py, cpp, java…
		FM.acts[FM.n++] = FA_TYPE;
	if (!locked) {
		FM.acts[FM.n++] = FA_RENAME;
		FM.acts[FM.n++] = FA_MOVE;
	}
	FM.acts[FM.n++] = FA_COPY;
	if (!locked)
		FM.acts[FM.n++] = FA_DELETE;
	if (!vw_is_open())
		FM.acts[FM.n++] = FA_SELECT;
	if (!e->dir)
		FM.acts[FM.n++] = FA_HASH;
	if (!F.trash)
		FM.acts[FM.n++] = FA_ZIP;
	if (!e->dir && !F.trash && cl_connected())
		FM.acts[FM.n++] = FA_CLOUD;
	FM.sel = 0;
	FM.color = e->color;
	FM.open = true;
	FM.just = true;
}

static const char *fa_name(int a)
{
	switch (a) {
	case FA_INSTALL: return _("Instalar");
	case FA_RENAME: return _("Renombrar");
	case FA_MOVE: return _("Cortar");
	case FA_COPY: return _("Copiar");
	case FA_DELETE: return _("Eliminar");
	case FA_ASTEXT: return _("Abrir como texto");
	case FA_TYPE: return _("Cambiar tipo");
	case FA_SELECT: return _("Seleccionar varios");
	case FA_HASH: return _("MD5 y SHA-256");
	case FA_ZIP: return _("Comprimir en ZIP");
	case FA_CLOUD: return _("Subir a OneDrive");
	case FA_READ: return _("Abrir en Libros");
	default: return _("Destacar");
	}
}

static IconId fa_icon(int a)
{
	static const IconId IC[13] = {IC_DOWNLOAD, IC_PEN, IC_FOLDER, IC_DUP, IC_TRASH, IC_STAR, IC_NOTE, IC_CODE, IC_CHECK, IC_SHIELD, IC_ARCHIVE, IC_CLOUD, IC_BOOK};
	return IC[a];
}

static void f_reload(void)
{
	char p[512];
	util_strlcpy(p, F.path, sizeof p);
	f_load(p);
}

// cambiar el tipo de un texto: la extensión. Con el editor abierto, sigue abierto con los colores nuevos
static const char *const TY_EXT[] = {"txt", "py", "c", "cpp", "h", "java", "js", "html", "css", "json", "lua", "md", "sh", "ini", "xml", "gm9"};
#define TY_N ((int)ARRAY_LEN(TY_EXT))
static struct {
	bool open, just;
	float anim;
	int sel;
} TY;

static void f_set_type(const char *ext)
{
	const FEnt *e = &F.e[FM.idx];
	char nm[140], full[700], dst[900], a[720], b[920];
	util_strlcpy(nm, e->name, sizeof nm);
	char *dot = strrchr(nm, '.');
	if (dot && dot != nm)
		*dot = 0;
	snprintf(nm + strlen(nm), sizeof nm - strlen(nm), ".%s", ext);
	if (!strcmp(nm, e->name))
		return;
	f_full(FM.idx, full, sizeof full);
	snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
	bool d;
	u64 sz;
	snprintf(a, sizeof a, "sdmc:%s", full);
	snprintf(b, sizeof b, "sdmc:%s", dst);
	if (fsx_stat(dst, &d, &sz) == 0) {
		toast_icon(_("Ya existe un archivo con ese nombre"), IC_CLOSE, T.danger);
		return;
	}
	if (rename(a, b) != 0) {
		toast_icon(_("No se pudo renombrar"), IC_CLOSE, T.danger);
		return;
	}
	state_lock();
	mark_moved(full, dst);
	event_add(EV_RENAME, nm, G.console, 0);
	G.rev++;
	state_unlock();
	bool open = VW.kind == VW_TXT;
	f_reload_keep();
	for (int i = 0; i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
			F.sel = i;
			if (open) { // el editor sigue con el mismo texto (con o sin cambios), ahora con otros colores
				VW.idx = F.v[i].idx;
				util_strlcpy(VW.path, dst, sizeof VW.path);
				VW.lang = hl_lang(ext);
				VW.hlv = 0;
			}
		}
	char msg[80];
	snprintf(msg, sizeof msg, _("Tipo cambiado a .%s"), ext);
	toast_icon(msg, IC_CODE, T.accent);
}

static void ty_draw(void)
{
	TY.anim = approach(TY.anim, TY.open ? 1 : 0, 14);
	if (TY.anim < 0.01f)
		return;
	g_sheets_now++;
	const int COLS = 4;
	const float G = 6, CW = (BOT_W - 32 - (COLS - 1) * G) / COLS, CH = 30;
	int rows = (TY_N + COLS - 1) / COLS;
	float y = f_sheet_bg(TY.anim, 76 + rows * (CH + G) + 12);
	bool fresh = TY.just, live = TY.open && !fresh;
	TY.just = false;
	const FEnt *e = &F.e[FM.idx];
	const char *cur = f_ext(e->name);
	g_fa = ease_out_cubic(TY.anim);
	IconId kic;
	u32 kcol;
	f_kind(e, &kic, &kcol);
	f_sheet_head(18, y + 18, kic, kcol, th_get(FM.idx), _("Cambiar tipo"), e->name, BOT_W - 36);
	char cap[64];
	util_strlcpy(cap, _("Cambiar tipo"), sizeof cap);
	f_upper(cap);
	f_caps(cap, 20, y + 60, BOT_W - 40);
	int pick = -1;
	if (U.buttons && live) {
		if (g_krepeat & KEY_RIGHT) TY.sel = (TY.sel + 1) % TY_N;
		if (g_krepeat & KEY_LEFT) TY.sel = (TY.sel + TY_N - 1) % TY_N;
		if (g_krepeat & KEY_DOWN) TY.sel = TY.sel + COLS < TY_N ? TY.sel + COLS : TY.sel % COLS;
		if (g_krepeat & KEY_UP) TY.sel = TY.sel >= COLS ? TY.sel - COLS : (rows - 1) * COLS + TY.sel < TY_N ? (rows - 1) * COLS + TY.sel : TY.sel;
	}
	float sa = g_fa;
	for (int i = 0; i < TY_N; i++) {
		float cx = 16 + (i % COLS) * (CW + G), cy = y + 76 + (i / COLS) * (CH + G);
		float k = f_stagger(TY.anim, i), s = g_a11y.reduce_motion ? 1 : 0.7f + 0.3f * ease_out_back(k);
		g_fa = sa * k;
		bool now = !strcasecmp(cur, TY_EXT[i]), me = U.buttons && TY.sel == i, pr = live && touch_in(cx, cy, CW, CH);
		float w = CW * s, h = CH * s, x = cx + (CW - w) / 2, yy = cy + (CH - h) / 2 + (pr ? 1 : 0);
		if (now)
			draw_button_body(x, yy, w, h, h / 2, FA(T.fill), pr, g_fa);
		else {
			draw_shadow(x, yy + 2, w, h, h / 2, FA(col_alpha(T.shadow, 0.5f)));
			draw_surface(x, yy, w, h, h / 2, g_fa);
			if (pr)
				draw_rrect(x, yy, w, h, h / 2, FA(col_alpha(T.text, 0.06f)));
		}
		if (me)
			draw_rrect_outline(x - 3, yy - 3, w + 6, h + 6, h / 2 + 3, 1.5f, FA(T.accent));
		char t[12];
		snprintf(t, sizeof t, ".%s", TY_EXT[i]);
		text_draw_center_clip(t, cx + CW / 2, yy + (h - text_lineh(TS_BODY)) / 2, w - 8, TS_BODY, FA(now ? T.on_fill : T.text));
		if (live && (tap(cx, cy, CW, CH) || (me && (g_kdown & KEY_A))))
			pick = i;
	}
	g_fa = 1;
	if (!live)
		return;
	if (pick >= 0) {
		TY.open = false;
		f_set_type(TY_EXT[pick]);
	} else if ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy < y)) {
		TY.open = false;
	}
	g_kdown &= ~(KEY_A | KEY_B);
	g_touch.up = false;
}

static void fa_run(int a)
{
	const FEnt *e = &F.e[FM.idx];
	char full[700];
	f_full(FM.idx, full, sizeof full);
	FM.open = false;
	if (a == FA_ASTEXT) {
		vw_load(FM.idx);
		return;
	}
	if (a == FA_READ) {
		rv_open(full, U.app);
		return;
	}
	if (a == FA_SELECT) {
		ms_start(e->name);
		f_build_view();
		return;
	}
	if (a == FA_ZIP) { // el nombre se pide con el teclado, fuera del dibujo
		zq_set(F.path, (char (*)[128])e->name, 1);
		return;
	}
	if (a == FA_HASH) { // se calcula aparte; la hoja y la pantalla de arriba lo enseñan
		hash_start(full);
		util_strlcpy(HS.path, full, sizeof HS.path);
		HS.cmp = HCHK_NONE;
		HS.open = HS.just = true;
		HS.sel = 0;
		return;
	}
	if (a == FA_CLOUD) { // a la carpeta de la nube que se está viendo; si no, a Cloud3DS
		const FEnt *e = f_selected();
		if (!e)
			return;
		char full[700];
		f_full(F.v[F.sel].idx, full, sizeof full);
		cloud_upload(full, cloud_depth() > 1 ? cloud_folder_id() : "");
		char m[200];
		snprintf(m, sizeof m, _("Subiendo «%s» a OneDrive"), e->name);
		toast_icon(m, IC_UPLOAD, T.accent);
		return;
	}
	if (a == FA_TYPE) { // también con el editor abierto: solo cambia la extensión
		TY.open = TY.just = true;
		TY.sel = 0;
		return;
	}
	// renombrar, mover, copiar o borrar lo que se está viendo: primero se cierra el visor
	if (vw_is_open() && a != FA_INSTALL) {
		if (vw_dirty()) {
			toast_icon(_("Primero guarda o descarta los cambios"), IC_INFO, T.warn);
			return;
		}
		vw_close();
	}
	if (a == FA_INSTALL) {
		char err[24] = "";
		int id = strlen(full) < 256 ? ins_request(full, G.console, false, err, sizeof err) : -1;
		if (id < 0) {
			toast_icon(!strcmp(err, "system_title") ? _("Por seguridad, no se instalan títulos del sistema") : !strcmp(err, "already") ? _("Ya está pendiente de instalación en la consola")
			                                                                                                  : _("La consola no reconoce este CIA"),
			           IC_CLOSE, T.danger);
			return;
		}
		// elegido aquí mismo: no hace falta la tarjeta de confirmación, salvo que no se pueda
		InsReq r;
		ins_peek(full, &r);
		if (r.self && !(r.inst_ver >= 0 && r.inst_ver > r.ver)) { // Cloud3DS: con el actualizador
			ins_decide(id, INS_KEEP);
			UL.n = 1;
			util_strlcpy(UL.f[0].path, full, sizeof UL.f[0].path);
			ins_ver_text(r.ver, UL.f[0].ver, sizeof UL.f[0].ver);
			char msg[400];
			snprintf(msg, sizeof msg, _("Se instalará i3DS v%s desde %s. No apagues la consola durante el proceso."), UL.f[0].ver, full);
			U.dlg_arg = 0;
			dialog_open(DLG_UPDFILE, _("¿Actualizar desde la SD?"), msg, _("Actualizar"), false);
			return;
		}
		if (r.inst_ver >= 0 && r.inst_ver > r.ver) {
			ins_decide(id, INS_KEEP);
			toast_icon(_("Ya hay una versión más reciente instalada"), IC_INFO, T.warn);
			return;
		}
		ins_decide(id, INS_ACCEPT);
		toast_icon(_("Instalando…"), IC_DOWNLOAD, T.ok);
	} else if (a == FA_RENAME) {
		U.want_frename = true;
	} else if (a == FA_DELETE) {
		char msg[200];
		snprintf(msg, sizeof msg, e->dir ? _("«%s» y todo su contenido irán a la papelera. Podrás recuperarlo durante %d días.")
		                                 : _("«%s» irá a la papelera. Podrás recuperarlo durante %d días."),
		         e->name, TRASH_DAYS);
		dialog_open(DLG_FDELETE, _("¿Eliminar?"), msg, _("Eliminar"), true);
		dialog_icon(IC_TRASH);
	} else if (a == FA_MOVE || a == FA_COPY) {
		FP.mode = a;
		FP.n = 0;
		CC.mode = CC.n = 0;
		util_strlcpy(FP.src, full, sizeof FP.src);
		util_strlcpy(FP.name, e->name, sizeof FP.name);
		FP.src_dir = e->dir;
		toast_icon(_("Copiado al portapapeles. Abre otra carpeta y pulsa X para pegar."), IC_DUP, T.accent);
	}
}

// menú de un archivo: arriba qué es (y «Cerrar»), las cuatro acciones de siempre en grande,
// el resto en una lista a dos columnas y abajo los colores. Con botones, la cruceta va a la
// casilla más cercana en esa dirección; en los colores, izquierda y derecha cambian el color
static void f_type_text(const FEnt *e, char *out, size_t n);

// la casilla más cercana desde la marcada en la dirección pulsada (dx, dy: -1, 0 o 1)
static int nav_nearest(const float (*r)[4], int n, int cur, int dx, int dy)
{
	float cx = r[cur][0] + r[cur][2] / 2, cy = r[cur][1] + r[cur][3] / 2;
	int best = -1;
	float bd = 1e9f;
	for (int i = 0; i < n; i++) {
		if (i == cur)
			continue;
		float x = r[i][0] + r[i][2] / 2, y = r[i][1] + r[i][3] / 2, ddx = x - cx, ddy = y - cy;
		if (dy && (dy > 0 ? ddy <= 2 : ddy >= -2))
			continue;
		if (dx && (fabsf(ddy) > 4 || (dx > 0 ? ddx <= 2 : ddx >= -2)))
			continue;
		float d = dy ? fabsf(ddy) * 4 + fabsf(ddx) : fabsf(ddx);
		if (d < bd)
			bd = d, best = i;
	}
	return best < 0 ? cur : best;
}

static void f_menu(void)
{
	FM.anim = approach(FM.anim, FM.open ? 1 : 0, 16);
	if (FM.anim < 0.01f)
		return;
	if (FM.idx >= F.n || strcmp(F.e[FM.idx].name, FM.name)) { // la carpeta cambió (web, copia…): el mismo de antes
		int k;
		for (k = 0; k < F.n && strcmp(F.e[k].name, FM.name); k++)
			;
		if (k == F.n) { // ya no está
			FM.open = false;
			return;
		}
		FM.idx = k;
	}
	const FEnt *e = &F.e[FM.idx];
	// las principales (Renombrar, Mover, Copiar, Eliminar) y las demás, en el orden en que se añadieron
	int prim[4], np = 0, sec[16], ns = 0;
	static const int PRIM_ORDER[4] = {FA_RENAME, FA_MOVE, FA_COPY, FA_DELETE};
	for (int k = 0; k < 4; k++)
		for (int i = 0; i < FM.n; i++)
			if (FM.acts[i] == PRIM_ORDER[k])
				prim[np++] = FM.acts[i];
	for (int i = 0; i < FM.n; i++)
		if (FM.acts[i] != FA_RENAME && FM.acts[i] != FA_MOVE && FM.acts[i] != FA_COPY && FM.acts[i] != FA_DELETE)
			sec[ns++] = FM.acts[i];
	const float X = 6, W = BOT_W - 12, PAD = 10, HH = 34, PH = 56, RH = 24, CH = 26;
	int srows = (ns + 1) / 2;
	float h = PAD + 8 + HH + 6 + PH + 8 + 1 + 6 + srows * RH + 6 + CH + 10;
	float y = f_sheet_bg(FM.anim, h) + 8; // sube con un pequeño rebote, con su agarradera arriba
	if (!FM.open)
		return;
	static const u32 MK[7] = {0, 0xFF4444EF, 0xFF1673F9, 0xFF08B3EA, 0xFF5EC522, 0xFFF6823B, 0xFFF755A8};
	int run = -1, close = 0;
	// el mismo toque o botón que abrió el menú no elige nada: ese frame no hay entrada
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	bool fresh = FM.just;
	FM.just = false;
	if (fresh) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	// casillas (para la cruceta): principales, secundarias y la fila de colores
	float rc[24][4];
	int nr = 0, act_of[24];
	// cabecera: icono, nombre, tipo y tamaño; a la derecha «Cerrar»
	float hy = y + PAD;
	IconId kic;
	u32 kcol;
	f_kind(e, &kic, &kcol);
	draw_rrect(X + PAD + 2, hy + 3, 28, 28, 9, col_alpha(kcol, 0.16f));
	draw_icon(kic, X + PAD + 16, hy + 17, 15, kcol);
	char cl[48];
	snprintf(cl, sizeof cl, "%s %s", GLYPH_B, _("Cerrar"));
	float cw = text_width(cl, TS_SUB) + 18, cx = X + W - PAD - cw;
	bool cp = touch_in(cx, hy + 2, cw, 30);
	draw_rrect(cx, hy + 7, cw, 20, 10, cp ? T.divider : T.surface2);
	text_draw_center(cl, cx + cw / 2, hy + 17 - text_lineh(TS_SUB) / 2, TS_SUB, T.text2);
	if (tap(cx, hy + 2, cw, 30))
		close = 1;
	float nx = X + PAD + 40, nw = cx - 8 - nx;
	text_draw_clip(e->name, nx, hy + 1, nw, TS_BODY, T.text);
	char tt[160], sz[24];
	f_type_text(e, tt, sizeof tt);
	if (!e->dir) {
		util_fmt_size(sz, sizeof sz, e->size);
		size_t l = strlen(tt);
		snprintf(tt + l, sizeof tt - l, " · %s", sz);
	}
	text_draw_clip(tt, nx, hy + 18, nw, TS_SUB, T.text3);
	// las cuatro de siempre, en grande
	float py = hy + HH + 6, pw = (W - 2 * PAD) / (np ? np : 1);
	for (int k = 0; k < np; k++) {
		int act = prim[k];
		float px = X + PAD + k * pw;
		int me = nr;
		rc[nr][0] = px, rc[nr][1] = py, rc[nr][2] = pw, rc[nr][3] = PH, act_of[nr++] = act;
		bool hl = (U.buttons && FM.sel == me) || touch_in(px, py, pw, PH);
		bool del = act == FA_DELETE;
		float icx = px + pw / 2, icy = py + 18;
		if (U.buttons && FM.sel == me)
			draw_rrect_outline(px + 4, py, pw - 8, PH, 12, 1.5f, T.accent);
		float pk = f_stagger(FM.anim, k), pr = 17 * (g_a11y.reduce_motion ? 1 : 0.6f + 0.4f * ease_out_back(pk));
		draw_circle(icx, icy, pr, del ? col_alpha(T.danger, hl ? 0.3f : 0.16f) : hl ? T.divider : T.surface2);
		draw_icon(fa_icon(act), icx, icy, 15, del ? T.danger : T.text2);
		const char *pl = act == FA_MOVE ? _("Cortar") : act == FA_COPY ? _("Copiar") : fa_name(act);
		text_draw_center_clip(pl, icx, py + 39, pw - 6, 0.38f, del ? T.danger : T.text);
		if (tap(px, py, pw, PH))
			run = act;
	}
	float dy = py + PH + 8;
	draw_rect(X + PAD + 4, dy, W - 2 * PAD - 8, 1, T.divider);
	// el resto, a dos columnas
	float sy = dy + 7, sw = (W - 2 * PAD) / 2;
	for (int k = 0; k < ns; k++) {
		int act = sec[k];
		float rx = X + PAD + (k % 2) * sw, ry = sy + (k / 2) * RH;
		int me = nr;
		rc[nr][0] = rx, rc[nr][1] = ry, rc[nr][2] = sw, rc[nr][3] = RH, act_of[nr++] = act;
		bool hl = (U.buttons && FM.sel == me) || touch_in(rx, ry, sw, RH);
		if (hl)
			draw_rrect(rx + 2, ry + 1, sw - 4, RH - 2, 8, T.surface2);
		if (U.buttons && FM.sel == me)
			draw_rrect_outline(rx + 2, ry + 1, sw - 4, RH - 2, 8, 1.5f, T.accent);
		u32 c = act == FA_INSTALL ? T.ok : T.text2;
		draw_icon(fa_icon(act), rx + 16, ry + RH / 2, 13, c);
		text_draw_clip(fa_name(act), rx + 30, ry + (RH - text_lineh(0.42f)) / 2, sw - 36, 0.42f, act == FA_INSTALL ? T.ok : T.text);
		if (tap(rx, ry, sw, RH))
			run = act;
	}
	// colores
	float cy = y + h - 6 - CH;
	int SC = nr;
	rc[nr][0] = X + PAD, rc[nr][1] = cy, rc[nr][2] = W - 2 * PAD, rc[nr][3] = CH, act_of[nr++] = FA_COLORS;
	if (U.buttons && FM.sel == SC) {
		draw_rrect(X + PAD, cy, W - 2 * PAD, CH, 10, T.surface2);
		draw_rrect_outline(X + PAD, cy, W - 2 * PAD, CH, 10, 1.5f, T.accent);
	}
	draw_icon(IC_STAR, X + PAD + 12, cy + CH / 2, 12, T.text3);
	text_draw(_("Destacar"), X + PAD + 26, cy + (CH - text_lineh(TS_SUB)) / 2, TS_SUB, T.text3);
	for (int k = 0; k < 7; k++) {
		float dx = X + W - PAD - 14 - (6 - k) * 22, dcy = cy + CH / 2;
		if (FM.color == k)
			draw_circle(dx, dcy, 9.5f, T.text);
		draw_circle(dx, dcy, 8, k ? MK[k] : T.surface2);
		if (!k)
			draw_line(dx - 3.5f, dcy + 3.5f, dx + 3.5f, dcy - 3.5f, 1.4f, T.text3);
		if (tap(dx - 11, cy, 22, CH)) {
			FM.color = k;
			run = FA_COLORS;
		}
	}
	// la cruceta
	if (U.buttons && nr) {
		if (FM.sel >= nr)
			FM.sel = 0;
		if (g_krepeat & KEY_DOWN)
			FM.sel = nav_nearest(rc, nr, FM.sel, 0, 1);
		if (g_krepeat & KEY_UP)
			FM.sel = nav_nearest(rc, nr, FM.sel, 0, -1);
		if (FM.sel == SC) {
			if (g_krepeat & (KEY_LEFT | KEY_RIGHT))
				FM.color = (FM.color + ((g_krepeat & KEY_RIGHT) ? 1 : 6)) % 7;
		} else {
			if (g_krepeat & KEY_RIGHT)
				FM.sel = nav_nearest(rc, nr, FM.sel, 1, 0);
			if (g_krepeat & KEY_LEFT)
				FM.sel = nav_nearest(rc, nr, FM.sel, -1, 0);
		}
		if (g_kdown & KEY_A)
			run = act_of[FM.sel];
	}
	if (close || (g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y)) // Y lo abre y Y lo cierra
		FM.open = false;
	else if (run == FA_COLORS) {
		char full[700];
		f_full(FM.idx, full, sizeof full);
		state_lock();
		mark_set(full, FM.color);
		G.rev++;
		state_unlock();
		FM.open = false;
		f_reload();
	} else if (run >= 0) {
		fa_run(run);
	}
	if (fresh)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y); // el menú se queda con la pulsación
	g_touch.up = false;
}

static void f_pick_do(const char *dst);
enum { XP_ASK, XP_REPLACE, XP_KEEP, XP_SKIP }; // al pegar, lo que ya exista: preguntar, sustituir, los dos u omitir
static void f_paste(int policy);

// ---- mover o copiar: se elige la carpeta navegando y se confirma con X o con el botón
// la cápsula de abajo para pegar (o descargar de la nube) aquí: «X Pegar aquí», cuántos, y «Vaciar».
// Sube con un pequeño rebote al aparecer; el número da un salto cuando cambia
static float g_pbar;
static void f_cap_bar(const char *label, int count, bool *go, bool *cancel)
{
	static int last;
	static float pop = 1;
	if (count != last)
		last = count, pop = 0;
	pop = g_a11y.reduce_motion ? 1 : approach(pop, 1, 9);
	g_pbar = g_a11y.reduce_motion ? 1 : approach(g_pbar, 1, 9);
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(g_pbar), a = ease_out_cubic(g_pbar);
	const float x = 10, w = BOT_W - 20, h = 44, dvx = BOT_W - 84;
	float y = VIEW_Y + VIEW_H - QR_PAD - h + (1 - k) * (h + 16); // por encima del botón del QR
	bool pg = touch_in(x, y, dvx - x, h), pc = touch_in(dvx, y, x + w - dvx, h);
	draw_shadow(x, y + 3, w, h, h / 2, col_alpha(T.shadow, a));
	draw_button_body(x, y, w, h, h / 2, col_alpha(T.fill, a), pg, a);
	if (pc)
		draw_rrect(dvx, y + 4, x + w - dvx - 4, h - 8, (h - 8) / 2, col_alpha(T.on_fill, 0.12f * a));
	u32 fg = col_alpha(T.on_fill, a);
	float cy = y + h / 2 + (pg ? 1 : 0);
	float gw = text_width(GLYPH_X, TS_BODY), lw = text_width(label, TS_BODY);
	float bw = count > 1 ? fmaxf(22, text_width("000", TS_SUB) * (count > 99 ? 1 : 0.7f) + 8) : 0;
	float tw = gw + 6 + lw + (bw ? 8 + bw : 0), tx = x + (dvx - x) / 2 - tw / 2;
	text_draw(GLYPH_X, tx, cy - text_lineh(TS_BODY) / 2, TS_BODY, fg);
	text_draw(label, tx + gw + 6, cy - text_lineh(TS_BODY) / 2, TS_BODY, fg);
	if (bw) {
		float s = 0.6f + 0.4f * ease_out_back(pop), bx = tx + gw + 6 + lw + 8;
		draw_rrect(bx + bw * (1 - s) / 2, cy - 8 * s, bw * s, 16 * s, 8 * s, col_alpha(T.on_fill, 0.2f * a));
		char n[12];
		snprintf(n, sizeof n, "%d", count);
		text_draw_center(n, bx + bw / 2, cy - text_lineh(TS_SUB) / 2, TS_SUB, fg);
	}
	draw_rect(dvx, y + 12, 1, h - 24, col_alpha(T.on_fill, 0.35f * a));
	text_draw_center(_("Vaciar"), dvx + (x + w - dvx) / 2, cy - text_lineh(TS_SUB) / 2, TS_SUB, fg);
	*cancel = tap(dvx, y, x + w - dvx, h);
	*go = (g_kdown & KEY_X) || (!*cancel && tap(x, y, dvx - x, h));
}

static void f_pick_bar(void)
{
	if (!FP.mode && CC.mode && !F.trash && !F.search && !F.titles && !F.nosaves && F.path[0] == '/') { // de la nube: se descarga aquí
		bool go, cancel;
		f_cap_bar(_("Descargar aquí"), CC.n, &go, &cancel);
		if (cancel)
			CC.mode = CC.n = 0;
		else if (go) {
			for (int k = 0; k < CC.n; k++)
				cloud_download_to(&CC.it[k], F.path);
			toast_icon(_("Descargando de OneDrive a esta carpeta. Puedes seguir el progreso en Descargas."), IC_DOWNLOAD, T.ok);
			if (CC.mode == CC_CUT) // (en la nube no se borra: de la nube a la SD siempre es una copia)
				CC.mode = CC.n = 0;
		}
		return;
	}
	if (!FP.mode) {
		g_pbar = 0; // la próxima vez vuelve a subir
		return;
	}
	bool go, cancel;
	f_cap_bar(_("Pegar aquí"), FP.n > 1 ? FP.n : 1, &go, &cancel);
	if (cancel) {
		FP.mode = 0;
		FP.n = 0;
		return;
	}
	if (go)
		f_paste(XP_ASK);
}

// pegar lo copiado aquí. policy: qué hacer con lo que ya exista; XP_ASK pregunta antes (si hay algo repetido)
static struct {
	bool open, just;
	float anim;
	int sel, n;      // cuántos ya existen
	bool dir;        // (uno solo, y es una carpeta: «Combinar»)
	char name[128];
} XS;
static int f_paste_conflicts(bool *one_dir, char *one, size_t on)
{
	int c = 0;
	for (int k = 0; k < (FP.n > 1 ? FP.n : 1); k++) {
		const char *src = FP.n > 1 ? FP.list[k] : FP.src, *nm = strrchr(src, '/') + 1;
		char dst[1100];
		snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
		bool d;
		u64 sz;
		if (strcasecmp(dst, src) && fsx_stat(dst, &d, &sz) == 0) {
			if (!c)
				*one_dir = d, util_strlcpy(one, nm, on);
			c++;
		}
	}
	return c;
}
static void f_paste(int policy)
{
	if (policy == XP_ASK) {
		XS.n = f_paste_conflicts(&XS.dir, XS.name, sizeof XS.name);
		if (XS.n) {
			XS.open = XS.just = true, XS.sel = 0;
			return;
		}
		policy = XP_REPLACE; // (nada repetido)
	}
	if (FP.n > 1) { // varios: lo que ya exista, según lo elegido (sustituir, los dos u omitir)
		if (V.protect_sys && fsx_is_system(F.path) && strcmp(F.path, "/")) {
			toast_icon(_("Carpeta protegida. Elige otra."), IC_LOCK, T.warn);
			return;
		}
		int done = 0;
		if (FP.mode == FA_COPY && !CQ.n) {
			CQ.src = malloc(FP.n * sizeof *CQ.src);
			CQ.dst = malloc(FP.n * sizeof *CQ.dst);
			if (!CQ.src || !CQ.dst) {
				free(CQ.src), free(CQ.dst);
				CQ.src = NULL, CQ.dst = NULL;
				return;
			}
			CQ.i = 0;
		} else if (FP.mode == FA_COPY) {
			toast_icon(_("Ya hay una copia en curso"), IC_CLOSE, T.danger);
			return;
		}
		for (int k = 0; k < FP.n; k++) {
			const char *src = FP.list[k], *nm = strrchr(src, '/') + 1;
			size_t pl = nm - 1 - src;
			bool here = (pl == 0 && !strcmp(F.path, "/")) || (strlen(F.path) == pl && !strncasecmp(F.path, src, pl));
			if (FP.mode == FA_MOVE && here)
				continue; // ya está aquí
			size_t sl = strlen(src);
			if (!strncasecmp(F.path, src, sl) && (F.path[sl] == 0 || F.path[sl] == '/'))
				continue; // una carpeta dentro de sí misma
			char dst[700];
			snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
			bool d, sdir = false;
			u64 sz;
			if (fsx_stat(dst, &d, &sz) == 0) {
				if (policy == XP_SKIP)
					continue;
				fsx_stat(src, &sdir, &sz);
				if (policy == XP_KEEP || (FP.mode == FA_COPY && here) || d != sdir) // (carpeta y archivo con el mismo nombre: los dos)
					ops_free_name(dst, sizeof dst, F.path, nm);
			}
			if (FP.mode == FA_MOVE) {
				if (ops_move(src, dst) == OPS_OK) {
					state_lock();
					mark_moved(src, dst);
					event_add(EV_MOVE, nm, G.console, 0);
					G.rev++;
					state_unlock();
					done++;
				}
			} else {
				util_strlcpy(CQ.src[CQ.n], src, sizeof CQ.src[0]);
				util_strlcpy(CQ.dst[CQ.n], dst, sizeof CQ.dst[0]);
				CQ.n++, done++;
			}
		}
		char msg[64];
		snprintf(msg, sizeof msg, FP.mode == FA_MOVE ? _("Elementos movidos: %d") : _("Copiando %d elementos…"), done);
		toast_icon(msg, IC_FOLDER, FP.mode == FA_MOVE ? T.accent2 : T.accent);
		if (FP.mode == FA_MOVE) // lo cortado ya no está donde estaba; lo copiado se puede volver a pegar
			FP.mode = 0, FP.n = 0;
		f_reload();
		return;
	}
	char dst[1100];
	snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", FP.name);
	if (FP.src_dir && (!strcasecmp(F.path, FP.src) || (!strncasecmp(F.path, FP.src, strlen(FP.src)) && F.path[strlen(FP.src)] == '/'))) {
		toast_icon(_("No se puede mover una carpeta dentro de sí misma"), IC_CLOSE, T.danger);
		return;
	}
	if (V.protect_sys && fsx_is_system(F.path) && strcmp(F.path, "/")) {
		toast_icon(_("Carpeta protegida. Elige otra."), IC_LOCK, T.warn);
		return;
	}
	bool d;
	u64 sz;
	if (fsx_stat(dst, &d, &sz) == 0) {
		if (FP.mode == FA_MOVE && !strcasecmp(dst, FP.src)) {
			FP.mode = 0; // ya está aquí
			return;
		}
		if (policy == XP_SKIP)
			return;
		if (policy == XP_KEEP || (FP.mode == FA_COPY && !strcasecmp(dst, FP.src)) || d != FP.src_dir) {
			char dir[512];
			util_strlcpy(dir, F.path, sizeof dir);
			ops_free_name(dst, sizeof dst, dir, FP.name);
		}
	}
	f_pick_do(dst);
}

// la hoja de «Ya existe»: sustituir (o combinar, si son carpetas), conservar los dos u omitir; vale para todos
static void xs_draw(void)
{
	static const IconId ic[3] = {IC_REFRESH, IC_DUP, IC_CLOSE};
	const char *lab[3] = {XS.n == 1 && XS.dir ? _("Combinar las carpetas") : XS.n == 1 ? _("Reemplazar") : _("Reemplazar todos (las carpetas se combinan)"),
	                      _("Conservar ambos (con otro nombre)"), XS.n == 1 ? _("Omitir") : _("Omitir los que ya existen")};
	const u32 col[3] = {T.warn, T.text, T.text2};
	char t[200];
	int r;
	if (XS.n == 1) {
		r = f_sheet_list(&XS.open, &XS.just, &XS.anim, &XS.sel, f_fake(XS.name, XS.dir), NULL, XS.name, _("Ya existe aquí"), ic, lab, col, 3);
	} else {
		snprintf(t, sizeof t, _("Ya existen %d elementos aquí"), XS.n);
		r = f_sheet_list(&XS.open, &XS.just, &XS.anim, &XS.sel, NULL, NULL, t, NULL, ic, lab, col, 3);
	}
	if (r >= 0)
		f_paste(r == 0 ? XP_REPLACE : r == 1 ? XP_KEEP : XP_SKIP);
}

static void f_pick_do(const char *dst)
{
	if (FP.mode == FA_MOVE) {
		int r = ops_move(FP.src, dst);
		if (r == OPS_OK) {
			state_lock();
			mark_moved(FP.src, dst);
			event_add(EV_MOVE, FP.name, G.console, 0);
			G.rev++;
			state_unlock();
			toast_icon(_("Movido"), IC_FOLDER, T.accent2);
		} else {
			toast_icon(_("No se pudo mover"), IC_CLOSE, T.danger);
		}
	} else {
		int r = ops_copy_start(FP.src, dst, G.console);
		toast_icon(r == OPS_OK ? _("Copiando…") : r == OPS_BUSY ? _("Ya hay una copia en curso") : r == OPS_NO_SPACE ? _("No hay espacio suficiente en la SD")
		                                                                                                    : _("No se pudo copiar"),
		           r == OPS_OK ? IC_FOLDER : IC_CLOSE, r == OPS_OK ? T.accent : T.danger);
	}
	if (FP.mode == FA_MOVE)
		FP.mode = 0;
	f_reload();
}

static void f_fmt_date(char *out, size_t n, u64 t)
{
	time_t tt = (time_t)t;
	struct tm tm;
	gmtime_r(&tt, &tm);
	if (g_lang == LANG_JA)
		snprintf(out, n, "%04d/%02d/%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
	else if (g_lang == LANG_EN)
		snprintf(out, n, "%02d/%02d/%04d %02d:%02d", tm.tm_mon + 1, tm.tm_mday, tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
	else
		snprintf(out, n, "%02d/%02d/%04d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
}

static void f_type_text(const FEnt *e, char *out, size_t n)
{
	const char *x = f_ext(e->name);
	char up[12] = "";
	for (int i = 0; x[i] && i < 10; i++)
		up[i] = (char)(x[i] >= 'a' && x[i] <= 'z' ? x[i] - 32 : x[i]);
	const FType *t = f_type(e);
	if (e->dir)
		util_strlcpy(out, e->sys ? _("Carpeta del sistema") : _("Carpeta"), n);
	else if (t && t->label && t->name)
		snprintf(out, n, tr(t->label), t->name);
	else if (t && t->label)
		util_strlcpy(out, tr(t->label), n);
	else if (!t && up[0])
		snprintf(out, n, _("Archivo %s"), up);
	else if (!t)
		util_strlcpy(out, _("Archivo"), n);
	else {
		static const char *const G[] = {
			[FK_IMG] = N_("Imagen %s"), [FK_VIDEO] = N_("Vídeo %s"), [FK_AUDIO] = N_("Audio %s"),
			[FK_TEXT] = N_("Texto %s"), [FK_ARCHIVE] = N_("Archivo comprimido %s"), [FK_FONT] = N_("Fuente %s"),
		};
		const char *g = t->k < ARRAY_LEN(G) && G[t->k] ? G[t->k] : N_("Archivo %s");
		snprintf(out, n, tr(g), up);
	}
}

// pantalla de arriba en Archivos con el QR cerrado: la información de lo elegido
// arriba, mientras se eligen varios: cuántos, cuánto ocupan y una tira con los primeros
static void ms_top(float a)
{
	char t[64], sz[24], sub[96], cap[64];
	snprintf(t, sizeof t, MS.n == 1 ? _("1 seleccionado") : _("%d seleccionados"), MS.n);
	int nd;
	util_fmt_size(sz, sizeof sz, ms_size(&nd));
	if (nd)
		snprintf(sub, sizeof sub, _("%s en archivos · %d carpetas"), sz, nd);
	else
		snprintf(sub, sizeof sub, _("%s en total"), sz);
	// a la izquierda, los primeros elegidos, uno encima de otro (el primero delante)
	int pick[3], np = 0;
	for (int i = 0; i < F.n && np < 3; i++)
		if (ms_has(F.e[i].name))
			pick[np++] = i;
	static int last_n;
	static float pop = 1; // cada vez que se elige otro, el montón da un pequeño salto
	if (MS.n != last_n)
		last_n = MS.n, pop = 0;
	pop = g_a11y.reduce_motion ? 1 : approach(pop, 1, 9);
	float ps = 0.92f + 0.08f * ease_out_back(pop);
	const float S = 84;
	if (!np)
		ui_tile(NULL, IC_CHECK, 26, BODY_Y + 18, S, a * 0.6f);
	for (int j = np - 1; j >= 0; j--) {
		int i = pick[j];
		float s = S * (j ? 1 : ps), x = 26 + j * 18 + (S - s) / 2, y = BODY_Y + 12 + (2 - j) * 6 + (S - s) / 2;
		IconId ic;
		u32 col;
		f_kind(&F.e[i], &ic, &col);
		const Texture *th = th_get(i);
		if (th) {
			draw_shadow(x, y + 3, s, s, 18, col_alpha(T.shadow, a));
			float k = fmaxf(s / th->w, s / th->h);
			draw_tile_body(x, y, s, a);
			gfx_clip(x + 2, y + 2, s - 4, s - 4);
			draw_texture((Texture *)th, x + s / 2 - th->w * k / 2, y + s / 2 - th->h * k / 2, th->w * k, th->h * k, a);
			gfx_clip_off();
		} else {
			draw_tile_body(x, y, s, a);
			draw_icon(ic, x + s / 2, y + s / 2, s * 0.42f, col_alpha(col, a));
		}
	}
	const float tx = 150, tw = TOP_W - 26 - tx;
	float y = BODY_Y + 14;
	util_strlcpy(cap, _("Seleccionar varios"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(t, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 1;
	text_draw_clip(MS.n ? sub : _("Toca un elemento o pulsa A para seleccionarlo"), tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	// sus nombres, en pastillas
	float cx = tx;
	for (int j = 0; j < np; j++) {
		const FEnt *e = &F.e[pick[j]];
		IconId ic;
		u32 col;
		f_kind(e, &ic, &col);
		char nm[24];
		util_strlcpy(nm, e->name, sizeof nm);
		if (strlen(e->name) >= sizeof nm)
			strcpy(nm + sizeof nm - 4, "…");
		float w = ui_chip(0, 0, nm, ic, true, 0, 0, false, a);
		if (cx + w > TOP_W - 26)
			break;
		cx += ui_chip(cx, y, nm, ic, true, T.text2, 0, true, a) + 6;
	}
	if (MS.n > np && np) {
		char more[16];
		snprintf(more, sizeof more, "+%d", MS.n - np);
		if (cx + ui_chip(0, 0, more, IC_PLUS, false, 0, 0, false, a) <= TOP_W - 26)
			ui_chip(cx, y, more, IC_PLUS, false, T.text2, 0, true, a);
	}
	if (U.buttons) {
		char hint[128];
		snprintf(hint, sizeof hint, "%s %s   %s %s   %s %s   %s %s", GLYPH_A, _("Seleccionar"), GLYPH_X, _("Todo"), GLYPH_Y, _("Acciones"), GLYPH_B, _("Salir"));
		text_draw_right(hint, TOP_W - 26, y + 30, TS_SUB, col_alpha(T.text3, a));
	}
}

static void f_fmt_date(char *out, size_t n, u64 t);

// arriba, en la papelera: de dónde venía, cuándo y quién lo borró, y cuánto le queda
static void trash_top(float a)
{
	const FEnt *e = f_selected();
	TrashItem t;
	if (!e || !trash_get(e->tid, &t)) {
		int n;
		char sz[24], msg[96];
		util_fmt_size(sz, sizeof sz, trash_size(&n));
		ui_tile(NULL, IC_TRASH, TOP_W / 2 - 36, BODY_Y + 30, 72, a);
		snprintf(msg, sizeof msg, _("Se conserva durante %d días · ocupa %s"), TRASH_DAYS, sz);
		text_draw_center(msg, TOP_W / 2, BODY_Y + 118, TS_BODY, col_alpha(T.text3, a));
		return;
	}
	if (F.top_for != F.sel)
		F.top_for = F.sel, F.top_k = 0;
	F.top_k = g_a11y.reduce_motion ? 1 : approach(F.top_k, 1, 10);
	float k = ease_out_cubic(F.top_k), ox = (1 - k) * 12;
	a *= 0.25f + 0.75f * k;
	IconId ic;
	u32 col;
	f_kind(e, &ic, &col);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	draw_tile_body(px, py, PS, a);
	draw_icon(ic, px + PS / 2, py + PS / 2, PS * 0.42f, col_alpha(col, a));
	float tx = px + PS + 20 + ox, tw = TOP_W - 26 - tx, y = py + 4;
	char v[512], b[48], cap[48];
	util_strlcpy(cap, _("Papelera"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(t.name, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 1;
	util_strlcpy(v, t.from, sizeof v); // de dónde venía
	char *sl = strrchr(v, '/');
	if (sl && sl != v)
		*sl = 0;
	else
		strcpy(v, "/");
	text_draw_clip(v, tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	util_fmt_size(b, sizeof b, t.size);
	float cx = tx + ui_chip(tx, y, b, IC_FILE, true, T.text2, 0, true, a) + 6;
	f_fmt_date(b, sizeof b, t.when);
	snprintf(v, sizeof v, t.device[0] ? "%s · %s" : "%s", b, t.device);
	if (cx + ui_chip(0, 0, v, IC_TRASH, true, 0, 0, false, a) <= TOP_W - 26)
		ui_chip(cx, y, v, IC_TRASH, true, T.text2, 0, true, a);
	// cuánto le queda, con la barra del banner
	u64 now = util_unix_now(), end = t.when + TRASH_DAYS * 86400ull;
	int days = end > now ? (int)((end - now + 86399) / 86400) : 0;
	if (days > TRASH_DAYS) // la hora de la consola pudo ir adelantada al borrar
		days = TRASH_DAYS;
	const float cy = BODY_Y + 122, cw = TOP_W - 52;
	draw_shadow(26, cy + 3, cw, 44, 14, col_alpha(T.shadow, a));
	draw_surface(26, cy, cw, 44, 14, a);
	char d[64];
	snprintf(d, sizeof d, days == 1 ? _("mañana") : _("en %d días"), days);
	snprintf(v, sizeof v, "%s %s", _("Se elimina"), d);
	text_draw_clip(v, 40, cy + 8, cw - 28, TS_SUB, col_alpha(days <= 1 ? T.warn : T.text2, a));
	draw_metal_bar(40, cy + 28, cw - 28, 5, days / (float)TRASH_DAYS, a);
	if (U.buttons) {
		char hint[96];
		snprintf(hint, sizeof hint, "%s %s   %s %s", GLYPH_A, _("Recuperar"), GLYPH_Y, _("Opciones"));
		text_draw_right(hint, TOP_W - 26, cy + 54, TS_SUB, col_alpha(T.text3, a));
	}
}

// arriba, una tarjeta con datos en columnas: la etiqueta en mayúsculas y debajo su valor
static void f_top_cols(float y, const char *const *k, const char *const *v, const u32 *c, int n, float a)
{
	const float x = 26, w = TOP_W - 52, h = 36, cw = w / n;
	draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, y, w, h, 14, a);
	for (int i = 0; i < n; i++) {
		float mx = x + i * cw + cw / 2;
		text_draw_center_clip(k[i], mx, y + 5, cw - 12, TS_CAPS, col_alpha(T.text3, a));
		text_draw_center_clip(v[i], mx, y + 18, cw - 12, TS_SUB, col_alpha(c[i], a));
		if (i)
			draw_rect(x + i * cw, y + 8, 1, h - 16, col_alpha(T.divider, a));
	}
}

static bool f_trash_now(void) { return F.trash; }

// abajo, la tarjeta SD: cuánto queda libre y, con el brillo del banner, lo usado
static void f_sd_bar(float a)
{
	static u64 fr, tot;
	static float t = -100;
	if (g_time - t > 3) {
		t = g_time;
		if (!sd_space(&fr, &tot))
			fr = tot = 0;
	}
	const float x = CARD_X, h = 40, y = SCR_H - 8 - h, w = CARD_W;
	bool low = tot && fr < 512ull * 1024 * 1024;
	draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, y, w, h, 14, a);
	if (low)
		draw_rrect_outline(x, y, w, h, 14, 1, col_alpha(T.danger, 0.45f * a));
	char cap[48];
	util_strlcpy(cap, low ? _("Espacio disponible bajo") : _("Tarjeta SD"), sizeof cap);
	f_upper(cap);
	text_draw(cap, x + 14, y + 7, TS_CAPS, col_alpha(low ? T.danger : T.text3, a));
	if (!tot) {
		text_draw_right(_("No se puede leer el espacio disponible"), x + w - 14, y + 5, TS_SUB, col_alpha(T.text3, a));
		return;
	}
	char fs[24], ts[24], r1[48], r2[48];
	util_fmt_size(fs, sizeof fs, fr);
	util_fmt_size(ts, sizeof ts, tot);
	snprintf(r1, sizeof r1, _("%s libres"), fs);
	snprintf(r2, sizeof r2, _("de %s"), ts);
	float w2 = text_width(r2, TS_SUB);
	text_draw_right(r2, x + w - 14, y + 5, TS_SUB, col_alpha(T.text3, a));
	text_draw_right(r1, x + w - 14 - w2 - 5, y + 5, TS_SUB, col_alpha(low ? T.danger : T.text2, a));
	float used = (float)((double)(tot - fr) / tot);
	static float shown = -1; // la barra se llena al aparecer
	shown = shown < 0 || g_a11y.reduce_motion ? used : approach(shown, used, 6);
	draw_metal_bar(x + 14, y + 25, w - 28, 5, shown, a);
}

static void files_top(float a)
{
	const FEnt *se = f_selected();
	if (mu_on() && se && !F.search && !strcmp(F.path, MU.s.dir) && !strcmp(se->name, MU.s.name) && !ZS.open && !HS.open) {
		music_top(a); // la que suena: su carátula y su tiempo
		return;
	}
	if (F.titles && !ZS.open && !HS.open) {
		titles_top(a);
		return;
	}
	if (ZS.open) {
		zip_top(a);
		return;
	}
	if (HS.open) {
		hash_top(a);
		return;
	}
	if (MS.on) {
		ms_top(a);
		return;
	}
	if (F.trash) {
		trash_top(a);
		return;
	}
	f_info_refresh();
	const FEnt *e = f_selected();
	// lo elegido entra con un pequeño desliz cada vez que cambia
	if (F.top_for != F.sel)
		F.top_for = F.sel, F.top_k = 0;
	F.top_k = g_a11y.reduce_motion ? 1 : approach(F.top_k, 1, 10);
	float k = ease_out_cubic(F.top_k), ox = (1 - k) * 12;
	a *= 0.25f + 0.75f * k;
	if (!e) {
		ui_tile(NULL, IC_FOLDER, TOP_W / 2 - 36, BODY_Y + 30, 72, a);
		text_draw_center(_("Selecciona un archivo para ver su información"), TOP_W / 2, BODY_Y + 118, TS_BODY, col_alpha(T.text3, a));
		return;
	}
	IconId ic;
	u32 col;
	f_kind(e, &ic, &col);
	// a la izquierda, en grande: la foto, el icono del programa, las primeras líneas o el icono de su tipo
	const float PS = 100, px = 26, py = BODY_Y + 6;
	if (F.thumb.ok) {
		float s = fminf(PS / F.thumb.w, PS / F.thumb.h), tw = F.thumb.w * s, th = F.thumb.h * s;
		draw_shadow(px + (PS - tw) / 2, py + (PS - th) / 2 + 3, tw, th, 14, col_alpha(T.shadow, a));
		draw_texture_round(&F.thumb, px + (PS - tw) / 2, py + (PS - th) / 2, tw, th, 14, a);
	} else if (F.cia_icon.ok)
		ui_tile(&F.cia_icon, ic, px, py, PS, a);
	else if (F.preview[0]) { // las primeras líneas, como una hoja
		draw_tile_body(px, py, PS, a);
		gfx_clip(px + 4, py + 4, PS - 8, PS - 8);
		text_wrap_lines(F.preview, PS - 14, 0.3f, 9, px + 8, py + 7, col_alpha(T.text2, a), true);
		gfx_clip_off();
	} else {
		draw_tile_body(px, py, PS, a);
		draw_icon(ic, px + PS / 2, py + PS / 2, PS * 0.42f, col_alpha(col, a));
	}
	if (e->color) // destacado: su punto de color en la esquina
		draw_circle(px + PS - 8, py + 8, 5, col_alpha(col, a));
	// a la derecha: qué es, el nombre, de quién o dónde está y sus datos en pastillas
	float tx = px + PS + 20 + ox, tw = TOP_W - 26 - tx, y = py + 4;
	char v[160], b[48];
	f_type_text(e, v, sizeof v);
	f_upper(v);
	text_draw_clip(v, tx, y, tw, TS_CAPS, col_alpha(e->sys ? T.warn : T.text3, a));
	y += 13;
	const char *title = F.cia_ok && F.cia->title[0] ? F.cia->title : F.app_title[0] ? F.app_title : e->name;
	text_draw_clip(title, tx, y, tw, 0.72f, col_alpha(T.text, a)); // si no cabe, se desplaza
	y += text_lineh(0.72f) + 1;
	const char *pub = F.cia_ok ? F.cia->publisher : F.app_pub;
	char full[700];
	if (pub[0])
		util_strlcpy(full, pub, sizeof full);
	else if (F.search || e->dir) { // la carpeta (o dónde está lo encontrado)
		f_full(F.v[F.sel].idx, full, sizeof full);
		if (!e->dir) {
			char *sl = strrchr(full, '/');
			if (sl)
				*(sl == full ? sl + 1 : sl) = 0;
		}
	} else
		util_strlcpy(full, F.path, sizeof full);
	text_draw_clip(full, tx, y, tw, TS_BODY, col_alpha(T.text2, a));
	y += text_lineh(TS_BODY) + 8;
	float cx = tx;
	if (F.cia_ok) {
		u32 vc;
		char vl[160];
		ins_version_line(F.cia, vl, sizeof vl, &vc);
		cx += ui_chip(cx, y, vl, IC_INFO, true, vc, 0, true, a) + 6;
	}
	if (e->mtime) {
		util_fmt_when(v, sizeof v, e->mtime);
		if (cx + ui_chip(0, 0, v, IC_CLOCK, true, 0, 0, false, a) <= TOP_W - 26)
			cx += ui_chip(cx, y, v, IC_CLOCK, true, T.text2, 0, true, a) + 6;
	}
	// debajo, una tarjeta con sus datos en columnas
	const char *ck[3], *cv[3];
	u32 cc[3] = {T.text, T.text, T.text};
	char k0[48], k1[48], k2[48], v0[64], v1[64], v2[64];
	int nc = 0;
	if (e->dir) {
		if (F.dir_count >= 0) {
			if (F.dir_more)
				snprintf(v0, sizeof v0, _("Más de %d elementos"), F.dir_count);
			else
				snprintf(v0, sizeof v0, F.dir_count == 1 ? _("1 elemento") : _("%d elementos"), F.dir_count);
			util_strlcpy(k0, _("Contenido"), sizeof k0);
			ck[nc] = k0, cv[nc++] = v0;
		}
	} else {
		util_fmt_size(b, sizeof b, e->size);
		util_strlcpy(k0, _("Tamaño"), sizeof k0);
		util_strlcpy(v0, b, sizeof v0);
		ck[nc] = k0, cv[nc++] = v0;
	}
	if (F.iw > 0) {
		util_strlcpy(k1, _("Dimensiones"), sizeof k1);
		snprintf(v1, sizeof v1, "%d × %d", F.iw, F.ih);
		ck[nc] = k1, cv[nc++] = v1;
	}
	if (F.cia_ok) {
		util_strlcpy(k2, _("ID"), sizeof k2);
		snprintf(v2, sizeof v2, "%016llX", (unsigned long long)F.cia->tid);
		ck[nc] = k2, cv[nc++] = v2;
	}
	for (int i = 0; i < nc; i++)
		f_upper((char *)ck[i]);
	if (nc)
		f_top_cols(BODY_Y + 118, ck, cv, cc, nc, a);
	if (U.buttons) { // con la cruceta, qué hacen los botones
		bool can_open = e->dir || f_is_img(e) || f_is_txt(e) || F.cia_ok;
		const char *open_l = F.cia_ok ? _("Instalar") : _("Abrir");
		char hint[96];
		if (F.search)
			snprintf(hint, sizeof hint, "%s %s   %s %s   %s %s", GLYPH_A, open_l, GLYPH_Y, _("Opciones"), GLYPH_X, _("Ubicación"));
		else if (can_open)
			snprintf(hint, sizeof hint, "%s %s   %s %s   %s %s", GLYPH_A, open_l, GLYPH_Y, _("Opciones"), GLYPH_X, _("Nuevo"));
		else
			snprintf(hint, sizeof hint, "%s %s   %s %s", GLYPH_Y, _("Opciones"), GLYPH_X, _("Nuevo"));
		text_draw_right(hint, TOP_W - 26, fminf(y + 26, BODY_Y + 102), TS_SUB, col_alpha(T.text3, a));
	}
}

// pantalla de arriba en Dispositivos con el QR cerrado: la información del elegido
static bool device_top(float a)
{
	const Device *d = NULL;
	for (int i = 0; i < MAX_DEVICES && !d; i++)
		if (V.dev[i].used && !strcmp(V.dev[i].token, U.dev_tok))
			d = &V.dev[i];
	if (!d) { // aún no se eligió ninguno: el primero de la lista
		int idx[MAX_DEVICES];
		if (!device_order(idx))
			return false;
		d = &V.dev[idx[0]];
	}
	bool on = dev_online(d);
	// su ficha con el punto verde si está conectado; a la derecha qué es, su nombre y cómo está
	const float S = 84, x = 26, y = BODY_Y + 10, tx = x + S + 20, tw = TOP_W - 26 - tx;
	ui_tile(NULL, dev_icon(d), x, y, S, a);
	if (on) {
		draw_circle(x + S - 6, y + S - 6, 7, col_alpha(T.bg, a));
		draw_circle(x + S - 6, y + S - 6, 5, col_alpha(T.ok, a));
	}
	const char *kind = d->kind == 0 ? _("MÓVIL") : d->kind == 2 ? _("TABLETA") : _("ORDENADOR");
	text_draw_clip(kind, tx, y + 3.5f, tw, TS_CAPS, col_alpha(T.text3, a));
	text_draw_clip(d->name, tx, y + 15, tw, 0.66f, col_alpha(T.text, a));
	char v[96], when[24];
	if (on)
		util_strlcpy(v, _("Conectado ahora"), sizeof v);
	else if (d->last_seen) {
		util_fmt_when(when, sizeof when, d->last_seen);
		snprintf(v, sizeof v, _("Última conexión: %s"), when);
	} else
		util_strlcpy(v, _("Desconectado"), sizeof v);
	text_draw_clip(v, tx, y + 40, tw, TS_BODY, col_alpha(T.text2, a));
	float cx = tx;
	if (on)
		cx += ui_chip(cx, y + 64, _("Conectado"), IC_WIFI, true, T.ok, col_lerp(T.bg, T.ok, 0.16f), true, a) + 6;
	if (d->ip[0])
		ui_chip(cx, y + 64, d->ip, IC_GLOBE, true, T.text2, 0, true, a);
	// debajo, sus datos en una tarjeta
	const char *k[3];
	char val[3][96];
	int nr = 0;
	const char *kd = d->kind == 0 ? _("Móvil") : d->kind == 2 ? _("Tableta") : _("Ordenador");
	k[nr] = _("Tipo");
	if (d->model[0])
		snprintf(val[nr], sizeof val[0], "%s · %s", kd, d->model);
	else
		util_strlcpy(val[nr], kd, sizeof val[0]);
	nr++;
	if (d->created) {
		k[nr] = _("Vinculado");
		f_fmt_date(val[nr], sizeof val[0], d->created);
		nr++;
	}
	k[nr] = _("Nombre");
	util_strlcpy(val[nr], d->named == NAME_CUSTOM ? _("Definido manualmente") : d->named == NAME_FOUND ? _("Obtenido de la red") : _("Detectado por el navegador"),
	             sizeof val[0]);
	nr++;
	const float RH = 22, X = 26, W = TOP_W - 52, cy = BODY_Y + 114;
	draw_shadow(X, cy + 3, W, RH * nr + 12, 14, col_alpha(T.shadow, a));
	draw_surface(X, cy, W, RH * nr + 12, 14, a);
	for (int i = 0; i < nr; i++) {
		float ry = cy + 6 + i * RH, my = ry + RH / 2 - text_lineh(TS_SUB) / 2;
		if (i)
			draw_rect(X + 14, ry, W - 28, 1, col_alpha(T.divider, 0.7f * a));
		float kw = text_width(k[i], TS_SUB);
		text_draw(k[i], X + 14, my, TS_SUB, col_alpha(T.text3, a));
		float vw = fminf(text_width(val[i], TS_SUB), W - 28 - kw - 16);
		text_draw_clip(val[i], X + W - 14 - vw, my, vw, TS_SUB, col_alpha(T.text, a));
	}
	return true;
}

static void set_flag(bool *f)
{
	state_lock();
	*f = !*f;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
}

// enciende o apaga el servidor (se guarda: sigue así al volver a abrir)
static void srv_set(bool on)
{
	state_lock();
	G.srv_off = !on;
	if (!on)
		G.qr_min = true; // sin servidor, el QR no sirve
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
	server_set_enabled(on);
	toast_icon(on ? _("Servidor encendido") : _("Servidor apagado"), on ? IC_WIFI : IC_LOCK, on ? T.ok : T.text3);
}

static void ask_exit(void);

// ------------------------------------------------------------ Ajustes › Accesibilidad (como en iOS)
enum { AX_TEXT, AX_BOLD, AX_CONTRAST, AX_MOTION, AX_SHAPES, AX_SOUNDS, AX_COUNT };

// pone en gfx lo guardado (al arrancar y al cambiar algo)
static void a11y_apply(void)
{
	state_lock();
	A11y a = {G.a11y_text, G.a11y_bold, G.a11y_contrast, G.a11y_motion, G.a11y_shapes};
	bool snd = G.a11y_sounds;
	state_unlock();
	a11y_set(&a);
	sfx_enable(snd);
}

static const char *ax_text_name(int t)
{
	return t == 2 ? _("Muy grande") : t == 1 ? _("Grande") : _("Normal");
}

// Ajustes → Iconos: los cuatro estilos de los iconos del inicio, con cómo se ve cada uno
static const char *icon_style_name(int st)
{
	switch (st) {
	case IS_COLOR: return _("Colores");
	case IS_BW: return _("Blanco y negro");
	case IS_MONO: return _("Un solo color");
	default: return _("Grafito");
	}
}
static const char *icon_style_sub(int st)
{
	switch (st) {
	case IS_COLOR: return _("Cada app con su color");
	case IS_BW: return _("Como el logo de i3DS");
	case IS_MONO: return _("Todas en el mismo azul");
	default: return _("Neutro, en gris y blanco");
	}
}
static const char *icon_style_desc(int st)
{
	switch (st) {
	case IS_COLOR: return _("Cada aplicación tiene su propio color, para reconocerla de un vistazo.");
	case IS_BW: return _("Iconos negros en el tema claro y blancos en el oscuro, a juego con el logo de i3DS.");
	case IS_MONO: return _("Todas las aplicaciones en el mismo azul. Un inicio ordenado que conserva algo de color.");
	default: return _("Fondo gris o blanco con el dibujo en negro o blanco, según el tema. Sobrio y fácil de leer.");
	}
}
// una fila de iconos de muestra en un estilo
static void icon_preview(int st, const int *apps, int n, float x, float y, float s, float gap, bool labels, float a)
{
	for (int k = 0; k < n; k++) {
		float tx = x + k * (s + gap);
		draw_shadow(tx, y + 2, s, s, s * 0.30f, col_alpha(T.shadow, a));
		ap_icon_body(st, apps[k], tx, y, s, a);
		if (labels) {
			const char *nm = ap_name(apps[k]);
			float lw = fminf(text_width(nm, 0.36f), s + gap);
			text_draw_clip(nm, tx + s / 2 - lw / 2, y + s + 4, s + gap, 0.36f, col_alpha(T.text2, a));
		}
	}
}


static void a11y_flag(bool *f)
{
	set_flag(f);
	a11y_apply();
	theme_set(!V.light);
}



// Ajustes → Conexión: el nombre en la red (mDNS) y la instalación remota de FBI
static void remote_changed(void)
{
	state_lock();
	G.remote_rev++;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
}




static void ul_draw(void)
{
	IconId ic[6];
	const char *lab[6];
	char tx[6][96];
	u32 col[6];
	for (int i = 0; i < UL.n; i++) {
		const char *b = strrchr(UL.f[i].path, '/');
		if (UL.f[i].ver[0])
			snprintf(tx[i], sizeof tx[i], "v%s · %s", UL.f[i].ver, b ? b + 1 : UL.f[i].path);
		else
			snprintf(tx[i], sizeof tx[i], "%s", b ? b + 1 : UL.f[i].path);
		ic[i] = IC_DOWNLOAD, lab[i] = tx[i], col[i] = T.ok;
	}
	int r = sheet_list(&UL.open, &UL.just, &UL.anim, &UL.sel, _("Selecciona el archivo"), ic, lab, col, UL.n);
	if (r >= 0 && r < UL.n) {
		char msg[400];
		if (UL.f[r].ver[0])
			snprintf(msg, sizeof msg, _("Se instalará i3DS v%s desde %s. No apagues la consola durante el proceso."), UL.f[r].ver, UL.f[r].path);
		else
			snprintf(msg, sizeof msg, _("Se instalará i3DS desde %s. No apagues la consola durante el proceso."), UL.f[r].path);
		U.dlg_arg = r;
		dialog_open(DLG_UPDFILE, _("¿Actualizar desde la SD?"), msg, _("Actualizar"), false);
	}
}



static void qr_show(bool on)
{
	if (V.qr_min == !on)
		return;
	state_lock();
	G.qr_min = !on;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
}

// botón central: «Traer a la consola», con las tres formas de traer algo (conectar un
// dispositivo, escanear un QR o descargar un enlace) en tarjetas grandes

static void qa_run(int i)
{
	QA.open = false;
	if (i == QA_CLOUD)
		cl_open();
	else if (i == QA_CONNECT) {
		if (V.srv_off)
			srv_set(true);
		qr_show(true);
	} else if (i == QA_SCAN)
		qrs_open();
	else if (i == QA_WEB)
		hm_launch(AP_HIST);
	else
		U.want_dlurl = true;
}

// el carrusel: la tarjeta marcada en el centro, más grande e iluminada; las de los lados asoman
#define QA_SP 106.0f // separación entre tarjetas
static void qa_card_text(int i, const char **lab, const char **sub);
static void cl_open(void);
static const IconId QA_IC[QA_N] = {IC_CLOUD, IC_QR, IC_CAMERA, IC_LINK, IC_CLOCK};
static u32 qa_col(int i)
{
	const u32 c[QA_N] = {T.accent, T.accent, T.ok, T.warn, T.accent2};
	return c[i];
}

static void qa_draw(void)
{
	QA.anim = approach(QA.anim, QA.open ? 1 : 0, 16);
	if (QA.anim < 0.01f)
		return;
	float a = ease_out_cubic(QA.anim);
	float bottom = SCR_H - TABBAR_H;
	draw_rect(0, 0, BOT_W, bottom, col_alpha(T.dim, a * 0.82f));
	if (!QA.drag)
		QA.pos = approach(QA.pos, (float)QA.sel, 14);
	float yo = (1 - a) * 24;
	text_draw_center(_("Descargar a la consola"), BOT_W / 2, 6 + yo, TS_TITLE, col_alpha(T.text, a));
	// de la más lejana a la marcada, para que la del centro quede encima
	int order[QA_N];
	for (int i = 0; i < QA_N; i++)
		order[i] = i;
	for (int i = 0; i < QA_N; i++)
		for (int j = i + 1; j < QA_N; j++)
			if (fabsf(order[j] - QA.pos) > fabsf(order[i] - QA.pos)) {
				int t = order[i];
				order[i] = order[j], order[j] = t;
			}
	const float cy = 30 + 66 + yo;
	int run = -1, hit = -1;
	for (int k = 0; k < QA_N; k++) {
		int i = order[k];
		float d = i - QA.pos, ad = fminf(fabsf(d), 2.2f);
		float sc = 1 - 0.24f * fminf(ad, 1) - 0.06f * fmaxf(0, ad - 1);
		float w = 120 * sc, h = 138 * sc, cx = BOT_W / 2 + d * QA_SP;
		float x = cx - w / 2, y = cy - h / 2;
		if (x > BOT_W || x + w < 0)
			continue;
		float al = a * (1 - 0.32f * fminf(ad, 1.6f));
		bool sel = fabsf(d) < 0.5f;
		u32 c = qa_col(i);
		if (sel) {
			draw_rrect(x - 3, y - 3, w + 6, h + 6, 21, col_alpha(c, 0.22f * a));
			draw_shadow(x, y + 4, w, h, 18, col_alpha(T.shadow, al));
		}
		draw_rrect(x, y, w, h, 18, col_alpha(sel ? col_lerp(T.surface2, c, 0.16f) : T.surface2, al));
		if (sel)
			draw_rrect_outline(x, y, w, h, 18, 1.5f, col_alpha(c, 0.9f * a));
		float ir = 23 * sc;
		draw_circle(cx, y + h * 0.34f, ir, col_alpha(c, 0.18f * al));
		draw_icon(QA_IC[i], cx, y + h * 0.34f, 22 * sc, col_alpha(c, al));
		const char *lab, *sb;
		qa_card_text(i, &lab, &sb);
		float ls = (sel ? 0.52f : 0.44f) * fmaxf(sc, 0.8f);
		text_draw_center_clip(lab, cx, y + h * 0.58f, w - 8, ls, col_alpha(T.text, al));
		if (sel) { // el subtítulo, en dos líneas, solo en la del centro
			char l1[64];
			const char *nl = strchr(sb, '\n');
			snprintf(l1, sizeof l1, "%.*s", nl ? (int)(nl - sb) : (int)strlen(sb), sb);
			text_draw_center_clip(l1, cx, y + h * 0.58f + 18, w - 10, 0.36f, col_alpha(T.text2, al));
			if (nl)
				text_draw_center_clip(nl + 1, cx, y + h * 0.58f + 18 + text_lineh(0.36f), w - 10, 0.36f, col_alpha(T.text2, al));
		}
		if (g_touch.up && !g_touch.drag && g_touch.sx >= x && g_touch.sx < x + w && g_touch.sy >= y && g_touch.sy < y + h && hit < 0)
			hit = i;
	}
	// puntos de posición y ayuda
	float dy = cy + 76;
	float dw = QA_N * 9 + 8, dx = BOT_W / 2 - dw / 2;
	for (int i = 0; i < QA_N; i++) {
		bool on = i == QA.sel;
		draw_rrect(dx, dy, on ? 14 : 5, 5, 2.5f, col_alpha(on ? qa_col(i) : T.divider, a));
		dx += on ? 18 : 9;
	}
	char h1[48], h2[64]; // a los lados del botón central, que tapa el medio
	snprintf(h1, sizeof h1, "%s  L R", GLYPH_DPAD);
	snprintf(h2, sizeof h2, "%s %s   %s %s", GLYPH_A, _("Abrir"), GLYPH_B, _("Cerrar"));
	text_draw_center(h1, BOT_W / 4 - 6, dy + 12, 0.38f, col_alpha(T.text3, a));
	text_draw_center(h2, BOT_W * 3 / 4 + 6, dy + 12, 0.38f, col_alpha(T.text3, a));
	if (!QA.open)
		return;
	bool fresh = QA.just;
	QA.just = false;
	if (fresh) {
		g_kdown = 0;
		g_touch.up = false;
		return;
	}
	// arrastrar de lado: el carrusel sigue al dedo y al soltar se queda en la más cercana
	if (g_touch.held && g_touch.sy < bottom) {
		if (!QA.drag && abs(g_touch.x - g_touch.sx) > 6) {
			QA.drag = true;
			QA.drag_pos = QA.pos;
		}
		if (QA.drag)
			QA.pos = clampf(QA.drag_pos - (g_touch.x - g_touch.sx) / QA_SP, -0.4f, QA_N - 0.6f);
	} else if (QA.drag) {
		QA.drag = false;
		QA.sel = (int)clampf(roundf(QA.pos), 0, QA_N - 1);
	}
	if (g_krepeat & (KEY_RIGHT | KEY_R))
		QA.sel = QA.sel + 1 < QA_N ? QA.sel + 1 : QA.sel;
	if (g_krepeat & (KEY_LEFT | KEY_L))
		QA.sel = QA.sel > 0 ? QA.sel - 1 : 0;
	if (g_kdown & KEY_A)
		run = QA.sel;
	if (hit >= 0) { // tocar la del centro la abre; una de los lados, la trae al centro
		if (hit == QA.sel)
			run = hit;
		else
			QA.sel = hit;
	}
	// el botón central (que ahora es una X) también la cierra
	float fx = BOT_W / 2, fy = bottom + 8;
	bool fab = tap(fx - 25, fy - 25, 50, SCR_H - (fy - 25));
	if (run >= 0)
		qa_run(run);
	else if ((g_kdown & KEY_B) || fab || (g_touch.up && !g_touch.drag && hit < 0 && (g_touch.sy < cy - 80 || (g_touch.sy >= bottom && !fab))))
		QA.open = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_L | KEY_R);
	g_krepeat &= ~(KEY_LEFT | KEY_RIGHT | KEY_L | KEY_R);
	g_touch.up = false;
}

static void qa_card_text(int i, const char **lab, const char **sb)
{
	switch (i) {
	case QA_CLOUD:
		*lab = _("Nube");
		*sb = cl_connected() ? _("Archivos de\nOneDrive") : _("Conecta tu\nOneDrive");
		break;
	case QA_CONNECT:
		*lab = ap_name(AP_CONNECT);
		*sb = V.srv_off ? _("Servidor\napagado") : _("Móvil o PC\ncon QR y PIN");
		break;
	case QA_SCAN: *lab = _("Escanear QR"), *sb = _("Con la cámara,\ncomo en FBI"); break;
	case QA_LINK: *lab = _("Descargar"), *sb = _("Escribir\nun enlace"); break;
	default: *lab = _("Enlaces"), *sb = _("Guardados y\ndescargados"); break;
	}
}

static const char *dl_dest_dir(const char *url);

// ---- Compartir: las consolas (vinculadas y las que se ven en la red) y lo que ofrece esta. Dentro de una vinculada,
// tres pestañas: sus apps (A la pide), Archivos (un explorador sencillo de la SD para elegir qué enviarle) e Historial
// (lo que se ha pasado con ella, como un chat). Lo que piden las demás se pregunta con un diálogo, en cualquier
// aplicación (sh_prompts)
#define SH_SEL 100 // lo que se puede elegir para enviar
#define SH_FE 400  // lo que se lista de una carpeta
enum { SHT_APPS, SHT_FILES, SHT_HIST };
static struct {
	int view, level, tab;  // view 0 consolas, 1 mis apps; level 1: dentro de una consola (tab: sus pestañas)
	List l[3], fl, hl;     // consolas, mis apps, sus apps; los archivos; el historial
	SharePeer peers[SHARE_PEERS];
	int npeers, np, npaired, order[SHARE_PEERS]; // order: primero las vinculadas, luego las que se ven
	ShareHist last[SHARE_PEERS];                  // lo último que se pasó con cada una (por su índice)
	bool has_last[SHARE_PEERS];
	ShareItem *items;      // de la consola abierta o las propias
	int ni, cat_peer, nshared;
	bool loading, failed;
	Texture tex[SHARE_ITEMS];
	u32 rev;
	bool om, om_just;      // la hoja de opciones (om_kind: 0 una consola, 1 una app, 2 algo del historial)
	float om_anim;
	int om_sel, om_i, om_kind;
	bool want_ip;
	int pair_seen;         // (para avisar una vez al terminar de vincular)
	float enter, seg0, seg1, hl_y, pill, top_k;
	int push, hl_for;
	u32 top_key;
	int trust_peer;        // el aviso del escudo: a cuál y si se marca o se quita
	bool trust_on;
	ShareHist *hist;       // el historial de la consola abierta (lo más viejo primero)
	int nh;
	bool hist_bottom;      // al entrar en el historial: abajo del todo, en lo último
	FsxEntry *fe;          // la carpeta abierta en Archivos
	int nfe;
	bool fe_err, fe_ok;
	char dir[256];
	char (*sel)[256];      // lo elegido para enviar (rutas enteras: se mantiene al cambiar de carpeta)
	u64 selsz[SH_SEL];
	bool seldir[SH_SEL], selcap[SH_SEL];
	int nsel;
} SH = {.seg0 = -1, .seg1 = -1, .hl_for = -1, .dir = "/"};

static void sh_refresh(void)
{
	u32 r = share_rev();
	if (r == SH.rev && SH.items)
		return;
	SH.rev = r;
	SH.npeers = share_peers(SH.peers, SHARE_PEERS);
	int k = 0; // primero las vinculadas, luego las que se ven
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < SH.npeers; i++)
			if (SH.peers[i].paired == !pass && (SH.peers[i].paired || SH.peers[i].online))
				SH.order[k++] = i;
	SH.np = k;
	SH.npaired = 0;
	for (int i = 0; i < SH.np; i++)
		SH.npaired += SH.peers[SH.order[i]].paired;
	for (int i = 0; i < SH.npeers; i++)
		SH.has_last[i] = SH.peers[i].paired && share_hist_last(SH.peers[i].id, &SH.last[i]);
	if (!SH.items && !(SH.items = malloc(sizeof(ShareItem) * SHARE_ITEMS)))
		return;
	if (!SH.hist)
		SH.hist = malloc(sizeof(ShareHist) * SHARE_HIST);
	SH.nh = SH.hist && SH.level == 1 && SH.cat_peer >= 0 && SH.cat_peer < SH.npeers ? share_history(SH.peers[SH.cat_peer].id, SH.hist, SHARE_HIST) : 0;
	SH.loading = SH.failed = false;
	if (SH.level == 1)
		SH.ni = share_catalog(SH.items, SHARE_ITEMS, &SH.cat_peer, &SH.loading, &SH.failed);
	else
		SH.ni = share_mine(SH.items, SHARE_ITEMS);
	SH.nshared = 0;
	for (int i = 0; i < SH.ni; i++)
		SH.nshared += !SH.items[i].hidden;
	if (SH.level == 0 && SH.view == 0) // (en Consolas, las propias solo se cuentan)
		SH.ni = 0;
	for (int i = 0; i < SHARE_ITEMS; i++) // los iconos, otra vez
		tex_free(&SH.tex[i]);
	for (int i = 0; i < SH.ni; i++)
		if (SH.items[i].has_icon)
			tex_from_rgb565(&SH.tex[i], SH.items[i].icon, 48, 48);
}

static const SharePeer *sh_peer(int pi) { return pi >= 0 && pi < SH.npeers ? &SH.peers[pi] : NULL; }
static const char *sh_name(int pi)
{
	const SharePeer *p = sh_peer(pi);
	return p && p->name[0] ? p->name : "3DS";
}

// ---- el historial: cómo se dice lo que pasó con cada cosa
static void sh_hist_title(const ShareHist *h, char *out, size_t n)
{
	if (h->kind == SH_FILES && h->count > 1)
		snprintf(out, n, _("%d elementos"), h->count);
	else
		util_strlcpy(out, h->name, n);
}

static const char *sh_hist_word(const ShareHist *h)
{
	bool fem = h->kind == SH_APP || (h->count == 1 && h->dirs == 1), pl = h->kind == SH_FILES && h->count > 1;
	switch (h->st) {
	case HS_RUN: return h->out ? _("Enviando…") : _("Recibiendo…");
	case HS_OK: return h->out ? (fem ? _("Enviada") : pl ? _("Enviados") : _("Enviado")) : (fem ? _("Recibida") : pl ? _("Recibidos") : _("Recibido"));
	case HS_REFUSED: return fem ? _("Rechazada") : pl ? _("Rechazados") : _("Rechazado");
	case HS_CANCELED: return fem ? _("Cancelada") : pl ? _("Cancelados") : _("Cancelado");
	default: return _("No se pudo completar");
	}
}

static u32 sh_hist_col(const ShareHist *h)
{
	return h->st == HS_OK ? T.ok : h->st == HS_REFUSED || h->st == HS_FAIL ? T.danger : T.text;
}

// la hora de algo: «Ahora», la hora si fue hoy, «Ayer» o la fecha
static void sh_when_short(u64 when, char *out, size_t n)
{
	time_t now = time(NULL);
	long day = (long)(when / 86400), today = (long)(now / 86400);
	if ((u64)now >= when && (u64)now - when < 60)
		util_strlcpy(out, _("Ahora"), n);
	else if (day == today) {
		time_t ts = (time_t)when;
		struct tm tm;
		gmtime_r(&ts, &tm);
		snprintf(out, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
	} else if (day == today - 1)
		util_strlcpy(out, _("Ayer"), n);
	else
		util_fmt_when(out, n, when);
}

// el icono de algo del historial: el de la app (si está en la lista que se ve) o el de su tipo
static void sh_hist_icon(const ShareHist *h, Texture **tex, IconId *ic, u32 *col)
{
	*tex = NULL;
	if (h->kind == SH_APP) {
		*ic = IC_GEM, *col = T.ok;
		for (int i = 0; i < SH.ni; i++)
			if (!strcmp(SH.items[i].name, h->name) && SH.tex[i].ok)
				*tex = &SH.tex[i];
		return;
	}
	if (h->count > 1) {
		*ic = IC_DUP, *col = T.accent;
		return;
	}
	bool tt = F.titles;
	F.titles = false;
	f_kind(f_fake(h->name, h->dirs > 0), ic, col);
	F.titles = tt;
}

// ---- piezas
// la consola: una baldosa con el logo de la app
static void sh_console_tile(float x, float y, float s, float a)
{
	draw_tile_body(x, y, s, a);
	draw_icon(IC_3DS, x + s / 2, y + s / 2, s * 0.46f, col_alpha(T.text, a));
}

// una pastilla redonda en la esquina de una baldosa
static void sh_badge(float cx, float cy, float r, IconId ic, u32 bg, float a)
{
	draw_circle(cx, cy, r + 2, col_alpha(T.bg, a));
	draw_circle(cx, cy, r, col_alpha(bg, a));
	draw_icon(ic, cx, cy, r * 1.1f, col_alpha(0xFFFFFFFF, a));
}

// el icono de un tipo de archivo en su baldosa grande
static void sh_kind_tile(const char *name, bool dir, float x, float y, float s, float a)
{
	IconId ic;
	u32 col;
	bool tt = F.titles;
	F.titles = false;
	f_kind(f_fake(name, dir), &ic, &col);
	F.titles = tt;
	cl_tile(ic, col, x, y, s, a);
}

// arriba, cada vez que cambia lo que se enseña, entra con un pequeño desliz
static float sh_top_in(u32 key, float *ox)
{
	if (key != SH.top_key)
		SH.top_key = key, SH.top_k = 0;
	SH.top_k = g_a11y.reduce_motion ? 1 : approach(SH.top_k, 1, 10);
	float k = ease_out_cubic(SH.top_k);
	*ox = (1 - k) * 12;
	return 0.25f + 0.75f * k;
}

// arriba, a la derecha de la baldosa: qué es (en mayúsculas), el nombre y una línea. Devuelve dónde siguen las pastillas
static float sh_head_text(const char *caps, const char *title, const char *line, float ox, float a)
{
	const float tx = 150 + ox, tw = TOP_W - 26 - tx;
	float y = BODY_Y + 10;
	char c[128];
	util_strlcpy(c, caps, sizeof c);
	f_upper(c);
	text_draw_clip(c, tx, y, tw, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(title, tx, y, tw, 0.72f, col_alpha(T.text, a));
	y += text_lineh(0.72f) + 1;
	if (line && *line) {
		text_draw_clip(line, tx, y, tw, TS_BODY, col_alpha(T.text2, a));
		y += text_lineh(TS_BODY);
	}
	return y + 8;
}

// abajo, arriba: esta consola, con su nombre y si las demás la ven
static void sh_me_bar(float a)
{
	const float x = CARD_X, h = 40, y = SCR_H - 8 - h, w = CARD_W;
	draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, y, w, h, 14, a);
	sh_console_tile(x + 10, y + 8, 24, a);
	bool vis = V.ip && !V.srv_off;
	const char *st = vis ? _("Visible en tu Wi-Fi") : !V.ip ? _("Sin Wi-Fi") : _("Servidor apagado");
	float sw = text_width(st, TS_SUB);
	char cap[48];
	util_strlcpy(cap, _("Esta consola"), sizeof cap);
	f_upper(cap);
	text_draw(cap, x + 44, y + 7, TS_CAPS, col_alpha(T.text3, a));
	text_draw_clip(share_my_name(), x + 44, y + 18, w - 44 - sw - 40, TS_BODY, col_alpha(T.text, a));
	text_draw_right(st, x + w - 14, y + 20 - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(T.text2, a));
	draw_circle(x + w - 14 - sw - 8, y + 20, 3.5f, col_alpha(vis ? T.ok : T.text3, a));
}

// arriba, algo en curso: una tarjeta con la barra, qué va a la izquierda y cuánto a la derecha
static void sh_prog_card(float y, const char *left, const char *right, float f, float a)
{
	const float x = 26, w = TOP_W - 52, h = 36;
	draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
	draw_surface(x, y, w, h, 14, a);
	draw_metal_bar(x + 14, y + 9, w - 28, 6, clampf(f, 0, 1), a);
	float rw = right && *right ? text_width(right, TS_SUB) + 10 : 0;
	text_draw_clip(left, x + 14, y + 19, w - 28 - rw, TS_SUB, col_alpha(T.text2, a));
	if (rw)
		text_draw_right(right, x + w - 14, y + 19, TS_SUB, col_alpha(T.text2, a));
}

// las columnas de abajo (con sus títulos en mayúsculas)
static void sh_cols(const char *k0, const char *v0, u32 c0, const char *k1, const char *v1, u32 c1, const char *k2, const char *v2, u32 c2, float a)
{
	char K[3][64];
	const char *ck[3], *cv[3];
	u32 cc[3];
	int n = 0;
	const char *ks[3] = {k0, k1, k2}, *vs[3] = {v0, v1, v2};
	u32 cs[3] = {c0, c1, c2};
	for (int i = 0; i < 3; i++)
		if (ks[i]) {
			util_strlcpy(K[n], ks[i], sizeof K[n]);
			f_upper(K[n]);
			ck[n] = K[n], cv[n] = vs[i], cc[n] = cs[i], n++;
		}
	f_top_cols(BODY_Y + 118, ck, cv, cc, n, a);
}

// ---- arriba
static void sh_top_pairing(const char *code, int pp)
{
	float ox, a = sh_top_in(1, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	cl_tile(IC_LINK, T.text, px, py, PS, a);
	char cap[96];
	snprintf(cap, sizeof cap, _("Vinculando con %s"), sh_name(pp));
	float y = sh_head_text(cap, _("Comprueba el código"), NULL, ox, a) - 6;
	const float tx = 150 + ox, tw = TOP_W - 26 - tx;
	y += text_wrap_lines(_("La otra consola debe mostrar este mismo código. Acepta la vinculación desde ella."), tw, TS_SUB, 2, tx, y, col_alpha(T.text2, a), true) * text_lineh(TS_SUB) + 8;
	// el código, cifra a cifra en su caja
	int nd = (int)strlen(code);
	float bw = nd * 26 + 24, bh = 38;
	draw_shadow(tx, y + 3, bw, bh, 12, col_alpha(T.shadow, a));
	draw_surface(tx, y, bw, bh, 12, a);
	for (int i = 0; i < nd; i++) {
		char d[2] = {code[i], 0};
		text_draw_center(d, tx + 12 + i * 26 + 13, y + (bh - text_lineh(0.9f)) / 2, 0.9f, col_alpha(T.text, a));
	}
	un_spinner(36, SCR_H - 22, 7, T.text2, a);
	text_draw_clip(_("Esperando la confirmación de la otra consola"), 50, SCR_H - 22 - text_lineh(TS_SUB) / 2, TOP_W - 76, TS_SUB, col_alpha(T.text2, a));
}

static void sh_top_building(const char *bn, const char *bw, u64 bd, u64 bt)
{
	float ox, a = sh_top_in(2, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	Texture *tex = NULL; // su icono, si está en la lista de las propias
	for (int i = 0; i < SH.ni && !SH.level; i++)
		if (!strcmp(SH.items[i].name, bn) && SH.tex[i].ok)
			tex = &SH.tex[i];
	ui_tile(tex, IC_DOWNLOAD, px, py, PS, a);
	draw_circle(px + PS - 8, py + PS - 8, 12, col_alpha(T.bg, a));
	draw_circle(px + PS - 8, py + PS - 8, 10, col_alpha(T.surface, a));
	un_spinner(px + PS - 8, py + PS - 8, 7, T.text2, a);
	char cap[96], t[160];
	snprintf(cap, sizeof cap, _("Enviando a %s"), bw);
	snprintf(t, sizeof t, _("Preparando «%s»"), bn);
	float y = sh_head_text(cap, t, NULL, ox, a) - 6;
	const float tx = 150 + ox;
	text_wrap_lines(_("Se genera su instalador a partir de la app instalada y después se envía. Puedes seguir usando la consola."), TOP_W - 26 - tx, TS_SUB, 3, tx, y,
	                col_alpha(T.text2, a), true);
	float f = bt ? (float)((double)bd / bt) : 0;
	char pc[16];
	snprintf(pc, sizeof pc, "%d %%", (int)(f * 100));
	sh_prog_card(BODY_Y + 118, _("Generando el instalador"), pc, f, a);
	sh_me_bar(a);
}

// unas cuantas baldosas, una encima de otra (lo elegido o lo que se envía); la de delante, la del primero
static void sh_stack(const char *first, bool dir, int count, float pop, float a)
{
	const float S = 84;
	int nb = count > 3 ? 2 : count - 1;
	for (int j = nb; j >= 1; j--)
		draw_tile_body(26 + j * 18, BODY_Y + 12 + (2 - j) * 6, S, a);
	float s = S * pop, x = 26 + (S - s) / 2, y = BODY_Y + 24 + (S - s) / 2;
	sh_kind_tile(first, dir, x, y, s, a);
}

static void sh_top_xfer(const ShareXfer *x, bool out)
{
	float ox, a = sh_top_in(out ? 3 : 4, &ox);
	sh_stack(x->first, false, x->count, 1, a);
	char cap[96], t[96], sz[24], dn[24], line[160], right[64];
	snprintf(cap, sizeof cap, out ? _("Enviando a %s") : _("Recibiendo de %s"), x->who);
	if (x->count == 1)
		util_strlcpy(t, x->first, sizeof t);
	else
		snprintf(t, sizeof t, _("%d elementos"), x->count);
	const char *ln = x->st == SF_PREP ? _("Preparando la lista…") : x->st == SF_WAIT ? _("Esperando la confirmación") : out ? _("Puedes seguir usando la consola.") : NULL;
	if (!out) {
		snprintf(line, sizeof line, _("Se guarda en %s"), SHARE_RECV_DIR);
		ln = line;
	}
	sh_head_text(cap, t, ln, ox, a);
	if (x->st == SF_RUN) {
		util_fmt_size(dn, sizeof dn, x->done);
		util_fmt_size(sz, sizeof sz, x->total);
		snprintf(right, sizeof right, _("%s de %s"), dn, sz);
		sh_prog_card(BODY_Y + 118, x->name, right, x->total ? (float)((double)x->done / x->total) : 0, a);
	}
	sh_me_bar(a);
}

static void sh_top_idle(void)
{
	float ox, a = sh_top_in(5, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	cl_tile(IC_SEND, T.text, px, py, PS, a);
	float y = sh_head_text(_("Compartir"), _("Compartir homebrew"), NULL, ox, a) - 6;
	const float tx = 150 + ox, tw = TOP_W - 26 - tx;
	y += text_wrap_lines(_("Envía apps homebrew y archivos a otra consola a través de la red Wi-Fi. No se comparten juegos de cartucho, de la eShop ni del sistema."), tw, TS_SUB, 3, tx, y,
	                     col_alpha(T.text2, a), true) *
	         text_lineh(TS_SUB) + 6;
	float cx = tx;
	cx += ui_chip(cx, y, _("Misma Wi-Fi"), IC_WIFI, true, T.text2, 0, true, a) + 6;
	if (cx + ui_chip(0, 0, _("i3DS abierto"), IC_3DS, true, 0, 0, false, a) <= TOP_W - 26)
		ui_chip(cx, y, _("i3DS abierto"), IC_3DS, true, T.text2, 0, true, a);
	char v0[16], v1[16], v2[32];
	snprintf(v0, sizeof v0, "%d", SH.npaired);
	snprintf(v1, sizeof v1, "%d", SH.np - SH.npaired);
	snprintf(v2, sizeof v2, SH.nshared == 1 ? _("1 app") : _("%d apps"), SH.nshared);
	sh_cols(_("Vinculadas"), v0, T.text, _("Sin vincular"), v1, T.text, _("Compartes"), v2, T.text, a);
	sh_me_bar(a);
}

static void sh_top_peer(int pi)
{
	const SharePeer *p = sh_peer(pi);
	if (!p) {
		sh_top_idle();
		return;
	}
	float ox, a = sh_top_in(100 + pi, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	sh_console_tile(px, py, PS, a);
	if (p->paired)
		sh_badge(px + PS - 8, py + PS - 8, 10, IC_LINK, T.ok, a);
	if (p->online)
		draw_circle(px + 8, py + PS - 8, 6, col_alpha(T.bg, a)), draw_circle(px + 8, py + PS - 8, 4.5f, col_alpha(T.ok, a));
	float y = sh_head_text(p->paired ? _("Consola vinculada") : _("Consola en tu Wi-Fi"), sh_name(pi), p->online ? _("Disponible en tu Wi-Fi") : _("No disponible ahora"), ox, a);
	if (p->trusted)
		ui_chip(150 + ox, y, _("De confianza"), IC_SHIELD, true, T.ok, col_alpha(T.ok, 0.15f), true, a);
	if (p->paired)
		sh_cols(_("Si solicita una app"), p->trusted ? _("Se envía sin confirmación") : _("Se te pregunta antes"), T.text, _("Al pulsar A"), _("Muestra sus apps"), T.text, NULL, NULL, 0, a);
	else
		sh_cols(_("Al pulsar A"), _("Inicia la vinculación"), T.text, NULL, NULL, 0, NULL, NULL, 0, a);
	sh_me_bar(a);
}

// lo que pasa con una app pedida, en dos palabras (y su color)
static const char *sh_st_short(const ShareItem *it, u32 *col)
{
	*col = T.text;
	switch (it->st) {
	case SHR_WAIT: return _("Pendiente de aceptar");
	case SHR_PREP: return _("Preparándose");
	case SHR_DOWNLOADING: return _("Recibiendo");
	case SHR_ASK: return _("Recibida");
	case SHR_INSTALLING: return _("Instalando…");
	case SHR_DONE: *col = T.ok; return it->kind == SK_3DSX ? _("Guardada en /3ds") : _("Instalada");
	case SHR_KEPT: return _("Guardada en /Downloads");
	case SHR_CANCELED: return _("Cancelada");
	case SHR_INSTFAIL: *col = T.danger; return _("No se pudo instalar");
	case SHR_NOTFOUND: *col = T.danger; return _("Sin confirmar");
	case SHR_REFUSED: *col = T.danger; return _("Rechazada");
	case SHR_FAIL: *col = T.danger; return _("No se pudo completar");
	}
	return NULL;
}

static const char *sh_kind_word(const ShareItem *it)
{
	return it->kind == SK_TITLE ? _("Instalada") : it->kind == SK_CIA ? "CIA" : "3DSX";
}

// una app: la propia (mine) o la de la consola abierta
static void sh_top_app(int i, bool mine)
{
	const ShareItem *it = &SH.items[i];
	float ox, a = sh_top_in((mine ? 300 : 600) + i, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	ui_tile(it->has_icon ? &SH.tex[i] : NULL, IC_GEM, px, py, PS, a * (mine && it->hidden ? 0.5f : 1));
	char cap[96], sz[24];
	if (mine)
		snprintf(cap, sizeof cap, "%s · %s", _("App homebrew"), sh_kind_word(it));
	else
		snprintf(cap, sizeof cap, _("App de %s"), sh_name(SH.cat_peer));
	float y = sh_head_text(cap, it->name, it->author[0] ? it->author : NULL, ox, a);
	float cx = 150 + ox;
	util_fmt_size(sz, sizeof sz, it->size);
	cx += ui_chip(cx, y, sz, IC_FILE, true, T.text2, 0, true, a) + 6;
	u32 sc;
	const char *st = mine ? NULL : sh_st_short(it, &sc);
	if (st && cx + ui_chip(0, 0, st, IC_DOWNLOAD, true, 0, 0, false, a) <= TOP_W - 26)
		ui_chip(cx, y, st, IC_DOWNLOAD, true, sc, 0, true, a);
	else if (!st && !mine && cx + ui_chip(0, 0, sh_kind_word(it), IC_FILE, false, 0, 0, false, a) <= TOP_W - 26)
		ui_chip(cx, y, sh_kind_word(it), IC_FILE, false, T.text2, 0, true, a);
	if (mine)
		sh_cols(_("Se comparte"), it->hidden ? _("No") : _("Sí"), it->hidden ? T.text2 : T.text, _("Al pulsar A"), it->hidden ? _("Se volverá a compartir") : _("Se dejará de compartir"), T.text,
		        NULL, NULL, 0, a);
	else if (st) {
		bool run = it->st == SHR_WAIT || it->st == SHR_PREP || it->st == SHR_DOWNLOADING;
		sh_cols(_("Estado"), st, sc, run ? _("Al terminar") : _("Al pulsar A"), run ? (it->kind == SK_3DSX ? _("Se guarda en /3ds") : _("Podrás instalarla")) : _("Se volverá a solicitar"),
		        T.text, NULL, NULL, 0, a);
	} else
		sh_cols(_("Tipo"), sh_kind_word(it), T.text, _("Al pulsar A"), _("Se solicitará"), T.text, NULL, NULL, 0, a);
	sh_me_bar(a);
}

// lo elegido en Archivos, para enviarlo
static void sh_top_sel(void)
{
	float ox, a = sh_top_in(7, &ox);
	static int last_n;
	static float pop = 1; // cada vez que se elige otro, el montón da un pequeño salto
	if (SH.nsel != last_n)
		last_n = SH.nsel, pop = 0;
	pop = g_a11y.reduce_motion ? 1 : approach(pop, 1, 9);
	const char *b = strrchr(SH.sel[SH.nsel - 1], '/');
	sh_stack(b ? b + 1 : SH.sel[SH.nsel - 1], SH.seldir[SH.nsel - 1], SH.nsel, 0.92f + 0.08f * ease_out_back(pop), a);
	char cap[96], t[48], sz[24], line[64];
	snprintf(cap, sizeof cap, _("Para %s"), sh_name(SH.cat_peer));
	snprintf(t, sizeof t, SH.nsel == 1 ? _("1 elegido") : _("%d elegidos"), SH.nsel);
	u64 tot = 0;
	bool cap_ = false;
	for (int i = 0; i < SH.nsel; i++)
		tot += SH.selsz[i], cap_ |= SH.selcap[i];
	util_fmt_size(sz, sizeof sz, tot);
	snprintf(line, sizeof line, _("%s en total"), sz);
	if (cap_)
		util_strlcpy(line + strlen(line), "+", sizeof line - strlen(line));
	float y = sh_head_text(cap, t, line, ox, a);
	if (U.buttons) {
		char hint[128];
		snprintf(hint, sizeof hint, "%s %s   %s %s", GLYPH_Y, _("Elegir"), GLYPH_X, _("Enviar"));
		text_draw(hint, 150 + ox, y, TS_SUB, col_alpha(T.text3, a));
	}
	sh_me_bar(a);
}

// algo del historial
static void sh_top_hist(int i)
{
	const ShareHist *h = &SH.hist[i];
	float ox, a = sh_top_in(1000 + h->id, &ox);
	const float PS = 100, px = 26, py = BODY_Y + 6;
	Texture *tex;
	IconId ic;
	u32 col;
	sh_hist_icon(h, &tex, &ic, &col);
	if (tex || h->kind == SH_APP)
		ui_tile(tex, ic, px, py, PS, a);
	else
		cl_tile(ic, col, px, py, PS, a);
	if (h->st == HS_OK)
		sh_badge(px + PS - 8, py + PS - 8, 10, IC_CHECK, T.ok, a);
	else if (h->st == HS_REFUSED || h->st == HS_FAIL)
		sh_badge(px + PS - 8, py + PS - 8, 10, IC_CLOSE, T.danger, a);
	else if (h->st == HS_RUN) {
		draw_circle(px + PS - 8, py + PS - 8, 12, col_alpha(T.bg, a));
		draw_circle(px + PS - 8, py + PS - 8, 10, col_alpha(T.surface, a));
		un_spinner(px + PS - 8, py + PS - 8, 7, T.text2, a);
	}
	char cap[96], t[96], line[160], sz[24], when[40];
	snprintf(cap, sizeof cap, h->out ? _("Para %s") : _("De %s"), sh_name(SH.cat_peer));
	sh_hist_title(h, t, sizeof t);
	if (h->kind == SH_APP)
		util_strlcpy(line, _("App homebrew"), sizeof line);
	else if (h->count > 1)
		snprintf(line, sizeof line, _("«%s» y %d más"), h->name, h->count - 1);
	else if (h->dirs)
		util_strlcpy(line, _("Carpeta"), sizeof line);
	else {
		bool tt = F.titles;
		F.titles = false;
		f_type_text(f_fake(h->name, false), line, sizeof line);
		F.titles = tt;
	}
	float y = sh_head_text(cap, t, line, ox, a);
	if (h->size) {
		util_fmt_size(sz, sizeof sz, h->size);
		ui_chip(150 + ox, y, sz, IC_FILE, true, T.text2, 0, true, a);
	}
	util_fmt_when(when, sizeof when, h->when);
	sh_cols(_("Fecha"), when, T.text, _("Estado"), sh_hist_word(h), sh_hist_col(h), NULL, NULL, 0, a);
	sh_me_bar(a);
}

static void sh_top(void)
{
	sh_refresh();
	int pp;
	char code[8];
	if (share_pair_state(&pp, code, sizeof code) == 1) { // vinculando: el código, a lo grande
		sh_top_pairing(code, pp);
		return;
	}
	char bn[200], bw[48];
	u64 bd = 0, bt = 1;
	if (share_build_state(bn, sizeof bn, bw, sizeof bw, &bd, &bt) == 1) { // armando el instalador que se va a enviar
		sh_top_building(bn, bw, bd, bt);
		return;
	}
	bool files = SH.level == 1 && SH.tab == SHT_FILES;
	if (files && SH.nsel) {
		sh_top_sel();
		return;
	}
	ShareXfer x;
	share_send_state(&x);
	if (x.st == SF_PREP || x.st == SF_WAIT || x.st == SF_RUN) {
		sh_top_xfer(&x, true);
		return;
	}
	share_recv_state(&x);
	if (x.st == SF_RUN) {
		sh_top_xfer(&x, false);
		return;
	}
	if (SH.level == 1) {
		if (SH.tab == SHT_APPS && SH.ni && SH.l[2].sel >= 0 && SH.l[2].sel < SH.ni)
			sh_top_app(SH.l[2].sel, false);
		else if (SH.tab == SHT_HIST && SH.nh && SH.hl.sel >= 0 && SH.hl.sel < SH.nh)
			sh_top_hist(SH.hl.sel);
		else
			sh_top_peer(SH.cat_peer);
		return;
	}
	if (SH.view == 1 && SH.ni && SH.l[1].sel >= 0 && SH.l[1].sel < SH.ni)
		sh_top_app(SH.l[1].sel, true);
	else if (SH.view == 0 && SH.np && SH.l[0].sel >= 0 && SH.l[0].sel < SH.np)
		sh_top_peer(SH.order[SH.l[0].sel]);
	else
		sh_top_idle();
}

// ---- lo que preguntan otras consolas: un diálogo (si no hay otro abierto ni nada delicado en marcha). Y los avisos de
// cómo acaba lo que se envía o se recibe (esté donde esté)
static void sh_prompts(void)
{
	// armando el instalador de una app para otra consola: se avisa al empezar y si falla
	static int bst;
	char bn[200], bw[48];
	u64 bd, bt;
	int b = share_build_state(bn, sizeof bn, bw, sizeof bw, &bd, &bt);
	if (b != bst) {
		if (b == 1) {
			char m[160];
			snprintf(m, sizeof m, _("Preparando «%s» para %s"), bn, bw);
			toast_icon(m, IC_SEND, T.accent);
		} else if (b == -1) {
			char m[260];
			snprintf(m, sizeof m, _("No se pudo preparar %s"), bn);
			toast_icon(m, IC_CLOSE, T.danger);
		}
		bst = b;
	}
	// archivos: cómo acabó lo enviado y lo recibido
	static int sst, rst;
	static u32 srev, rrev;
	ShareXfer x;
	char m[200];
	share_send_state(&x);
	if (x.rev != srev || x.st != sst) {
		if (x.rev == srev || sst == SF_RUN || sst == SF_WAIT || sst == SF_PREP) {
			if (x.st == SF_DONE)
				snprintf(m, sizeof m, _("Enviado a %s"), x.who), toast_icon(m, IC_CHECK, T.ok);
			else if (x.st == SF_REFUSED)
				snprintf(m, sizeof m, _("%s no lo aceptó"), x.who), toast_icon(m, IC_CLOSE, T.danger);
			else if (x.st == SF_NOSPACE)
				snprintf(m, sizeof m, _("%s no tiene espacio suficiente"), x.who), toast_icon(m, IC_CLOSE, T.danger);
			else if (x.st == SF_FAIL)
				snprintf(m, sizeof m, _("No se pudo enviar a %s"), x.who), toast_icon(m, IC_CLOSE, T.danger);
			else if (x.st == SF_CANCELED)
				toast_icon(_("Envío cancelado"), IC_CLOSE, T.text2);
		}
		srev = x.rev, sst = x.st;
	}
	share_recv_state(&x);
	if (x.rev != rrev || x.st != rst) {
		if (x.st == SF_RUN && (x.rev != rrev || rst != SF_RUN))
			snprintf(m, sizeof m, _("Recibiendo de %s"), x.who), toast_icon(m, IC_DOWNLOAD, T.accent);
		else if (x.st == SF_DONE) {
			char b[96];
			snprintf(m, sizeof m, _("Recibido de %s"), x.who);
			snprintf(b, sizeof b, _("Está en %s"), SHARE_RECV_DIR);
			nt_post(NA_SHARE, -1, m, b);
		} else if (x.st == SF_NOSPACE)
			nt_post(NA_SHARE, -1, _("No hay espacio en la SD para recibirlo"), x.who);
		else if (x.st == SF_FAIL)
			snprintf(m, sizeof m, _("No se pudo recibir de %s"), x.who), nt_post(NA_SHARE, -1, m, NULL);
		else if (x.st == SF_CANCELED)
			toast_icon(_("Recepción cancelada"), IC_CLOSE, T.text2);
		rrev = x.rev, rst = x.st;
	}
	SharePrompt sp;
	if (g_dialog.open || guard_on() || !share_prompt(&sp))
		return;
	char t[120], ms[300], sz[24];
	U.dlg_arg = sp.rid;
	util_fmt_size(sz, sizeof sz, sp.size);
	if (sp.kind == SP_PAIR) {
		snprintf(t, sizeof t, _("«%s» quiere vincularse"), sp.who);
		snprintf(ms, sizeof ms, _("Comprueba que en su pantalla aparece el código %s. Una vez vinculadas, cada consola podrá ver las apps homebrew de la otra y solicitarlas."), sp.code);
		dialog_open(DLG_SHARE, t, ms, _("Vincular"), false);
		dialog_icon(IC_LINK);
	} else if (sp.kind == SP_FILES) {
		if (sp.count == 1) {
			snprintf(t, sizeof t, _("«%s» te envía 1 elemento"), sp.who);
			snprintf(ms, sizeof ms, _("«%s» (%s). Se guarda en %s."), sp.item, sz, SHARE_RECV_DIR);
		} else {
			snprintf(t, sizeof t, _("«%s» te envía %d elementos"), sp.who, sp.count);
			snprintf(ms, sizeof ms, _("%s. Se guardan en %s."), sz, SHARE_RECV_DIR);
		}
		dialog_open(DLG_SHARE, t, ms, _("Recibir"), false);
		dialog_icon(IC_DOWNLOAD);
	} else {
		snprintf(t, sizeof t, _("«%s» solicita una app"), sp.who);
		snprintf(ms, sizeof ms, _("Solicita «%s» (%s). Si aceptas, se enviará por la red Wi-Fi."), sp.item, sz);
		dialog_open(DLG_SHARE, t, ms, _("Enviar"), false);
		dialog_icon(IC_DOWNLOAD);
	}
	char nb[96]; // (y en el panel de notificaciones, para saber luego qué se pidió)
	if (sp.kind == SP_PAIR)
		snprintf(nb, sizeof nb, _("Código %s"), sp.code);
	else if (sp.kind == SP_FILES)
		util_strlcpy(nb, sz, sizeof nb);
	else
		snprintf(nb, sizeof nb, _("Solicita «%s»"), sp.item);
	nt_post(NA_SHARE, -1, t, nb);
}

static void sh_kind_text(const ShareItem *it, char *out, size_t n)
{
	char sz[24];
	util_fmt_size(sz, sizeof sz, it->size);
	const char *st = NULL;
	switch (it->st) {
	case SHR_WAIT: st = _("Solicitud enviada. Pendiente de aceptación."); break;
	case SHR_PREP: st = _("Solicitud aceptada. La otra consola está preparando el instalador."); break;
	case SHR_DOWNLOADING: st = it->kind == SK_3DSX ? _("Recibiendo. Se guardará en /3ds.") : _("Recibiendo. Al terminar, podrás instalarla."); break;
	case SHR_ASK: st = _("Recibida. Elige si instalarla."); break;
	case SHR_INSTALLING: st = _("Instalando…"); break;
	case SHR_DONE: st = it->kind == SK_3DSX ? _("Recibida y guardada en /3ds.") : _("Instalada correctamente."); break;
	case SHR_INSTFAIL: st = _("Recibida, pero no se pudo instalar. El archivo está en /Downloads."); break;
	case SHR_KEPT: st = _("Recibida y guardada en /Downloads sin instalar."); break;
	case SHR_CANCELED: st = _("Recepción cancelada."); break;
	case SHR_NOTFOUND: st = _("La instalación terminó, pero la app no aparece en la consola con la versión enviada."); break;
	case SHR_REFUSED: st = _("La otra consola rechazó la solicitud."); break;
	case SHR_FAIL: st = _("No se pudo completar la solicitud."); break;
	}
	if (st)
		snprintf(out, n, "%s", st);
	else
		snprintf(out, n, "%s%s%s · %s%s", it->hidden ? _("No se comparte · ") : "", it->author, it->author[0] ? " · " : "", sh_kind_word(it), "");
	if (!st)
		snprintf(out + strlen(out), n - strlen(out), " · %s", sz);
}

// ---- abajo: piezas
// cuando no hay nada que enseñar: su baldosa (con un pequeño rebote), qué pasa y debajo, más
static void sh_empty(IconId ic, bool console, bool bad, const char *title, const char *text, float y)
{
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(SH.enter * 1.6f, 0, 1)), a = clampf(SH.enter * 2.5f, 0, 1);
	float s = 64 * (0.7f + 0.3f * k);
	if (console && !bad) { // buscando: un aro que se abre, como una onda
		float ph = g_a11y.reduce_motion ? 0.5f : fmodf(g_time * 0.6f, 1);
		draw_ring(BOT_W / 2, y + 32, 38 + ph * 14, 1.2f, col_alpha(T.text3, a * (1 - ph) * 0.6f));
		draw_ring(BOT_W / 2, y + 32, 40, 1, col_alpha(T.divider, a));
	}
	if (console)
		sh_console_tile(BOT_W / 2 - s / 2, y + 32 - s / 2, s, a);
	else {
		draw_tile_body(BOT_W / 2 - s / 2, y + 32 - s / 2, s, a);
		draw_icon(ic, BOT_W / 2, y + 32, s * 0.46f, col_alpha(T.text, a));
	}
	if (bad)
		sh_badge(BOT_W / 2 + s / 2 - 6, y + 32 + s / 2 - 6, 8, IC_INFO, T.danger, a);
	text_draw_center_clip(title, BOT_W / 2, y + 74, BOT_W - 40, 0.56f, col_alpha(T.text, a));
	if (text && *text)
		wrap_center(text, BOT_W / 2, y + 100, BOT_W - 50, TS_SUB, 3, col_alpha(T.text2, a));
}

// el resaltado de la fila elegida, que se desliza hasta ella (list: de qué lista es; otra, aparece sin deslizarse)
static void sh_hl(int list, float x, float y0, float ty, float w, float rh)
{
	if (SH.hl_for != list || g_a11y.reduce_motion)
		SH.hl_y = ty, SH.hl_for = list;
	SH.hl_y = approach(SH.hl_y, ty, 26);
	f_hl(x + 4, y0 + SH.hl_y + 2, w - 8, rh - 4, 9, U.buttons);
}

// cambiar de lista: las filas llegan desde el lado por el que se va
static void sh_go(int push)
{
	SH.enter = 0, SH.push = push, SH.hl_for = -1;
}

static void sh_open_peer(int pi)
{
	SH.level = 1, SH.tab = SHT_APPS, SH.cat_peer = pi, SH.seg1 = -1;
	SH.l[2].sel = 0, SH.l[2].off = SH.l[2].target = 0;
	SH.nsel = 0;
	share_open_catalog(pi);
	SH.rev = ~0u;
	sh_go(1);
}

static void sh_pair(int pi)
{
	char c[8];
	if (share_pair(pi, c, sizeof c))
		SH.pair_seen = 1, sh_go(1);
	else
		toast_icon(_("No se pudo conectar con esa consola"), IC_CLOSE, T.danger);
}

// el aviso del escudo: marcar o quitar una consola de las de confianza
static void sh_ask_trust(int pi)
{
	const SharePeer *p = sh_peer(pi);
	if (!p)
		return;
	char t[120];
	SH.trust_peer = pi, SH.trust_on = !p->trusted;
	if (SH.trust_on) {
		snprintf(t, sizeof t, _("¿Marcar «%s» como de confianza?"), sh_name(pi));
		dialog_open(DLG_SHTRUST, t, _("Las apps que solicite se enviarán sin pedir confirmación."), _("Marcar"), false);
	} else {
		snprintf(t, sizeof t, _("¿Quitar «%s» de las consolas de confianza?"), sh_name(pi));
		dialog_open(DLG_SHTRUST, t, _("Se te pedirá confirmación para cada app que solicite."), _("Quitar"), false);
	}
	dialog_icon(IC_SHIELD);
}

static void sh_menu(int kind, int i)
{
	SH.om = SH.om_just = true, SH.om_sel = 0, SH.om_kind = kind, SH.om_i = i;
}

// ---- Consolas
static void sh_consoles(void)
{
	const float RH = 36, X = 12, W = BOT_W - 24, CAP = 20, GAP = 10;
	static float ys[SHARE_PEERS];
	float y1 = SH.npaired ? CAP + SH.npaired * RH + GAP : 0; // dónde empieza «En tu Wi-Fi»
	for (int i = 0; i < SH.np; i++)
		ys[i] = i < SH.npaired ? CAP + i * RH : y1 + CAP + (i - SH.npaired) * RH;
	float end = SH.np ? ys[SH.np - 1] + RH : 0;
	List *l = &SH.l[0];
	list_update_v(l, SH.np, ys, RH, end + 50, 0);
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float k0 = f_stagger(SH.enter, 0), dx0 = SH.push * (1 - k0) * 28, y0 = VIEW_Y - l->off;
	if (!SH.np) {
		sh_empty(IC_3DS, true, false, _("Buscando consolas…"), _("Abre i3DS en la otra consola, en la misma Wi-Fi. Si no aparece, añádela por su IP con «+»."), VIEW_Y + 14);
		gfx_clip_off();
		return;
	}
	// las letras pequeñas y las tarjetas de cada grupo
	char cap[48];
	g_fa = k0;
	if (SH.npaired) {
		util_strlcpy(cap, _("Vinculadas"), sizeof cap);
		f_upper(cap);
		f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
		f_card(X + dx0, y0 + CAP, W, SH.npaired * RH, 14);
	}
	if (SH.np > SH.npaired) {
		g_fa = f_stagger(SH.enter, SH.npaired + 1);
		util_strlcpy(cap, _("En tu Wi-Fi"), sizeof cap);
		f_upper(cap);
		f_caps(cap, 24 + dx0, y0 + y1 + 4, BOT_W - 48);
		f_card(X + dx0, y0 + y1 + CAP, W, (SH.np - SH.npaired) * RH, 14);
	}
	g_fa = k0;
	sh_hl(0, X + dx0, y0, ys[l->sel], W, RH);
	g_fa = 1;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
	int open = -1, menu = -1, trust = -1, pair = -1;
	for (int i = 0; i < SH.np; i++) {
		float y = y0 + ys[i];
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		int pi = SH.order[i];
		const SharePeer *p = &SH.peers[pi];
		float ek = f_stagger(SH.enter, i + 1), x = X + SH.push * (1 - ek) * 28;
		g_fa = ek;
		bool selected = l->sel == i;
		if (i && i != SH.npaired)
			draw_rect(x + 42, y, W - 46, 1, FA(T.divider));
		if (inview && touch_in(X, y, W, RH) && !selected)
			f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
		float ix = x + 10;
		draw_tile_body(ix, y + 6, 24, g_fa);
		draw_icon(IC_3DS, ix + 12, y + 18, 12, FA(T.text));
		if (p->online)
			draw_circle(ix + 2, y + 28, 4.2f, FA(T.surface)), draw_circle(ix + 2, y + 28, 3, FA(T.ok));
		// a la derecha: en la elegida, el escudo y ⋮; en las demás, la hora de lo último (o «›»); sin vincular, «Vincular»
		char sub[160], when[24] = "";
		float rw = 12;
		const ShareHist *h = SH.has_last[pi] ? &SH.last[pi] : NULL;
		if (!p->paired) {
			const char *vl = _("Vincular");
			float pw = text_width(vl, TS_SUB) + 20, px = x + W - 10 - pw;
			bool pp = inview && touch_in(px, y + 8, pw, 20);
			draw_rrect(px, y + 8, pw, 20, 10, FA(pp ? col_lerp(T.fill, T.text3, 0.3f) : T.fill));
			text_draw_center(vl, px + pw / 2, y + 18 - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.on_fill));
			rw = pw + 18;
			if (inview && tap(px - 4, y, pw + 8, RH))
				pair = i;
			snprintf(sub, sizeof sub, "%s", _("Pulsa A para vincular"));
		} else {
			if (selected) {
				bool tp = inview && touch_in(x + W - 62, y, 26, RH), mp = inview && touch_in(x + W - 36, y, 36, RH);
				draw_circle(x + W - 49, y + RH / 2, 11, FA(p->trusted ? col_alpha(T.ok, tp ? 0.3f : 0.18f) : tp ? T.divider : T.surface2));
				draw_icon(IC_SHIELD, x + W - 49, y + RH / 2, 12, FA(p->trusted ? T.ok : T.text2));
				draw_circle(x + W - 23, y + RH / 2, 11, FA(mp ? T.divider : T.surface2));
				draw_icon(IC_DOTS, x + W - 23, y + RH / 2, 12, FA(T.text));
				rw = 66;
				if (inview && tap(x + W - 62, y, 26, RH))
					trust = i;
				else if (inview && tap(x + W - 36, y, 36, RH))
					menu = i;
			} else if (h) {
				sh_when_short(h->when, when, sizeof when);
				float ww = text_width(when, TS_SUB);
				text_draw_right(when, x + W - 12, y + 4, TS_SUB, FA(T.text3));
				if (p->trusted)
					draw_icon(IC_SHIELD, x + W - 18, y + 26, 10, FA(T.ok));
				rw = ww + 20;
			} else {
				draw_icon(IC_CHEV_RIGHT, x + W - 16, y + RH / 2, 10, FA(T.text3));
				if (p->trusted)
					draw_icon(IC_SHIELD, x + W - 34, y + RH / 2, 10, FA(T.ok));
				rw = p->trusted ? 44 : 28;
			}
			if (h) { // lo último que se pasó
				char t[96];
				sh_hist_title(h, t, sizeof t);
				if (!h->out && h->st == HS_RUN)
					snprintf(sub, sizeof sub, _("Recibiendo %s…"), t);
				else if (h->out)
					snprintf(sub, sizeof sub, _("Esta consola: %s · %s"), t, sh_hist_word(h));
				else
					snprintf(sub, sizeof sub, "%s · %s", t, sh_hist_word(h));
			} else
				snprintf(sub, sizeof sub, "%s%s", p->online ? _("Disponible") : _("No disponible ahora"), p->trusted ? _(" · De confianza") : "");
		}
		float tx = ix + 32, tw = x + W - tx - rw;
		g_clip_ell = !selected;
		text_draw_clip(sh_name(pi), tx, y + 3, tw, TS_BODY, FA(T.text));
		text_draw_clip(sub, tx, y + 19, tw, TS_SUB, FA(T.text3));
		g_clip_ell = false;
		if (trust < 0 && menu < 0 && pair < 0 && inview && tap(X, y, W, RH)) {
			if (selected)
				open = i;
			else
				l->sel = i;
		}
	}
	g_fa = f_stagger(SH.enter, SH.np + 1);
	// debajo, cómo añadir otra
	float hy = y0 + end + 10;
	wrap_center(_("¿No aparece alguna? Abre i3DS en ella o añádela por su IP con «+» (la encontrarás en su app Móvil y PC)."), BOT_W / 2, hy, 270, TS_SUB, 3, FA(T.text3));
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && !g_dialog.open && (g_kdown & KEY_A))
		open = l->sel;
	if ((g_kdown & KEY_Y) && SH.np)
		menu = l->sel;
	if (trust >= 0)
		l->sel = trust, sh_ask_trust(SH.order[trust]);
	else if (menu >= 0)
		l->sel = menu, sh_menu(0, menu);
	else if (pair >= 0)
		l->sel = pair, sh_pair(SH.order[pair]);
	else if (open >= 0 && open < SH.np) {
		int pi = SH.order[open];
		if (SH.peers[pi].paired)
			sh_open_peer(pi);
		else
			sh_pair(pi);
	}
}

// ---- las apps: las propias (mine) o las de la consola abierta
static void sh_apps(bool mine)
{
	const float RH = 36, X = 12, W = BOT_W - 24, CAP = 20;
	List *l = &SH.l[mine ? 1 : 2];
	static float ys[SHARE_ITEMS];
	for (int i = 0; i < SH.ni; i++)
		ys[i] = CAP + i * RH;
	list_update_v(l, SH.ni, ys, RH, CAP + SH.ni * RH + 8, 0);
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float k0 = f_stagger(SH.enter, 0), dx0 = SH.push * (1 - k0) * 28, y0 = VIEW_Y - l->off;
	if (!SH.ni) {
		if (mine)
			sh_empty(IC_GEM, false, false, _("Nada que compartir"), _("Aquí aparecen las apps homebrew instaladas en esta consola."), VIEW_Y + 14);
		else if (SH.loading)
			sh_empty(IC_3DS, true, false, _("Obteniendo su lista de apps…"), _("Espera un momento."), VIEW_Y + 14);
		else if (SH.failed)
			sh_empty(IC_3DS, true, true, _("No responde"), _("Comprueba que la otra consola tiene i3DS abierto y está en la misma Wi-Fi."), VIEW_Y + 14);
		else
			sh_empty(IC_GEM, false, false, _("Sin apps disponibles"), _("No tiene apps homebrew disponibles para compartir."), VIEW_Y + 14);
		gfx_clip_off();
		return;
	}
	char cap[128], c2[64];
	if (mine) {
		snprintf(cap, sizeof cap, SH.ni == 1 ? _("1 app") : _("%d apps"), SH.ni);
		if (SH.ni - SH.nshared) {
			snprintf(c2, sizeof c2, _("%d sin compartir"), SH.ni - SH.nshared);
			snprintf(cap + strlen(cap), sizeof cap - strlen(cap), " · %s", c2);
		}
	} else {
		snprintf(c2, sizeof c2, SH.ni == 1 ? _("1 app disponible para solicitar") : _("%d apps disponibles para solicitar"), SH.ni);
		snprintf(cap, sizeof cap, "%s · %s", sh_name(SH.cat_peer), c2);
	}
	f_upper(cap);
	g_fa = k0;
	f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
	f_card(X + dx0, y0 + CAP, W, SH.ni * RH, 14);
	sh_hl(mine ? 1 : 2, X + dx0, y0, ys[l->sel], W, RH);
	g_fa = 1;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
	int open = -1, menu = -1, vis = 0;
	for (int i = 0; i < SH.ni; i++) {
		float y = y0 + ys[i];
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const ShareItem *it = &SH.items[i];
		float ek = f_stagger(SH.enter, ++vis), x = X + SH.push * (1 - ek) * 28;
		g_fa = ek;
		bool selected = l->sel == i, dim = mine && it->hidden;
		if (i)
			draw_rect(x + 42, y, W - 46, 1, FA(T.divider));
		if (inview && touch_in(X, y, W, RH) && !selected)
			f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
		ui_tile(it->has_icon ? &SH.tex[i] : NULL, IC_GEM, x + 10, y + 6, 24, g_fa * (dim ? 0.45f : 1));
		char sub[200];
		sh_kind_text(it, sub, sizeof sub);
		u32 sc = T.text3;
		if (!mine && (it->st == SHR_DONE))
			sc = T.ok;
		else if (!mine && (it->st == SHR_REFUSED || it->st == SHR_FAIL || it->st == SHR_INSTFAIL || it->st == SHR_NOTFOUND))
			sc = T.danger;
		bool mp = inview && touch_in(x + W - 36, y, 36, RH);
		float tx = x + 42, tw = x + W - tx - (selected ? 40 : 12);
		g_clip_ell = !selected;
		text_draw_clip(it->name, tx, y + 3, tw, TS_BODY, FA(dim ? T.text2 : T.text));
		text_draw_clip(sub, tx, y + 19, tw, TS_SUB, FA(sc));
		g_clip_ell = false;
		if (selected) { // ⋮ en la elegida (lo mismo que Y)
			draw_circle(x + W - 23, y + RH / 2, 11, FA(mp ? T.divider : T.surface2));
			draw_icon(IC_DOTS, x + W - 23, y + RH / 2, 12, FA(T.text));
			if (inview && tap(x + W - 36, y, 36, RH))
				menu = i;
		}
		if (menu != i && inview && tap(X, y, selected ? W - 36 : W, RH)) {
			if (selected)
				open = i;
			else
				l->sel = i;
		}
	}
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && !g_dialog.open && (g_kdown & KEY_A))
		open = l->sel;
	if ((g_kdown & KEY_Y) && SH.ni)
		menu = l->sel;
	if (menu >= 0)
		l->sel = menu, sh_menu(1, menu);
	else if (open >= 0 && open < SH.ni) {
		if (mine)
			share_hide(SH.items[open].path, !SH.items[open].hidden);
		else {
			share_request(SH.cat_peer, SH.items[open].id);
			toast_icon(_("Solicitud enviada. La otra consola debe aceptarla."), IC_SEND, T.accent);
		}
	}
}

// ---- Archivos: un explorador sencillo de la SD para elegir qué enviar
static bool sh_fe_cb(const FsxEntry *e, void *u)
{
	(void)u;
	if (SH.nfe >= SH_FE)
		return false;
	SH.fe[SH.nfe++] = *e;
	return true;
}

static int sh_fe_cmp(const void *a, const void *b)
{
	const FsxEntry *x = a, *y = b;
	if (x->dir != y->dir)
		return x->dir ? -1 : 1;
	return strcasecmp(x->name, y->name);
}

static void sh_fload(const char *dir, const char *select)
{
	if (!SH.fe && !(SH.fe = malloc(sizeof(FsxEntry) * SH_FE)))
		return;
	util_strlcpy(SH.dir, dir, sizeof SH.dir);
	SH.nfe = 0;
	SH.fe_err = fsx_list(dir, false, sh_fe_cb, NULL) < 0;
	qsort(SH.fe, SH.nfe, sizeof *SH.fe, sh_fe_cmp);
	SH.fl.sel = 0, SH.fl.off = SH.fl.target = 0;
	for (int i = 0; select && i < SH.nfe; i++)
		if (!strcmp(SH.fe[i].name, select))
			SH.fl.sel = i, SH.fl.off = SH.fl.target = fmaxf(0, 20 + i * 36 - VIEW_H / 2);
	SH.fe_ok = true;
}

static void sh_fpath(int i, char *out, size_t n)
{
	if (snprintf(out, n, "%s%s%s", SH.dir, strcmp(SH.dir, "/") ? "/" : "", SH.fe[i].name) >= (int)n)
		out[0] = 0; // (demasiado larga: no se puede elegir)
}

static int sh_sel_find(const char *path)
{
	for (int i = 0; i < SH.nsel; i++)
		if (!strcmp(SH.sel[i], path))
			return i;
	return -1;
}

// lo que ocupa una carpeta (sin pasar de unas cuantas: si no, se dice «+»)
static u64 g_dsz;
static int g_dsz_n;
static bool sh_dsz_cb(const FsxEntry *e, void *u)
{
	const char *dir = u;
	if (++g_dsz_n > 1500)
		return false;
	if (e->dir) {
		char p[300];
		if (snprintf(p, sizeof p, "%s/%s", dir, e->name) < (int)sizeof p)
			fsx_list(p, false, sh_dsz_cb, p);
	} else
		g_dsz += e->size;
	return g_dsz_n <= 1500;
}

static void sh_sel_toggle(int i)
{
	char p[256];
	sh_fpath(i, p, sizeof p);
	if (!p[0])
		return;
	int k = sh_sel_find(p);
	if (k >= 0) {
		for (int j = k; j < SH.nsel - 1; j++) {
			memcpy(SH.sel[j], SH.sel[j + 1], sizeof SH.sel[0]);
			SH.selsz[j] = SH.selsz[j + 1], SH.seldir[j] = SH.seldir[j + 1], SH.selcap[j] = SH.selcap[j + 1];
		}
		SH.nsel--;
		return;
	}
	if (!SH.sel && !(SH.sel = malloc(SH_SEL * sizeof *SH.sel)))
		return;
	if (SH.nsel >= SH_SEL) {
		char m[96];
		snprintf(m, sizeof m, _("Puedes elegir hasta %d"), SH_SEL);
		toast_icon(m, IC_INFO, T.text2);
		return;
	}
	util_strlcpy(SH.sel[SH.nsel], p, sizeof SH.sel[0]);
	SH.seldir[SH.nsel] = SH.fe[i].dir;
	SH.selcap[SH.nsel] = false;
	if (SH.fe[i].dir) {
		g_dsz = 0, g_dsz_n = 0;
		fsx_list(p, false, sh_dsz_cb, p);
		SH.selsz[SH.nsel] = g_dsz;
		SH.selcap[SH.nsel] = g_dsz_n > 1500;
	} else
		SH.selsz[SH.nsel] = SH.fe[i].size;
	SH.nsel++;
}

static void sh_send_sel(void)
{
	const char *pp[SH_SEL];
	for (int i = 0; i < SH.nsel; i++)
		pp[i] = SH.sel[i];
	if (share_send_files(SH.cat_peer, pp, SH.nsel)) {
		char m[120];
		snprintf(m, sizeof m, _("Enviando a %s"), sh_name(SH.cat_peer));
		toast_icon(m, IC_SEND, T.accent);
		SH.nsel = 0;
	} else
		toast_icon(_("Ya se está enviando algo. Espera a que termine."), IC_CLOSE, T.danger);
}

static void sh_files_up(void)
{
	char d[256], nm[256];
	util_strlcpy(d, SH.dir, sizeof d);
	char *b = strrchr(d, '/');
	util_strlcpy(nm, b ? b + 1 : "", sizeof nm);
	if (b && b != d)
		*b = 0;
	else
		util_strlcpy(d, "/", sizeof d);
	sh_fload(d, nm);
	sh_go(-1);
}

static void sh_files(void)
{
	if (!SH.fe_ok)
		sh_fload(SH.dir, NULL);
	const float RH = 36, X = 12, W = BOT_W - 24, CAP = 20;
	List *l = &SH.fl;
	static float ys[SH_FE];
	for (int i = 0; i < SH.nfe; i++)
		ys[i] = CAP + i * RH;
	ShareXfer sx;
	share_send_state(&sx);
	bool sending = sx.st == SF_PREP || sx.st == SF_WAIT || sx.st == SF_RUN, bar = SH.nsel || sending;
	g_list_bar = bar ? 44 : 0;
	list_update_v(l, SH.nfe, ys, RH, CAP + SH.nfe * RH + 8, 0);
	g_list_bar = 0;
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float k0 = f_stagger(SH.enter, 0), dx0 = SH.push * (1 - k0) * 28, y0 = VIEW_Y - l->off;
	// dónde está: «Tu SD · Elige qué enviar a…» en la raíz; dentro, «Tu SD › Música › …»
	char cap[300];
	if (!strcmp(SH.dir, "/"))
		snprintf(cap, sizeof cap, _("Tu SD · Elige qué enviar a %s"), sh_name(SH.cat_peer));
	else {
		snprintf(cap, sizeof cap, "%s", _("Tu SD"));
		for (const char *p = SH.dir; *p && strlen(cap) < sizeof cap - 8; p++)
			if (*p == '/')
				util_strlcpy(cap + strlen(cap), " › ", sizeof cap - strlen(cap));
			else
				cap[strlen(cap) + 1] = 0, cap[strlen(cap)] = *p;
	}
	f_upper(cap);
	g_fa = k0;
	f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
	g_fa = 1;
	if (!SH.nfe) {
		sh_empty(IC_FOLDER, false, SH.fe_err, SH.fe_err ? _("No se pudo abrir la carpeta") : _("Carpeta vacía"), NULL, VIEW_Y + 20);
	} else {
		g_fa = k0;
		f_card(X + dx0, y0 + CAP, W, SH.nfe * RH, 14);
		sh_hl(3, X + dx0, y0, ys[l->sel], W, RH);
		g_fa = 1;
	}
	float pill_y = VIEW_Y + VIEW_H - 8 - 30;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open && !(bar && g_touch.sy >= pill_y - 4);
	int open = -1, tog = -1, vis = 0;
	for (int i = 0; i < SH.nfe; i++) {
		float y = y0 + ys[i];
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const FsxEntry *e = &SH.fe[i];
		float ek = f_stagger(SH.enter, ++vis), x = X + SH.push * (1 - ek) * 28;
		g_fa = ek;
		bool selected = l->sel == i;
		char p[256];
		sh_fpath(i, p, sizeof p);
		bool on = sh_sel_find(p) >= 0;
		if (i)
			draw_rect(x + 64, y, W - 68, 1, FA(T.divider));
		if (inview && touch_in(X, y, W, RH) && !selected)
			f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
		f_check(x + 18, y + RH / 2, on);
		IconId ic;
		u32 col;
		bool tt = F.titles;
		F.titles = false;
		f_kind(f_fake(e->name, e->dir), &ic, &col);
		F.titles = tt;
		f_kicon(ic, col, x + 32, y + 6, 24, 6);
		char sb[48];
		if (e->dir)
			util_strlcpy(sb, _("Carpeta"), sizeof sb);
		else
			util_fmt_size(sb, sizeof sb, e->size);
		float tx = x + 64, tw = x + W - tx - (e->dir ? 28 : 12);
		g_clip_ell = !selected;
		text_draw_clip(e->name, tx, y + 3, tw, TS_BODY, FA(T.text));
		text_draw_clip(sb, tx, y + 19, tw, TS_SUB, FA(T.text3));
		g_clip_ell = false;
		if (e->dir)
			draw_icon(IC_CHEV_RIGHT, x + W - 16, y + RH / 2, 10, FA(T.text3));
		if (inview && tap(X, y, 30, RH)) // la casilla: elegir (también una carpeta)
			tog = i;
		else if (inview && tap(X + 30, y, W - 30, RH)) {
			l->sel = i;
			if (e->dir)
				open = i;
			else
				tog = i;
		}
	}
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && !g_dialog.open && SH.nfe && (g_kdown & KEY_A)) {
		if (SH.fe[l->sel].dir)
			open = l->sel;
		else
			tog = l->sel;
	}
	if ((g_kdown & KEY_Y) && SH.nfe)
		tog = l->sel;
	if (tog >= 0)
		sh_sel_toggle(tog);
	else if (open >= 0) {
		char p[256];
		sh_fpath(open, p, sizeof p);
		sh_fload(p, NULL);
		sh_go(1);
	}
	// abajo, flotando: «Enviar 3 · 1,7 GB» (o, enviando, para cancelar)
	SH.pill = bar ? (g_a11y.reduce_motion ? 1 : approach(SH.pill, 1, 9)) : 0;
	if (!bar)
		return;
	char lab[96], sz[24];
	u64 tot = 0;
	for (int i = 0; i < SH.nsel; i++)
		tot += SH.selsz[i];
	util_fmt_size(sz, sizeof sz, tot);
	if (sending && !SH.nsel)
		util_strlcpy(lab, _("Cancelar envío"), sizeof lab);
	else
		snprintf(lab, sizeof lab, _("Enviar %d · %s"), SH.nsel, sz);
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(SH.pill), a = ease_out_cubic(SH.pill);
	float pw = text_width(lab, TS_BODY) + 44, px = BOT_W / 2 - pw / 2, py = pill_y + (1 - k) * 40;
	bool pr = touch_in(px, py, pw, 30);
	draw_shadow(px, py + 3, pw, 30, 15, col_alpha(T.shadow, a));
	draw_button_body(px, py, pw, 30, 15, col_alpha(T.fill, a), pr, a);
	draw_icon(sending && !SH.nsel ? IC_CLOSE : IC_SEND, px + 18, py + 15 + (pr ? 1 : 0), 11, col_alpha(T.on_fill, a));
	text_draw(lab, px + 30, py + 15 + (pr ? 1 : 0) - text_lineh(TS_BODY) / 2, TS_BODY, col_alpha(T.on_fill, a));
	if ((!g_dialog.open && tap(px, py, pw, 30)) || (g_kdown & KEY_X)) {
		if (SH.nsel)
			sh_send_sel();
		else
			share_send_cancel();
	}
}

// ---------------------------------------------------------------- Conectar: abrir otra 3DS
// La tarjeta SD de otra consola con i3DS en la misma Wi-Fi, desde Conectar (el botón con el logo):
// se elige en la lista de su Wi-Fi (o se escanea su código QR, que no pide PIN), se entra con su PIN y
// se ve su SD como en Archivos. Lo elegido se trae a /i3DS/Recibidos; con «Enviar aquí», lo de esta SD
// va a la carpeta suya que se está viendo. Cada pantalla entra deslizándose y con un fundido.
enum { OXS_PICK, OXS_PIN, OXS_JOIN, OXS_SD, OXS_PUSH, OXS_LOST };
#define OX_LS  600 /* lo que se enseña de una carpeta */
#define OX_SEL 64  /* lo que se elige de una vez */
static struct {
	bool open;
	int scr;
	float enter;  // la entrada de la pantalla (0 → 1)
	int push;     // por qué lado llega: 1 desde la derecha (entrar), -1 desde la izquierda (volver)
	u32 top_key;  // arriba: cambia lo que se enseña → entra deslizándose
	float top_k;
	SharePeer peers[SHARE_PEERS];
	int np, av[SHARE_PEERS], na;
	u32 prev;
	List pl, fl, ll;
	u32 ip;
	int port;
	char id[17], name[48];
	char pin[5];
	int pin_err;   // 1 PIN equivocado, 2 demasiados intentos
	float shake;   // las cajitas del PIN, al fallar
	int kf;        // la tecla del teclado con la cruceta
	float kp[12];  // lo pulsado, que se apaga poco a poco
	int lst;       // el estado de la conexión que se vio
	FsxEntry *re;  // su carpeta
	int nre;
	char rpath[256];
	bool rload, rfail;
	u32 rrev;
	char (*sel)[256]; // lo elegido suyo (con su ruta: se mantiene al cambiar de carpeta)
	bool seldir[OX_SEL];
	u64 selsz[OX_SEL];
	int nsel;
	FsxEntry *le;  // (enviando) una carpeta de aquí
	int nle;
	char ldir[256];
	bool lerr, lok;
	char (*lsel)[256];
	bool lseldir[OX_SEL];
	u64 lselsz[OX_SEL];
	int nlsel;
	float pill;
	int xst;       // lo que se trae o se envía, como se vio
	bool xpush;
} OX;

static bool ox_is_open(void) { return OX.open; }

static void ox_go(int scr, int push)
{
	OX.scr = scr, OX.enter = 0, OX.push = push;
}

static void ox_open(void)
{
	if (!OX.sel)
		OX.sel = malloc(OX_SEL * sizeof *OX.sel);
	if (!OX.lsel)
		OX.lsel = malloc(OX_SEL * sizeof *OX.lsel);
	if (!OX.re)
		OX.re = malloc(OX_LS * sizeof *OX.re);
	if (!OX.le)
		OX.le = malloc(OX_LS * sizeof *OX.le);
	if (!OX.sel || !OX.lsel || !OX.re || !OX.le)
		return;
	OX.open = true;
	OX.prev = ~0u;
	OX.lst = ot_state();
	if (OX.lst == OTC_OK) // (seguía dentro de su SD)
		ox_go(OXS_SD, 1);
	else {
		OX.pl.sel = 0, OX.pl.off = OX.pl.target = 0;
		ox_go(OXS_PICK, 1);
		share_discover();
	}
}

static void ox_close(void)
{
	OX.open = false;
	g_kdown = 0;
}

static void ox_peers(void)
{
	if (share_rev() == OX.prev)
		return;
	OX.prev = share_rev();
	OX.np = share_peers(OX.peers, SHARE_PEERS);
	OX.na = 0;
	for (int i = 0; i < OX.np; i++)
		if (OX.peers[i].online && OX.peers[i].ip)
			OX.av[OX.na++] = i;
}

static void ox_ip_text(u32 ip, char *out, size_t n)
{
	struct in_addr ia = {ip};
	util_strlcpy(out, inet_ntoa(ia), n);
}

static void ox_join(const char *pin, const char *key)
{
	OX.lst = OTC_JOIN;
	ot_connect(OX.ip, OX.port, OX.id, OX.name, pin, key);
	ox_go(OXS_JOIN, 1);
}

static void ox_pick(int pi)
{
	const SharePeer *p = &OX.peers[pi];
	OX.ip = p->ip, OX.port = p->port;
	util_strlcpy(OX.id, p->id, sizeof OX.id);
	util_strlcpy(OX.name, p->name, sizeof OX.name);
	OX.nsel = OX.nlsel = 0;
	util_strlcpy(OX.rpath, "/", sizeof OX.rpath);
	if (ot_has_session(OX.id)) // (ya entró otra vez: sin PIN)
		ox_join(NULL, NULL);
	else {
		OX.pin[0] = 0, OX.pin_err = 0, OX.kf = 0;
		ox_go(OXS_PIN, 1);
	}
}

// el código de Conectar de la otra: «http://IP[:puerto]/#k=CLAVE». Con él se entra sin PIN
static void ox_qr_read(const char *t)
{
	const char *h = strstr(t, "://");
	h = h ? h + 3 : t;
	char host[64], key[40] = "";
	snprintf(host, sizeof host, "%.*s", (int)strcspn(h, ":/#?"), h);
	int port = 80;
	if (h[strlen(host)] == ':')
		port = atoi(h + strlen(host) + 1);
	const char *k = strstr(t, "#k=");
	if (k) {
		k += 3;
		size_t l = 0;
		while (l < sizeof key - 1 && isalnum((unsigned char)k[l]))
			key[l] = k[l], l++;
		key[l] = 0;
	}
	struct in_addr ia;
	if (!key[0] || !inet_aton(host, &ia) || port <= 0 || port > 65535) {
		toast_icon(_("Ese código no es de i3DS"), IC_CLOSE, T.danger);
		QRS.st = 0; // (sigue buscando)
		return;
	}
	OX.ip = ia.s_addr, OX.port = port;
	OX.id[0] = 0;
	util_strlcpy(OX.name, host, sizeof OX.name);
	ox_peers();
	for (int i = 0; i < OX.np; i++) // (si está en la lista: con su nombre)
		if (OX.peers[i].ip == OX.ip) {
			util_strlcpy(OX.id, OX.peers[i].id, sizeof OX.id);
			util_strlcpy(OX.name, OX.peers[i].name, sizeof OX.name);
		}
	OX.nsel = OX.nlsel = 0;
	util_strlcpy(OX.rpath, "/", sizeof OX.rpath);
	qrs_close();
	ox_join(NULL, key);
}

static void ox_qr_open(void)
{
	QRS.inner = false; // (la cámara de fuera)
	qrs_open();
	QRS.ox = QRS.open;
	OX.enter = 0;
}

// ---- arriba
static float ox_top_in(u32 key, float *ox)
{
	if (key != OX.top_key)
		OX.top_key = key, OX.top_k = 0;
	OX.top_k = g_a11y.reduce_motion ? 1 : approach(OX.top_k, 1, 10);
	float k = ease_out_cubic(OX.top_k);
	*ox = (1 - k) * 12;
	return 0.25f + 0.75f * k;
}

// la cabecera de arriba: el dibujo (iw de ancho, ih de alto) y, a su lado, qué es, el título y una línea,
// todo centrado a lo ancho y a lo alto entre la barra de estado y bot. ew/eh: lo que va debajo del texto
typedef struct {
	float ix, iy, tx, y, w;
} OxH;
static OxH ox_head(float iw, float ih, const char *caps, const char *title, const char *text, u32 tcol, float ew, float eh, float maxw, float bot, float ox, float a)
{
	const float TT = 0.82f;
	char c[128];
	util_strlcpy(c, caps, sizeof c);
	f_upper(c);
	int nl = text && *text ? text_wrap_lines(text, maxw, TS_SUB, 3, 0, 0, 0, false) : 0;
	float w = fmaxf(text_width(c, TS_CAPS), fminf(text_width(title, TT), maxw));
	if (nl)
		w = fmaxf(w, nl > 1 ? maxw : fminf(text_width(text, TS_SUB), maxw));
	w = fmaxf(w, ew);
	float th = 13 + text_lineh(TT) + 4 + (nl ? nl * text_lineh(TS_SUB) : 0) + (eh > 0 ? 8 + eh : 0);
	float bh = fmaxf(ih, th), top = BODY_Y + 2, y0 = top + (bot - top - bh) / 2, x0 = (TOP_W - (iw + 20 + w)) / 2;
	OxH h = {x0, y0 + (bh - ih) / 2, x0 + iw + 20 + ox, 0, w};
	float y = y0 + (bh - th) / 2;
	text_draw_clip(c, h.tx, y, w, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(title, h.tx, y, w, TT, col_alpha(T.text, a));
	y += text_lineh(TT) + 4;
	if (nl)
		text_wrap_lines(text, maxw, TS_SUB, 3, h.tx, y, col_alpha(tcol, a), true), y += nl * text_lineh(TS_SUB);
	h.y = y + 8;
	return h;
}

// unas baldosas, una encima de otra (lo elegido); la de delante, la del primero
#define OX_STK 28
static void ox_stack(float x, float y, float S, const char *first, bool dir, int count, float a)
{
	int nb = count > 2 ? 2 : count - 1;
	for (int j = nb; j >= 1; j--)
		draw_tile_body(x + j * OX_STK / 2, y - j * 4, S, a);
	sh_kind_tile(first, dir, x, y, S, a);
}

// una pastilla pequeña (las de «Misma Wi-Fi», «Conectada»…), seguidas: devuelve el ancho de todas
static float ox_chips(float x, float y, const char *const *t, const IconId *ic, const u32 *fg, const u32 *bg, int n, bool draw, float a)
{
	float w = 0;
	for (int i = 0; i < n; i++)
		w += ui_chip(x + w, y, t[i], ic[i], true, fg[i], bg[i], draw, a) + (i + 1 < n ? 6 : 0);
	return w;
}

static void ox_cols(float y, const char *k0, const char *v0, const char *k1, const char *v1, float a)
{
	char K[2][64];
	util_strlcpy(K[0], k0, sizeof K[0]);
	util_strlcpy(K[1], k1, sizeof K[1]);
	f_upper(K[0]), f_upper(K[1]);
	const char *k[2] = {K[0], K[1]}, *v[2] = {v0, v1};
	u32 c[2] = {T.text, T.text};
	f_top_cols(y, k, v, c, 2, a);
}

static void ox_top(void)
{
	OtXfer x;
	ot_xfer(&x);
	bool run = x.st == OTX_PREP || x.st == OTX_RUN;
	float ox, a;
	char cap[96], t[96], ln[200];
	if (OX.scr == OXS_PICK) { // qué es: abrir la SD de otra consola
		a = ox_top_in(1, &ox);
		const char *ct[2] = {_("Misma Wi-Fi"), _("i3DS abierto")};
		IconId ci[2] = {IC_WIFI, IC_3DS};
		u32 cf[2] = {T.text2, T.text2}, cb[2] = {0, 0};
		float cw = ox_chips(0, 0, ct, ci, cf, cb, 2, false, a);
		OxH h = ox_head(124, 124, _("Otra 3DS"), _("Accede a su tarjeta SD"), _("En la otra consola, abre Móvil y PC y escanea su código, o selecciónala abajo."), T.text2, cw, 20, 196, 192, ox, a);
		sh_console_tile(h.ix, h.iy, 124, a);
		ox_chips(h.tx, h.y, ct, ci, cf, cb, 2, true, a);
	} else if (OX.scr == OXS_PIN) { // las cuatro cajitas del PIN
		a = ox_top_in(2, &ox);
		snprintf(cap, sizeof cap, _("Acceder a %s"), OX.name);
		const float BW = 42, BH = 50, G = 8, ew = 4 * BW + 3 * G;
		bool bad = OX.pin_err == 1 && !OX.pin[0];
		OxH h = ox_head(124, 124, cap, _("Escribe su PIN"), NULL, T.text2, ew, BH + (OX.pin_err ? 18 : 0), 200, 192, ox, a);
		sh_console_tile(h.ix, h.iy, 124, a);
		OX.shake = approach(OX.shake, 0, 6);
		float sx = g_a11y.reduce_motion ? 0 : sinf(OX.shake * 30) * 8 * OX.shake;
		int n = (int)strlen(OX.pin);
		for (int i = 0; i < 4; i++) {
			float bx = h.tx + sx + i * (BW + G);
			bool cur = i == n;
			draw_shadow(bx, h.y + 3, BW, BH, 12, col_alpha(T.shadow, a * 0.7f));
			draw_surface(bx, h.y, BW, BH, 12, a);
			if (bad)
				draw_rrect_outline(bx, h.y, BW, BH, 12, 1.5f, col_alpha(T.danger, a));
			else if (cur) { // donde va la siguiente: con el contorno y el cursor que parpadea
				draw_rrect_outline(bx, h.y, BW, BH, 12, 2, col_alpha(T.text, a));
				if (g_a11y.reduce_motion || fmodf(g_time, 1) < 0.6f)
					draw_rect(bx + BW / 2 - 1, h.y + 14, 2, BH - 28, col_alpha(T.text, a));
			}
			if (i < n)
				draw_circle(bx + BW / 2, h.y + BH / 2, 5, col_alpha(T.text, a));
		}
		if (OX.pin_err)
			text_draw_clip(OX.pin_err == 2 ? _("Demasiados intentos. Espera un momento e inténtalo de nuevo.") : _("El PIN no es correcto"), h.tx, h.y + BH + 6, ew + 40, TS_SUB, col_alpha(T.danger, a));
	} else if (OX.scr == OXS_JOIN) { // entrando: su consola con la ruedita
		a = ox_top_in(3, &ox);
		OxH h = ox_head(124, 124, _("Accediendo"), OX.name, _("Abriendo su tarjeta SD…"), T.text2, 0, 0, 196, 192, ox, a);
		sh_console_tile(h.ix, h.iy, 124, a);
		float bx = h.ix + 124 - 8, by = h.iy + 124 - 8;
		draw_circle(bx, by, 13, col_alpha(T.bg, a));
		draw_circle(bx, by, 11, col_alpha(T.surface, a));
		un_spinner(bx, by, 7, T.text2, a);
	} else if (OX.scr == OXS_LOST) {
		a = ox_top_in(4, &ox);
		OxH h = ox_head(124, 124, _("Sin conexión"), OX.name, NULL, T.text2, 0, 0, 196, 192, ox, a);
		sh_console_tile(h.ix, h.iy, 124, a);
		sh_badge(h.ix + 124 - 10, h.iy + 124 - 10, 10, IC_INFO, T.danger, a);
	} else if (run) { // trayendo o enviando: lo que va y la barra
		bool out = x.push;
		a = ox_top_in(out ? 5 : 6, &ox);
		snprintf(cap, sizeof cap, out ? _("Enviando a %s") : _("Copiando desde %s"), OX.name);
		if (x.count == 1)
			util_strlcpy(t, x.first, sizeof t);
		else
			snprintf(t, sizeof t, _("%d elementos"), x.count);
		const float S = 104;
		OxH h = ox_head(S + OX_STK, S, cap, t, out ? _("Puedes seguir usando la consola.") : _("Puedes seguir explorando su tarjeta SD mientras tanto."), T.text2, 0, 36, 196, 192, ox, a);
		ox_stack(h.ix, h.iy, S, x.first, false, x.count, a);
		float w = fmaxf(h.w, 200), cy = h.y;
		draw_shadow(h.tx, cy + 3, w, 36, 14, col_alpha(T.shadow, a));
		draw_surface(h.tx, cy, w, 36, 14, a);
		float f = x.total ? (float)((double)x.done / x.total) : 0;
		draw_metal_bar(h.tx + 14, cy + 9, w - 28, 6, clampf(x.st == OTX_RUN ? f : 0, 0, 1), a);
		char dn[24], sz[24], right[64] = "";
		if (x.st == OTX_RUN) {
			util_fmt_size(dn, sizeof dn, x.done);
			util_fmt_size(sz, sizeof sz, x.total);
			snprintf(right, sizeof right, _("%s de %s"), dn, sz);
		}
		float rw = right[0] ? text_width(right, TS_SUB) + 10 : 0;
		text_draw_clip(x.st == OTX_RUN ? x.name : _("Preparando la lista…"), h.tx + 14, cy + 19, w - 28 - rw, TS_SUB, col_alpha(T.text2, a));
		if (rw)
			text_draw_right(right, h.tx + w - 14, cy + 19, TS_SUB, col_alpha(T.text2, a));
	} else if ((OX.scr == OXS_SD && OX.nsel) || (OX.scr == OXS_PUSH && OX.nlsel)) { // lo elegido
		bool out = OX.scr == OXS_PUSH;
		int n = out ? OX.nlsel : OX.nsel;
		a = ox_top_in(out ? 7 : 8, &ox);
		u64 tot = 0;
		bool unk = false;
		for (int i = 0; i < n; i++)
			tot += out ? OX.lselsz[i] : OX.selsz[i], unk |= !out && OX.seldir[i];
		char sz[24];
		util_fmt_size(sz, sizeof sz, tot);
		snprintf(cap, sizeof cap, out ? _("Para %s") : _("De %s"), OX.name);
		snprintf(t, sizeof t, n == 1 ? _("1 elegido") : _("%d elegidos"), n);
		snprintf(ln, sizeof ln, _("%s en total"), sz);
		const float S = 104;
		const char *first = out ? OX.lsel[0] : OX.sel[0];
		const char *b = strrchr(first, '/');
		OxH h = ox_head(S + OX_STK, S, cap, t, unk ? NULL : ln, T.text2, 0, 0, 196, 146, ox, a);
		ox_stack(h.ix, h.iy, S, b ? b + 1 : first, out ? OX.lseldir[0] : OX.seldir[0], n, a);
		char v0[160], v1[32];
		u64 fr = 0, tt = 0;
		if (out) {
			const char *fd = strrchr(OX.rpath, '/');
			if (!strcmp(OX.rpath, "/"))
				util_strlcpy(v0, _("Su SD"), sizeof v0);
			else
				snprintf(v0, sizeof v0, _("Su carpeta %s"), fd ? fd + 1 : OX.rpath);
			bool has = ot_space(&fr, &tt);
			util_fmt_size(v1, sizeof v1, fr);
			ox_cols(150, _("Se guarda en"), v0, _("Su espacio libre"), has ? v1 : "…", a);
		} else {
			util_strlcpy(v0, OT_RECV_DIR, sizeof v0);
			if (!sd_space(&fr, &tt))
				fr = 0;
			util_fmt_size(v1, sizeof v1, fr);
			ox_cols(150, _("Se guarda en"), v0, _("Tu espacio libre"), v1, a);
		}
	} else { // dentro de su SD, sin nada elegido
		a = ox_top_in(9, &ox);
		char ip[20];
		ox_ip_text(OX.ip, ip, sizeof ip);
		const char *ct[2] = {_("Conectada"), ip};
		IconId ci[2] = {IC_WIFI, IC_GLOBE};
		u32 cf[2] = {T.ok, T.text2}, cb[2] = {col_alpha(T.ok, 0.16f), 0};
		float cw = ox_chips(0, 0, ct, ci, cf, cb, 2, false, a);
		OxH h = ox_head(96, 96, _("Conectada por Wi-Fi"), OX.name, _("Estás viendo su tarjeta SD. Copia a esta consola lo que elijas o envía tus archivos con «Enviar aquí»."), T.text2, cw, 20, 240, 146, ox, a);
		sh_console_tile(h.ix, h.iy, 96, a);
		ox_chips(h.tx, h.y, ct, ci, cf, cb, 2, true, a);
		u64 fr, tt;
		char v0[96], f[24], tz[24], v1[96];
		if (ot_space(&fr, &tt)) {
			util_fmt_size(f, sizeof f, fr);
			util_fmt_size(tz, sizeof tz, tt);
			snprintf(v0, sizeof v0, _("%s libres de %s"), f, tz);
		} else
			util_strlcpy(v0, "…", sizeof v0);
		snprintf(v1, sizeof v1, _("Destino: %s"), OT_RECV_DIR);
		ox_cols(150, _("Su SD"), v0, _("Copiando a esta consola"), v1, a);
	}
	sh_me_bar(a);
}

// ---- abajo
// la cabecera «‹ Título» de cada pantalla; tocándola o con B, atrás
static bool ox_header(const char *title, float maxw)
{
	tab_header_w(title, true, maxw);
	return (g_kdown & KEY_B) && !g_dialog.open;
}

// lo que va saliendo de una lista: cada fila llega desde el lado de la pantalla, con un fundido
static float ox_row_in(int i, float *dx)
{
	float k = f_stagger(OX.enter, i);
	*dx = OX.push * (1 - k) * 28;
	return k;
}

static void ox_wait(const char *title, const char *text, bool bad, bool spin)
{
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(OX.enter * 1.6f, 0, 1)), a = clampf(OX.enter * 2.5f, 0, 1);
	float s = 64 * (0.7f + 0.3f * k), cy = VIEW_Y + 46;
	if (spin && !bad) { // buscando: un aro que se abre, como una onda
		float ph = g_a11y.reduce_motion ? 0.5f : fmodf(g_time * 0.6f, 1);
		draw_ring(BOT_W / 2, cy, 38 + ph * 14, 1.2f, col_alpha(T.text3, a * (1 - ph) * 0.6f));
		draw_ring(BOT_W / 2, cy, 40, 1, col_alpha(T.divider, a));
	}
	sh_console_tile(BOT_W / 2 - s / 2, cy - s / 2, s, a);
	if (bad)
		sh_badge(BOT_W / 2 + s / 2 - 6, cy + s / 2 - 6, 8, IC_INFO, T.danger, a);
	text_draw_center_clip(title, BOT_W / 2, cy + 42, BOT_W - 40, 0.56f, col_alpha(T.text, a));
	if (text && *text)
		wrap_center(text, BOT_W / 2, cy + 66, BOT_W - 50, TS_SUB, 3, col_alpha(T.text2, a));
}

// la lista de las consolas de su Wi-Fi con i3DS abierto
static void ox_pick_screen(void)
{
	if (ox_header(_("Abrir otra 3DS"), 200)) {
		ox_close();
		return;
	}
	bool ref;
	f_hpill(BOT_W - 8, NULL, IC_REFRESH, true, T.text, 0, &ref);
	if (ref) {
		share_discover();
		toast_icon(_("Buscando consolas en la Wi-Fi…"), IC_REFRESH, T.accent);
	}
	ox_peers();
	const float RH = 36, X = 12, W = BOT_W - 24, CAP = 20;
	static float ys[SHARE_PEERS];
	for (int i = 0; i < OX.na; i++)
		ys[i] = CAP + i * RH;
	List *l = &OX.pl;
	float end = OX.na ? CAP + OX.na * RH : 0;
	list_update_v(l, OX.na, ys, RH, end + 70, 0);
	bool qr = (g_kdown & KEY_X) && !g_dialog.open;
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float dx0, k0 = ox_row_in(0, &dx0), y0 = VIEW_Y - l->off;
	float by;
	if (!OX.na) {
		ox_wait(_("Buscando consolas…"), _("¿No aparece? Abre Móvil y PC en ella y escanea su código."), false, true);
		by = SCR_H - 44;
	} else {
		char cap[48];
		util_strlcpy(cap, _("En tu Wi-Fi"), sizeof cap);
		f_upper(cap);
		g_fa = k0;
		f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
		f_card(X + dx0, y0 + CAP, W, OX.na * RH, 14);
		if (U.buttons)
			f_hl(X + dx0 + 4, y0 + ys[l->sel] + 2, W - 8, RH - 4, 9, true);
		bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
		int open = -1;
		for (int i = 0; i < OX.na; i++) {
			float y = y0 + ys[i];
			if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
				continue;
			const SharePeer *p = &OX.peers[OX.av[i]];
			float dx;
			g_fa = ox_row_in(i + 1, &dx);
			float x = X + dx;
			if (i)
				draw_rect(x + 42, y, W - 46, 1, FA(T.divider));
			if (inview && touch_in(X, y, W, RH))
				f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
			float ix = x + 10;
			draw_tile_body(ix, y + 6, 24, g_fa);
			draw_icon(IC_3DS, ix + 12, y + 18, 12, FA(T.text));
			draw_circle(ix + 2, y + 28, 4.2f, FA(T.surface)), draw_circle(ix + 2, y + 28, 3, FA(T.ok));
			char ip[20], sub[96];
			ox_ip_text(p->ip, ip, sizeof ip);
			snprintf(sub, sizeof sub, "%s · %s", _("i3DS abierto"), ip);
			g_clip_ell = l->sel != i;
			text_draw_clip(p->name, x + 44, y + 3, W - 44 - 24, TS_BODY, FA(T.text));
			text_draw_clip(sub, x + 44, y + 19, W - 44 - 24, TS_SUB, FA(T.text3));
			g_clip_ell = false;
			draw_icon(IC_CHEV_RIGHT, x + W - 14, y + RH / 2, 10, FA(T.text3));
			if (inview && tap(X, y, W, RH))
				l->sel = i, open = i;
		}
		g_fa = 1;
		if (U.buttons && !g_dialog.open && (g_kdown & KEY_A))
			open = l->sel;
		by = y0 + end + 12;
		if (open >= 0) {
			gfx_clip_off();
			ox_pick(OX.av[open]);
			return;
		}
	}
	// escanear su QR (sin PIN) y, debajo, qué hacer si no aparece
	float dx;
	g_fa = ox_row_in(OX.na + 1, &dx);
	const float bw = 156;
	if (f_btn(BOT_W / 2 - bw / 2 + dx, by, bw, 28, GLYPH_X, _("Escanear su QR"), 1, false))
		qr = true;
	if (OX.na)
		text_draw_center_clip(_("¿No aparece? Abre Móvil y PC en ella y escanea su código."), BOT_W / 2 + dx, by + 36, BOT_W - 30, TS_SUB, FA(T.text3));
	g_fa = 1;
	gfx_clip_off();
	if (qr)
		ox_qr_open();
}

// el PIN: un teclado propio (1-9, Borrar, 0, Entrar); con 4 cifras entra solo
static void ox_pin_screen(void)
{
	char t[96];
	snprintf(t, sizeof t, _("PIN de %s"), OX.name);
	if (ox_header(t, 230)) {
		ox_go(OXS_PICK, -1);
		return;
	}
	float dx, k = ox_row_in(0, &dx);
	g_fa = k;
	text_draw_center_clip(_("Aparece en su app Móvil y PC"), BOT_W / 2 + dx, VIEW_Y + 8, BOT_W - 30, TS_SUB, FA(T.text3));
	const float KW = 94, KH = 30, G = 6, SY = 38, x0 = (BOT_W - 3 * KW - 2 * G) / 2, y0 = VIEW_Y + 28;
	const char *lab[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", _("Borrar"), "0", _("Entrar")};
	int hit = -1;
	if (U.buttons && !g_dialog.open) { // con la cruceta, de tecla en tecla
		if (g_krepeat & KEY_RIGHT)
			OX.kf = OX.kf % 3 < 2 ? OX.kf + 1 : OX.kf;
		if (g_krepeat & KEY_LEFT)
			OX.kf = OX.kf % 3 > 0 ? OX.kf - 1 : OX.kf;
		if (g_krepeat & KEY_DOWN)
			OX.kf = OX.kf < 9 ? OX.kf + 3 : OX.kf;
		if (g_krepeat & KEY_UP)
			OX.kf = OX.kf >= 3 ? OX.kf - 3 : OX.kf;
		if (g_kdown & KEY_A)
			hit = OX.kf;
		if (g_kdown & KEY_Y)
			hit = 9;
	}
	int n = (int)strlen(OX.pin);
	for (int i = 0; i < 12; i++) {
		float kd;
		g_fa = ox_row_in(i / 3 + 1, &kd);
		float x = x0 + (i % 3) * (KW + G) + kd, y = y0 + (i / 3) * SY;
		bool go = i == 11, can = go ? n == 4 : i == 9 ? n > 0 : n < 4;
		OX.kp[i] = approach(OX.kp[i], 0, 7);
		bool pr = touch_in(x, y, KW, KH) || OX.kp[i] > 0.05f;
		u32 bg = go ? T.fill : T.dark ? T.surface2 : 0xFFFFFFFF, fg = go ? T.on_fill : i == 9 ? T.text2 : T.text;
		if (OX.kp[i] > 0.05f) // lo pulsado: más oscuro un momento
			bg = col_lerp(bg, T.text3, 0.35f * OX.kp[i]);
		draw_button_body(x, y, KW, KH, 9, FA(bg), pr, g_fa * (can ? 1 : 0.5f));
		if (!go && !T.dark)
			draw_rrect_outline(x, y + (pr ? 1 : 0), KW, KH, 9, 1, FA(RGBA(0, 0, 0, 30)));
		if (U.buttons && OX.kf == i)
			draw_rrect_outline(x - 3, y - 3, KW + 6, KH + 6, 12, 1.5f, FA(T.accent));
		float sc = i < 9 || i == 10 ? TS_TITLE : TS_BODY;
		text_draw_center(lab[i], x + KW / 2, y + (pr ? 1 : 0) + (KH - text_lineh(sc)) / 2, sc, FA(can ? fg : T.text3));
		if (!g_dialog.open && tap(x, y, KW, KH))
			hit = i, OX.kf = i;
	}
	g_fa = 1;
	if (hit < 0)
		return;
	OX.kp[hit] = 1;
	if (hit == 9) {
		if (n)
			OX.pin[n - 1] = 0;
	} else if (hit == 11) {
		if (n == 4)
			ox_join(OX.pin, NULL);
	} else if (n < 4) {
		OX.pin[n] = lab[hit][0], OX.pin[n + 1] = 0;
		OX.pin_err = OX.pin_err == 2 ? 2 : 0;
		if (n + 1 == 4)
			ox_join(OX.pin, NULL);
	}
}

static void ox_join_screen(void)
{
	if (ox_header(OX.name, 230)) {
		ot_disconnect();
		ox_go(OXS_PICK, -1);
		return;
	}
	char t[96];
	snprintf(t, sizeof t, _("Accediendo a %s…"), OX.name);
	ox_wait(t, NULL, false, true);
	float dx;
	g_fa = ox_row_in(2, &dx);
	if (f_btn(BOT_W / 2 - 80 + dx, SCR_H - 44, 160, 32, GLYPH_B, _("Cancelar"), 1, false)) {
		ot_disconnect();
		ox_go(OXS_PICK, -1);
	}
	g_fa = 1;
}

static void ox_lost_screen(void)
{
	if (ox_header(OX.name, 230)) {
		ot_disconnect();
		ox_go(OXS_PICK, -1);
		return;
	}
	char t[96], m[200];
	snprintf(t, sizeof t, _("%s ya no responde"), OX.name);
	snprintf(m, sizeof m, _("Es posible que se haya cerrado i3DS o que se haya desconectado de la red Wi-Fi. Lo recibido hasta ahora está en %s."), OT_RECV_DIR);
	ox_wait(t, m, true, false);
	float dx;
	g_fa = ox_row_in(2, &dx);
	bool again = f_btn(BOT_W / 2 - 80 + dx, SCR_H - 44, 160, 32, GLYPH_A, _("Reintentar"), 1, U.buttons);
	g_fa = 1;
	if (again || ((g_kdown & KEY_A) && !g_dialog.open)) {
		ox_join(NULL, NULL); // (con la sesión que ya tenía)
		util_strlcpy(OX.rpath, "/", sizeof OX.rpath);
	}
}

// ---- las dos listas de archivos (la suya y, para enviarle, la de aquí)
static int ox_sel_find(bool local, const char *p)
{
	int n = local ? OX.nlsel : OX.nsel;
	for (int i = 0; i < n; i++)
		if (!strcmp(local ? OX.lsel[i] : OX.sel[i], p))
			return i;
	return -1;
}

static void ox_path(const char *dir, const char *name, char *out, size_t n)
{
	util_strlcpy(out, dir, n);
	if (strcmp(dir, "/"))
		util_strlcpy(out + strlen(out), "/", n - strlen(out));
	util_strlcpy(out + strlen(out), name, n - strlen(out));
}

static void ox_sel_toggle(bool local, const FsxEntry *e, const char *dir)
{
	char p[256];
	ox_path(dir, e->name, p, sizeof p);
	int k = ox_sel_find(local, p);
	int *n = local ? &OX.nlsel : &OX.nsel;
	char (*s)[256] = local ? OX.lsel : OX.sel;
	bool *sd = local ? OX.lseldir : OX.seldir;
	u64 *sz = local ? OX.lselsz : OX.selsz;
	if (k >= 0) {
		for (int j = k; j < *n - 1; j++)
			memcpy(s[j], s[j + 1], sizeof s[0]), sd[j] = sd[j + 1], sz[j] = sz[j + 1];
		(*n)--;
		return;
	}
	if (*n >= OX_SEL) {
		char m[96];
		snprintf(m, sizeof m, _("Puedes elegir hasta %d"), OX_SEL);
		toast_icon(m, IC_INFO, T.text2);
		return;
	}
	util_strlcpy(s[*n], p, sizeof s[0]);
	sd[*n] = e->dir;
	sz[*n] = e->size;
	if (e->dir && local) { // (de aquí se sabe cuánto ocupa la carpeta)
		g_dsz = 0, g_dsz_n = 0;
		fsx_list(p, false, sh_dsz_cb, p);
		sz[*n] = g_dsz;
	} else if (e->dir)
		sz[*n] = 0;
	(*n)++;
}

static bool ox_lcb(const FsxEntry *e, void *u)
{
	(void)u;
	if (OX.nle >= OX_LS)
		return false;
	if (e->name[0] == '.' && !strncmp(e->name, ".c3d_", 5))
		return true;
	OX.le[OX.nle++] = *e;
	return true;
}

static int ox_cmp(const void *a, const void *b)
{
	const FsxEntry *x = a, *y = b;
	if (x->dir != y->dir)
		return x->dir ? -1 : 1;
	return strcasecmp(x->name, y->name);
}

static void ox_lload(const char *dir, const char *select)
{
	util_strlcpy(OX.ldir, dir, sizeof OX.ldir);
	OX.nle = 0;
	OX.lerr = fsx_list(dir, false, ox_lcb, NULL) < 0;
	qsort(OX.le, OX.nle, sizeof *OX.le, ox_cmp);
	OX.lok = true;
	OX.ll.sel = 0, OX.ll.off = OX.ll.target = 0;
	for (int i = 0; select && i < OX.nle; i++)
		if (!strcmp(OX.le[i].name, select))
			OX.ll.sel = i;
}

static void ox_rload(const char *dir)
{
	util_strlcpy(OX.rpath, dir, sizeof OX.rpath);
	OX.fl.sel = 0, OX.fl.off = OX.fl.target = 0;
	OX.nre = 0, OX.rload = true;
	ot_list(dir);
}

static void ox_parent(const char *p, char *out, size_t n, char *name, size_t nn)
{
	util_strlcpy(out, p, n);
	char *b = strrchr(out, '/');
	util_strlcpy(name, b ? b + 1 : "", nn);
	if (b && b != out)
		*b = 0;
	else
		util_strlcpy(out, "/", n);
}

// «SD de Ana-3DS › Música» o «Tu SD › Fotos»
static void ox_caps(const char *root, const char *dir, char *cap, size_t n)
{
	util_strlcpy(cap, root, n);
	for (const char *p = dir; *p && strlen(cap) < n - 8; p++)
		if (*p == '/') {
			if (p[1])
				util_strlcpy(cap + strlen(cap), " › ", n - strlen(cap));
		} else
			cap[strlen(cap) + 1] = 0, cap[strlen(cap)] = *p;
	f_upper(cap);
}

// la lista (de su SD o de esta): con su casilla para elegir; devuelve la fila abierta (una carpeta) o -1
static int ox_files(bool local, const FsxEntry *e, int n, const char *dir, const char *cap, bool loading, bool fail, bool bar)
{
	const float RH = 36, X = 12, W = BOT_W - 24, CAP = 20;
	List *l = local ? &OX.ll : &OX.fl;
	static float ys[OX_LS];
	for (int i = 0; i < n; i++)
		ys[i] = CAP + i * RH;
	g_list_bar = bar ? 44 : 0;
	list_update_v(l, n, ys, RH, CAP + n * RH + 8, 0);
	g_list_bar = 0;
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float dx0, k0 = ox_row_in(0, &dx0), y0 = VIEW_Y - l->off;
	g_fa = k0;
	f_caps(cap, 24 + dx0, y0 + 4, BOT_W - 48);
	g_fa = 1;
	if (!n) {
		gfx_clip_off();
		if (loading)
			un_spinner(BOT_W / 2, VIEW_Y + 70, 9, T.text2, k0);
		else {
			float k = g_a11y.reduce_motion ? 1 : ease_out_back(clampf(OX.enter * 1.6f, 0, 1)), a = clampf(OX.enter * 2.5f, 0, 1), s = 56 * (0.7f + 0.3f * k);
			draw_tile_body(BOT_W / 2 - s / 2, VIEW_Y + 70 - s / 2, s, a);
			draw_icon(IC_FOLDER, BOT_W / 2, VIEW_Y + 70, s * 0.46f, col_alpha(T.text, a));
			text_draw_center_clip(fail ? _("No se pudo abrir la carpeta") : _("Carpeta vacía"), BOT_W / 2, VIEW_Y + 106, BOT_W - 40, 0.56f, col_alpha(T.text, a));
		}
		return -1;
	}
	g_fa = k0;
	f_card(X + dx0, y0 + CAP, W, n * RH, 14);
	if (U.buttons)
		f_hl(X + dx0 + 4, y0 + ys[l->sel] + 2, W - 8, RH - 4, 9, true);
	g_fa = 1;
	float pill_y = VIEW_Y + VIEW_H - 8 - 30;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open && !(bar && g_touch.sy >= pill_y - 4);
	int open = -1, tog = -1, vis = 0;
	for (int i = 0; i < n; i++) {
		float y = y0 + ys[i];
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		float dx;
		g_fa = ox_row_in(++vis, &dx);
		float x = X + dx;
		bool selected = l->sel == i;
		char p[256];
		ox_path(dir, e[i].name, p, sizeof p);
		bool on = ox_sel_find(local, p) >= 0;
		if (i)
			draw_rect(x + 64, y, W - 68, 1, FA(T.divider));
		if (inview && touch_in(X, y, W, RH) && !selected)
			f_hl(x + 4, y + 2, W - 8, RH - 4, 9, false);
		f_check(x + 18, y + RH / 2, on);
		IconId ic;
		u32 col;
		bool tt = F.titles;
		F.titles = false;
		f_kind(f_fake(e[i].name, e[i].dir), &ic, &col);
		F.titles = tt;
		f_kicon(ic, col, x + 32, y + 6, 24, 6);
		char sb[48];
		if (e[i].dir)
			util_strlcpy(sb, _("Carpeta"), sizeof sb);
		else
			util_fmt_size(sb, sizeof sb, e[i].size);
		float tx = x + 64, tw = x + W - tx - (e[i].dir ? 28 : 12);
		g_clip_ell = !selected;
		text_draw_clip(e[i].name, tx, y + 3, tw, TS_BODY, FA(T.text));
		text_draw_clip(sb, tx, y + 19, tw, TS_SUB, FA(T.text3));
		g_clip_ell = false;
		if (e[i].dir)
			draw_icon(IC_CHEV_RIGHT, x + W - 16, y + RH / 2, 10, FA(T.text3));
		if (inview && tap(X, y, 30, RH)) // la casilla: elegir (también una carpeta)
			tog = i;
		else if (inview && tap(X + 30, y, W - 30, RH)) {
			l->sel = i;
			if (e[i].dir)
				open = i;
			else
				tog = i;
		}
	}
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && !g_dialog.open && (g_kdown & KEY_A)) {
		if (e[l->sel].dir)
			open = l->sel;
		else
			tog = l->sel;
	}
	if ((g_kdown & KEY_Y) && !g_dialog.open)
		tog = l->sel;
	if (tog >= 0)
		ox_sel_toggle(local, &e[tog], dir);
	return tog >= 0 ? -1 : open;
}

// abajo, flotando: «Traer 2 · 1,7 GB», «Enviar aquí 2 · 3,5 MB» o, mientras va, «Cancelar»
static bool ox_pill(bool show, const char *lab, IconId ic)
{
	OX.pill = show ? (g_a11y.reduce_motion ? 1 : approach(OX.pill, 1, 9)) : 0;
	if (!show)
		return false;
	float k = g_a11y.reduce_motion ? 1 : ease_out_back(OX.pill), a = ease_out_cubic(OX.pill);
	float pw = text_width(lab, TS_BODY) + 44, px = BOT_W / 2 - pw / 2, py = VIEW_Y + VIEW_H - 8 - 30 + (1 - k) * 40;
	bool pr = touch_in(px, py, pw, 30);
	draw_shadow(px, py + 3, pw, 30, 15, col_alpha(T.shadow, a));
	draw_button_body(px, py, pw, 30, 15, col_alpha(T.fill, a), pr, a);
	draw_icon(ic, px + 18, py + 15 + (pr ? 1 : 0), 11, col_alpha(T.on_fill, a));
	text_draw(lab, px + 30, py + 15 + (pr ? 1 : 0) - text_lineh(TS_BODY) / 2, TS_BODY, col_alpha(T.on_fill, a));
	return (!g_dialog.open && tap(px, py, pw, 30)) || (g_kdown & KEY_X);
}

static void ox_sel_label(bool local, const char *verb, char *lab, size_t n)
{
	int c = local ? OX.nlsel : OX.nsel;
	u64 tot = 0;
	bool unk = false;
	for (int i = 0; i < c; i++)
		tot += local ? OX.lselsz[i] : OX.selsz[i], unk |= !local && OX.seldir[i];
	char sz[24];
	util_fmt_size(sz, sizeof sz, tot);
	if (unk) // (lo que hay dentro de sus carpetas se sabe al traerlas)
		snprintf(lab, n, "%s %d", verb, c);
	else
		snprintf(lab, n, "%s %d · %s", verb, c, sz);
}

static bool ox_busy(void)
{
	OtXfer x;
	ot_xfer(&x);
	return x.st == OTX_PREP || x.st == OTX_RUN;
}

// su SD, como en Archivos
static void ox_sd_screen(void)
{
	if (ot_rev() != OX.rrev) {
		OX.rrev = ot_rev();
		char p[256];
		OX.nre = ot_listing(OX.re, OX_LS, p, sizeof p, &OX.rload, &OX.rfail);
		if (strcmp(p, OX.rpath)) // (la que se pidió aún no llegó)
			OX.nre = 0, OX.rload = true;
	}
	bool busy = ox_busy();
	bool back = ox_header(OX.name, 160);
	bool go_push;
	float pw = f_hpill(BOT_W - 8, _("Enviar aquí"), IC_UPLOAD, true, T.text, 0, &go_push);
	(void)pw;
	if (go_push && !g_dialog.open) {
		if (busy)
			toast_icon(_("Espera a que termine la operación en curso"), IC_INFO, T.text2);
		else {
			OX.nlsel = 0;
			ox_lload("/", NULL);
			ox_go(OXS_PUSH, 1);
			return;
		}
	}
	if (back) {
		if (strcmp(OX.rpath, "/")) { // una carpeta más arriba
			char up[256], nm[256];
			ox_parent(OX.rpath, up, sizeof up, nm, sizeof nm);
			ox_rload(up);
			ox_go(OXS_SD, -1);
		} else if (busy)
			toast_icon(_("Espera a que termine la operación en curso"), IC_INFO, T.text2);
		else {
			ot_disconnect();
			OX.nsel = 0;
			ox_go(OXS_PICK, -1);
		}
		return;
	}
	char root[96], cap[320];
	snprintf(root, sizeof root, _("SD de %s"), OX.name);
	ox_caps(root, OX.rpath, cap, sizeof cap);
	bool bar = OX.nsel || busy;
	int open = ox_files(false, OX.re, OX.nre, OX.rpath, cap, OX.rload, OX.rfail, bar);
	if (open >= 0) {
		char p[256];
		ox_path(OX.rpath, OX.re[open].name, p, sizeof p);
		ox_rload(p);
		ox_go(OXS_SD, 1);
		return;
	}
	char lab[96];
	if (busy && !OX.nsel)
		util_strlcpy(lab, _("Cancelar"), sizeof lab);
	else
		ox_sel_label(false, _("Copiar aquí"), lab, sizeof lab);
	if (ox_pill(bar, lab, busy && !OX.nsel ? IC_CLOSE : IC_DOWN)) {
		if (!OX.nsel)
			ot_cancel();
		else if (busy)
			toast_icon(_("Espera a que termine la operación en curso"), IC_INFO, T.text2);
		else {
			const char *pp[OX_SEL];
			for (int i = 0; i < OX.nsel; i++)
				pp[i] = OX.sel[i];
			if (ot_pull(pp, OX.seldir, OX.selsz, OX.nsel))
				OX.nsel = 0;
			else
				toast_icon(_("No se pudo conectar con esa consola"), IC_CLOSE, T.danger);
		}
	}
}

// «Enviar aquí»: tu SD, para mandarle cosas a la carpeta suya en la que estás
static void ox_push_screen(void)
{
	if (!OX.lok)
		ox_lload(OX.ldir[0] ? OX.ldir : "/", NULL);
	char t[300];
	const char *fd = strrchr(OX.rpath, '/');
	if (strcmp(OX.rpath, "/"))
		snprintf(t, sizeof t, _("Enviar a %s › %s"), OX.name, fd ? fd + 1 : OX.rpath);
	else
		snprintf(t, sizeof t, _("Enviar a %s"), OX.name);
	if (ox_header(t, 270)) {
		if (strcmp(OX.ldir, "/")) {
			char up[256], nm[256];
			ox_parent(OX.ldir, up, sizeof up, nm, sizeof nm);
			ox_lload(up, nm);
			ox_go(OXS_PUSH, -1);
		} else
			ox_go(OXS_SD, -1);
		return;
	}
	char cap[320];
	if (!strcmp(OX.ldir, "/")) {
		util_strlcpy(cap, _("Tu SD · Elige qué enviar"), sizeof cap);
		f_upper(cap);
	} else
		ox_caps(_("Tu SD"), OX.ldir, cap, sizeof cap);
	int open = ox_files(true, OX.le, OX.nle, OX.ldir, cap, false, OX.lerr, OX.nlsel > 0);
	if (open >= 0) {
		char p[256];
		ox_path(OX.ldir, OX.le[open].name, p, sizeof p);
		ox_lload(p, NULL);
		ox_go(OXS_PUSH, 1);
		return;
	}
	char lab[96];
	ox_sel_label(true, _("Enviar aquí"), lab, sizeof lab);
	if (ox_pill(OX.nlsel > 0, lab, IC_UP)) {
		const char *pp[OX_SEL];
		for (int i = 0; i < OX.nlsel; i++)
			pp[i] = OX.lsel[i];
		if (ox_busy())
			toast_icon(_("Espera a que termine la operación en curso"), IC_INFO, T.text2);
		else if (ot_push(pp, OX.lseldir, OX.nlsel, OX.rpath)) {
			OX.nlsel = 0;
			ox_go(OXS_SD, -1); // (se ve cómo va arriba, sobre su SD)
		} else
			toast_icon(_("No se pudo conectar con esa consola"), IC_CLOSE, T.danger);
	}
}

// lo que cambia por la red: entró (o no), se cortó, terminó lo que se traía o enviaba
static void ox_events(void)
{
	int st = ot_state();
	if (st != OX.lst) {
		if (OX.scr == OXS_JOIN) {
			if (st == OTC_OK) {
				ox_rload("/");
				ox_go(OXS_SD, 1);
			} else if (st == OTC_NEEDPIN) {
				OX.pin[0] = 0, OX.pin_err = 0;
				ox_go(OXS_PIN, 1);
			} else if (st == OTC_BADPIN || st == OTC_LOCKED) {
				OX.pin[0] = 0, OX.pin_err = st == OTC_BADPIN ? 1 : 2, OX.shake = 1;
				ox_go(OXS_PIN, -1);
			} else if (st == OTC_FAIL) {
				toast_icon(_("No se pudo conectar con esa consola"), IC_CLOSE, T.danger);
				ox_go(OXS_PICK, -1);
			}
		} else if ((OX.scr == OXS_SD || OX.scr == OXS_PUSH) && st == OTC_LOST)
			ox_go(OXS_LOST, 1);
		else if ((OX.scr == OXS_SD || OX.scr == OXS_PUSH) && st == OTC_NEEDPIN) { // (la otra la quitó de sus dispositivos)
			OX.pin[0] = 0, OX.pin_err = 0;
			ox_go(OXS_PIN, -1);
		}
		OX.lst = st;
	}
	OtXfer x;
	ot_xfer(&x);
	bool was = OX.xst == OTX_PREP || OX.xst == OTX_RUN;
	if (was && x.st != OTX_PREP && x.st != OTX_RUN) { // terminó: se avisa
		char m[480];
		if (x.st == OTX_DONE && !x.push)
			snprintf(m, sizeof m, _("Guardado en %s"), x.where), toast_icon(m, IC_CHECK, T.ok);
		else if (x.st == OTX_DONE)
			snprintf(m, sizeof m, _("Enviado a %s"), OX.name), toast_icon(m, IC_CHECK, T.ok);
		else if (x.st == OTX_NOSPACE)
			toast_icon(x.push ? _("La otra consola no tiene espacio suficiente") : _("No hay espacio suficiente en la SD"), IC_CLOSE, T.danger);
		else if (x.st == OTX_DENIED)
			toast_icon(_("Esa carpeta está protegida en la otra consola"), IC_LOCK, T.danger);
		else if (x.st == OTX_CANCELED)
			toast_icon(_("Cancelado"), IC_CLOSE, T.text2);
		else if (x.st == OTX_FAIL)
			toast_icon(_("No se pudo completar"), IC_CLOSE, T.danger);
		if (x.st != OTX_LOST)
			ot_clear();
		OX.lok = false; // (lo de aquí se vuelve a leer: puede haber cosas nuevas)
	}
	OX.xst = x.st, OX.xpush = x.push;
}

static void ox_bottom(void)
{
	OX.enter = fminf(1, OX.enter + g_dt / 0.5f);
	ot_tick();
	ox_events();
	if (!OX.open)
		return;
	switch (OX.scr) {
	case OXS_PICK: ox_pick_screen(); break;
	case OXS_PIN: ox_pin_screen(); break;
	case OXS_JOIN: ox_join_screen(); break;
	case OXS_SD: ox_sd_screen(); break;
	case OXS_PUSH: ox_push_screen(); break;
	case OXS_LOST: ox_lost_screen(); break;
	}
}

// escaneando su QR (la cámara, arriba): abajo, qué hacer y cancelar
static void ox_qr_bottom(void)
{
	if (QRS.st == 0) {
		char t[1024];
		if (qrcam_take(t, sizeof t)) {
			QRS.st = 1;
			ox_qr_read(t);
			if (!QRS.open)
				return;
		}
	}
	OX.enter = fminf(1, OX.enter + g_dt / 0.5f);
	draw_screen_bg(BOT_W);
	const char *ttl = _("Escanear su QR");
	if (touch_in(0, 0, 170, VIEW_Y))
		draw_rrect(6, 4, text_width(ttl, TS_TITLE) + 36, 24, 12, T.surface);
	draw_icon(IC_CHEV_LEFT, 20, 16, 14, T.accent);
	text_draw(ttl, 32, 7, TS_TITLE, T.text);
	float dx;
	g_fa = ox_row_in(2, &dx);
	bool cancel = f_btn(BOT_W / 2 - 80 + dx, SCR_H - 44, 160, 32, GLYPH_B, _("Cancelar"), 1, false);
	g_fa = 1;
	if (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B) || cancel) {
		qrs_close();
		g_kdown = 0;
		return;
	}
	Result err;
	int cs = qrcam_state(&err);
	if (cs == QRC_FAIL) {
		char e[160];
		snprintf(e, sizeof e, _("No se pudo abrir la cámara (error %08lX). Ciérrala en otras aplicaciones y vuelve a intentarlo."), (unsigned long)err);
		ox_wait(_("No se pudo abrir la cámara"), e, true, false);
	} else
		ox_wait(_("Apunta la cámara exterior"), _("al código que muestra Móvil y PC en la otra consola."), false, false);
	g_kdown = 0;
	g_touch.up = false;
}

// ============================================================ Ajustes, por secciones
// Cada página es una lista de filas agrupadas en tarjetas con su título encima, como en iOS. Las tarjetas llegan una
// tras otra, deslizándose desde el lado por el que se entra; arriba, en grande, lo que hace la fila elegida
enum { SG_NAV, SG_TOG, SG_TAP, SG_BTN, SG_NONE, SG_CON };
typedef struct {
	const char *cap;       // empieza aquí una tarjeta: su título ("" sin título); NULL, sigue la de antes
	int kind;              // SNG*: a la derecha, «›», un interruptor, solo el dato, un botón, nada o la tarjeta de la consola
	IconId ic;
	const char *t, *s, *val, *btn;
	bool on, danger, dim, badge, avatar;
	Texture *tex;          // (el icono de una app, en vez del dibujo)
	const char *desc, *st; // arriba: qué hace y, al pie, cómo está
	u32 stc;
	const char *tcap;      // arriba, en vez del título de la tarjeta
	bool check, logo, qr;  // a la derecha, la marca de «elegido»; el logo de i3DS en vez de la baldosa; el QR al elegirla
	int prev;              // (1 + un estilo de iconos) tres iconos de muestra en vez de la baldosa
} SRow;

#define SG_MAX 100
static struct {
	int page;          // la que se dibujó en la vuelta anterior
	float enter, push; // la entrada de la página (0 → 1) y desde qué lado llega (1 derecha, -1 izquierda)
	float last;        // cuándo se dibujó Ajustes por última vez (al volver, entra otra vez)
	float tg[SG_MAX];  // los interruptores, deslizándose
	bool tg_ok;
	bool ov;           // hay una hoja o el ecualizador encima: B no vuelve atrás
	float end_y;       // dónde acaba la última tarjeta (en la pantalla)
	// arriba: la fila elegida
	int top_kind;
	IconId top_ic;
	bool top_avatar, top_danger, top_on;
	Texture *top_tex;
	char top_cap[64], top_t[96], top_desc[600], top_st[160];
	u32 top_stc, top_key;
	float top_k;
	bool top_logo;     // el logo de i3DS
	int top_style;     // (-1) la baldosa en un estilo de iconos
	int top_badge;     // en la esquina del logo: 1 girando, 2 ✓, 3 «!», 4 «1»
	float top_mw, top_bot;
	int top_maxd, top_ns;
	const char *top_help; // una línea más, en azul
	// la hoja para elegir el orden o cómo agrupar
	bool sh_open, sh_just;
	float sh_anim;
	int sh_sel, sh_kind;
	// Compartir: lo que ofrece esta consola (con sus iconos), las consolas vinculadas y las otras 3DS abiertas
	ShareItem *apps;
	Texture *atex;
	int napps;
	u32 apps_rev, peers_rev;
	SharePeer peers[SHARE_PEERS];
	int npeers;
	OtSess sess[16];
	int nsess;
} SV = {.page = -1, .apps_rev = 0xFFFFFFFF, .peers_rev = 0xFFFFFFFF};

static int set_depth(int p)
{
	return p == PAGE_MAIN ? 0 : p == PAGE_PIN || p == PAGE_SHAPPS || p == PAGE_TRUST || p == PAGE_OTHERS ? 2 : 1;
}

static bool set_is_engine(int p)
{
	return p >= PAGE_MAIN && p < PAGE_N;
}

// a qué página se vuelve con B, y qué fila de ella abría esta
static int set_parent(int p)
{
	return p == PAGE_PIN ? PAGE_CONN : p == PAGE_SHAPPS || p == PAGE_TRUST || p == PAGE_OTHERS ? PAGE_SSET : PAGE_MAIN;
}

static int set_row_of(int p)
{
	switch (p) {
	case PAGE_CONN: return SET_CONSOLE;
	case PAGE_LANG: return SET_LANG;
	case PAGE_ABOUT: return SET_ABOUT;
	case PAGE_UPDATE: return SET_UPDATE;
	case PAGE_A11Y: return SET_A11Y;
	case PAGE_ICONS: return SET_ICONS;
	case PAGE_FSET: return SET_FILES;
	case PAGE_MSET: return SET_MUSIC;
	case PAGE_CSET: return SET_CLOUD;
	case PAGE_SSET: return SET_SHARE;
	case PAGE_CCSET: return SET_CC;
	case PAGE_NSET: return SET_NOTIF;
	case PAGE_PIN: return 4; // (en Esta consola)
	case PAGE_SHAPPS: return 0;
	case PAGE_TRUST: return 1;
	case PAGE_OTHERS: return 2;
	}
	return 0;
}

static List *set_list(int p)
{
	return p == PAGE_MAIN ? &U.list[TAB_SETTINGS] : &U.list[TAB_COUNT + p - 1];
}

static void set_open(int p, int sel)
{
	U.page = p;
	List *l = set_list(p);
	l->sel = sel;
	l->off = l->target = 0;
}

// atrás (B o «‹»): a la página de la que se vino, con su fila elegida
static void set_back(void)
{
	if (SV.ov)
		return;
	int p = U.page, q = set_parent(p);
	U.page = q;
	set_list(q)->sel = set_row_of(p);
}

static void sv_apps_free(void)
{
	if (SV.atex)
		for (int i = 0; i < SHARE_ITEMS; i++)
			tex_free(&SV.atex[i]);
	free(SV.atex), free(SV.apps);
	SV.atex = NULL, SV.apps = NULL, SV.napps = 0, SV.apps_rev = 0xFFFFFFFF;
	SV.top_tex = NULL;
}

// lo que ofrece esta consola y las consolas vinculadas (se vuelven a leer cuando cambian)
static void sv_share_refresh(bool apps)
{
	u32 r = share_rev();
	if (r != SV.peers_rev) {
		SV.peers_rev = r;
		SV.npeers = share_peers(SV.peers, SHARE_PEERS);
	}
	if (!apps || r == SV.apps_rev)
		return;
	if (!SV.apps) {
		SV.apps = malloc(sizeof(ShareItem) * SHARE_ITEMS);
		SV.atex = calloc(SHARE_ITEMS, sizeof(Texture));
		if (!SV.apps || !SV.atex) {
			sv_apps_free();
			return;
		}
	}
	SV.apps_rev = r;
	SV.top_tex = NULL;
	for (int i = 0; i < SHARE_ITEMS; i++)
		tex_free(&SV.atex[i]);
	SV.napps = share_mine(SV.apps, SHARE_ITEMS);
	for (int i = 0; i < SV.napps; i++)
		if (SV.apps[i].has_icon)
			tex_from_rgb565(&SV.atex[i], SV.apps[i].icon, 48, 48);
}

// al empezar la pantalla de abajo en Ajustes: al cambiar de página (o volver a Ajustes), la entrada empieza otra vez
static void set_frame(void)
{
	bool back = g_time - SV.last > 0.25f;
	if (U.page != SV.page || back) {
		SV.push = back || SV.page < 0 || set_depth(U.page) >= set_depth(SV.page) ? 1 : -1;
		SV.enter = 0, SV.tg_ok = false, SV.page = U.page, SV.top_key = 0xFFFFFFFF;
		SV.sh_open = false, SV.sh_anim = 0;
		if (U.page != PAGE_SSET && U.page != PAGE_SHAPPS)
			sv_apps_free();
	}
	SV.last = g_time;
	SV.enter = g_a11y.reduce_motion ? 1 : fminf(1, SV.enter + g_dt / 0.5f);
	SV.ov = SV.sh_open || EQB.open || UL.open;
}

// el interruptor de siempre, pero con la entrada (se desvanece con su tarjeta)
static void stoggle(float x, float y, float anim)
{
	float w = 36, h = 20;
	u32 off = col_lerp(T.surface2, T.text3, 0.45f);
	draw_rrect(x, y, w, h, h / 2, FA(col_lerp(off, T.fill_ok, anim)));
	if (g_a11y.shapes) {
		if (anim > 0.5f)
			draw_rect(x + 9, y + 6, 1.5f, h - 12, FA(0xFFFFFFFF));
		else
			draw_ring(x + w - 10, y + h / 2, 3.5f, 1.2f, FA(T.text));
	}
	// la bolita se estira como una gota mientras cruza y vuelve a ser redonda al llegar
	float st = g_a11y.reduce_motion ? 0 : 7 * sinf((float)M_PI * anim), kw = 15 + st, kx = x + 10 + (w - 20) * anim - kw / 2;
	draw_shadow(kx, y + 3, kw, 15, 7.5f, FA(col_alpha(T.shadow, 0.6f)));
	draw_rrect(kx, y + 2.5f, kw, 15, 7.5f, FA(0xFFFFFFFF));
}

// arriba se enseña la fila elegida: se copia lo que hace falta
static void sv_top_set(const SRow *r, const char *cap)
{
	SV.top_kind = r->kind, SV.top_ic = r->ic, SV.top_avatar = r->avatar, SV.top_danger = r->danger, SV.top_tex = r->tex;
	SV.top_on = r->on;
	util_strlcpy(SV.top_cap, r->tcap ? r->tcap : cap ? cap : "", sizeof SV.top_cap);
	f_upper(SV.top_cap);
	util_strlcpy(SV.top_t, r->t ? r->t : "", sizeof SV.top_t);
	util_strlcpy(SV.top_desc, r->desc ? r->desc : "", sizeof SV.top_desc);
	util_strlcpy(SV.top_st, r->st ? r->st : "", sizeof SV.top_st);
	SV.top_stc = r->stc ? r->stc : T.text3;
	SV.top_logo = r->logo, SV.top_style = r->prev - 1, SV.top_badge = 0;
	SV.top_mw = 230, SV.top_bot = 0, SV.top_maxd = 5, SV.top_ns = 2, SV.top_help = NULL;
}

// la tarjeta de la consola: su baldosa con el punto del servidor, el nombre y una línea
static void sv_console(float x, float y, float S, bool on, float a)
{
	sh_console_tile(x, y, S, a);
	float r = S * 0.13f;
	draw_circle(x + S - r * 0.6f, y + S - r * 0.6f, r + 1.5f, col_alpha(T.surface, a));
	draw_circle(x + S - r * 0.6f, y + S - r * 0.6f, r, col_alpha(on ? T.ok : T.text3, a));
}

// la lista de una página: dibuja las tarjetas y devuelve la fila que se tocó (o se eligió con A), o -1
static int srows(const SRow *r, int n, bool live)
{
	List *l = cur_list();
	const float X = 12, W = BOT_W - 24, RH = 36, CH = 48;
	float ys[SG_MAX], hs[SG_MAX], y = 6;
	if (n > SG_MAX)
		n = SG_MAX;
	for (int i = 0; i < n; i++) {
		if (r[i].cap && i)
			y += 12;
		if (r[i].cap && *r[i].cap)
			y += 14;
		ys[i] = y, hs[i] = r[i].kind == SG_CON ? CH : r[i].prev ? 40 : RH;
		y += hs[i];
	}
	if (live)
		list_update_v(l, n, ys, RH, y + 6, 0);
	else
		l->off = approach(l->off, l->target, 18);
	if (l->sel >= n)
		l->sel = n - 1;
	if (l->sel < 0)
		l->sel = 0;
	if (!SV.tg_ok) // (al entrar, cada interruptor ya está en su sitio)
		for (int i = 0; i < n; i++)
			SV.tg[i] = r[i].on ? 1 : 0;
	SV.tg_ok = true;
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	float sa = g_fa, dx = 0;
	int hit = -1, g = -1;
	const char *cap = NULL, *selcap = NULL;
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H;
	for (int i = 0; i < n; i++) {
		SV.tg[i] = g_a11y.reduce_motion ? (r[i].on ? 1 : 0) : approach(SV.tg[i], r[i].on ? 1 : 0, 14);
		if (r[i].cap && *r[i].cap)
			cap = r[i].cap;
		if (i == l->sel)
			selcap = cap;
		if (r[i].cap || !i) { // una tarjeta nueva: llega con su título, un poco después que la de antes
			g++;
			float k = f_stagger(SV.enter, g);
			g_fa = sa * k, dx = SV.push * (1 - k) * 28;
			int e = i + 1;
			while (e < n && !r[e].cap)
				e++;
			float cy = VIEW_Y + ys[i] - l->off;
			if (r[i].cap && *r[i].cap) {
				char c[64];
				util_strlcpy(c, r[i].cap, sizeof c);
				f_upper(c);
				f_caps(c, X + 12 + dx, cy - 13, W - 24);
			}
			f_card(X + dx, cy, W, ys[e - 1] + hs[e - 1] - ys[i], 14);
		}
		float ry = VIEW_Y + ys[i] - l->off, h = hs[i], x = X + dx;
		if (ry + h < VIEW_Y || ry > VIEW_Y + VIEW_H)
			continue;
		float ga = g_fa;
		bool foc = U.buttons && l->sel == i && live;
		float lx = r[i].prev ? 88 : 42; // donde empieza el texto
		if (i && !r[i].cap)
			draw_rect(x + lx, ry, W - lx - 4, 1, FA(T.divider));
		if ((live && inview && !r[i].dim && touch_in(X, ry, W, h)) || foc)
			f_hl(x + 4, ry + 2, W - 8, h - 4, 10, foc);
		g_fa = ga * (r[i].dim ? 0.4f : 1);
		if (r[i].kind == SG_CON) {
			if (r[i].logo)
				draw_mark(x + 27, ry + 24, 34, g_fa);
			else
				sv_console(x + 10, ry + 7, 34, r[i].on, g_fa);
			text_draw_clip(r[i].t, x + 54, ry + 5, W - 54 - 26, 0.56f, FA(T.text));
			g_clip_ell = true;
			text_draw_clip(r[i].s, x + 54, ry + 27, W - 54 - 26, TS_SUB, FA(T.text3));
			g_clip_ell = false;
		} else if (r[i].prev) {
			static const int APPS[3] = {AP_FILES, AP_DL, AP_SETTINGS};
			icon_preview(r[i].prev - 1, APPS, 3, x + 10, ry + (h - 20) / 2, 20, 4, false, g_fa);
		} else if (r[i].avatar)
			cl_avatar(x + 22, ry + h / 2, 12, g_fa);
		else if (r[i].tex)
			ui_tile(r[i].tex, r[i].ic, x + 10, ry + 6, 24, g_fa);
		else {
			draw_tile_body(x + 10, ry + 6, 24, g_fa);
			draw_icon(r[i].ic, x + 22, ry + 18, 13, FA(r[i].danger ? T.danger : T.text));
		}
		float right = x + W - 10;
		bool bt = false;
		if (r[i].kind == SG_TOG) {
			stoggle(right - 36, ry + h / 2 - 10, r[i].dim ? 0 : SV.tg[i]);
			right -= 44;
		} else if (r[i].kind == SG_BTN) {
			float bw = text_width(r[i].btn, TS_SUB) + 18, bx = right - bw, by = ry + h / 2 - 11;
			bool bp = live && inview && touch_in(bx - 4, ry, bw + 8, h);
			draw_rrect(bx, by, bw, 22, 11, FA(col_alpha(T.danger, bp ? 0.24f : 0.13f)));
			text_draw_center(r[i].btn, bx + bw / 2, by + (22 - text_lineh(TS_SUB)) / 2, TS_SUB, FA(T.danger));
			bt = live && inview && tap(bx - 4, ry, bw + 8, h);
			right = bx - 8;
		} else if (r[i].check || (r[i].qr && i == l->sel)) {
			draw_icon(r[i].check ? IC_CHECK : IC_QR, right - 6, ry + h / 2, 13, FA(T.accent));
			right -= 20;
		} else if ((r[i].kind == SG_NAV || r[i].kind == SG_CON) && !r[i].logo && !r[i].qr) {
			draw_icon(IC_CHEV_RIGHT, right - 4, ry + h / 2, 10, FA(T.text3));
			right -= 16;
		}
		if (r[i].badge) { // la medalla de iOS
			draw_circle(right - 9, ry + h / 2, 9, FA(T.fill_danger));
			text_draw_center("1", right - 9, ry + h / 2 - text_lineh(0.36f) / 2, 0.36f, FA(0xFFFFFFFF));
			right -= 24;
		}
		if (r[i].val && *r[i].val) {
			float vw = fminf(text_width(r[i].val, TS_SUB), 120);
			text_draw_clip(r[i].val, right - vw, ry + (h - text_lineh(TS_SUB)) / 2, vw, TS_SUB, FA(T.text3));
			right -= vw + 8;
		}
		if (r[i].kind != SG_CON) {
			float tx = x + lx, tw = right - tx;
			u32 tc = r[i].danger ? T.danger : T.text;
			if (r[i].s && *r[i].s) {
				text_draw_clip(r[i].t, tx, ry + 3, tw, TS_BODY, FA(tc));
				g_clip_ell = true;
				text_draw_clip(r[i].s, tx, ry + 19, tw, TS_SUB, FA(T.text3));
				g_clip_ell = false;
			} else
				text_draw_clip(r[i].t, tx, ry + (h - text_lineh(TS_BODY)) / 2, tw, TS_BODY, FA(tc));
		}
		g_fa = ga;
		bool t = live && inview && tap(X, ry, W, h);
		if (t)
			l->sel = i;
		if (r[i].kind == SG_BTN)
			t = bt;
		if (!r[i].dim && (t || (foc && (g_kdown & KEY_A))))
			hit = i;
	}
	g_fa = sa;
	gfx_clip_off();
	SV.end_y = VIEW_Y + y - l->off;
	if (n)
		sv_top_set(&r[l->sel], selcap);
	return hit;
}

// arriba, en Ajustes: la fila elegida en grande (su baldosa a la izquierda; qué es, el nombre, qué hace y cómo está),
// todo centrado. Al cambiar de fila, entra con un pequeño desliz
static void set_top_extra(float a, float ox);
static bool about_qr_top(float a, float k);

static void settings_top(float a)
{
	u32 key = (u32)U.page * 128 + (u32)cur_list()->sel;
	if (key != SV.top_key)
		SV.top_key = key, SV.top_k = 0;
	SV.top_k = g_a11y.reduce_motion ? 1 : approach(SV.top_k, 1, 10);
	float k = ease_out_cubic(SV.top_k), ox = (1 - k) * 12;
	a *= 0.25f + 0.75f * k;
	if (about_qr_top(a, k)) // Acerca de: el QR de un enlace
		return;
	bool con = SV.top_kind == SG_CON && !SV.top_logo;
	const float S = 80, MW = SV.top_mw > 0 ? SV.top_mw : 230;
	float TT = 0.82f;
	float bot = SV.top_bot > 0 ? SV.top_bot : con ? SCR_H - 8 - 36 - 6 : SCR_H - 8;
	const char *d = SV.top_desc, *st = SV.top_st, *hp = SV.top_help;
	while (TT > 0.6f && text_width(SV.top_t, TT) > MW) // un título largo se hace un poco más pequeño
		TT -= 0.02f;
	int nl = *d ? text_wrap_lines(d, MW, TS_SUB, SV.top_maxd, 0, 0, 0, false) : 0;
	int nh = hp && *hp ? text_wrap_lines(hp, MW, TS_SUB, 2, 0, 0, 0, false) : 0;
	float w = fmaxf(text_width(SV.top_cap, TS_CAPS), fminf(text_width(SV.top_t, TT), MW));
	if (nl)
		w = fmaxf(w, nl > 1 ? MW : fminf(text_width(d, TS_SUB), MW));
	if (nh)
		w = fmaxf(w, nh > 1 ? MW : fminf(text_width(hp, TS_SUB), MW));
	int ns = *st ? text_wrap_lines(st, MW, TS_SUB, SV.top_ns, 0, 0, 0, false) : 0;
	if (ns)
		w = fmaxf(w, ns > 1 ? MW : fminf(text_width(st, TS_SUB), MW));
	w = fminf(w, MW);
	float th = 13 + text_lineh(TT) + 4 + nl * text_lineh(TS_SUB) + (nh ? 4 + nh * text_lineh(TS_SUB) : 0) + (ns ? 6 + ns * text_lineh(TS_SUB) : 0);
	float bh = fmaxf(S, th), top = BODY_Y + 2, y0 = top + (bot - top - bh) / 2, x0 = (TOP_W - (S + 20 + w)) / 2;
	float ix = x0, iy = y0 + (bh - S) / 2;
	if (SV.top_logo)
		draw_mark(ix + S / 2, iy + S / 2, S, a);
	else if (SV.top_style >= 0) {
		draw_shadow(ix, iy + 3, S, S, S * 0.3f, col_alpha(T.shadow, a));
		ap_icon_body(SV.top_style, AP_SETTINGS, ix, iy, S, a);
	} else if (con)
		sv_console(ix, iy, S, SV.top_on, a);
	else if (SV.top_avatar) {
		draw_tile_body(ix, iy, S, a);
		cl_avatar(ix + S / 2, iy + S / 2, 24, a);
	} else if (SV.top_tex)
		ui_tile(SV.top_tex, SV.top_ic, ix, iy, S, a);
	else
		cl_tile(SV.top_ic, SV.top_danger ? T.danger : T.text, ix, iy, S, a);
	if (SV.top_badge) { // en la esquina: cómo va (buscando, al día, un error o una versión nueva)
		float cx = ix + S - 10, cy = iy + S - 10, r = 14;
		int b = SV.top_badge;
		u32 bg = b == 1 ? T.surface : b == 2 ? T.fill_ok : T.fill_danger;
		draw_circle(cx, cy, r + 2, col_alpha(T.bg, a));
		draw_circle(cx, cy, r, col_alpha(bg, a));
		if (b == 1)
			draw_arc(cx, cy, 7, 2, g_time * 6, g_time * 6 + 4.2f, col_alpha(T.text2, a));
		else if (b == 2)
			draw_icon(IC_CHECK, cx, cy, 13, col_alpha(0xFFFFFFFF, a));
		else
			text_draw_center(b == 3 ? "!" : "1", cx, cy - text_lineh(0.5f) / 2, 0.5f, col_alpha(0xFFFFFFFF, a));
	}
	float tx = x0 + S + 20 + ox, y = y0 + (bh - th) / 2;
	text_draw_clip(SV.top_cap, tx, y, w, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(SV.top_t, tx, y, w, TT, col_alpha(SV.top_danger ? T.danger : T.text, a));
	y += text_lineh(TT) + 4;
	if (nl)
		text_wrap_lines(d, MW, TS_SUB, SV.top_maxd, tx, y, col_alpha(T.text2, a), true), y += nl * text_lineh(TS_SUB);
	if (nh)
		text_wrap_lines(hp, MW, TS_SUB, 2, tx, y + 4, col_alpha(T.accent, a), true), y += 4 + nh * text_lineh(TS_SUB);
	if (ns)
		text_wrap_lines(st, MW, TS_SUB, SV.top_ns, tx, y + 6, col_alpha(SV.top_stc, a), true);
	if (con) { // la consola: el servidor, su nombre en la red y el PIN
		char nm[64];
		snprintf(nm, sizeof nm, "%s.local", V.net_name);
		const char *kk[3] = {_("Servidor"), _("En la red"), _("PIN")};
		char K[3][32];
		for (int i = 0; i < 3; i++)
			util_strlcpy(K[i], kk[i], sizeof K[i]), f_upper(K[i]);
		const char *ck[3] = {K[0], K[1], K[2]}, *cv[3] = {V.srv_off ? _("Desactivado") : _("Activado"), V.mdns ? nm : _("Desactivado"), V.pin};
		u32 cc[3] = {V.srv_off ? T.text3 : T.ok, T.text, T.text};
		f_top_cols(SCR_H - 8 - 36, ck, cv, cc, 3, a);
	}
	set_top_extra(a, ox);
}

static const char *on_off(bool on) { return on ? _("Activado") : _("Desactivado"); }

// ---- la lista de Ajustes
static void set_main(bool live)
{
	if ((g_kdown & KEY_B) && live) { // en la raíz de la aplicación: al inicio
		hm_show();
		return;
	}
	tab_header(_("Ajustes"), false);
	static SRow r[SET_COUNT];
	memset(r, 0, sizeof r);
	char cs[120], uv[32], ab[48];
	snprintf(cs, sizeof cs, V.srv_off ? _("Esta consola · Servidor apagado · PIN %s") : _("Esta consola · Servidor activado · PIN %s"), V.pin);
	r[SET_CONSOLE] = (SRow){.cap = "", .kind = SG_CON, .ic = IC_3DS, .t = V.net_name, .s = cs, .on = !V.srv_off, .tcap = _("Esta consola"),
	                        .desc = _("Su nombre en la red, el servidor, el PIN y las capturas.")};
	r[SET_READONLY] = (SRow){.cap = _("Protección"), .kind = SG_TOG, .ic = IC_LOCK, .t = _("Solo lectura"), .s = _("Solo consulta y descarga"),
	                         .on = V.readonly, .st = on_off(V.readonly), .stc = V.readonly ? T.warn : T.text3,
	                         .desc = _("Con «Solo lectura», los dispositivos pueden ver y descargar archivos, pero no subir, renombrar ni eliminar.")};
	r[SET_PROTECT] = (SRow){.kind = SG_TOG, .ic = IC_SHIELD, .t = _("Proteger carpetas del sistema"), .s = _("Nintendo 3DS, luma y otras"),
	                        .on = V.protect_sys, .st = on_off(V.protect_sys), .stc = V.protect_sys ? T.ok : T.text3,
	                        .desc = _("Las carpetas del sistema (Nintendo 3DS, 3ds, luma, boot.firm…) no se pueden renombrar, mover ni borrar, ni desde la consola ni desde la web.")};
	r[SET_THEME] = (SRow){.cap = _("Apariencia"), .kind = SG_TAP, .ic = IC_PALETTE, .t = _("Tema"), .val = V.light ? _("Claro") : _("Oscuro"),
	                      .desc = _("Tema oscuro o claro para la consola. La web sigue el tema de tu móvil o tu PC.")};
	r[SET_ICONS] = (SRow){.kind = SG_NAV, .ic = IC_GRID, .t = _("Iconos"), .val = icon_style_name(V.icon_style),
	                      .desc = _("Cómo se ven los iconos del inicio: en grafito, con su color, en blanco y negro o todos en azul.")};
	r[SET_LANG] = (SRow){.kind = SG_NAV, .ic = IC_GLOBE, .t = _("Idioma"), .val = lang_setting_name(V.lang),
	                     .desc = _("Idioma de la consola. La web usa el idioma de tu móvil o tu PC.")};
	r[SET_A11Y] = (SRow){.kind = SG_NAV, .ic = IC_TEXTSIZE, .t = _("Accesibilidad"), .s = _("Texto, contraste y movimiento"),
	                     .desc = _("Texto más grande o en negrita, más contraste, menos movimiento y formas de botón.")};
	r[SET_FILES] = (SRow){.cap = _("Funciones"), .kind = SG_NAV, .ic = IC_FOLDER, .t = _("Archivos"), .s = _("Orden, vista e instalar"),
	                      .desc = _("Cómo se ordenan y se muestran los archivos, y qué ocurre con el archivo CIA tras instalarlo.")};
	r[SET_MUSIC] = (SRow){.kind = SG_NAV, .ic = IC_SPEAKER, .t = _("Música"), .s = _("Ecualizador y tapa cerrada"),
	                      .desc = _("El ecualizador y si la música sigue sonando con la tapa cerrada.")};
	r[SET_CLOUD] = (SRow){.kind = SG_NAV, .ic = IC_CLOUD, .t = _("Nube"), .s = _("OneDrive, capturas y partidas"),
	                      .desc = _("Tu cuenta de OneDrive y la copia automática de capturas y partidas.")};
	r[SET_SHARE] = (SRow){.kind = SG_NAV, .ic = IC_SEND, .t = _("Compartir"), .s = _("Apps, confianza y otras 3DS"),
	                      .desc = _("Las apps que compartes, las consolas de confianza y las otras 3DS en las que entras sin PIN.")};
	r[SET_CC] = (SRow){.kind = SG_NAV, .ic = IC_MENU, .t = _("Centro de control"), .s = _("Botones visibles"),
	                   .desc = _("Elige qué botones aparecen en el centro de control. Los que quites dejarán su espacio libre.")};
	r[SET_NOTIF] = (SRow){.kind = SG_NAV, .ic = IC_BELL, .t = _("Notificaciones"), .s = _("También en el menú HOME"),
	                      .desc = _("Qué avisos de i3DS llegan también a las Notificaciones de la consola, en el menú HOME.")};
	r[SET_UPDATE] = (SRow){.cap = _("Sistema"), .kind = SG_NAV, .ic = IC_REFRESH, .t = _("Actualizaciones"),
	                       .s = U.upd.st == UPD_AVAILABLE ? _("Hay una versión nueva") : U.upd.st == UPD_LATEST ? _("i3DS está al día")
	                          : U.upd.st == UPD_CHECKING ? _("Buscando actualizaciones…") : _("Buscar versiones nuevas"),
	                       .badge = U.upd.st == UPD_AVAILABLE && U.upd.has_file,
	                       .desc = _("Busca versiones nuevas de i3DS y las instala sin salir de la app.")};
	if (U.upd.st == UPD_AVAILABLE) {
		snprintf(uv, sizeof uv, "v%s", U.upd.latest);
		r[SET_UPDATE].val = uv;
	}
	snprintf(ab, sizeof ab, "v%s · %s", APP_VERSION, "VENOMSHiNE");
	r[SET_ABOUT] = (SRow){.kind = SG_NAV, .ic = IC_INFO, .t = _("Acerca de i3DS"), .s = ab, .desc = _("Versión, créditos y enlaces a la comunidad.")};
	r[SET_RESET] = (SRow){.kind = SG_NAV, .ic = IC_UNDO, .t = _("Restablecer ajustes"), .s = _("Tus archivos no se modifican"),
	                      .desc = _("Los ajustes vuelven a sus valores predeterminados. Tus archivos, el PIN y las consolas guardadas no cambian.")};
	r[SET_EXIT] = (SRow){.cap = "", .kind = SG_NONE, .ic = IC_POWER, .t = _("Salir"), .s = _("También con START"), .danger = true,
	                     .desc = _("Cierra i3DS. Se detendrán las copias e instalaciones en curso.")};
	switch (srows(r, SET_COUNT, live)) {
	case SET_CONSOLE: set_open(PAGE_CONN, 0); break;
	case SET_READONLY:
		set_flag(&G.readonly);
		toast_icon(V.readonly ? _("Modo solo lectura activado") : _("Modo solo lectura desactivado"), IC_LOCK, T.warn);
		break;
	case SET_PROTECT: set_flag(&G.protect_sys); break;
	case SET_THEME:
		set_flag(&G.light);
		theme_set(!V.light);
		break;
	case SET_ICONS: set_open(PAGE_ICONS, V.icon_style); break;
	case SET_LANG: set_open(PAGE_LANG, V.lang); break;
	case SET_A11Y: set_open(PAGE_A11Y, 0); break;
	case SET_FILES: set_open(PAGE_FSET, 0); break;
	case SET_MUSIC: set_open(PAGE_MSET, 0); break;
	case SET_CLOUD:
		cloud_get(&CLU.info);
		set_open(PAGE_CSET, 0);
		break;
	case SET_SHARE: set_open(PAGE_SSET, 0); break;
	case SET_CC: set_open(PAGE_CCSET, 0); break;
	case SET_NOTIF: set_open(PAGE_NSET, 0); break;
	case SET_UPDATE:
		set_open(PAGE_UPDATE, 0);
		if (U.upd.st == UPD_IDLE || U.upd.st == UPD_ERROR)
			upd_check();
		break;
	case SET_ABOUT: set_open(PAGE_ABOUT, AB_APP); break;
	case SET_RESET:
		dialog_open(DLG_RESET, _("¿Restablecer los ajustes?"),
		            _("Vuelven a sus valores predeterminados. Tus archivos, el PIN y las consolas guardadas no cambian."), _("Restablecer"), true);
		dialog_icon(IC_UNDO);
		break;
	case SET_EXIT: ask_exit(); break; // el mismo diálogo que START
	}
}

// ---- Esta consola: el servidor, el nombre en la red y FBI; el PIN y las capturas
static void set_conn(bool live)
{
	tab_header(_("Esta consola"), true);
	SRow r[6];
	memset(r, 0, sizeof r);
	char s1[96], f1[96], f3[96], pv[16];
	bool off = V.srv_off;
	r[0] = (SRow){.cap = _("En la red"), .kind = SG_TOG, .ic = IC_WIFI, .t = _("Servidor para el PC y el móvil"), .on = !off,
	              .s = off ? _("Desactivado · La Nube sigue disponible") : _("Activado · Web y subidas disponibles"),
	              .desc = off ? _("Sin servidor no están disponibles la web, i3ds.local, las subidas desde el PC ni la instalación remota. La Nube y las descargas funcionan con normalidad.")
	                          : _("Con el servidor activo, el móvil o el PC acceden a la consola desde el navegador para ver, subir y descargar archivos e instalar CIA."),
	              .st = off ? _("Desactivado consume menos batería. Se activa aquí o al abrir Móvil y PC.") : _("Si no lo usas, puedes desactivarlo para ahorrar batería.")};
	if (V.mdns && !(V.remote_ok & 1) && V.running)
		util_strlcpy(s1, _("No se pudo activar en esta red"), sizeof s1);
	else
		snprintf(s1, sizeof s1, _("Acceso por %s.local"), V.net_name);
	snprintf(f1, sizeof f1, V.mdns ? _("Activado: %s.local") : _("Desactivado"), V.net_name);
	r[1] = (SRow){.kind = SG_TOG, .ic = IC_GLOBE, .t = _("Nombre en la red"), .s = s1, .on = V.mdns, .dim = off, .st = f1, .stc = V.mdns ? T.ok : T.text3,
	              .desc = _("Permite acceder a la consola por su nombre aunque cambie su IP. Funciona en la mayoría de móviles y PC; si alguno no lo admite, usa la IP.")};
	r[2] = (SRow){.kind = SG_TOG, .ic = IC_DOWNLOAD, .t = _("Instalación remota (FBI)"), .on = V.fbi_remote, .dim = off,
	              .s = V.fbi_remote && !(V.remote_ok & 2) && V.running ? _("El puerto 5000 está ocupado") : _("Apps de PC para FBI · puerto 5000"),
	              .st = on_off(V.fbi_remote), .stc = V.fbi_remote ? T.ok : T.text3,
	              .desc = _("Las aplicaciones de PC diseñadas para FBI (como servefiles o sendurls) pueden enviar CIA a la consola por el puerto 5000, igual que a FBI.")};
	snprintf(f3, sizeof f3, _("Ahora: %s.local"), V.net_name);
	r[3] = (SRow){.kind = SG_NAV, .ic = IC_EDIT, .t = _("Cambiar el nombre"), .s = _("Útil con varias consolas, p. ej. 3ds-salon.local"), .dim = off, .st = f3,
	              .desc = _("Si tienes varias consolas, asigna un nombre distinto a cada una (por ejemplo, 3ds-salon) para distinguirlas en la red.")};
	util_strlcpy(pv, V.pin, sizeof pv);
	r[4] = (SRow){.cap = _("Para entrar"), .kind = SG_NAV, .ic = IC_KEY, .t = _("PIN"), .s = _("No caduca"), .val = pv,
	              .desc = _("El PIN sirve para vincular un dispositivo sin escanear el QR. Se mantiene hasta que lo cambies; los ya vinculados siguen conectados.")};
	r[5] = (SRow){.kind = SG_TOG, .ic = IC_CAMERA, .t = _("Capturas al instante"), .s = _("Aparecen al instante en la web"), .on = V.shots_live,
	              .st = on_off(V.shots_live), .stc = V.shots_live ? T.ok : T.text3,
	              .desc = _("Cada captura de pantalla nueva aparece al instante en la web abierta, lista para descargar.")};
	switch (srows(r, 6, live)) {
	case 0: srv_set(V.srv_off); break;
	case 1:
		set_flag(&G.mdns);
		remote_changed();
		break;
	case 2:
		set_flag(&G.fbi_remote);
		remote_changed();
		break;
	case 3: U.want_netname = true; break;
	case 4: set_open(PAGE_PIN, PIN_CUSTOM); break;
	case 5: set_flag(&G.shots_live); break;
	}
}

// ---- Archivos: el orden, la vista, las carpetas y qué pasa con el CIA
static const char *const SV_SORT[4] = {N_("Nombre"), N_("Fecha"), N_("Tamaño"), N_("Tipo")};
static const char *const SV_GROUP[5] = {N_("Ninguno"), N_("Tipo"), N_("Fecha"), N_("Tamaño"), N_("Color")};

static void set_files(bool live)
{
	tab_header(_("Archivos"), true);
	SRow r[6];
	memset(r, 0, sizeof r);
	r[0] = (SRow){.cap = _("Orden y vista"), .kind = SG_NAV, .ic = IC_SORT, .t = _("Ordenar por"), .val = _(SV_SORT[V.f_sort % 4]),
	              .st = V.f_desc ? _("Orden inverso") : NULL,
	              .desc = _("El orden de los archivos y las carpetas. Si vuelves a elegir el mismo, se invierte el orden.")};
	r[1] = (SRow){.kind = SG_NAV, .ic = IC_LIST, .t = _("Agrupar por"), .val = _(SV_GROUP[V.f_group % 5]),
	              .desc = _("Agrupa los archivos en secciones según su tipo, fecha, tamaño o color.")};
	r[2] = (SRow){.kind = SG_TAP, .ic = IC_GRID, .t = _("Vista"), .val = V.f_grid ? _("Iconos") : _("Lista"),
	              .desc = _("Los archivos en una lista o en una cuadrícula de iconos. Tócalo para cambiar.")};
	r[3] = (SRow){.cap = _("Carpetas"), .kind = SG_TOG, .ic = IC_SHIELD, .t = _("Separar sistema"), .s = _("Nintendo 3DS, luma y otras"), .on = V.f_sysapart,
	              .st = on_off(V.f_sysapart), .stc = V.f_sysapart ? T.ok : T.text3,
	              .desc = _("Las carpetas del sistema van en su propio apartado, separadas de las tuyas.")};
	r[4] = (SRow){.kind = SG_TOG, .ic = IC_STAR, .t = _("Destacados primero"), .s = _("Los que tienen color"), .on = V.f_pin,
	              .st = on_off(V.f_pin), .stc = V.f_pin ? T.ok : T.text3,
	              .desc = _("Las carpetas y los archivos que marcas con un color desde la web aparecen en primer lugar.")};
	r[5] = (SRow){.cap = _("Al instalar un CIA"), .kind = SG_TOG, .ic = IC_TRASH, .t = _("Borrar el .cia al terminar"), .on = V.ins_del,
	              .st = on_off(V.ins_del), .stc = V.ins_del ? T.ok : T.text3,
	              .desc = _("Al instalar un CIA que recibes, el archivo .cia se borra después para liberar espacio. También puedes cambiarlo en la pantalla de instalación.")};
	switch (srows(r, 6, live)) {
	case 0:
	case 1: {
		int k = cur_list()->sel;
		SV.sh_kind = k, SV.sh_open = SV.sh_just = true, SV.sh_sel = k ? V.f_group : V.f_sort;
		break;
	}
	case 2: f_set_view(-1, -1, -1, !V.f_grid); break;
	case 3: f_toggle(&G.f_sysapart); break;
	case 4: f_toggle(&G.f_pin); break;
	case 5: set_flag(&G.ins_del); break;
	}
}

// la hoja para elegir el orden (otra vez el mismo: al revés) o cómo agrupar
static void set_sheet(void)
{
	bool grp = SV.sh_kind == 1;
	int n = grp ? 5 : 4, cur = grp ? V.f_group : V.f_sort;
	IconId ic[5];
	const char *lab[5];
	u32 col[5];
	for (int i = 0; i < n; i++) {
		lab[i] = _(grp ? SV_GROUP[i] : SV_SORT[i]);
		ic[i] = i != cur ? (grp ? IC_LIST : IC_SORT) : grp ? IC_CHECK : V.f_desc ? IC_DOWN : IC_UP;
		col[i] = i == cur ? T.accent : T.text;
	}
	int h = sheet_list(&SV.sh_open, &SV.sh_just, &SV.sh_anim, &SV.sh_sel, grp ? _("Agrupar por") : _("Ordenar por"), ic, lab, col, n);
	if (h < 0)
		return;
	if (grp)
		f_set_view(-1, -1, h, -1);
	else if (h == V.f_sort)
		f_set_view(-1, !V.f_desc, -1, -1);
	else
		f_set_view(h, -1, -1, -1);
}

// ---- Música: el ecualizador y la tapa cerrada
static void set_music(bool live)
{
	tab_header(_("Música"), true);
	SRow r[2];
	memset(r, 0, sizeof r);
	int eq = music_eq();
	r[0] = (SRow){.cap = _("Sonido"), .kind = SG_NAV, .ic = IC_SORT, .t = _("Ecualizador"), .val = eq >= 0 && eq < MU_EQ_N ? _(EQ_NAMES[eq]) : NULL,
	              .desc = _("Ajusta los graves, los medios y los agudos con cinco barras, o elige un preajuste. Los cambios se aplican al instante.")};
	r[1] = (SRow){.cap = _("Con la tapa cerrada"), .kind = SG_TOG, .ic = IC_SPEAKER, .t = _("Seguir sonando"), .s = _("La consola no entra en reposo mientras suena"),
	              .on = V.mu_lid, .st = on_off(V.mu_lid), .stc = V.mu_lid ? T.ok : T.text3,
	              .desc = _("Al cerrar la tapa, la música sigue sonando. Si lo desactivas, se pausa y la consola entra en reposo.")};
	switch (srows(r, 2, live)) {
	case 0: EQB.open = EQB.just = true; break;
	case 1: set_flag(&G.mu_lid); break;
	}
}

// ---- Nube: la cuenta y lo que se sube solo
static void set_cloud(bool live)
{
	tab_header(_("Nube"), true);
	static float at = -100;
	if (g_time - at > 1)
		at = g_time, cloud_get(&CLU.info);
	const CloudInfo *ci = &CLU.info;
	bool on = ci->st == CLS_ON;
	char fr[80] = "";
	cl_free_text(fr, sizeof fr);
	SRow r[3];
	memset(r, 0, sizeof r);
	if (on)
		r[0] = (SRow){.cap = "OneDrive", .kind = SG_NAV, .avatar = true, .ic = IC_CLOUD, .t = ci->email[0] ? ci->email : ci->name, .s = fr,
		              .desc = _("Tu cuenta de OneDrive. Tócala para abrir la Nube y ver tus archivos.")};
	else
		r[0] = (SRow){.cap = "OneDrive", .kind = SG_NAV, .ic = IC_CLOUD, .t = _("Conectar OneDrive"),
		              .desc = _("Abre la Nube para conectar tu cuenta de OneDrive.")};
	r[1] = (SRow){.cap = _("Subida automática"), .kind = SG_TOG, .ic = IC_CAMERA, .t = _("Las capturas nuevas"), .on = on && ci->caps, .dim = !on,
	              .s = ci->caps ? _("Al instante, en /i3DS/Capturas") : _("Desactivado"), .st = on_off(on && ci->caps), .stc = on && ci->caps ? T.ok : T.text3,
	              .desc = _("Cada captura de pantalla nueva se sube automáticamente a la carpeta i3DS de OneDrive.")};
	r[2] = (SRow){.kind = SG_TOG, .ic = IC_GAMEPAD, .t = _("Las partidas"), .on = on && ci->saves, .dim = !on,
	              .s = ci->saves ? _("Checkpoint y JKSM, en /i3DS/Partidas") : _("Desactivado"), .st = on_off(on && ci->saves), .stc = on && ci->saves ? T.ok : T.text3,
	              .desc = _("Las copias de tus partidas de Checkpoint y JKSM se suben automáticamente a la carpeta i3DS de OneDrive.")};
	switch (srows(r, 3, live)) {
	case 0: hm_launch(AP_CLOUD); break;
	case 1:
		cloud_set_caps(!ci->caps);
		CLU.info.caps = !ci->caps;
		break;
	case 2: {
		bool s = !ci->saves;
		cloud_set_saves(s);
		CLU.info.saves = s;
		if (s)
			toast_icon(_("Copia de partidas activada"), IC_GAMEPAD, T.ok);
		break;
	}
	}
}

// ---- Compartir: mis apps, las de confianza y las otras 3DS abiertas
static void set_share(bool live)
{
	tab_header(_("Compartir"), true);
	sv_share_refresh(true);
	static float st_t = -100;
	if (g_time - st_t > 1)
		st_t = g_time, SV.nsess = ot_sessions(SV.sess, 16);
	int shared = 0, trusted = 0;
	for (int i = 0; i < SV.napps; i++)
		shared += !SV.apps[i].hidden;
	for (int i = 0; i < SV.npeers; i++)
		trusted += SV.peers[i].paired && SV.peers[i].trusted;
	char v0[32], v1[16], v2[16];
	snprintf(v0, sizeof v0, _("%d de %d"), shared, SV.napps);
	snprintf(v1, sizeof v1, "%d", trusted);
	snprintf(v2, sizeof v2, "%d", SV.nsess);
	SRow r[3];
	memset(r, 0, sizeof r);
	r[0] = (SRow){.cap = _("Contenido compartido"), .kind = SG_NAV, .ic = IC_GEM, .t = _("Mis apps"), .val = v0,
	              .desc = _("Elige qué apps de esta consola pueden solicitar otras 3DS.")};
	r[1] = (SRow){.cap = _("Otras consolas"), .kind = SG_NAV, .ic = IC_SHIELD, .t = _("De confianza"), .s = _("Sus solicitudes se envían sin confirmación"), .val = v1,
	              .desc = _("Cuando una consola de confianza solicita una app, se envía sin pedir confirmación. Las demás requieren tu aprobación.")};
	r[2] = (SRow){.kind = SG_NAV, .ic = IC_3DS, .t = _("Otras 3DS abiertas"), .s = _("Acceso sin PIN"), .val = v2,
	              .desc = _("Las 3DS a las que ya accediste desde Móvil y PC. Mientras estén en esta lista, podrás acceder sin introducir su PIN ni escanear su QR.")};
	int h = srows(r, 3, live);
	if (h == 0)
		set_open(PAGE_SHAPPS, 0);
	else if (h == 1)
		set_open(PAGE_TRUST, 0);
	else if (h == 2)
		set_open(PAGE_OTHERS, 0);
}

static void set_apps(bool live)
{
	tab_header(_("Mis apps"), true);
	sv_share_refresh(true);
	if (!SV.napps) {
		g_fa = f_stagger(SV.enter, 0);
		empty_state(IC_GEM, _("No hay apps para compartir"), _("Las apps instaladas que se pueden compartir aparecerán aquí."));
		g_fa = 1;
		return;
	}
	static SRow r[SHARE_ITEMS];
	int n = SV.napps < SHARE_ITEMS ? SV.napps : SHARE_ITEMS;
	memset(r, 0, sizeof r);
	for (int i = 0; i < n; i++) {
		const ShareItem *it = &SV.apps[i];
		r[i] = (SRow){.cap = i ? NULL : _("Disponibles para solicitar"), .kind = SG_TOG, .ic = IC_GEM, .tex = SV.atex[i].ok ? &SV.atex[i] : NULL, .t = it->name,
		              .s = it->author[0] ? it->author : NULL, .on = !it->hidden, .st = it->hidden ? _("No se comparte") : _("Se comparte"),
		              .stc = it->hidden ? T.text3 : T.ok, .tcap = _("Mis apps"),
		              .desc = _("Si está activado, otras 3DS pueden solicitar esta app. Si no, no la verán.")};
	}
	int h = srows(r, n, live);
	if (h >= 0) {
		ShareItem *it = &SV.apps[h];
		it->hidden = !it->hidden;
		share_hide(it->path, it->hidden);
	}
}

static void set_trust(bool live)
{
	tab_header(_("De confianza"), true);
	sv_share_refresh(false);
	int idx[SHARE_PEERS], n = 0;
	for (int i = 0; i < SV.npeers; i++)
		if (SV.peers[i].paired)
			idx[n++] = i;
	if (!n) {
		g_fa = f_stagger(SV.enter, 0);
		empty_state(IC_SHIELD, _("Ninguna consola vinculada"), _("Vincula otra 3DS desde Compartir para poder marcarla como de confianza."));
		g_fa = 1;
		return;
	}
	SRow r[SHARE_PEERS];
	memset(r, 0, sizeof r);
	for (int k = 0; k < n; k++) {
		const SharePeer *p = &SV.peers[idx[k]];
		r[k] = (SRow){.cap = k ? NULL : _("Consolas vinculadas"), .kind = SG_TOG, .ic = IC_3DS, .t = p->name[0] ? p->name : "3DS",
		              .s = p->online ? _("Conectada") : _("Sin conexión"), .on = p->trusted, .tcap = _("De confianza"),
		              .st = p->trusted ? _("De confianza") : _("Requiere confirmación"), .stc = p->trusted ? T.ok : T.text3,
		              .desc = _("Si está activado, las apps que solicite esta consola se enviarán sin pedir confirmación.")};
	}
	int h = srows(r, n, live);
	if (h < 0)
		return;
	const SharePeer *p = &SV.peers[idx[h]];
	char t[120];
	SH.trust_peer = idx[h], SH.trust_on = !p->trusted;
	if (SH.trust_on) {
		snprintf(t, sizeof t, _("¿Marcar «%s» como de confianza?"), p->name[0] ? p->name : "3DS");
		dialog_open(DLG_SHTRUST, t, _("Las apps que solicite se enviarán sin pedir confirmación."), _("Marcar"), false);
	} else {
		snprintf(t, sizeof t, _("¿Quitar «%s» de las consolas de confianza?"), p->name[0] ? p->name : "3DS");
		dialog_open(DLG_SHTRUST, t, _("Se te pedirá confirmación para cada app que solicite."), _("Quitar"), false);
	}
	dialog_icon(IC_SHIELD);
}

static void set_others(bool live)
{
	tab_header(_("Otras 3DS abiertas"), true);
	static float st_t = -100;
	if (g_time - st_t > 1 || SV.enter < 0.05f)
		st_t = g_time, SV.nsess = ot_sessions(SV.sess, 16);
	int n = SV.nsess;
	if (!n) {
		g_fa = f_stagger(SV.enter, 0);
		empty_state(IC_3DS, _("Ninguna 3DS abierta"), _("Cuando accedas a otra 3DS desde Móvil y PC, aparecerá aquí y la próxima vez podrás acceder sin PIN."));
		g_fa = 1;
		return;
	}
	SRow r[16];
	char s[16][64];
	memset(r, 0, sizeof r);
	for (int i = 0; i < n; i++) {
		char w[32] = "";
		if (SV.sess[i].when)
			sh_when_short(SV.sess[i].when, w, sizeof w);
		snprintf(s[i], sizeof s[i], _("Última vez: %s"), w);
		r[i] = (SRow){.cap = i ? NULL : _("Acceso sin PIN"), .kind = SG_BTN, .ic = IC_3DS, .t = SV.sess[i].name[0] ? SV.sess[i].name : "3DS",
		              .s = SV.sess[i].when ? s[i] : NULL, .btn = _("Olvidar"), .tcap = _("Otras 3DS abiertas"),
		              .desc = _("Mientras esté en esta lista, podrás acceder sin introducir su PIN ni escanear su QR.")};
	}
	int h = srows(r, n, live);
	g_fa = f_stagger(SV.enter, 1);
	wrap_center(_("Si la olvidas, la próxima vez se te pedirá su PIN o su QR."), BOT_W / 2, SV.end_y + 10, 260, TS_SUB, 2, FA(T.text3));
	g_fa = 1;
	if (h >= 0) {
		char m[96];
		snprintf(m, sizeof m, _("Se olvidó «%s»"), SV.sess[h].name[0] ? SV.sess[h].name : "3DS");
		ot_forget(SV.sess[h].id);
		SV.nsess = ot_sessions(SV.sess, 16);
		toast_icon(m, IC_3DS, T.text2);
	}
}

// ---- Centro de control: qué botones salen
static void set_cc(bool live)
{
	tab_header(_("Centro de control"), true);
	static int n3 = -1;
	if (n3 < 0) {
		bool b = false;
		APT_CheckNew3DS(&b);
		n3 = b;
	}
	const char *nm[CC_N] = {_("Servidor"), _("Código QR"), n3 ? _("Modo rápido") : _("Reducir movimiento"), _("Sonido"), _("Reproductor"),
	                        _("Brillo"), _("Reconocer canciones"), _("Tema"), _("Descargas")};
	const IconId ic[CC_N] = {IC_WIFI, IC_QR, n3 ? IC_BOLT : IC_SPARK, IC_SPEAKER, IC_NOTE, IC_BULB, IC_MIC, IC_PALETTE, IC_DOWNLOAD};
	SRow r[CC_N];
	memset(r, 0, sizeof r);
	for (int i = 0; i < CC_N; i++) {
		bool on = !(V.cc_hide & (1u << i));
		r[i] = (SRow){.cap = i ? NULL : _("Botones visibles"), .kind = SG_TOG, .ic = ic[i], .t = nm[i], .on = on, .st = on ? _("Visible") : _("Oculto"),
		              .stc = on ? T.ok : T.text3, .desc = _("Si lo ocultas, no aparecerá en el centro de control y su espacio quedará libre.")};
	}
	int h = srows(r, CC_N, live);
	if (h >= 0) {
		state_lock();
		G.cc_hide ^= (u16)(1u << h);
		G.dirty_cfg = true;
		G.rev++;
		memcpy(&V, &G, sizeof G);
		state_unlock();
	}
}

// Restablecer: los ajustes, como venían (los archivos, el PIN, el nombre y las consolas guardadas se quedan)
static void set_reset(void)
{
	bool was_off = V.srv_off;
	state_lock();
	G.lang = 0, G.light = false, G.icon_style = 0;
	G.a11y_text = 0, G.a11y_bold = G.a11y_contrast = G.a11y_motion = G.a11y_shapes = false, G.a11y_sounds = true;
	G.readonly = false, G.protect_sys = true;
	G.mdns = G.fbi_remote = G.shots_live = true;
	G.qr_min = G.srv_off = false;
	G.f_sort = 0, G.f_desc = false, G.f_group = 0, G.f_sysapart = G.f_pin = true, G.f_grid = false, G.ins_del = false;
	G.upd_auto = true, G.mu_lid = true, G.cc_hide = 0;
	G.nw_home = G.upd_6h = true, G.nw_mask = NW_UPD | NW_DL | NW_REQ;
	G.remote_rev++;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
	music_set_eq(MU_EQ_NORMAL);
	music_eq_save();
	i18n_apply(0);
	theme_set(true);
	a11y_apply();
	if (was_off)
		server_set_enabled(true);
	f_reload_keep();
	toast_icon(_("Ajustes restablecidos"), IC_UNDO, T.ok);
}

// una nota al pie de la última tarjeta, centrada (llega con ella)
static void set_foot(const char *t, int g)
{
	float sa = g_fa;
	g_fa = sa * f_stagger(SV.enter, g);
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	wrap_center(t, BOT_W / 2, SV.end_y + 10, BOT_W - 48, TS_SUB, 3, FA(T.text3));
	gfx_clip_off();
	g_fa = sa;
}

// ---- Notificaciones: cuáles llegan también al menú HOME (las manda news.c, en su hilo)
static void set_notif(bool live)
{
	tab_header(_("Notificaciones"), true);
	enum { R_HOME, R_UPD, R_DL, R_REQ, R_SHARE, R_N };
	static const u8 bit[R_N] = {0, NW_UPD, NW_DL, NW_REQ, NW_SHARE};
	const char *lim = _("Solo con i3DS abierta o detrás del menú HOME.");
	SRow r[R_N];
	memset(r, 0, sizeof r);
	bool home = V.nw_home;
	r[R_HOME] = (SRow){.cap = _("En el menú HOME"), .kind = SG_TOG, .ic = IC_HOME, .t = _("También en el menú HOME"),
	                   .s = _("En las Notificaciones de la consola"), .on = home, .st = home ? lim : _("Desactivado"), .stc = T.text3,
	                   .desc = home ? _("Los avisos que elijas llegan a las Notificaciones de la consola y se enciende su luz, aunque estés en otra app del menú HOME.")
	                                : _("Los avisos solo se muestran dentro de i3DS, como banners y en el panel de notificaciones.")};
	r[R_UPD] = (SRow){.cap = _("Qué avisos llegan"), .kind = SG_TOG, .ic = IC_REFRESH, .t = _("Versión nueva de i3DS"), .s = _("Cuando hay una actualización disponible"),
	                  .desc = _("Cuando i3DS encuentra una versión nueva, al abrirla o en la búsqueda de cada 6 horas."), .st = lim, .stc = T.text3};
	r[R_DL] = (SRow){.kind = SG_TOG, .ic = IC_DOWNLOAD, .t = _("Descargas"), .s = _("Terminadas o fallidas"),
	                 .desc = _("Cuando una descarga termina, falla o su comprobación no coincide.")};
	r[R_REQ] = (SRow){.kind = SG_TOG, .ic = IC_LINK, .t = _("Solicitudes"), .s = _("Vinculaciones, solicitudes de apps y envíos"),
	                  .desc = _("Cuando otra 3DS solicita vincularse, pide una app o quiere enviarte archivos. Vuelve a i3DS antes de 2 minutos para responder.")};
	r[R_SHARE] = (SRow){.kind = SG_TOG, .ic = IC_3DS, .t = _("Recibido de otra 3DS"), .s = _("Archivos recibidos por Compartir"),
	                    .desc = _("Cuando finaliza la recepción de algo enviado por Compartir, o si no se pudo recibir.")};
	for (int i = R_UPD; i < R_N; i++) {
		r[i].on = home && (V.nw_mask & bit[i]);
		r[i].dim = !home;
		r[i].tcap = _("Qué avisos llegan");
	}
	int h = srows(r, R_N, live);
	set_foot(_("Solo llegan con i3DS abierta o detrás del menú HOME. Con la app cerrada no puede avisar."), 2);
	if (h == R_HOME)
		set_flag(&G.nw_home);
	else if (h > R_HOME && home) {
		state_lock();
		G.nw_mask ^= bit[h];
		G.dirty_cfg = true;
		G.rev++;
		memcpy(&V, &G, sizeof G);
		state_unlock();
	}
}

// ---- Idioma: el del sistema o uno fijo
static void set_lang(bool live)
{
	tab_header(_("Idioma"), true);
	SRow r[4];
	memset(r, 0, sizeof r);
	for (int i = 0; i < 4; i++) {
		bool sys = i == LSET_SYSTEM, cur = V.lang == i;
		r[i] = (SRow){.cap = i ? NULL : "", .kind = SG_NONE, .ic = sys ? IC_GEAR : IC_GLOBE, .t = lang_setting_name(i),
		              .s = sys ? _("Usa el idioma de la consola") : NULL, .check = cur, .tcap = _("Idioma"),
		              .desc = sys ? _("Usa el idioma de la consola") : NULL, .st = cur ? _("En uso") : NULL, .stc = T.ok};
	}
	int h = srows(r, 4, live);
	if (cur_list()->sel == LSET_SYSTEM)
		util_strlcpy(SV.top_t, _("Sistema"), sizeof SV.top_t);
	if (h < 0)
		return;
	state_lock();
	G.lang = h;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
	i18n_apply(h);
	U.page = PAGE_MAIN; // vuelve a Ajustes con el idioma ya aplicado
	U.list[TAB_SETTINGS].sel = SET_LANG;
}

// ---- Iconos: los cuatro estilos, cada uno con tres iconos de muestra
static void set_icons(bool live)
{
	tab_header(_("Iconos"), true);
	SRow r[IS_COUNT];
	memset(r, 0, sizeof r);
	for (int i = 0; i < IS_COUNT; i++) {
		bool cur = V.icon_style == i;
		r[i] = (SRow){.cap = i ? NULL : "", .kind = SG_NONE, .prev = i + 1, .t = icon_style_name(i), .s = icon_style_sub(i), .check = cur,
		              .tcap = _("Iconos"), .desc = icon_style_desc(i), .st = cur ? _("En uso") : NULL, .stc = T.ok};
	}
	int h = srows(r, IS_COUNT, live);
	SV.top_bot = 150; // (debajo, la muestra del inicio)
	set_foot(_("Se aplica al instante en el inicio. En la pantalla superior se muestra una vista previa."), 1);
	if (h < 0 || V.icon_style == h)
		return;
	state_lock();
	G.icon_style = h;
	G.dirty_cfg = true;
	G.rev++;
	memcpy(&V, &G, sizeof G);
	state_unlock();
}

// ---- Accesibilidad: el texto, la pantalla y el sonido
static void set_a11y(bool live)
{
	tab_header(_("Accesibilidad"), true);
	SRow r[AX_COUNT];
	memset(r, 0, sizeof r);
	char now[64];
	snprintf(now, sizeof now, _("Ahora: %s"), ax_text_name(V.a11y_text));
	r[AX_TEXT] = (SRow){.cap = _("Texto"), .kind = SG_NAV, .ic = IC_TEXTSIZE, .t = _("Texto más grande"), .s = _("A para cambiar el tamaño"),
	                    .val = ax_text_name(V.a11y_text), .st = now,
	                    .desc = _("Aumenta el tamaño del texto en toda la app. El texto que no quepa se desplaza para leerlo completo o continúa en la línea siguiente.")};
	r[AX_BOLD] = (SRow){.kind = SG_TOG, .ic = IC_FONT, .t = _("Texto en negrita"), .s = _("Todo el texto más grueso"), .on = V.a11y_bold,
	                    .st = on_off(V.a11y_bold), .stc = V.a11y_bold ? T.ok : T.text3,
	                    .desc = _("Dibuja todo el texto más grueso, para leerlo mejor en las pantallas pequeñas.")};
	r[AX_CONTRAST] = (SRow){.cap = _("Pantalla"), .kind = SG_TOG, .ic = IC_PALETTE, .t = _("Aumentar contraste"), .s = _("Textos y líneas más marcados"),
	                        .on = V.a11y_contrast, .st = on_off(V.a11y_contrast), .stc = V.a11y_contrast ? T.ok : T.text3,
	                        .desc = _("Oscurece o aclara los textos secundarios y las líneas para que se distingan mejor del fondo.")};
	r[AX_MOTION] = (SRow){.kind = SG_TOG, .ic = IC_BOLT, .t = _("Reducir movimiento"), .s = _("Sin giros ni texto en movimiento"), .on = V.a11y_motion,
	                      .st = on_off(V.a11y_motion), .stc = V.a11y_motion ? T.ok : T.text3,
	                      .desc = _("Elimina los giros, los pulsos y el desplazamiento automático del texto. Los nombres largos terminan en «...».")};
	r[AX_SHAPES] = (SRow){.kind = SG_TOG, .ic = IC_EDIT, .t = _("Formas de botón"), .s = _("Contornos e interruptores I/O"), .on = V.a11y_shapes,
	                      .st = on_off(V.a11y_shapes), .stc = V.a11y_shapes ? T.ok : T.text3,
	                      .desc = _("Marca con un contorno los botones que solo son texto, y con «I» y «O» si un interruptor está encendido o apagado.")};
	r[AX_SOUNDS] = (SRow){.cap = _("Sonido"), .kind = SG_TOG, .ic = IC_SPEAKER, .t = _("Sonidos de la interfaz"), .s = _("Clics al moverte y confirmar"),
	                      .on = V.a11y_sounds, .st = on_off(V.a11y_sounds), .stc = V.a11y_sounds ? T.ok : T.text3,
	                      .desc = _("Un clic suave al moverte con la cruceta, otro al confirmar y otro al volver. Suenan junto a la música, con el volumen de la consola.")};
	switch (srows(r, AX_COUNT, live)) {
	case AX_TEXT: // normal → grande → muy grande → normal
		state_lock();
		G.a11y_text = (G.a11y_text + 1) % 3;
		G.dirty_cfg = true;
		G.rev++;
		memcpy(&V, &G, sizeof G);
		state_unlock();
		a11y_apply();
		break;
	case AX_BOLD: a11y_flag(&G.a11y_bold); break;
	case AX_CONTRAST: a11y_flag(&G.a11y_contrast); break;
	case AX_MOTION: a11y_flag(&G.a11y_motion); break;
	case AX_SHAPES: a11y_flag(&G.a11y_shapes); break;
	case AX_SOUNDS: a11y_flag(&G.a11y_sounds); break;
	}
}

// ---- PIN: uno elegido o uno aleatorio
static void set_pin(bool live)
{
	tab_header(_("PIN"), true);
	SRow r[PIN_COUNT];
	memset(r, 0, sizeof r);
	char now[48];
	snprintf(now, sizeof now, _("PIN actual: %s"), V.pin);
	r[PIN_CUSTOM] = (SRow){.cap = "", .kind = SG_NAV, .ic = IC_KEY, .t = _("Definir un PIN"), .s = _("Cuatro cifras fáciles de recordar"), .st = now,
	                       .tcap = _("PIN"),
	                       .desc = _("Escribe cuatro cifras que te resulten fáciles de recordar. El código QR se renueva con él y los dispositivos ya vinculados siguen conectados.")};
	r[PIN_RANDOM] = (SRow){.kind = SG_NAV, .ic = IC_REFRESH, .t = _("PIN aleatorio nuevo"), .s = _("La consola genera uno aleatorio"), .st = now,
	                       .tcap = _("PIN"),
	                       .desc = _("La consola genera un PIN aleatorio y un nuevo código QR; los anteriores dejan de ser válidos. Los dispositivos ya vinculados siguen conectados.")};
	int h = srows(r, PIN_COUNT, live);
	set_foot(_("Al cambiar el PIN también se renueva el código QR. Los dispositivos vinculados seguirán conectados."), 1);
	if (h == PIN_CUSTOM)
		U.want_pin = true;
	else if (h == PIN_RANDOM)
		dialog_open(DLG_NEWPIN, _("¿Crear un PIN nuevo?"), _("El PIN y el código QR actuales dejarán de funcionar. Los dispositivos vinculados seguirán conectados."),
		            _("Cambiar"), false);
}

// ---- Actualizaciones: buscar e instalar, desde GitHub o desde un archivo de la SD
static void set_update(bool live)
{
	tab_header(_("Actualizaciones"), true);
	enum { R_MAIN, R_FILE, R_AUTO, R_6H, R_N };
	SRow r[R_N];
	memset(r, 0, sizeof r);
	int st = U.upd.st;
	bool busy = st == UPD_DOWNLOADING || st == UPD_INSTALLING || st == UPD_CHECKING, hb = envIsHomebrew();
	char tb[64], sb[64];
	if (st == UPD_AVAILABLE && U.upd.has_file) {
		snprintf(tb, sizeof tb, _("Actualizar a la versión %s"), U.upd.latest);
		r[R_MAIN] = (SRow){.ic = IC_DOWNLOAD, .t = tb, .s = _("Se descarga, se verifica y se instala")};
	} else if (st == UPD_DONE && !hb)
		r[R_MAIN] = (SRow){.ic = IC_REFRESH, .t = _("Reiniciar i3DS"), .s = _("Para usar la nueva versión")};
	else {
		snprintf(sb, sizeof sb, _("Versión instalada: v%s"), APP_VERSION);
		r[R_MAIN] = (SRow){.ic = IC_REFRESH, .t = _("Buscar actualizaciones"), .s = sb};
	}
	r[R_MAIN].cap = "", r[R_MAIN].kind = SG_NAV, r[R_MAIN].dim = busy;
	r[R_FILE] = (SRow){.kind = SG_NAV, .ic = IC_FOLDER, .t = _("Instalar desde un archivo"), .dim = busy,
	                   .s = hb ? _("Un archivo .3dsx de i3DS copiado en la SD") : _("Un archivo CIA de i3DS copiado en la SD")};
	r[R_AUTO] = (SRow){.cap = "", .kind = SG_TOG, .ic = IC_CLOCK, .t = _("Buscar al abrir la app"), .s = _("Consulta GitHub en segundo plano"), .on = V.upd_auto};
	r[R_6H] = (SRow){.kind = SG_TOG, .ic = IC_REFRESH, .t = _("Buscar cada 6 horas"), .s = _("Mientras i3DS esté abierta"), .on = V.upd_6h,
	                 .tcap = _("Actualizaciones"),
	                 .desc = _("Si dejas i3DS abierta o en segundo plano tras el menú HOME, consulta GitHub cada 6 horas. Si hay una versión nueva, te avisa en el menú HOME.")};
	int h = srows(r, R_N, live);
	// arriba, siempre cómo va: el logo con su marca, qué pasa y las versiones
	const char *info = _("i3DS busca versiones nuevas en GitHub y, antes de instalarlas, verifica la integridad del archivo descargado (SHA-256).");
	const char *d = info;
	bool notes = st == UPD_AVAILABLE && U.upd.has_file && U.upd.notes[0];
	if (st == UPD_ERROR)
		d = upd_err_text(U.upd.err);
	else if (st == UPD_DONE)
		d = hb ? _("Cierra i3DS y vuelve a abrirlo para usar la nueva versión.") : _("Reinicia i3DS para usar la nueva versión.");
	else if (st == UPD_AVAILABLE && !U.upd.has_file)
		d = _("Esta versión no incluye el archivo de verificación (Cloud3DS.sha256), por lo que no se puede instalar desde aquí.");
	else if (notes || st == UPD_DOWNLOADING || st == UPD_INSTALLING)
		d = "";
	char v[96];
	if (U.upd.latest[0] && st != UPD_LATEST)
		snprintf(v, sizeof v, _("Instalada: v%s · Última: v%s"), APP_VERSION, U.upd.latest);
	else
		snprintf(v, sizeof v, _("Instalada: v%s"), APP_VERSION);
	SV.top_kind = SG_NONE, SV.top_logo = true, SV.top_style = -1, SV.top_danger = false;
	SV.top_badge = busy ? 1 : st == UPD_LATEST || st == UPD_DONE ? 2 : st == UPD_ERROR ? 3 : st == UPD_AVAILABLE ? 4 : 0;
	util_strlcpy(SV.top_cap, _("Actualizaciones"), sizeof SV.top_cap);
	f_upper(SV.top_cap);
	util_strlcpy(SV.top_t, upd_title(), sizeof SV.top_t);
	util_strlcpy(SV.top_desc, d, sizeof SV.top_desc);
	util_strlcpy(SV.top_st, v, sizeof SV.top_st);
	SV.top_stc = T.text3;
	SV.top_bot = notes ? 128 : st == UPD_DOWNLOADING || st == UPD_INSTALLING ? 150 : 0;
	if (h == R_AUTO) {
		set_flag(&G.upd_auto);
	} else if (h == R_6H) {
		set_flag(&G.upd_6h);
	} else if (h == R_FILE) {
		UL.n = upd_find_local(UL.f, 6);
		if (!UL.n)
			toast_icon(hb ? _("No hay ningún i3DS .3dsx en la SD") : _("No se encontró ningún CIA de i3DS en /cias, /Downloads ni en la raíz de la SD"), IC_INFO, T.warn);
		else
			UL.open = UL.just = true, UL.sel = 0;
	} else if (h == R_MAIN) {
		if (st == UPD_AVAILABLE && U.upd.has_file) {
			char msg[200];
			snprintf(msg, sizeof msg, _("Se descargará la versión %s desde GitHub, se verificará y se instalará. No apagues la consola durante el proceso."),
			         U.upd.latest);
			dialog_open(DLG_UPDATE, _("¿Actualizar i3DS?"), msg, _("Actualizar"), false);
		} else if (st == UPD_DONE) {
			if (!hb) {
				aptSetChainloaderToSelf(); // vuelve a abrir i3DS, ya con la versión nueva
				U.quit = true;
			}
		} else
			upd_check();
	}
}

// ---- Acerca de: i3DS, la ayuda y los enlaces (arriba, su QR)
static void set_about(bool live)
{
	tab_header(_("Acerca de i3DS"), true);
	SRow r[AB_COUNT];
	memset(r, 0, sizeof r);
	r[AB_APP] = (SRow){.cap = "", .kind = SG_CON, .logo = true, .t = "i3DS " APP_VERSION, .s = _("Gracias por usar i3DS"), .tcap = _("Acerca de"),
	                   .desc = _(ABOUT_TEXT)};
	r[AB_REPORT] = (SRow){.cap = _("Ayuda"), .kind = SG_NONE, .qr = true, .ic = IC_EDIT, .t = _("Informar de un problema"),
	                      .s = _("Incluye tu versión y modelo de consola")};
	r[AB_GITHUB] = (SRow){.cap = _("Enlaces"), .kind = SG_NONE, .qr = true, .ic = IC_CODE, .t = "GitHub", .s = _("Código fuente e informes de errores")};
	r[AB_DISCORD] = (SRow){.kind = SG_NONE, .qr = true, .ic = IC_CHAT, .t = "Discord", .s = _("Comunidad y ayuda")};
	r[AB_KOFI] = (SRow){.kind = SG_NONE, .qr = true, .ic = IC_HEART, .t = "Ko-fi", .s = _("Apoyar el desarrollo")};
	srows(r, AB_COUNT, live);
	if (cur_list()->sel == AB_APP) {
		static char st[160];
		snprintf(st, sizeof st, _("v%s · desarrollado por %s"), APP_VERSION, "VENOMSHiNE");
		size_t n = strlen(st);
		snprintf(st + n, sizeof st - n, "\n%s", _("Software libre · licencia GPL-3.0"));
		util_strlcpy(SV.top_t, "i3DS", sizeof SV.top_t);
		util_strlcpy(SV.top_st, st, sizeof SV.top_st);
		SV.top_mw = 250, SV.top_maxd = 9, SV.top_help = _("Para obtener ayuda, contacta por GitHub o Discord.");
	}
}

// arriba, en Acerca de: el QR del enlace elegido y, a su lado, qué es (el informe lleva los datos de la consola)
static bool about_qr_top(float a, float k)
{
	if (U.page != PAGE_ABOUT)
		return false;
	int sel = set_list(PAGE_ABOUT)->sel;
	if (sel <= AB_APP || sel >= AB_COUNT)
		return false;
	bool rep = sel == AB_REPORT;
	int lk = sel - AB_GITHUB;
	const char *url = rep ? rp_url() : LINKS[lk];
	const float Q = 168, G = 22, W = 168, TT = 0.62f;
	float x0 = (TOP_W - (Q + G + W)) / 2, y0 = BODY_Y + (SCR_H - 8 - BODY_Y - Q) / 2, ox = (1 - k) * 12;
	draw_qr(url, x0, y0, Q, a);
	char cap[32];
	util_strlcpy(cap, rep ? _("Ayuda") : _("Enlaces"), sizeof cap);
	f_upper(cap);
	static const char *const NAMES[3] = {"GitHub", "Discord", "Ko-fi"};
	const char *title = rep ? _("Informar de un problema") : NAMES[lk];
	const char *desc[3] = {_("Código fuente y nuevas versiones. Si encuentras un error, puedes notificarlo abriendo una incidencia (issue)."),
	                       _("Únete a la comunidad: soporte, ideas y novedades de cada versión."),
	                       _("Si i3DS te resulta útil, puedes apoyar su desarrollo con una donación.")};
	const char *d = rep ? _("Escanéalo con tu móvil: se abrirá un informe en GitHub con estos datos ya incluidos. Solo tienes que describir el problema.") : desc[lk];
	const float L = text_lineh(TS_SUB);
	int nd = text_wrap_lines(d, W, TS_SUB, 5, 0, 0, 0, false);
	// el enlace: si no cabe, se corta en la última «/» y no a mitad del código
	const char *link = rep ? NULL : url + 8, *cut = link ? strrchr(link, '/') : NULL;
	bool two = link && cut && text_width(link, TS_SUB) > W;
	float extra = rep ? 8 + 2 * (12 + L) + 6 : 8 + L + (two ? 2 : 1) * L;
	float th = 13 + text_lineh(TT) + 4 + nd * L + extra, x = x0 + Q + G + ox, y = y0 + (Q - th) / 2;
	text_draw_clip(cap, x, y, W, TS_CAPS, col_alpha(T.text3, a));
	y += 13;
	text_draw_clip(title, x, y, W, TT, col_alpha(T.text, a));
	y += text_lineh(TT) + 4;
	text_wrap_lines(d, W, TS_SUB, 5, x, y, col_alpha(T.text2, a), true);
	y += nd * L + 8;
	if (rep) { // los datos que van en el informe, de dos en dos
		const char *lab[4] = {_("Versión"), _("Tipo"), _("Consola"), _("Sistema")};
		const char *val[4] = {APP_VERSION, RP.kind, RP.model, RP.sys};
		for (int i = 0; i < 4; i++) {
			float cx = x + (i % 2) * (W / 2), cy = y + (i / 2) * (12 + L + 6);
			char c[32];
			util_strlcpy(c, lab[i], sizeof c);
			f_upper(c);
			text_draw_clip(c, cx, cy, W / 2 - 6, TS_CAPS, col_alpha(T.text3, a));
			text_draw_clip(val[i], cx, cy + 12, W / 2 - 6, TS_SUB, col_alpha(T.text, a));
		}
	} else {
		text_draw_clip(_("Escanéalo con tu móvil"), x, y, W, TS_SUB, col_alpha(T.text3, a));
		y += L;
		if (two) {
			char first[64];
			snprintf(first, sizeof first, "%.*s", (int)(cut - link + 1), link);
			text_draw_clip(first, x, y, W, TS_SUB, col_alpha(T.accent, a));
			text_draw_clip(cut + 1, x, y + L, W, TS_SUB, col_alpha(T.accent, a));
		} else
			text_draw_clip(link, x, y, W, TS_SUB, col_alpha(T.accent, a));
	}
	return true;
}

// arriba, debajo de la fila elegida: la muestra del inicio (Iconos), y las novedades o el progreso (Actualizaciones)
static void set_top_extra(float a, float ox)
{
	if (U.page == PAGE_ICONS) {
		static const int APPS[5] = {AP_FILES, AP_TITLES, AP_DL, AP_CLOUD, AP_SETTINGS};
		int st = SV.top_style >= 0 ? SV.top_style : V.icon_style;
		const float S = 40, G = 22, w = 5 * S + 4 * G;
		icon_preview(st, APPS, 5, (TOP_W - w) / 2 + ox, 158, S, G, true, a);
		return;
	}
	if (U.page != PAGE_UPDATE)
		return;
	int st = U.upd.st;
	if (st == UPD_DOWNLOADING || st == UPD_INSTALLING) {
		const float X = 70 + ox, W = 260;
		float frac = U.upd.total ? (float)((double)U.upd.done / U.upd.total) : 0;
		brand_bar(X, 168, W, 8, frac);
		char s1[24], s2[24], line[80], pc[16];
		util_fmt_size(s1, sizeof s1, U.upd.done);
		util_fmt_size(s2, sizeof s2, U.upd.total);
		snprintf(line, sizeof line, _("%s de %s"), s1, s2);
		snprintf(pc, sizeof pc, "%d %%", (int)(frac * 100 + 0.5f));
		text_draw_clip(line, X, 182, W - 50, TS_SUB, col_alpha(T.text2, a));
		text_draw(pc, X + W - text_width(pc, TS_SUB), 182, TS_SUB, col_alpha(T.text2, a));
		wrap_center(_("No apagues la consola ni cierres i3DS hasta que termine."), TOP_W / 2 + ox, 206, 300, TS_SUB, 2, col_alpha(T.text3, a));
		return;
	}
	if (st != UPD_AVAILABLE || !U.upd.has_file || !U.upd.notes[0])
		return;
	// las novedades de la versión, sin los símbolos de Markdown
	static char notes[1500];
	int o = 0;
	for (const char *p = U.upd.notes; *p && o < (int)sizeof notes - 1; p++) {
		if (*p == '#' || *p == '*' || *p == '`' || *p == '\r' || *p == '_')
			continue;
		notes[o++] = *p;
	}
	notes[o] = 0;
	const float X = 26 + ox, Y = 136, W = TOP_W - 52, H = 96;
	draw_shadow(X, Y + 3, W, H, 14, col_alpha(T.shadow, a));
	draw_surface(X, Y, W, H, 14, a);
	char cap[32];
	util_strlcpy(cap, _("Novedades"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, X + 14, Y + 10, W - 28, TS_CAPS, col_alpha(T.text3, a));
	text_wrap_lines(notes, W - 28, 0.42f, 5, X + 14, Y + 26, col_alpha(T.text2, a), true);
}

// la pantalla de abajo de las páginas de Ajustes por secciones
static void settings_engine(void)
{
	bool live = !g_dialog.open && !SV.sh_open && !EQB.open && !UL.open;
	switch (U.page) {
	case PAGE_LANG: set_lang(live); break;
	case PAGE_ICONS: set_icons(live); break;
	case PAGE_A11Y: set_a11y(live); break;
	case PAGE_PIN: set_pin(live); break;
	case PAGE_UPDATE: set_update(live); break;
	case PAGE_ABOUT: set_about(live); break;
	case PAGE_CONN: set_conn(live); break;
	case PAGE_FSET: set_files(live); break;
	case PAGE_MSET: set_music(live); break;
	case PAGE_CSET: set_cloud(live); break;
	case PAGE_SSET: set_share(live); break;
	case PAGE_SHAPPS: set_apps(live); break;
	case PAGE_TRUST: set_trust(live); break;
	case PAGE_OTHERS: set_others(live); break;
	case PAGE_CCSET: set_cc(live); break;
	case PAGE_NSET: set_notif(live); break;
	default: set_main(live); break;
	}
	if (U.page == PAGE_FSET)
		set_sheet();
	if (U.page == PAGE_MSET)
		eq_bars();
}

// ---- Historial: lo que se ha pasado con esta consola, como un chat (lo de aquí a la derecha, lo suyo a la izquierda)
static void sh_history(void)
{
	const float BH = 34, X = 12;
	static float ys[SHARE_HIST], sep[SHARE_HIST], bw[SHARE_HIST];
	float y = 6;
	long pday = -1;
	for (int i = 0; i < SH.nh; i++) {
		const ShareHist *h = &SH.hist[i];
		long day = (long)(h->when / 86400);
		sep[i] = -1;
		if (day != pday)
			sep[i] = y, y += 22, pday = day;
		ys[i] = y;
		y += BH + 18;
		char t[96], s[96], sz[24];
		sh_hist_title(h, t, sizeof t);
		util_fmt_size(sz, sizeof sz, h->size);
		snprintf(s, sizeof s, h->size ? "%s · %s" : "%s", sh_hist_word(h), sz);
		bw[i] = clampf(fmaxf(text_width(t, TS_BODY), text_width(s, TS_SUB)) + 52, 120, 236);
	}
	float total = y;
	List *l = &SH.hl;
	if (SH.hist_bottom && SH.nh) { // al entrar: abajo del todo, en lo último
		SH.hist_bottom = false;
		l->sel = SH.nh - 1;
		l->off = l->target = fmaxf(0, total + QR_PAD - VIEW_H);
	}
	list_update_v(l, SH.nh, ys, BH, total, 0);
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	if (!SH.nh) {
		char tx[200];
		snprintf(tx, sizeof tx, _("Aquí aparecerá todo lo que le envíes a %s y todo lo que recibas de ella."), sh_name(SH.cat_peer));
		sh_empty(IC_CHAT, false, false, _("Aún no hay transferencias"), tx, VIEW_Y + 14);
		gfx_clip_off();
		return;
	}
	float y0 = VIEW_Y - l->off, k0 = f_stagger(SH.enter, 0);
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H && !g_dialog.open;
	int menu = -1;
	time_t now = time(NULL);
	long today = (long)(now / 86400);
	for (int i = 0; i < SH.nh; i++) {
		const ShareHist *h = &SH.hist[i];
		float by = y0 + ys[i];
		if (by + BH + 40 < VIEW_Y || by - 30 > VIEW_Y + VIEW_H)
			continue;
		g_fa = k0;
		if (sep[i] >= 0) { // el día
			char d[40];
			long day = (long)(h->when / 86400);
			if (day == today)
				util_strlcpy(d, _("Hoy"), sizeof d);
			else if (day == today - 1)
				util_strlcpy(d, _("Ayer"), sizeof d);
			else
				util_fmt_when(d, sizeof d, h->when);
			f_upper(d);
			float dw = text_width(d, TS_CAPS) + 16, sy = y0 + sep[i] + 3;
			draw_rrect(BOT_W / 2 - dw / 2, sy, dw, 14, 7, FA(T.dark ? T.surface2 : col_lerp(T.bg, 0xFF000000, 0.06f)));
			text_draw_center(d, BOT_W / 2, sy + 7 - text_lineh(TS_CAPS) / 2, TS_CAPS, FA(T.text3));
		}
		float w = bw[i], bx = h->out ? BOT_W - X - w : X;
		bool selected = l->sel == i, pr = inview && touch_in(bx, by, w, BH);
		u32 fg = h->out ? T.on_fill : T.text, fg2 = h->out ? col_alpha(T.on_fill, 0.7f) : T.text2;
		if (h->st == HS_REFUSED || h->st == HS_FAIL)
			fg2 = h->out ? col_lerp(T.danger, 0xFFFFFFFF, 0.25f) : T.danger;
		if (h->out) {
			draw_shadow(bx, by + 2, w, BH, 12, FA(col_alpha(T.shadow, 0.6f)));
			draw_rrect(bx, by, w, BH, 12, FA(pr ? col_lerp(T.fill, T.text3, 0.25f) : T.fill));
		} else {
			draw_shadow(bx, by + 2, w, BH, 12, FA(col_alpha(T.shadow, 0.6f)));
			draw_surface(bx, by, w, BH, 12, g_fa);
			if (pr)
				draw_rrect(bx, by, w, BH, 12, FA(col_alpha(T.text, 0.06f)));
		}
		if (selected && U.buttons)
			draw_rrect_outline(bx - 3, by - 3, w + 6, BH + 6, 14, 1.5f, FA(T.accent));
		Texture *tex;
		IconId ic;
		u32 col;
		sh_hist_icon(h, &tex, &ic, &col);
		if (tex)
			draw_texture_round(tex, bx + 6, by + 5, 24, 24, 6, g_fa);
		else
			draw_rrect(bx + 6, by + 5, 24, 24, 6, FA(col_alpha(col, h->out ? 0.35f : 0.18f))), draw_icon(ic, bx + 18, by + 17, 13, FA(h->out ? T.on_fill : col));
		char t[96], s[96], sz[24], tm[16];
		sh_hist_title(h, t, sizeof t);
		util_fmt_size(sz, sizeof sz, h->size);
		snprintf(s, sizeof s, h->size ? "%s · %s" : "%s", sh_hist_word(h), sz);
		g_clip_ell = !selected;
		text_draw_clip(t, bx + 38, by + 3, w - 46, TS_BODY, FA(fg));
		text_draw_clip(s, bx + 38, by + 19, w - 46, TS_SUB, FA(fg2));
		g_clip_ell = false;
		time_t ts = (time_t)h->when;
		struct tm tmv;
		gmtime_r(&ts, &tmv);
		snprintf(tm, sizeof tm, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
		if (h->out)
			text_draw_right(tm, bx + w - 4, by + BH + 3, 0.36f, FA(T.text3));
		else
			text_draw(tm, bx + 4, by + BH + 3, 0.36f, FA(T.text3));
		if (inview && tap(bx, by, w, BH)) {
			if (selected)
				menu = i;
			else
				l->sel = i;
		}
	}
	g_fa = 1;
	gfx_clip_off();
	if (U.buttons && !g_dialog.open && (g_kdown & (KEY_A | KEY_Y)))
		menu = l->sel;
	if (menu >= 0)
		l->sel = menu, sh_menu(2, menu);
}

// abrir en Archivos algo recibido: su carpeta, con él elegido (la de Recibidos, por dentro)
static void sh_open_in_files(const char *path)
{
	char dir[256], nm[256] = "";
	util_strlcpy(dir, path, sizeof dir);
	if (strcmp(path, SHARE_RECV_DIR)) {
		char *b = strrchr(dir, '/');
		util_strlcpy(nm, b ? b + 1 : "", sizeof nm);
		if (b && b != dir)
			*b = 0;
		else
			util_strlcpy(dir, "/", sizeof dir);
	}
	hm_launch(AP_FILES);
	f_load(dir);
	for (int i = 0; nm[0] && i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
			F.sel = i;
			F.target = fmaxf(0, F.v[i].y - VIEW_H / 2);
		}
}

// ---- vinculando: los pasos en la otra consola y «Cancelar»
static void sh_pair_bottom(const char *code, int pp)
{
	char t[96];
	snprintf(t, sizeof t, _("Vinculando con %s"), sh_name(pp));
	tab_header_w(t, false, BOT_W - 60);
	char cap[48];
	util_strlcpy(cap, _("En la otra consola"), sizeof cap);
	f_upper(cap);
	g_fa = f_stagger(SH.enter, 0);
	f_caps(cap, 24, VIEW_Y + 4, BOT_W - 48);
	const float X = 12, W = BOT_W - 24, Y = VIEW_Y + 20, RH = 40;
	f_card(X, Y, W, 2 * RH, 14);
	char s1[96];
	snprintf(s1, sizeof s1, _("Comprueba que muestra el código %s"), code);
	const char *st[2] = {s1, _("Pulsa «Vincular» en su aviso")};
	for (int i = 0; i < 2; i++) {
		float k = f_stagger(SH.enter, i + 1), dx = (1 - k) * 20, ry = Y + i * RH;
		g_fa = k;
		if (i)
			draw_rect(X + 40, ry, W - 48, 1, FA(T.divider));
		char n[4];
		snprintf(n, sizeof n, "%d", i + 1);
		float cx = X + 22 + dx, cy = ry + RH / 2;
		if (!i) {
			draw_circle(cx, cy, 11, FA(T.fill));
			text_draw_center(n, cx, cy - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.on_fill));
		} else {
			draw_ring(cx, cy, 10.4f, 1.3f, FA(T.text3));
			text_draw_center(n, cx, cy - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.text2));
		}
		text_draw_clip(st[i], X + 44 + dx, cy - text_lineh(TS_BODY) / 2, W - 56, TS_BODY, FA(T.text));
	}
	g_fa = f_stagger(SH.enter, 3);
	wrap_center(_("Solo es necesario la primera vez. Después, cada consola podrá ver las apps de la otra."), BOT_W / 2, Y + 2 * RH + 10, 270, TS_SUB, 2, FA(T.text2));
	g_fa = f_stagger(SH.enter, 4);
	if (f_btn(70, Y + 2 * RH + 46, BOT_W - 140, 30, GLYPH_B, _("Cancelar"), 1, U.buttons) || (g_kdown & KEY_B))
		share_pair_cancel();
	g_fa = 1;
}

// ---- la hoja de opciones: la cabecera con su icono (o la consola) y las opciones en una tarjeta
static int sh_sheet(Texture *thumb, IconId hic, u32 hcol, bool console, const char *title, const char *sub, const IconId *ic, const char *const *lab, const u32 *col, int n)
{
	SH.om_anim = approach(SH.om_anim, SH.om ? 1 : 0, 14);
	if (SH.om_anim < 0.01f)
		return -1;
	g_sheets_now++;
	const float RH = 34, top = 60, bot = 16;
	float y = f_sheet_bg(SH.om_anim, top + n * RH + bot);
	bool fresh = SH.om_just, live = SH.om && !fresh;
	SH.om_just = false;
	g_fa = ease_out_cubic(SH.om_anim);
	if (console) {
		draw_tile_body(18, y + 18, 30, g_fa);
		draw_icon(IC_3DS, 33, y + 33, 15, FA(T.text));
		text_draw_clip(title, 60, y + 17, BOT_W - 78, TS_BODY, FA(T.text));
		if (sub && *sub)
			text_draw_clip(sub, 60, y + 33, BOT_W - 78, TS_SUB, FA(T.text3));
	} else if (thumb) {
		draw_texture_round(thumb, 18, y + 18, 30, 30, 8, g_fa);
		text_draw_clip(title, 60, y + 17, BOT_W - 78, TS_BODY, FA(T.text));
		if (sub && *sub)
			text_draw_clip(sub, 60, y + 33, BOT_W - 78, TS_SUB, FA(T.text3));
	} else
		f_sheet_head(18, y + 18, hic, hcol, NULL, title, sub, BOT_W - 36);
	if (SH.om_sel >= n)
		SH.om_sel = 0;
	if (U.buttons && live && n) {
		if (g_krepeat & KEY_DOWN) SH.om_sel = (SH.om_sel + 1) % n;
		if (g_krepeat & KEY_UP) SH.om_sel = (SH.om_sel + n - 1) % n;
	}
	int run = f_opts(14, y + top, BOT_W - 28, RH, n, ic, lab, col, NULL, SH.om_sel, live, SH.om_anim);
	g_fa = 1;
	if (!live)
		return -1;
	if (U.buttons && n && (g_kdown & KEY_A))
		run = SH.om_sel;
	if ((g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y))
		SH.om = false, run = -1;
	else if (run >= 0)
		SH.om = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
	g_touch.up = false;
	return run;
}

static void sh_options(void)
{
	IconId ic[4];
	const char *lab[4];
	u32 col[4];
	int act[4], n = 0;
	char title[96] = "", sub[160] = "", l3[120];
	Texture *thumb = NULL;
	IconId hic = IC_FILE;
	u32 hcol = 0;
	bool console = false;
	enum { O_APPS, O_TRUST, O_UNPAIR, O_PAIR, O_REQ, O_HIDE, O_OPEN, O_DEL, O_CLEAR, O_CANCEL };
	int pi = SH.om_kind == 0 && SH.om_i >= 0 && SH.om_i < SH.np ? SH.order[SH.om_i] : -1;
	const SharePeer *op = sh_peer(pi);
	const ShareItem *it = SH.om_kind == 1 && SH.om_i >= 0 && SH.om_i < SH.ni ? &SH.items[SH.om_i] : NULL;
	const ShareHist *h = SH.om_kind == 2 && SH.om_i >= 0 && SH.om_i < SH.nh ? &SH.hist[SH.om_i] : NULL;
	if (op) {
		console = true;
		util_strlcpy(title, sh_name(pi), sizeof title);
		if (op->paired) {
			snprintf(sub, sizeof sub, "%s · %s", _("Vinculada"), op->online ? _("Disponible") : _("No disponible ahora"));
			ic[n] = IC_GRID, lab[n] = _("Ver sus apps"), col[n] = T.text, act[n++] = O_APPS;
			ic[n] = op->trusted ? IC_CLOSE : IC_SHIELD, lab[n] = op->trusted ? _("Quitar de las consolas de confianza") : _("Marcar como de confianza (enviar sin confirmar)"), col[n] = T.text, act[n++] = O_TRUST;
			ic[n] = IC_LOGOUT, lab[n] = _("Desvincular"), col[n] = T.danger, act[n++] = O_UNPAIR;
		} else {
			util_strlcpy(sub, _("Disponible"), sizeof sub);
			ic[n] = IC_LINK, lab[n] = _("Vincular"), col[n] = T.accent, act[n++] = O_PAIR;
		}
	} else if (it) {
		util_strlcpy(title, it->name, sizeof title);
		sh_kind_text(it, sub, sizeof sub);
		thumb = it->has_icon && SH.tex[SH.om_i].ok ? &SH.tex[SH.om_i] : NULL;
		hic = IC_GEM, hcol = T.ok;
		if (SH.level == 1)
			ic[n] = IC_DOWNLOAD, lab[n] = _("Solicitar esta app"), col[n] = T.ok, act[n++] = O_REQ;
		else
			ic[n] = it->hidden ? IC_CHECK : IC_CLOSE, lab[n] = it->hidden ? _("Volver a compartir") : _("No compartir esta app"), col[n] = T.text, act[n++] = O_HIDE;
	} else if (h) {
		sh_hist_title(h, title, sizeof title);
		char when[40];
		util_fmt_when(when, sizeof when, h->when);
		snprintf(sub, sizeof sub, "%s · %s", sh_hist_word(h), when);
		sh_hist_icon(h, &thumb, &hic, &hcol);
		bool dir;
		u64 fsz;
		if (h->st == HS_RUN && h->kind == SH_FILES)
			ic[n] = IC_CLOSE, lab[n] = h->out ? _("Cancelar el envío") : _("Cancelar la recepción"), col[n] = T.danger, act[n++] = O_CANCEL;
		if (!h->out && h->st == HS_OK && h->path[0] && fsx_stat(h->path, &dir, &fsz) == 0)
			ic[n] = IC_FOLDER, lab[n] = _("Abrir en Archivos"), col[n] = T.text, act[n++] = O_OPEN;
		ic[n] = IC_TRASH, lab[n] = _("Borrar del historial"), col[n] = T.text, act[n++] = O_DEL;
		snprintf(l3, sizeof l3, _("Borrar todo el historial con %s"), sh_name(SH.cat_peer));
		ic[n] = IC_TRASH, lab[n] = l3, col[n] = T.danger, act[n++] = O_CLEAR;
	}
	if (!n)
		SH.om = false;
	int r = sh_sheet(thumb, hic, hcol, console, title, sub, ic, lab, col, n);
	if (r < 0)
		return;
	switch (act[r]) {
	case O_APPS: sh_open_peer(pi); break;
	case O_TRUST: sh_ask_trust(pi); break;
	case O_UNPAIR: share_unpair(pi); break;
	case O_PAIR: sh_pair(pi); break;
	case O_REQ:
		share_request(SH.cat_peer, it->id);
		toast_icon(_("Solicitud enviada. La otra consola debe aceptarla."), IC_SEND, T.accent);
		break;
	case O_HIDE: share_hide(it->path, !it->hidden); break;
	case O_OPEN: {
		char p[160];
		util_strlcpy(p, h->path, sizeof p);
		sh_open_in_files(p);
		break;
	}
	case O_DEL: share_hist_del(h->id); break;
	case O_CLEAR: share_hist_clear(sh_peer(SH.cat_peer) ? SH.peers[SH.cat_peer].id : ""); break;
	case O_CANCEL:
		if (h->out)
			share_send_cancel();
		else
			share_recv_cancel();
		break;
	}
}

static void sh_bottom(void)
{
	sh_refresh();
	int pp;
	char code[8];
	int pst = share_pair_state(&pp, code, sizeof code);
	if (pst != SH.pair_seen) { // terminó de vincular: se avisa y, si salió bien, a sus apps
		if (SH.pair_seen == 1 && pst == 2) {
			toast_icon(_("Vinculadas"), IC_LINK, T.ok);
			sh_open_peer(pp);
		} else if (SH.pair_seen == 1 && pst == 3)
			toast_icon(_("La otra consola no aceptó la vinculación"), IC_CLOSE, T.danger), sh_go(-1);
		else if (SH.pair_seen == 1 && pst == 4)
			toast_icon(_("No se pudo conectar con esa consola"), IC_CLOSE, T.danger), sh_go(-1);
		else if (pst == 1)
			sh_go(1);
		SH.pair_seen = pst;
	}
	SH.enter = fminf(1, SH.enter + g_dt / 0.5f);
	bool sheet = SH.om || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	if (pst == 1) // vinculando: los pasos (el código está arriba)
		sh_pair_bottom(code, pp);
	else if (SH.level == 0) {
		tab_header_w("", false, 0);
		const char *opts[2] = {_("Consolas"), _("Mis apps")};
		int r = f_seg(40, 5, 150, 22, opts, 2, SH.view, false, &SH.seg0);
		if (hdr_hit(40, 5, 75, 22))
			r = 0;
		if (hdr_hit(115, 5, 75, 22))
			r = 1;
		if (g_kdown & (KEY_L | KEY_R | KEY_ZL | KEY_ZR))
			r = !SH.view;
		if (r >= 0 && r != SH.view)
			sh_go(r > SH.view ? 1 : -1), SH.view = r, SH.rev = ~0u;
		if (SH.view == 0) { // buscar otra vez y añadir por la IP
			bool h_ref, h_add;
			f_hpill(BOT_W - 8 - 26 - 6, NULL, IC_REFRESH, true, T.text, 0, &h_ref);
			f_hpill(BOT_W - 8, NULL, IC_PLUS, true, T.text, 0, &h_add);
			if (h_ref) {
				share_discover();
				toast_icon(_("Buscando consolas en la Wi-Fi…"), IC_REFRESH, T.accent);
			}
			if (h_add || (g_kdown & KEY_X))
				SH.want_ip = true;
		}
		if ((g_kdown & KEY_B) && !g_dialog.open) {
			if (sheet)
				g_kdown = kd, g_krepeat = kr, g_touch = tc;
			hm_show();
			return;
		}
		sh_refresh();
		if (SH.view == 0)
			sh_consoles();
		else
			sh_apps(true);
	} else {
		// atrás, las tres pestañas y, en Apps, pedir otra vez su lista
		bool bp = touch_in(0, 0, 36, VIEW_Y), back = false;
		draw_rrect(6, 5, 26, 22, 11, col_alpha(T.accent, bp ? 0.35f : 0.18f));
		draw_icon(IC_CHEV_LEFT, 19, 16, 12, T.accent);
		if (!g_dialog.open && hdr_hit(6, 5, 26, 22))
			back = true;
		const char *opts[3] = {_("Apps"), _("Archivos"), _("Historial")};
		int r = f_seg(40, 5, 216, 22, opts, 3, SH.tab, false, &SH.seg1);
		for (int k = 0; k < 3; k++)
			if (hdr_hit(40 + k * 72, 5, 72, 22))
				r = k;
		if (g_kdown & (KEY_R | KEY_ZR))
			r = SH.tab < 2 ? SH.tab + 1 : SH.tab;
		if (g_kdown & (KEY_L | KEY_ZL))
			r = SH.tab > 0 ? SH.tab - 1 : SH.tab;
		if (r >= 0 && r != SH.tab) {
			sh_go(r > SH.tab ? 1 : -1);
			SH.tab = r;
			if (r == SHT_HIST)
				SH.hist_bottom = true;
		}
		if (SH.tab == SHT_APPS) {
			bool h_ref;
			f_hpill(BOT_W - 8, NULL, IC_REFRESH, true, T.text, 0, &h_ref);
			if (h_ref)
				share_open_catalog(SH.cat_peer), sh_go(0);
		}
		if (back || (g_kdown & KEY_B)) {
			if (SH.tab == SHT_FILES && strcmp(SH.dir, "/") && !back)
				sh_files_up();
			else
				SH.level = 0, SH.rev = ~0u, SH.nsel = 0, sh_go(-1);
		}
		sh_refresh();
		if (SH.level == 1) {
			if (SH.tab == SHT_APPS)
				sh_apps(false);
			else if (SH.tab == SHT_FILES)
				sh_files();
			else
				sh_history();
		}
	}
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	sh_options();
}

// ---- Archivos: «Enviar a otra 3DS». Busca las consolas vinculadas que están disponibles ahora y envía lo elegido a la
// que se toque
static struct {
	bool open, just;
	float anim, t0;
	int sel;
	char (*paths)[256];
	int n;
	u64 size;
	int ndir;
	SharePeer peers[SHARE_PEERS];
	int np, avail[SHARE_PEERS], na, npaired;
	u32 rev;
	bool all;      // «Ver todo»: la lista entera en lugar del radar
	int sent;      // a cuál se está enviando (su sitio en peers) o -1
	u32 sent_rev;  // (el envío que es)
	float sent_t;  // desde cuándo se ve cómo acabó
} SXP = {.rev = ~0u, .sent = -1};

static bool sx_is_open(void) { return SXP.open || SXP.anim > 0.01f; }

static void sx_open(void)
{
	if (!MS.n)
		return;
	if (!SXP.paths && !(SXP.paths = malloc(F_MAX * sizeof *SXP.paths)))
		return;
	SXP.n = 0;
	for (int i = 0; i < MS.n; i++)
		if (snprintf(SXP.paths[SXP.n], sizeof SXP.paths[0], "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", MS.nm[i]) < (int)sizeof SXP.paths[0])
			SXP.n++; // (una ruta demasiado larga se queda fuera)
	SXP.size = ms_size(&SXP.ndir);
	share_discover(); // (comprueba también cuáles de las vinculadas responden ahora)
	SXP.t0 = g_time, SXP.rev = ~0u, SXP.sel = 0;
	SXP.all = false, SXP.sent = -1;
	SXP.open = SXP.just = true;
}

// una consola en el radar: el logo de i3DS en redondo, su nombre y por dónde llega; enviando, un aro con lo que va
static void sx_avatar(const SharePeer *p, float cx, float cy, bool hl, bool ring, const ShareXfer *x, float a)
{
	const float R = 22;
	if (hl)
		draw_circle(cx, cy, R + 5, col_alpha(T.accent, 0.25f * a)), draw_ring(cx, cy, R + 4, 1.5f, col_alpha(T.accent, a));
	draw_circle(cx, cy, R + 1, col_alpha(T.surface2, a));
	draw_mark(cx, cy, R * 1.55f, a);
	if (ring && x) {
		if (x->st == SF_RUN && x->total) {
			float f = (float)((double)x->done / x->total);
			draw_ring(cx, cy, R + 4, 3, col_alpha(T.text3, 0.25f * a));
			draw_arc(cx, cy, R + 4, 3, -(float)M_PI / 2, -(float)M_PI / 2 + 2 * (float)M_PI * f, col_alpha(T.accent, a));
		} else if (x->st == SF_PREP || x->st == SF_WAIT || x->st == SF_RUN) {
			float a0 = g_a11y.reduce_motion ? 0 : g_time * 5;
			draw_arc(cx, cy, R + 4, 3, a0, a0 + 1.6f, col_alpha(T.accent, a));
		} else if (x->st == SF_DONE)
			sh_badge(cx + R * 0.72f, cy + R * 0.72f, 8, IC_CHECK, T.ok, a);
		else
			sh_badge(cx + R * 0.72f, cy + R * 0.72f, 8, IC_CLOSE, T.danger, a);
	} else if (p->trusted)
		sh_badge(cx + R * 0.72f, cy + R * 0.72f, 7, IC_SHIELD, T.ok, a);
	text_draw_center_clip(p->name[0] ? p->name : "3DS", cx, cy + R + 7, 96, TS_SUB, col_alpha(T.text, a));
	const char *how = _("Wi-Fi");
	if (ring && x)
		how = x->st == SF_DONE ? _("Enviado") : x->st == SF_REFUSED ? _("Rechazado") : x->st == SF_NOSPACE ? _("Sin espacio")
		    : x->st == SF_FAIL ? _("No se envió") : x->st == SF_CANCELED ? _("Cancelado") : x->st == SF_RUN ? _("Enviando…") : _("Esperando…");
	text_draw_center_clip(how, cx, cy + R + 7 + text_lineh(TS_SUB), 96, TS_SUB,
	                      col_alpha(ring && x && x->st == SF_DONE ? T.ok : ring && x && x->st >= SF_REFUSED ? T.danger : T.text3, a));
}

static void sx_draw(void)
{
	SXP.anim = approach(SXP.anim, SXP.open ? 1 : 0, 14);
	if (SXP.anim < 0.01f)
		return;
	g_sheets_now++;
	if (share_rev() != SXP.rev) {
		SXP.rev = share_rev();
		SXP.np = share_peers(SXP.peers, SHARE_PEERS);
		SXP.na = SXP.npaired = 0;
		for (int i = 0; i < SXP.np; i++) {
			SXP.npaired += SXP.peers[i].paired;
			if (SXP.peers[i].paired && SXP.peers[i].online)
				SXP.avail[SXP.na++] = i;
		}
		for (int i = 3; SXP.sent >= 0 && i < SXP.na; i++) // (a la que se envía, siempre entre las tres de delante)
			if (SXP.avail[i] == SXP.sent) {
				int t = SXP.avail[2];
				SXP.avail[2] = SXP.sent, SXP.avail[i] = t;
			}
	}
	// como AirDrop: hasta tres consolas en un radar y, si hay más, «Ver todo» con la lista entera
	ShareXfer x;
	share_send_state(&x);
	bool sending = SXP.sent >= 0 && x.rev == SXP.sent_rev;
	if (sending && x.st >= SF_DONE && !SXP.sent_t)
		SXP.sent_t = g_time;
	if (sending && SXP.sent_t && g_time - SXP.sent_t > 1.6f && SXP.open) // (acabó: se ve un momento y se cierra)
		SXP.open = false;
	bool list = SXP.all && SXP.na > 3 && !sending;
	const float RH = 36, top = 66, bot = 16, RAD = 104;
	float body = !SXP.na ? 84 : list ? SXP.na * RH : RAD + (SXP.na > 3 ? 30 : 0);
	if (list && top + body + bot > SCR_H - 8)
		body = SCR_H - 8 - top - bot;
	float y = f_sheet_bg(SXP.anim, top + body + bot);
	bool fresh = SXP.just, live = SXP.open && !fresh;
	SXP.just = false;
	g_fa = ease_out_cubic(SXP.anim);
	text_draw_clip(list ? _("Todas tus consolas") : _("Enviar a otra 3DS"), 20, y + 16, BOT_W - 40, 0.56f, FA(T.text));
	char sub[96], sz[24];
	snprintf(sub, sizeof sub, SXP.n == 1 ? _("1 elemento") : _("%d elementos"), SXP.n);
	if (!SXP.ndir && SXP.size) {
		util_fmt_size(sz, sizeof sz, SXP.size);
		snprintf(sub + strlen(sub), sizeof sub - strlen(sub), " · %s", sz);
	}
	text_draw_clip(sub, 20, y + 36, BOT_W - 40, TS_SUB, FA(T.text3));
	char cap[48];
	util_strlcpy(cap, _("Disponibles"), sizeof cap);
	f_upper(cap);
	f_caps(cap, 24, y + top - 14, BOT_W - 48);
	const float X = 14, W = BOT_W - 28;
	float cy = y + top;
	int pick = -1;
	bool see_all = false;
	if (!SXP.na) { // aún nada: buscando, o ninguna disponible
		draw_shadow(X, cy + 2, W, body, 12, FA(col_alpha(T.shadow, 0.6f)));
		draw_surface(X, cy, W, body, 12, g_fa);
		bool searching = g_time - SXP.t0 < 4;
		if (searching) { // las ondas del radar, buscando
			for (int k = 0; k < 3 && !g_a11y.reduce_motion; k++) {
				float ph = fmodf(g_time * 0.7f + k / 3.0f, 1);
				draw_ring(BOT_W / 2, cy + 24, 8 + 22 * ph, 1.2f, FA(col_alpha(T.accent, 0.5f * (1 - ph))));
			}
			draw_mark(BOT_W / 2, cy + 24, 20, g_fa);
		} else
			draw_icon(IC_3DS, BOT_W / 2, cy + 24, 18, FA(T.text3));
		const char *t = searching ? _("Buscando tus consolas…") : SXP.npaired ? _("Ninguna está disponible ahora") : _("Aún no has vinculado ninguna consola");
		const char *s = searching ? "" : SXP.npaired ? _("Abre i3DS en la otra consola, conectada a la misma red Wi-Fi.") : _("Vincúlala desde Compartir.");
		text_draw_center_clip(t, BOT_W / 2, cy + 42, W - 20, TS_BODY, FA(T.text));
		if (*s)
			text_draw_center_clip(s, BOT_W / 2, cy + 60, W - 20, TS_SUB, FA(T.text2));
	} else if (!list) {
		draw_shadow(X, cy + 2, W, body, 12, FA(col_alpha(T.shadow, 0.6f)));
		draw_surface(X, cy, W, body, 12, g_fa);
		int shown = SXP.na < 3 ? SXP.na : 3;
		if (SXP.sel >= shown)
			SXP.sel = 0;
		if (U.buttons && live && !sending) {
			if (g_krepeat & KEY_RIGHT) SXP.sel = (SXP.sel + 1) % shown;
			if (g_krepeat & KEY_LEFT) SXP.sel = (SXP.sel + shown - 1) % shown;
			if ((g_krepeat & KEY_DOWN) && SXP.na > 3) SXP.sel = 3;
			if ((g_krepeat & KEY_UP) && SXP.sel == 3) SXP.sel = 0;
		}
		// las ondas detrás, que salen del centro
		float rcy = cy + 34;
		gfx_clip(X, cy, W, RAD);
		for (int k = 0; k < 3 && !g_a11y.reduce_motion; k++) {
			float ph = fmodf(g_time * 0.35f + k / 3.0f, 1);
			draw_ring(BOT_W / 2, rcy, 20 + 120 * ph, 1, FA(col_alpha(T.accent, 0.22f * (1 - ph))));
		}
		gfx_clip_off();
		float sa = g_fa, colw = W / shown;
		for (int i = 0; i < shown; i++) {
			int pi = SXP.avail[i];
			const SharePeer *p = &SXP.peers[pi];
			float k = f_stagger(SXP.anim, i + 1), ax = X + colw * (i + 0.5f), ay = rcy + (1 - k) * 8;
			g_fa = sa * k;
			bool me = sending && pi == SXP.sent;
			bool hl = !sending && ((U.buttons && SXP.sel == i) || (live && touch_in(ax - colw / 2, cy, colw, RAD)));
			sx_avatar(p, ax, ay, hl, me, me ? &x : NULL, g_fa * (sending && !me ? 0.4f : 1));
			if (live && !sending && (tap(ax - colw / 2, cy, colw, RAD) || (U.buttons && SXP.sel == i && (g_kdown & KEY_A))))
				pick = pi;
		}
		g_fa = sa;
		if (SXP.na > 3) { // «Ver todo (N)»
			char va[48];
			snprintf(va, sizeof va, _("Ver todo (%d)"), SXP.na);
			float vw = text_width(va, TS_SUB) + 24, vx = BOT_W / 2 - vw / 2, vy = cy + RAD + 2;
			bool vh = (U.buttons && SXP.sel == 3) || (live && touch_in(vx, vy, vw, 24));
			draw_rrect(vx, vy, vw, 22, 11, FA(vh ? col_alpha(T.accent, 0.25f) : T.surface2));
			if (U.buttons && SXP.sel == 3)
				draw_rrect_outline(vx, vy, vw, 22, 11, 1.5f, FA(T.accent));
			text_draw_center(va, BOT_W / 2, vy + 11 - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.accent));
			see_all = live && !sending && (tap(vx, vy, vw, 24) || (U.buttons && SXP.sel == 3 && (g_kdown & KEY_A)));
		}
	} else { // la lista entera
		draw_shadow(X, cy + 2, W, body, 12, FA(col_alpha(T.shadow, 0.6f)));
		draw_surface(X, cy, W, body, 12, g_fa);
		if (SXP.sel >= SXP.na)
			SXP.sel = 0;
		if (U.buttons && live) {
			if (g_krepeat & KEY_DOWN) SXP.sel = (SXP.sel + 1) % SXP.na;
			if (g_krepeat & KEY_UP) SXP.sel = (SXP.sel + SXP.na - 1) % SXP.na;
		}
		int fit = (int)(body / RH), first = SXP.sel >= fit ? SXP.sel - fit + 1 : 0;
		float sa = g_fa;
		for (int i = first; i < SXP.na && i < first + fit; i++) {
			const SharePeer *p = &SXP.peers[SXP.avail[i]];
			int v = i - first;
			float k = f_stagger(SXP.anim, v + 1), ry = cy + v * RH + (1 - k) * 6;
			g_fa = sa * k;
			if (v)
				draw_rect(X + 42, cy + v * RH, W - 48, 1, FA(T.divider));
			bool hl = (U.buttons && SXP.sel == i) || (live && touch_in(X, ry, W, RH));
			if (hl)
				f_hl(X + 4, ry + 2, W - 8, RH - 4, 9, U.buttons && SXP.sel == i);
			draw_circle(X + 22, ry + 18, 13, FA(T.surface2));
			draw_mark(X + 22, ry + 18, 20, g_fa);
			text_draw_clip(p->name[0] ? p->name : "3DS", X + 42, ry + 3, W - 70, TS_BODY, FA(T.text));
			text_draw_clip(p->trusted ? _("Wi-Fi · De confianza") : _("Wi-Fi"), X + 42, ry + 19, W - 70, TS_SUB, FA(T.text3));
			draw_icon(IC_SEND, X + W - 18, ry + RH / 2, 11, FA(T.accent));
			if (live && (tap(X, ry, W, RH) || (U.buttons && SXP.sel == i && (g_kdown & KEY_A))))
				pick = SXP.avail[i];
		}
		g_fa = sa;
	}
	g_fa = 1;
	if (!live)
		return;
	if (see_all) {
		SXP.all = true, SXP.sel = 0;
	} else if (pick >= 0) {
		const char *pp[F_MAX];
		for (int i = 0; i < SXP.n; i++)
			pp[i] = SXP.paths[i];
		if (share_send_files(pick, pp, SXP.n)) {
			share_send_state(&x);
			SXP.sent = pick, SXP.sent_rev = x.rev, SXP.sent_t = 0;
			SXP.all = false; // (se ve en el radar, con su aro)
			for (int i = 0; i < SXP.na; i++) // (la elegida, entre las tres de delante)
				if (SXP.avail[i] == pick && i >= 3) {
					int t = SXP.avail[2];
					SXP.avail[2] = pick, SXP.avail[i] = t;
				}
			ms_end();
		} else
			toast_icon(_("Ya se está enviando algo. Espera a que termine."), IC_CLOSE, T.danger);
	} else if ((g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y)) {
		if (SXP.all && (g_kdown & KEY_B))
			SXP.all = false, SXP.sel = 0;
		else
			SXP.open = false; // (lo que se envía sigue: se avisa al acabar)
	}
	g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
	g_touch.up = false;
}

/* ------------------------------------------------------------ inicio por aplicaciones
 * La pantalla de inicio: cada función de Cloud3DS es una aplicación con su icono. Arriba, la elegida en grande con
 * lo más útil de ella (espacio libre, la cuenta de la nube, el QR para conectar…); abajo, la cuadrícula (dos tamaños,
 * como en el menú de la consola). Al abrir una, se muestra la pantalla de siempre de esa función; el botón central de
 * la barra (o SELECT) vuelve aquí. Lo que se abre encima (la nube, el navegador, el escáner, la música) vuelve solo. */
#define HM_CFG APP_DIR "/inicio.cfg"
#define HM_BAR 30
static struct {
	bool open, small, loaded;
	int sel;
	float page_pos;  // página a la vista (animada hacia la de la elegida)
	float fade;      // entrada al abrir el inicio
	bool dragging;
	float drag_dx;
	bool strip;      // la franja de abajo, elegida con la cruceta
	int scur;        // su tarjeta a la vista
	float sdrag;     // deslizando sobre ella
	u8 ord[AP_N];    // qué app va en cada hueco (se puede reordenar, como en iOS)
	bool edit;       // modo edición: los iconos tiemblan y se pueden mover
	int lift;        // el hueco del icono que se lleva (-1 ninguno)
	bool lift_key;   // …cogido con A (se mueve con la cruceta)
	float edit_a;    // entrada del modo edición
} HM = {.open = true, .lift = -1};

static int hm_app(int slot) { return HM.ord[slot]; }

// mover el icono del hueco a al hueco b; los de en medio se corren uno
static void hm_move(int a, int b)
{
	if (a == b || a < 0 || b < 0 || a >= AP_N || b >= AP_N)
		return;
	u8 v = HM.ord[a];
	if (a < b)
		memmove(&HM.ord[a], &HM.ord[a + 1], b - a);
	else
		memmove(&HM.ord[b + 1], &HM.ord[b], a - b);
	HM.ord[b] = v;
}

#define HM_STRIP_Y (SCR_H - 25)
#define HM_STRIP_H 20

/* ---- la franja de abajo del inicio (una línea): lo que está pasando. Si hay varias cosas, una tarjeta por cada una
 * (lo más urgente primero: instalaciones, luego transferencias y descargas, y la música) y un punto por tarjeta a la
 * derecha; se cambia deslizando, tocando los puntos o con ← → (bajando a ella con la cruceta). Si no pasa nada, el
 * espacio de la SD y, cada pocos segundos, un consejo. Tocarla abre lo suyo */
static void hm_launch(int i);
static void hm_strip(bool modal)
{
	enum { K_IDLE, K_MUSIC, K_XFER };
	int kind[MAX_XFERS + 2], xi[MAX_XFERS + 2], n = 0;
	for (int pass = 0; pass < 2; pass++) // (las instalaciones, las primeras)
		for (int k = 0; k < MAX_XFERS; k++)
			if (V.xfers[k].st == XS_RUNNING && (V.xfers[k].kind == XF_INSTALL) == !pass)
				kind[n] = K_XFER, xi[n++] = k;
	if (mu_on())
		kind[n] = K_MUSIC, xi[n++] = 0;
	if (!n)
		kind[n] = K_IDLE, xi[n++] = 0;
	if (HM.scur >= n)
		HM.scur = n - 1;
	const float x = 8, w = BOT_W - 16, y = HM_STRIP_Y, h = HM_STRIP_H;
	float rx = x + w - (n > 1 ? 14 : 4); // (lo de la derecha acaba aquí; luego, los puntos)
	bool foc = U.buttons && HM.strip && !modal, pr = touch_in(x, y, w, h) && !modal && fabsf(HM.sdrag) < 8;
	draw_shadow(x, y + 1.5f, w, h, h / 2, T.shadow);
	draw_rrect(x, y, w, h, h / 2, pr ? T.surface2 : T.surface);
	if (foc)
		draw_rrect_outline(x - 2, y - 2, w + 4, h + 4, h / 2 + 2, 1.5f, T.accent);
	int c = HM.scur;
	float ty = y + h / 2 - text_lineh(TS_SUB) / 2, tx = x + 10;
	char line[300];
	float f = -1;
	u32 fc = T.accent2;
	int open_app = AP_FILES;
	if (kind[c] == K_MUSIC) {
		mu_sync_cover();
		if (MU.cover.ok)
			draw_texture_round(&MU.cover, x + 3, y + 3, h - 6, h - 6, 3, 1);
		else
			draw_icon(IC_SPEAKER, x + 3 + (h - 6) / 2, y + h / 2, 10, T.accent2);
		tx = x + h + 4;
		snprintf(line, sizeof line, MU.s.artist[0] ? "%s · %s" : "%s", MU.s.title, MU.s.artist);
		f = MU.s.dur_ms ? fminf(1, (float)mu_pos() / MU.s.dur_ms) : 0;
		// pausa y siguiente, pequeños
		float px = rx - 30, nx = rx - 10;
		mu_icon(px, y + h / 2, 10, MU.s.st == MU_PLAY, T.text);
		draw_tri(nx - 5, y + h / 2 - 4, nx - 5, y + h / 2 + 4, nx, y + h / 2, T.text);
		draw_tri(nx, y + h / 2 - 4, nx, y + h / 2 + 4, nx + 5, y + h / 2, T.text);
		if (!modal && tap(px - 10, y, 20, h)) {
			music_toggle(), g_touch.up = false;
		} else if (!modal && tap(nx - 10, y, 20, h))
			music_next(), g_touch.up = false;
		rx = px - 14;
		open_app = -1;
	} else if (kind[c] == K_XFER) {
		const Xfer *t = &V.xfers[xi[c]];
		static const char *const L[] = {N_("Recibiendo «%s»"), N_("Enviando «%s»"), N_("Copiando «%s»"), N_("Instalando «%s»"), N_("Comprimiendo «%s»"),
		                                N_("Descomprimiendo «%s»"), N_("Descargando «%s»")};
		static const IconId IC[] = {IC_DOWNLOAD, IC_UPLOAD, IC_DUP, IC_DOWNLOAD, IC_ARCHIVE, IC_ARCHIVE, IC_DOWNLOAD};
		int kd = t->kind;
		fc = kd == XF_INSTALL ? T.ok : T.accent;
		draw_icon(IC[kd], x + 12, y + h / 2, 10, fc);
		tx = x + 22;
		char nm[200], pc[24] = "", sp[24] = "";
		snprintf(nm, sizeof nm, _(L[kd]), t->name);
		f = t->total ? fminf(1, (float)((double)t->done / t->total)) : 0;
		if (t->total)
			snprintf(pc, sizeof pc, " · %d %%", (int)(f * 100));
		if (t->speed && kd != XF_INSTALL) {
			char sz[16];
			util_fmt_size(sz, sizeof sz, t->speed);
			snprintf(sp, sizeof sp, " · %s/s", sz);
		}
		snprintf(line, sizeof line, "%s%s%s", nm, pc, sp);
		open_app = kd == XF_FETCH ? AP_DL : kd == XF_UPLOAD || kd == XF_DOWNLOAD ? AP_CONNECT : kd == XF_INSTALL ? -2 : AP_FILES;
	} else { // nada en marcha: la SD y, cada 6 s, un consejo
		static const char *const TIPS[] = {N_("Consejo: con la tapa cerrada, L y R pausan o cambian la música"), N_("Consejo: en Música, el Circle Pad de lado recorre la canción"),
		                                   N_("Consejo: escanea el QR de Móvil y PC con el móvil para ver tu tarjeta SD"), N_("Consejo: SELECT vuelve al inicio desde cualquier aplicación"),
		                                   N_("Consejo: Y cambia el tamaño de los iconos del inicio")};
		int slot = (int)(util_ms() / 6000);
		u64 fr = 0, tot = 0;
		bool sp = sd_space(&fr, &tot) && tot;
		if (slot % 2 == 0 && sp) {
			char a[24], b[24];
			util_fmt_size(a, sizeof a, fr), util_fmt_size(b, sizeof b, tot);
			snprintf(line, sizeof line, _("Tarjeta SD · %s libres de %s"), a, b);
			f = 1 - (float)((double)fr / tot);
			draw_icon(IC_FOLDER, x + 12, y + h / 2, 10, T.accent2);
			tx = x + 22;
		} else {
			util_strlcpy(line, _(TIPS[(slot / 2) % (sizeof TIPS / sizeof TIPS[0])]), sizeof line);
			draw_icon(IC_BULB, x + 12, y + h / 2, 10, T.warn);
			tx = x + 22;
		}
	}
	g_clip_ell = !foc;
	text_draw_clip(line, tx, ty, rx - tx - 4, TS_SUB, T.text);
	g_clip_ell = false;
	if (f >= 0) { // el progreso: una línea fina al pie
		float pw = rx - tx - 4;
		draw_rect(tx, y + h - 3, pw, 1.5f, col_alpha(T.text3, 0.25f));
		draw_rect(tx, y + h - 3, pw * f, 1.5f, fc);
	}
	if (n > 1) { // un punto por tarjeta; el de la que se ve, más grande y de color
		float dx = x + w - 8, gap = 5, top = y + h / 2 - (n - 1) * gap / 2;
		for (int k = 0; k < n; k++)
			draw_circle(dx, top + k * gap, k == c ? 2.2f : 1.5f, k == c ? T.accent2 : col_alpha(T.text3, 0.6f));
		if (!modal && tap(x + w - 16, y, 16, h))
			HM.scur = (c + 1) % n, g_touch.up = false;
	}
	if (modal)
		return;
	// deslizar sobre ella: la siguiente o la anterior
	if (g_touch.held && g_touch.drag && touch_in(x, y - 6, w, h + 12) && g_touch.sy >= y - 6)
		HM.sdrag += g_touch.x - g_touch.px;
	if (!g_touch.held && HM.sdrag) {
		if (HM.sdrag < -24 && n > 1)
			HM.scur = (c + 1) % n;
		else if (HM.sdrag > 24 && n > 1)
			HM.scur = (c + n - 1) % n;
		HM.sdrag = 0;
		g_touch.up = false;
	}
	if (HM.strip && U.buttons) {
		if ((g_krepeat & KEY_RIGHT) && n > 1)
			HM.scur = (c + 1) % n;
		if ((g_krepeat & KEY_LEFT) && n > 1)
			HM.scur = (c + n - 1) % n;
		g_krepeat &= ~(KEY_LEFT | KEY_RIGHT);
	}
	bool go = tap(x, y, rx - x, h) || (HM.strip && U.buttons && (g_kdown & KEY_A));
	if (go) {
		g_kdown &= ~KEY_A, g_touch.up = false;
		if (open_app == -1)
			MU.open = MU.just = true, MU.sel = 2;
		else if (open_app >= 0)
			hm_launch(open_app);
	}
}


// ---- el navegador, próximamente: en esta versión no está listo. Su icono, qué será y cómo enterarse cuando llegue
static const char *ap_name(int i);
static void soon_top(void)
{
	draw_screen_bg(TOP_W);
	u32 c = T.accent2; // el navegador ya no tiene casilla en el inicio (la ocupa el Historial)
	draw_halo_col(TOP_W / 2, 110, 150, col_alpha(c, 0.35f));
	draw_header();
	const float S = 96, x = TOP_W / 2 - S / 2, y = 40 + 4 * sinf(g_time * 1.5f);
	draw_rrect(x, y, S, S, S * 0.3f, col_lerp(T.bg, c, 0.22f));
	draw_rrect_outline(x, y, S, S, S * 0.3f, 1.5f, col_alpha(c, 0.6f));
	draw_icon(IC_GLOBE, x + S / 2, y + S / 2, 48, c);
	const char *pill = _("Próximamente");
	float pw = text_width(pill, TS_SUB) + 20;
	draw_rrect(TOP_W / 2 - pw / 2, 146, pw, 18, 9, col_alpha(c, 0.22f));
	text_draw_center(pill, TOP_W / 2, 155 - text_lineh(TS_SUB) / 2, TS_SUB, c);
	text_draw_center(_("Navegador"), TOP_W / 2, 170, TS_TITLE, T.text);
	wrap_center(_("Estamos terminando el navegador para que las páginas carguen rápido y se vean bien en la 3DS. Llegará en una próxima actualización."),
	            TOP_W / 2, 196, TOP_W - 60, TS_SUB, 3, T.text2);
}

static void soon_bottom(void)
{
	tab_header_w(_("Navegador"), true, 200);
	float x = 16, w = BOT_W - 32, y = VIEW_Y + 14;
	draw_shadow(x, y + 3, w, 120, 16, T.shadow);
	draw_surface(x, y, w, 120, 16, 1);
	draw_circle(x + 30, y + 30, 16, col_alpha(T.accent2, 0.18f));
	draw_icon(IC_REFRESH, x + 30, y + 30, 16, T.accent2);
	text_draw_clip(_("Te avisaremos cuando esté listo"), x + 56, y + 14, w - 68, TS_BODY, T.text);
	text_wrap_lines(_("i3DS busca versiones nuevas al abrirse. Cuando el navegador esté disponible, lo verás en Ajustes → Actualizaciones."),
	                w - 68, TS_SUB, 4, x + 56, y + 36, T.text2, true);
	const char *bl = _("Volver al inicio");
	char b[64];
	snprintf(b, sizeof b, "%s %s", GLYPH_A, bl);
	float bw = text_width(b, TS_BODY) + 36, bx = BOT_W / 2 - bw / 2, by = y + 140;
	draw_rrect(bx, by, bw, 32, 16, touch_in(bx, by, bw, 32) ? col_lerp(T.fill, T.text, 0.15f) : T.fill);
	text_draw_center(b, BOT_W / 2, by + 16 - text_lineh(TS_BODY) / 2, TS_BODY, T.on_fill);
	bool back = tap(bx, by, bw, 32) || tap(0, 0, 170, VIEW_Y) || (g_kdown & (KEY_A | KEY_B | KEY_SELECT));
	if (back) {
		U.soon = false;
		g_kdown = 0;
		hm_show();
	}
}

// ---- Enlaces: los guardados «para luego» (aún sin descargar) y el enlace de cada descarga, en dos pestañas. A, sus
// opciones; arriba, el elegido con su código QR (el logo de i3DS en medio) para abrirlo con otro móvil o con otra 3DS.
// También se manda al móvil como una tarjeta 4:3 (card.c), que la web enseña para compartirla o guardarla
static struct {
	List l;
	bool om, om_just;
	float om_anim;
	int om_sel;
	char om_url[2048];      // el de las opciones (por su enlace: la lista puede cambiar mientras tanto)
	int tab;                // 0 para luego, 1 descargados
	float seg, sw;          // la pastilla de las pestañas; y el deslizamiento al cambiar de una a otra
	int swdir;
	int map[HIST_MAX], n, nlater; // las filas de la pestaña (su índice en el historial) y cuántos hay para luego
	u32 map_rev;
	int map_tab;
	bool ad, ad_just;       // Añadir un enlace: escribirlo o escanearlo
	float ad_anim;
	int ad_sel;
	bool want_add;          // (el teclado se abre fuera del dibujo)
	char want_name[2048];   // cambiar el nombre de este enlace
	char top_url[2048];     // el de arriba, para que entre con un fundido al cambiar
	float top_t;
	// Enviar al móvil
	bool dv, dv_just;
	float dv_anim;
	int dv_sel;
	char send_url[2048];
	Texture prev;           // arriba: cómo llegará
	bool send_pend;         // mandarla en cuanto acabe la vista previa
	char send_tok[33], send_dev[48];
} HI = {.seg = -1, .map_tab = -1, .sw = 1};

// qué es, por su extensión: el dibujo de su ficha y cómo se llama el tipo (arriba, en versalitas)
static IconId hi_icon(const char *name, const char **kind)
{
	const char *e = strrchr(name, '.');
	const char *k = _("ARCHIVO");
	IconId ic = IC_FILE;
	if (e && !strcasecmp(e, ".cia"))
		k = _("APLICACIÓN CIA"), ic = IC_GAMEPAD;
	else if (e && !strcasecmp(e, ".3dsx"))
		k = _("HOMEBREW 3DSX"), ic = IC_CODE;
	else if (e && (!strcasecmp(e, ".zip") || !strcasecmp(e, ".7z") || !strcasecmp(e, ".rar")))
		k = _("ARCHIVO COMPRIMIDO"), ic = IC_ARCHIVE;
	if (kind)
		*kind = k;
	return ic;
}

// el nombre sin la extensión cuando el tipo ya lo dice (CIA, 3DSX, comprimido)
static void hi_title(const char *name, char *out, size_t n)
{
	util_strlcpy(out, name, n);
	char *e = strrchr(out, '.');
	if (e && e != out && hi_icon(name, NULL) != IC_FILE)
		*e = 0;
}

// cómo se llama en la lista: el nombre que le puso el usuario o el del archivo
static const char *hi_name(const HistEnt *e)
{
	return e->label[0] ? e->label : e->name;
}

// el sello de «instalado»: un círculo verde con ✓, recortado sobre el fondo
static void hi_seal(float cx, float cy, float r, u32 ring)
{
	draw_circle(cx, cy, r + 2, ring);
	draw_circle(cx, cy, r, T.ok);
	draw_icon(IC_CHECK, cx, cy, r * 1.08f, 0xFFFFFFFF);
}

// las filas de la pestaña elegida (solo se rehacen si algo cambió)
static void hi_remap(void)
{
	u32 rv = hist_rev();
	if (rv == HI.map_rev && HI.tab == HI.map_tab)
		return;
	HI.map_rev = rv, HI.map_tab = HI.tab;
	static HistEnt e;
	int n = hist_count();
	if (n > HIST_MAX)
		n = HIST_MAX;
	HI.n = HI.nlater = 0;
	for (int i = 0; i < n; i++) {
		if (!hist_get(i, &e))
			break;
		HI.nlater += e.later;
		if (e.later == (HI.tab == 0))
			HI.map[HI.n++] = i;
	}
	if (HI.l.sel >= HI.n)
		HI.l.sel = HI.n ? HI.n - 1 : 0;
}

static void hi_set_tab(int t)
{
	if (t == HI.tab)
		return;
	HI.swdir = t > HI.tab ? 1 : -1;
	HI.sw = 0;
	HI.tab = t;
	HI.l.sel = 0, HI.l.off = HI.l.target = 0;
	hi_remap();
}

// al guardar uno para luego desde el escáner: su pestaña, con él arriba
static void hi_show_later(void)
{
	hi_set_tab(0);
	HI.l.sel = 0, HI.l.off = HI.l.target = 0;
}

static bool hi_sel(HistEnt *e)
{
	hi_remap();
	return HI.l.sel >= 0 && HI.l.sel < HI.n && hist_get(HI.map[HI.l.sel], e);
}

// ---- la tarjeta para el móvil: se dibuja en otro hilo (la vista previa de arriba, o la grande para guardarla y mandarla)
static struct {
	Thread th;
	volatile int st; // 0 libre, 1 dibujando, 2 hecha
	bool save, ok;
	int w, h;
	u8 *rgba;
	char url[2048], kind[48], title[128], file[128], meta[160], hint[160], foot[96], date[24];
	bool dark;
	char path[192]; // en la SD, sin «sdmc:» (así la pide la web)
} HW;

static void hw_thread(void *arg)
{
	(void)arg;
	CardInfo ci = {HW.url, HW.kind, HW.title, HW.file, HW.meta, HW.hint, HW.foot, HW.date, HW.dark};
	HW.rgba = card_render(&ci, HW.w, HW.h);
	HW.ok = HW.rgba != NULL;
	if (HW.save && HW.rgba) {
		char full[220];
		fsx_mkdirs("/3ds/i3DS/Tarjetas");
		snprintf(full, sizeof full, "sdmc:%s", HW.path);
		HW.ok = card_save_png(HW.rgba, HW.w, HW.h, full);
		free(HW.rgba);
		HW.rgba = NULL;
	}
	__sync_synchronize();
	HW.st = 2;
}

static bool hw_start(const HistEnt *e, bool save)
{
	if (HW.st != 0)
		return false;
	const char *kind;
	hi_icon(e->name, &kind);
	util_strlcpy(HW.url, e->url, sizeof HW.url);
	util_strlcpy(HW.kind, kind, sizeof HW.kind);
	if (e->label[0])
		util_strlcpy(HW.title, e->label, sizeof HW.title);
	else
		hi_title(e->name, HW.title, sizeof HW.title);
	util_strlcpy(HW.file, e->label[0] ? e->name : "", sizeof HW.file);
	if (e->size) {
		char sz[24];
		util_fmt_size(sz, sizeof sz, e->size);
		snprintf(HW.meta, sizeof HW.meta, "%s · %s", e->host, sz);
	} else
		util_strlcpy(HW.meta, e->host, sizeof HW.meta);
	util_strlcpy(HW.hint, _("Escanéalo con la cámara para descargarlo en tu 3DS."), sizeof HW.hint);
	util_strlcpy(HW.foot, _("Compartido con i3DS para Nintendo 3DS"), sizeof HW.foot);
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(HW.date, sizeof HW.date, "%d/%m/%Y", &tm);
	HW.dark = T.dark;
	// el archivo: por el nombre, solo con letras y números (si ya estaba, se cambia por la nueva)
	char safe[64];
	size_t k = 0;
	for (const char *p = HW.title; *p && k < sizeof safe - 1; p++) {
		unsigned char ch = (unsigned char)*p;
		safe[k++] = isalnum(ch) || ch == '-' || ch == '_' ? (char)ch : ch == ' ' || ch == '.' ? '_' : (ch & 0x80) ? 0 : '_';
		if (!safe[k - 1])
			k--;
	}
	safe[k] = 0;
	snprintf(HW.path, sizeof HW.path, "/3ds/i3DS/Tarjetas/%s.png", k ? safe : "enlace");
	HW.save = save;
	HW.w = save ? 1200 : 496, HW.h = save ? 900 : 372;
	HW.rgba = NULL;
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	HW.st = 1;
	HW.th = threadCreate(hw_thread, NULL, 64 * 1024, prio + 1, -2, false);
	if (!HW.th) {
		HW.st = 0;
		return false;
	}
	return true;
}

static void hi_send_go(void)
{
	static HistEnt e;
	int i = hist_find(HI.send_url);
	if (i < 0 || !hist_get(i, &e) || !hw_start(&e, true))
		toast_icon(_("No se pudo preparar la tarjeta"), IC_CLOSE, T.danger);
}

// cada fotograma (esté donde esté): recoge lo que dibujó el hilo de la tarjeta
static void hi_tick(void)
{
	if (!HI.send_pend) { // la web pide la tarjeta de un enlace (su botón del QR): como «Enviar a» ese dispositivo
		state_lock();
		bool rq = G.card_req;
		if (rq) {
			G.card_req = false;
			util_strlcpy(HI.send_url, G.card_req_url, sizeof HI.send_url);
			util_strlcpy(HI.send_tok, G.card_req_tok, sizeof HI.send_tok);
			util_strlcpy(HI.send_dev, G.card_req_dev, sizeof HI.send_dev);
		}
		state_unlock();
		if (rq) {
			if (HW.st != 0)
				HI.send_pend = true;
			else
				hi_send_go();
		}
	}
	if (HW.st == 0 && HI.send_pend) { // una que esperaba a que el hilo quedara libre
		HI.send_pend = false;
		hi_send_go();
	}
	if (HW.st != 2)
		return;
	threadJoin(HW.th, U64_MAX);
	threadFree(HW.th);
	HW.th = NULL;
	HW.st = 0;
	if (!HW.save) { // la vista previa: a una textura, si la hoja sigue abierta
		tex_free(&HI.prev);
		if (HW.rgba && HI.dv)
			tex_from_rgba(&HI.prev, HW.rgba, HW.w, HW.h);
		free(HW.rgba);
		HW.rgba = NULL;
		return;
	}
	if (!HW.ok) {
		toast_icon(_("No se pudo guardar la tarjeta en la tarjeta SD"), IC_CLOSE, T.danger);
		return;
	}
	// a la web de ese dispositivo: la verá en cuanto mire si hay novedades (cada 2 s mientras esté abierta)
	state_lock();
	u32 r = (u32)time(NULL);
	G.card_rev = r > G.card_rev ? r : G.card_rev + 1;
	util_strlcpy(G.card_tok, HI.send_tok, sizeof G.card_tok);
	util_strlcpy(G.card_path, HW.path, sizeof G.card_path);
	util_strlcpy(G.card_title, HW.title, sizeof G.card_title);
	G.rev++;
	state_unlock();
	bool on = false;
	for (int k = 0; k < MAX_DEVICES; k++)
		if (V.dev[k].used && !strcmp(V.dev[k].token, HI.send_tok))
			on = dev_online(&V.dev[k]);
	char m[160];
	snprintf(m, sizeof m, on ? _("Enviado a %s") : _("%s lo recibirá al abrir la web"), HI.send_dev);
	toast_icon(m, IC_CHECK, T.ok);
	if (HI.dv && !HI.prev.ok) { // (se abrió otra mientras se guardaba esta: su vista previa, ahora)
		static HistEnt pe;
		int pi = hist_find(HI.send_url);
		if (pi >= 0 && hist_get(pi, &pe))
			hw_start(&pe, false);
	}
}

// Enviar al móvil: a cuál (los vinculados en Conectar); sin ninguno, a Conectar
static void hi_send_open(const char *url)
{
	int idx[MAX_DEVICES];
	if (!device_order(idx)) {
		dialog_open(DLG_NODEV, _("No hay ningún móvil vinculado"), _("Vincúlalo en Móvil y PC escaneando el código QR."), _("Ir a Móvil y PC"), false);
		return;
	}
	util_strlcpy(HI.send_url, url, sizeof HI.send_url);
	HI.dv = HI.dv_just = true, HI.dv_sel = 0;
	HI.send_pend = false;
	tex_free(&HI.prev);
	static HistEnt e;
	int i = hist_find(url);
	if (i >= 0 && hist_get(i, &e))
		hw_start(&e, false);
}

static void hi_dev_sheet(void)
{
	HI.dv_anim = approach(HI.dv_anim, HI.dv ? 1 : 0, 14);
	if (HI.dv_anim < 0.01f) {
		if (HI.prev.ok)
			tex_free(&HI.prev);
		return;
	}
	g_sheets_now++;
	int idx[MAX_DEVICES], n = device_order(idx);
	if (n > 3)
		n = 3;
	const float PAD = 10, HH = 34, RH = 42, BH = 34;
	float h = 14 + HH + n * RH + 10 + BH + 16;
	float y = f_sheet_bg(HI.dv_anim, h);
	bool fresh = HI.dv_just, live = HI.dv && !fresh;
	HI.dv_just = false;
	float sa = ease_out_cubic(HI.dv_anim);
	g_fa = sa;
	// el título y «B Cerrar»
	float hy = y + 14;
	char cl[48];
	snprintf(cl, sizeof cl, "%s %s", GLYPH_B, _("Cerrar"));
	float cw = text_width(cl, TS_SUB) + 18, cx = BOT_W - 6 - PAD - cw;
	draw_rrect(cx, hy + 7, cw, 20, 10, FA(touch_in(cx, hy + 2, cw, 30) ? T.divider : T.surface2));
	text_draw_center(cl, cx + cw / 2, hy + 17 - text_lineh(TS_SUB) / 2, TS_SUB, FA(T.text2));
	text_draw_clip(_("Enviar al móvil"), 6 + PAD + 6, hy + 17 - text_lineh(TS_BODY) / 2, cx - 26, TS_BODY, FA(T.text));
	if (HI.dv_sel >= n)
		HI.dv_sel = 0;
	if (U.buttons && live && n) {
		if (g_krepeat & KEY_DOWN) HI.dv_sel = (HI.dv_sel + 1) % n;
		if (g_krepeat & KEY_UP) HI.dv_sel = (HI.dv_sel + n - 1) % n;
	}
	// los dispositivos: los conectados primero
	for (int i = 0; i < n; i++) {
		const Device *d = &V.dev[idx[i]];
		float ry = hy + HH + i * RH, rx = 6 + PAD, rw = BOT_W - 12 - 2 * PAD;
		float k = f_stagger(HI.dv_anim, i + 1), dy = (1 - k) * 6;
		g_fa = sa * k;
		if (i == HI.dv_sel || (live && touch_in(rx, ry, rw, RH)))
			draw_rrect(rx, ry + 1, rw, RH - 2, 10, FA(T.surface2));
		if (U.buttons && i == HI.dv_sel)
			draw_rrect_outline(rx, ry + 1, rw, RH - 2, 10, 1.5f, FA(T.accent));
		draw_rrect(rx + 6, ry + 6 + dy, 28, 28, 8, FA(T.dark ? T.surface : T.bg));
		draw_icon(dev_icon(d), rx + 20, ry + RH / 2 + dy, 14, FA(T.text2));
		text_draw_clip(d->name, rx + 44, ry + 5 + dy, rw - 54, TS_BODY, FA(T.text));
		char v[96], when[24];
		bool on = dev_online(d);
		if (on)
			util_strlcpy(v, _("Conectado ahora"), sizeof v);
		else if (d->last_seen) {
			util_fmt_when(when, sizeof when, d->last_seen);
			snprintf(v, sizeof v, _("Última conexión: %s"), when);
		} else
			util_strlcpy(v, _("Desconectado"), sizeof v);
		float vx = rx + 44;
		if (on) {
			draw_circle(vx + 3.5f, ry + 28 + dy, 3.5f, FA(T.ok));
			vx += 11;
		}
		text_draw_clip(v, vx, ry + 22 + dy, rw - (vx - rx) - 10, TS_SUB, FA(on ? T.ok : T.text3));
		if (live && tap(rx, ry, rw, RH))
			HI.dv_sel = i;
	}
	g_fa = sa * f_stagger(HI.dv_anim, n + 1);
	float by = hy + HH + n * RH + 10;
	char bl[96];
	snprintf(bl, sizeof bl, _("Enviar a %s"), n ? V.dev[idx[HI.dv_sel]].name : "");
	bool send = lb_btn(16, by + (1 - g_fa) * 6, BOT_W - 32, BH, GLYPH_A, bl, FA(T.on_fill), FA(T.fill));
	g_fa = 1;
	if (!live)
		return;
	if (n && (send || (g_kdown & KEY_A))) {
		const Device *d = &V.dev[idx[HI.dv_sel]];
		util_strlcpy(HI.send_tok, d->token, sizeof HI.send_tok);
		util_strlcpy(HI.send_dev, d->name, sizeof HI.send_dev);
		HI.dv = false;
		if (HW.st != 0)
			HI.send_pend = true; // (el hilo aún dibuja otra: en cuanto acabe, esta)
		else
			hi_send_go();
	} else if (tap(cx, hy + 2, cw, 30) || (g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy < y))
		HI.dv = false;
	g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y);
	g_touch.up = false;
}

// arriba, el elegido: su QR (con el logo en medio) y, al lado, qué es. Con «Enviar al móvil» abierto, cómo llegará
static void hi_top(void)
{
	if (HI.dv_anim > 0.01f) {
		float a = ease_out_cubic(HI.dv_anim), dy = (1 - a) * 12;
		const float w = 248, h = 186, x = (TOP_W - w) / 2, y = BODY_Y + 18 + dy;
		text_draw_center(_("ASÍ LLEGARÁ AL MÓVIL"), TOP_W / 2, BODY_Y + 2 + dy, TS_CAPS, col_alpha(T.text3, a));
		draw_shadow(x, y + 3, w, h, 14, col_alpha(T.shadow, a));
		if (HI.prev.ok)
			draw_texture_round(&HI.prev, x, y, w, h, 14, a);
		else {
			draw_surface(x, y, w, h, 14, a);
			text_draw_center(_("Preparando la tarjeta…"), TOP_W / 2, y + h / 2 - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(T.text3, a));
		}
		return;
	}
	static HistEnt e;
	if (!hi_sel(&e)) {
		HI.top_url[0] = 0;
		if (HI.tab == 0)
			app_idle_top(IC_LINK, _("Enlaces"), _("Guarda enlaces para descargarlos luego, o compártelos con su código QR."));
		else
			app_idle_top(IC_CLOCK, _("Enlaces"), _("Aquí se guardarán los enlaces de tus descargas para que puedas volver a descargarlas cuando quieras."));
		return;
	}
	if (strcmp(HI.top_url, e.url)) { // otro: entra con un fundido
		util_strlcpy(HI.top_url, e.url, sizeof HI.top_url);
		HI.top_t = g_a11y.reduce_motion ? 1 : 0;
	}
	HI.top_t = approach(HI.top_t, 1, 12);
	float a = ease_out_cubic(HI.top_t), dx = (1 - a) * 10;
	const float x = 22, y = BODY_Y + 8, S = fminf(SCR_H - 12 - y, 172);
	draw_shadow(x, y + 3, S, S, 18, col_alpha(T.shadow, a));
	if (!draw_qr_mark(e.url, x, y, S, a))
		draw_qr(e.url, x, y, S, a);
	const float tx = x + S + 20 + dx, tw = TOP_W - 16 - tx;
	const char *kind;
	hi_icon(e.name, &kind);
	text_draw_clip(e.later ? _("PARA LUEGO") : kind, tx, y + 4, tw, TS_CAPS, col_alpha(T.text3, a));
	char nm[128];
	if (e.label[0])
		util_strlcpy(nm, e.label, sizeof nm);
	else
		hi_title(e.name, nm, sizeof nm);
	float ly = y + 17;
	int nl = text_wrap_lines(nm, tw, 0.62f, 2, tx, ly, col_alpha(T.text, a), true);
	ly += (nl ? nl : 1) * text_lineh(0.62f) + 2;
	if (e.label[0]) { // el suyo arriba; debajo, el del archivo
		draw_icon(IC_FILE, tx + 5, ly + text_lineh(TS_SUB) / 2, 9, col_alpha(T.text2, a));
		text_draw_clip(e.name, tx + 13, ly, tw - 13, TS_SUB, col_alpha(T.text2, a));
		ly += text_lineh(TS_SUB) + 1;
	}
	char sz[24], when[48], sub[120];
	util_fmt_when(when, sizeof when, e.when);
	if (e.later)
		snprintf(sub, sizeof sub, _("Guardado: %s"), when);
	else if (e.size) {
		util_fmt_size(sz, sizeof sz, e.size);
		snprintf(sub, sizeof sub, "%s · %s", when, sz);
	} else
		util_strlcpy(sub, when, sizeof sub);
	text_draw_clip(sub, tx, ly, tw, TS_SUB, col_alpha(T.text2, a));
	float chy = ly + text_lineh(TS_SUB) + 8, cx = tx;
	if (e.installed)
		cx += ui_chip(cx, chy, _("Instalado"), IC_CHECK, true, T.ok, col_lerp(T.bg, T.ok, 0.16f), true, a) + 6;
	if (e.host[0] && cx + ui_chip(0, 0, e.host, IC_GLOBE, true, 0, 0, false, a) <= TOP_W - 16)
		ui_chip(cx, chy, e.host, IC_GLOBE, true, T.text2, 0, true, a);
	// abajo, qué hacer con el QR
	const char *hint = _("Escanéalo con el móvil para abrir el enlace.");
	float hl = text_wrap_lines(hint, tw, TS_SUB, 2, tx, 0, 0, false);
	text_wrap_lines(hint, tw, TS_SUB, 2, tx, y + S - hl * text_lineh(TS_SUB) - 2, col_alpha(T.text3, a), true);
}

static void hi_options(void)
{
	static HistEnt e;
	int hi = hist_find(HI.om_url);
	bool have = hi >= 0 && hist_get(hi, &e);
	enum { O_GET, O_SEND, O_NAME, O_COPY, O_DEL };
	const IconId ic[5] = {IC_DOWNLOAD, IC_SEND, IC_EDIT, IC_DUP, IC_TRASH};
	const bool later = have && e.later;
	const char *lab[5] = {later ? _("Descargar ahora") : _("Volver a descargar"), _("Enviar al móvil"), _("Cambiar el nombre"),
	                      _("Copiar el enlace"), later ? _("Borrar de la lista") : _("Borrar del historial")};
	const u32 col[5] = {T.accent, T.text, T.text, T.text, T.danger};
	int r = sheet_list(&HI.om, &HI.om_just, &HI.om_anim, &HI.om_sel, have ? hi_name(&e) : "", ic, lab, col, 5);
	if (r < 0 || !have)
		return;
	if (r == O_GET) {
		if (dl_add(e.url, dl_dest_dir(e.url), "", DLA_INSTALL | DLA_STREAM, G.console, NULL) == 0)
			toast_icon(later ? _("Descargando. Puedes seguir el progreso en Descargas.") : _("Descargando de nuevo. Puedes seguir el progreso en Descargas."), IC_DOWNLOAD, T.accent);
		else
			toast_icon(_("No se pudo descargar ese enlace"), IC_CLOSE, T.danger);
	} else if (r == O_SEND)
		hi_send_open(e.url);
	else if (r == O_NAME)
		util_strlcpy(HI.want_name, e.url, sizeof HI.want_name);
	else if (r == O_COPY) {
		clip_set_text(e.url);
		toast_icon(_("Enlace copiado. Puedes pegarlo en Descargas."), IC_DUP, T.accent2);
	} else {
		hist_del(hi);
		toast_icon(later ? _("Quitado de la lista") : _("Quitado del historial"), IC_TRASH, T.text2);
	}
}

// Añadir un enlace: escribirlo o escanear su QR
static void hi_add_sheet(void)
{
	const IconId ic[2] = {IC_EDIT, IC_QR};
	const char *lab[2] = {_("Escribir un enlace"), _("Escanear un QR")};
	const u32 col[2] = {T.text, T.text};
	int r = sheet_list(&HI.ad, &HI.ad_just, &HI.ad_anim, &HI.ad_sel, _("Añadir un enlace"), ic, lab, col, 2);
	if (r == 0)
		HI.want_add = true;
	else if (r == 1)
		qrs_open();
}

// los teclados (fuera del dibujo): un enlace para luego y el nombre de uno
static void hi_keyboards(void)
{
	if (HI.want_add) {
		HI.want_add = false;
		char url[1024];
		const char *cl = clip_text(); // (un enlace copiado, por ejemplo en el Navegador)
		bool clu = !strncasecmp(cl, "http://", 7) || !strncasecmp(cl, "https://", 8);
		if (kb_input(_("Enlace para guardar (https://…)"), clu ? cl : "https://", url, sizeof url, false, false) && url[0] &&
		    strcmp(url, "https://")) {
			char nm[256], host[64];
			url_parts(url, nm, sizeof nm, host, sizeof host);
			if (hist_later(url, nm, host)) {
				hi_show_later();
				toast_icon(_("Guardado para luego"), IC_CLOCK, T.text);
			} else if (hist_find(url) >= 0)
				toast_icon(_("Ese enlace ya está en Enlaces"), IC_LINK, T.text2);
			else
				toast_icon(_("El enlace no es válido"), IC_CLOSE, T.danger);
		}
	}
	if (HI.want_name[0]) {
		static char u[2048];
		static HistEnt e;
		util_strlcpy(u, HI.want_name, sizeof u);
		HI.want_name[0] = 0;
		int i = hist_find(u);
		if (i < 0 || !hist_get(i, &e))
			return;
		char cur[128], nm[128];
		if (e.label[0])
			util_strlcpy(cur, e.label, sizeof cur);
		else
			hi_title(e.name, cur, sizeof cur);
		if (!kb_input(_("Nombre del enlace (vacío: el del archivo)"), cur, nm, sizeof nm, false, false))
			return;
		char plain[128];
		hi_title(e.name, plain, sizeof plain);
		if (!strcmp(nm, plain) || !strcmp(nm, e.name))
			nm[0] = 0; // (el mismo que el del archivo: sin nombre propio)
		i = hist_find(u);
		if (i >= 0) {
			hist_set_label(i, nm);
			toast_icon(nm[0] ? _("Nombre cambiado") : _("Se restableció el nombre del archivo"), IC_EDIT, T.text);
		}
	}
}

static void hi_bottom(void)
{
	hi_remap();
	tab_header(_("Enlaces"), false);
	bool busy = HI.om || HI.ad || HI.dv || g_dialog.open;
	// a la derecha de la cabecera: «+ Añadir» (Y) en Para luego; «Borrar todo» (X) en Descargados
	if (HI.tab == 0) {
		if (hdr_pill_fill(_("Añadir"), IC_PLUS, true) || (!busy && (g_kdown & KEY_Y))) {
			if (!busy)
				HI.ad = HI.ad_just = true, HI.ad_sel = 0;
		}
	} else if (HI.n) {
		const char *bl = _("Borrar todo");
		float bw = text_width(bl, TS_SUB) + 20, bx = BOT_W - 8 - bw;
		draw_rrect(bx, 5, bw, 22, 11, touch_in(bx, 0, bw, VIEW_Y) ? col_alpha(T.danger, 0.28f) : col_alpha(T.danger, 0.14f));
		text_draw_center(bl, bx + bw / 2, 16 - text_lineh(TS_SUB) / 2, TS_SUB, T.danger);
		if (!busy && (hdr_hit(bx, 5, bw, 22) || (g_kdown & KEY_X)))
			dialog_open(DLG_HISTCLEAR, _("¿Borrar los descargados?"),
			            _("Se eliminarán los enlaces de los elementos descargados. Los enlaces guardados para luego se conservan y los archivos descargados permanecen en la tarjeta SD."),
			            _("Borrar"), true);
	}
	if (!busy && (g_kdown & KEY_B)) {
		hm_show();
		return;
	}
	// las pestañas (también con L y R)
	char t0[48];
	if (HI.nlater)
		snprintf(t0, sizeof t0, _("Para luego · %d"), HI.nlater);
	else
		util_strlcpy(t0, _("Para luego"), sizeof t0);
	const char *opts[2] = {t0, _("Descargados")};
	g_fa = 1;
	int st = f_seg(12, VIEW_Y + 2, BOT_W - 24, 24, opts, 2, HI.tab, false, &HI.seg);
	if (!busy && st >= 0)
		hi_set_tab(st);
	else if (!busy && (g_kdown & KEY_L))
		hi_set_tab(0);
	else if (!busy && (g_kdown & KEY_R))
		hi_set_tab(1);
	HI.sw = g_a11y.reduce_motion ? 1 : approach(HI.sw, 1, 12);
	float la = ease_out_cubic(HI.sw), ox = (1 - la) * 22 * HI.swdir;
#define LA(c) col_alpha((c), la)
	// la lista: en Para luego, una tarjeta; en Descargados, por días como el historial de Safari (HOY, AYER…)
	const float TOPY = VIEW_Y + 32, RH = 40, CAP = 18, GAP = 10, CX = 12 + ox, CW = BOT_W - 24;
	const int n = HI.n;
	static float ry[HIST_MAX];
	static signed char rg[HIST_MAX];
	static HistEnt e; // (grande: mejor fuera de la pila)
	long today = (long)(time(NULL) / 86400);
	float cur = HI.tab ? 2 : 4;
	for (int r = 0; r < n; r++) {
		int g = 0;
		if (HI.tab && hist_get(HI.map[r], &e)) {
			long d = today - (long)(e.when / 86400);
			g = d <= 0 ? 0 : d == 1 ? 1 : d < 7 ? 2 : 3;
		}
		rg[r] = (signed char)g;
		if (HI.tab && (!r || g != rg[r - 1]))
			cur += (r ? GAP : 0) + CAP;
		ry[r] = cur, cur += RH;
	}
	float total = cur + (HI.tab ? 8 : 30);
	u32 kd = g_kdown, kr = g_krepeat;
	if (busy)
		g_kdown = g_krepeat = 0;
	List *l = &HI.l;
	float vh = SCR_H - TABBAR_H - TOPY - g_list_bar, max = fmaxf(0, total + QR_PAD - vh);
	if (g_touch.held && g_touch.drag && g_touch.sy >= TOPY && g_touch.sy < TOPY + vh) {
		l->target -= g_touch.y - g_touch.py;
		l->off = l->target;
	}
	if (U.buttons && !g_dialog.open && n) {
		if (g_krepeat & KEY_DOWN) l->sel++;
		if ((g_krepeat & KEY_UP) && !(l->sel == 0 && hdr_enter())) l->sel--;
		if (l->sel >= n) l->sel = n - 1;
		if (l->sel < 0) l->sel = 0;
		if (g_krepeat & (KEY_UP | KEY_DOWN)) {
			bool first = HI.tab && (!l->sel || rg[l->sel] != rg[l->sel - 1]);
			float top = ry[l->sel] - (first ? CAP : 0) - 4; // (que se vea el título del día de la primera)
			if (top < l->target) l->target = top;
			if (ry[l->sel] + RH + 4 > l->target + vh) l->target = ry[l->sel] + RH + 4 - vh;
		}
	}
	l->target = clampf(l->target, 0, max);
	l->off = approach(l->off, l->target, 18);
	if (!n) {
		float k = la;
		g_fa = k;
		if (HI.tab == 0)
			empty_state(IC_CLOCK, _("Nada guardado para luego"), _("Guarda un enlace y descárgalo cuando quieras, con «Añadir» o al escanear un QR."));
		else
			empty_state(IC_CLOCK, _("Sin descargas todavía"), _("Lo que descargues desde un enlace o un código QR aparecerá aquí, con su enlace guardado."));
		g_fa = 1;
	}
	const char *gn[4] = {_("HOY"), _("AYER"), _("ESTA SEMANA"), _("ANTES")};
	gfx_clip(0, TOPY, BOT_W, vh + g_list_bar);
	bool inview = g_touch.sy >= TOPY && g_touch.sy < TOPY + vh;
	for (int r = 0; r < n; r++) {
		float y = TOPY + ry[r] - l->off;
		bool first = !r || (HI.tab && rg[r] != rg[r - 1]);
		if (first) { // la tarjeta (en Descargados, el título del día y la de su grupo)
			int last = r;
			while (last + 1 < n && (!HI.tab || rg[last + 1] == rg[r]))
				last++;
			float h = ry[last] + RH - ry[r];
			if (y + h >= TOPY && y - CAP <= TOPY + vh) {
				if (HI.tab)
					text_draw(gn[(int)rg[r]], CX + 12, y - CAP + 2, TS_CAPS, LA(T.text3));
				draw_shadow(CX, y + 3, CW, h, 14, LA(T.shadow));
				draw_surface(CX, y, CW, h, 14, la);
			}
		}
		if (y + RH < TOPY || y > TOPY + vh)
			continue;
		if (!hist_get(HI.map[r], &e))
			break;
		bool press = inview && touch_in(CX, y, CW, RH), focus = U.buttons && r == l->sel && !g_dialog.open;
		if (press || focus)
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, (T.dark ? 0.10f : 0.055f) * la));
		if (focus)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 2, LA(T.accent));
		bool t = inview && !busy && tap(CX, y, CW, RH);
		if (t)
			l->sel = r;
		if (!busy && (t || activate(l, r))) {
			util_strlcpy(HI.om_url, e.url, sizeof HI.om_url);
			HI.om = HI.om_just = true, HI.om_sel = 0;
		}
		if (!first && !press && !focus)
			draw_rect(CX + 46, y, CW - 46, 1, col_alpha(T.divider, 0.7f * la));
		ui_tile(NULL, hi_icon(e.name, NULL), CX + 10, y + (RH - 28) / 2, 28, la);
		char when[48], sub[200];
		if (HI.tab && rg[r] <= 1) {
			time_t ts = (time_t)e.when;
			struct tm tm;
			gmtime_r(&ts, &tm);
			snprintf(when, sizeof when, "%02d:%02d", tm.tm_hour, tm.tm_min);
		} else
			util_fmt_when(when, sizeof when, e.when);
		if (e.label[0]) // con nombre propio: debajo, el del archivo
			snprintf(sub, sizeof sub, "%s · %s", e.name, e.host);
		else
			snprintf(sub, sizeof sub, "%s · %s", e.host, when);
		float rx = CX + CW - 12 - (e.installed ? 26 : 8);
		g_clip_ell = l->sel != r;
		text_draw_clip(hi_name(&e), CX + 46, y + 4, rx - CX - 52, TS_BODY, LA(T.text));
		text_draw_clip(sub, CX + 46, y + 21, rx - CX - 52, TS_SUB, LA(T.text3));
		g_clip_ell = false;
		if (e.installed)
			hi_seal(CX + CW - 34, y + RH / 2, 7, 0);
		draw_icon(IC_CHEV_RIGHT, CX + CW - 14, y + RH / 2, 11, LA(T.text3));
	}
	if (n && HI.tab == 0) // debajo de lo guardado: qué es
		text_draw_center(_("Los enlaces guardados aquí no se descargan hasta que lo decidas."), BOT_W / 2 + ox, TOPY + cur + 8 - l->off, TS_SUB, LA(T.text3));
	gfx_clip_off();
#undef LA
	g_kdown = kd, g_krepeat = kr;
	hi_options();
	hi_add_sheet();
	hi_dev_sheet();
}

static u32 ap_col(int i)
{
	static const u32 hex[AP_N] = {0x0062CC, 0xC0262D, 0x1E7B34, 0xB25000, 0x5856D6, 0x0E7C86, 0xC2185B, 0x7A3EB1, 0x0A72B8, 0x636366}; // (blanco encima: 4,5:1 o más)
	return col_hex(hex[i]);
}
// el cuerpo de un icono del inicio (sin su sombra) en un estilo: el fondo con volumen, su filo de luz y el dibujo
static void ap_icon_body(int style, int i, float x, float y, float s, float a)
{
	float r = s * 0.30f;
	u32 top, bot, edge, glyph;
	if (style == IS_GRAPHITE) { // neutro: gris y blanco
		top = T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF);
		bot = T.dark ? col_hex(0x2C2C2E) : col_hex(0xF2F2F7);
		edge = col_alpha(T.dark ? col_hex(0x48484A) : col_hex(0xD1D1D6), 0.9f);
		glyph = T.dark ? col_hex(0xFFFFFF) : col_hex(0x1C1C1E);
	} else if (style == IS_BW) { // como el logo: negro sobre claro, blanco sobre oscuro
		top = T.dark ? col_hex(0xFFFFFF) : col_hex(0x2C2C2E);
		bot = T.dark ? col_hex(0xE5E5EA) : col_hex(0x111111);
		edge = T.dark ? col_alpha(col_hex(0xC7C7CC), 0.6f) : col_alpha(col_hex(0x000000), 0.5f);
		glyph = T.dark ? col_hex(0x111111) : col_hex(0xFFFFFF);
	} else { // su color (o el de acento para todas)
		u32 c = style == IS_MONO ? col_hex(T.dark ? 0x409CFF : 0x0040DD) : ap_col(i); // (un solo color: azul)
		u32 base = col_lerp(T.bg, c, 0.20f);
		top = col_lerp(base, 0xFFFFFFFF, T.dark ? 0.05f : 0.45f);
		bot = col_lerp(base, c, T.dark ? 0.06f : 0.10f);
		edge = col_alpha(c, 0.40f);
		glyph = style == IS_COLOR && T.dark ? col_lerp(c, 0xFFFFFFFF, 0.25f) : c; // (en oscuro, algo más de luz)
	}
	draw_rrect_vgrad(x, y, s, s, r, col_alpha(top, a), col_alpha(bot, a));
	draw_sheen(x, y, s, r, a);
	draw_rrect_outline(x, y, s, s, r, 1, col_alpha(edge, ((edge >> 24) & 0xFF) / 255.0f * a));
	// el dibujo, relleno y a dos tonos; sus huecos, del color de la ficha
	draw_app_glyph((AppGlyph)i, x + s / 2, y + s / 2, s * 0.52f, col_alpha(glyph, a), col_alpha(col_lerp(top, bot, 0.5f), a));
}
static const char *ap_name(int i)
{
	switch (i) {
	case AP_FILES: return _("Archivos");
	case AP_TITLES: return _("Juegos");
	case AP_CONNECT: return _("Móvil y PC");
	case AP_DL: return _("Descargas");
	case AP_CLOUD: return _("Nube");
	case AP_HIST: return _("Enlaces");
	case AP_MUSIC: return _("Música");
	case AP_READER: return _("Libros");
	case AP_SHARE: return _("Compartir");
	default: return _("Ajustes");
	}
}
static const char *ap_desc(int i)
{
	switch (i) {
	case AP_FILES: return _("La tarjeta SD: carpetas, capturas, fotos, CIA, homebrew, partidas y papelera.");
	case AP_TITLES: return _("Tus juegos y apps en una biblioteca: tiempo de juego, inicio rápido, copias de seguridad de partidas y desinstalación.");
	case AP_CONNECT: return _("Transfiere archivos con el móvil o el ordenador desde el navegador, con un código QR. Incluye la actividad y los dispositivos vinculados.");
	case AP_DL: return _("Descarga archivos desde un enlace o un código QR y consulta los archivos descargados (carpeta /Downloads). Los CIA se instalan durante la descarga.");
	case AP_CLOUD:
		return cl_connected() ? _("Tu OneDrive en la consola: explora y organiza tus archivos. Las capturas y las copias de tus partidas se suben automáticamente en segundo plano.")
		                      : _("Conecta tu cuenta de OneDrive con un código QR, sin escribir contraseñas en la consola.");
	case AP_HIST: return _("Los enlaces que guardas para luego y los de tus descargas: vuelve a descargarlos, compártelos con su código QR o envíalos al móvil.");
	case AP_MUSIC: return _("Escucha SoundCloud en streaming y la música de tu tarjeta SD. Sigue sonando en segundo plano.");
	case AP_READER: return _("PDF, manga y cómics (CBZ), EPUB, DOCX y TXT de la tarjeta SD, organizados en una biblioteca. Se leen con la consola en vertical, con zoom.");
	case AP_SHARE: return _("Envía archivos y apps homebrew a otras consolas cercanas de la misma red Wi-Fi. Vincúlalas una vez y comparte con un toque.");
	default: return _("Conexión, seguridad, idioma, tema y actualizaciones.");
	}
}

static void hm_load(void)
{
	if (HM.loaded)
		return;
	HM.loaded = true;
	// lo de cada día arriba y, abajo, lo de conectar y configurar
	static const u8 DEF[AP_N] = {AP_FILES, AP_TITLES, AP_DL, AP_MUSIC, AP_READER, AP_CLOUD, AP_HIST, AP_CONNECT, AP_SHARE, AP_SETTINGS};
	memcpy(HM.ord, DEF, sizeof DEF);
	FILE *f = fopen(HM_CFG, "r");
	char ln[128];
	bool v2 = false; // (un orden guardado antes de este se cambia por el nuevo)
	u8 saved[AP_N];
	bool have = false;
	while (f && fgets(ln, sizeof ln, f)) {
		if (!strncmp(ln, "v=2", 3))
			v2 = true;
		if (!strncmp(ln, "small=", 6))
			HM.small = atoi(ln + 6) != 0;
		else if (!strncmp(ln, "sel=", 4))
			HM.sel = clampf(atoi(ln + 4), 0, AP_N - 1);
		else if (!strncmp(ln, "order=", 6)) { // solo si es un orden completo (cada app una vez)
			u8 o[AP_N];
			bool seen[AP_N] = {0}, ok = true;
			char *p = ln + 6;
			for (int i = 0; i < AP_N && ok; i++) {
				int v = (int)strtol(p, &p, 10);
				ok = v >= 0 && v < AP_N && !seen[v];
				if (ok)
					seen[v] = true, o[i] = v;
				if (*p == ',')
					p++;
			}
			if (ok)
				memcpy(saved, o, sizeof o), have = true;
		}
	}
	if (f)
		fclose(f);
	if (have && v2)
		memcpy(HM.ord, saved, sizeof saved);
}
static void hm_save(void)
{
	FILE *f = fopen(HM_CFG, "w");
	if (!f)
		return;
	fprintf(f, "v=2\nsmall=%d\nsel=%d\norder=", HM.small ? 1 : 0, HM.sel);
	for (int i = 0; i < AP_N; i++)
		fprintf(f, i ? ",%d" : "%d", HM.ord[i]);
	fputc('\n', f);
	fclose(f);
}

static void hm_edit_end(void)
{
	HM.edit = HM.lift_key = false;
	HM.lift = -1;
	hm_save();
}

static bool hm_is_open(void) { return HM.open && !U.ins_pend; }
static int hm_cols(void) { return HM.small ? 6 : 5; }
static int hm_rows(void) { return HM.small ? 3 : 2; }
static int hm_per_page(void) { return hm_cols() * hm_rows(); }
static int hm_pages(void) { return (AP_N + hm_per_page() - 1) / hm_per_page(); }

// ---- abrir y cerrar una app desde su icono (como en iOS): al abrirla, la app aparece por un hueco que crece desde
// su icono hasta llenar la pantalla; al volver, una tarjeta de su color se encoge hasta su icono del inicio.
// Con «Reducir movimiento», nada de esto: el inicio ya aparece fundiéndose
static struct {
	bool on, open;
	int app;
	Spring p;
	struct { float x, y, s, at; } r[AP_N]; // (dónde se dibujó cada icono la última vez)
} ZM;

static void zm_note(int app, float x, float y, float s)
{
	if (app >= 0 && app < AP_N)
		ZM.r[app].x = x, ZM.r[app].y = y, ZM.r[app].s = s, ZM.r[app].at = g_time;
}

static void zm_start(int app, bool open)
{
	if (g_a11y.reduce_motion || app < 0 || app >= AP_N || (open && g_time - ZM.r[app].at > 0.5f))
		return; // (al volver, su sitio se apunta al dibujar el inicio en este mismo fotograma)
	ZM.on = true, ZM.open = open, ZM.app = app;
	spring_set(&ZM.p, 0);
}

static void zm_draw(void)
{
	if (!ZM.on || (!ZM.open && g_time - ZM.r[ZM.app].at > 0.5f)) { // (volviendo: si su icono no se ve, sin tarjeta)
		ZM.on = false;
		return;
	}
	float e = fminf(1.04f, spring_step(&ZM.p, 1, 0.42f, 0.88f));
	if (e >= 0.995f && fabsf(ZM.p.v) < 0.05f) {
		ZM.on = false;
		return;
	}
	float f = ZM.open ? e : 1 - e; // (cuánto de la pantalla ocupa)
	const float *t = &ZM.r[ZM.app].x;
	float x = t[0] * (1 - f), y = t[1] * (1 - f), w = t[2] + (BOT_W - t[2]) * f, h = t[2] + (SCR_H - t[2]) * f;
	float r = t[2] * 0.30f * (1 - f) + 12 * f;
	u32 col = ap_col(ZM.app);
	if (ZM.open) {
		// fuera del hueco, aún el inicio; dentro, la app con su color encima que se va
		float oa = 1 - clampf(e * 1.4f, 0, 1);
		u32 bg = col_alpha(T.bg, oa);
		draw_rect(0, 0, BOT_W, y, bg);
		draw_rect(0, y + h, BOT_W, SCR_H - y - h, bg);
		draw_rect(0, y, x, h, bg);
		draw_rect(x + w, y, BOT_W - x - w, h, bg);
		float ca = 1 - clampf((e - 0.25f) / 0.55f, 0, 1);
		draw_rrect(x, y, w, h, r, col_alpha(col, ca));
		ap_icon_body(V.icon_style, ZM.app, x + w / 2 - t[2] / 2, y + h / 2 - t[2] / 2, t[2], ca * (1 - clampf(e * 2, 0, 1)));
	} else {
		// la tarjeta de la app que se encoge hasta su icono, y se funde con él al llegar
		float ca = 1 - clampf((e - 0.7f) / 0.3f, 0, 1);
		draw_shadow(x, y + 3, w, h, r, col_alpha(T.shadow, ca));
		draw_rrect(x, y, w, h, r, col_alpha(col, ca));
		float is = t[2] * (0.6f + 0.4f * e);
		ap_icon_body(V.icon_style, ZM.app, x + w / 2 - is / 2, y + h / 2 - is / 2, is, ca * clampf(e * 2, 0, 1));
	}
}

static void hm_show(void)
{
	if (!HM.open && U.app >= 0 && U.app < AP_N)
		zm_start(U.app, false); // (de la app a su icono)
	hm_load();
	// las hojas abiertas en una aplicación se cierran: si no, al abrir otra seguirían tapando su entrada sin verse
	HB.focus = -1;
	XS.open = QA.open = DVS.open = UL.open = FM.open = PM.open = TY.open = VS.open = MA.open = MC.open = SXP.open = TS.open = HS.open = ZS.open = DS.open = TT.open = TT.rs_open = false;
	HM.open = true;
	HM.fade = 0;
	HM.page_pos = HM.sel / hm_per_page();
	U.nav_eat = true;
}

// abrir una aplicación: lo que tiene pantalla propia encima del inicio (vuelve sola aquí) o la suya
static void hm_launch(int i)
{
	WHERE("abrir una app");
	if (HM.open)
		zm_start(i, true); // (desde su icono)
	hm_save();
	if (U.app == AP_FILES && U.tab == TAB_FILES && (F.path[0] == '/' || F.trash))
		util_strlcpy(FILES_LAST, F.path, sizeof FILES_LAST);
	switch (i) {
	case AP_CLOUD: cl_open(); return;
	case AP_HIST:
		hist_init();
		HI.l.sel = 0, HI.l.off = HI.l.target = 0, HI.om = HI.ad = HI.dv = false;
		HI.map_tab = -1, HI.tab = 0;
		hi_remap();
		if (!HI.nlater && hist_count()) // nada para luego: a lo descargado
			HI.tab = 1, HI.map_tab = -1, hi_remap();
		HI.sw = 1;
		break;
	case AP_MUSIC:
		mlib_init(); // (la biblioteca: busca lo nuevo en segundo plano)
		break;
	case AP_SHARE:
		share_discover();
		break;
	case AP_READER:
		rlib_init(); // (la biblioteca: busca lo nuevo en segundo plano)
		rv_cfg_load();
		break;
	default: break;
	}
	HM.open = false;
	U.page = PAGE_MAIN;
	U.buttons = false;
	U.app = i;
	U.app_root[0] = 0;
	if (i == AP_CONNECT) { // el QR arriba; abajo, la actividad y los dispositivos
		if (V.srv_off)
			srv_set(true);
		if (U.tab != TAB_DEVICES)
			U.tab = TAB_ACTIVITY;
		return;
	}
	if (i == AP_SETTINGS) {
		U.tab = TAB_SETTINGS;
		return;
	}
	U.tab = TAB_FILES;
	F.ret_from[0] = F.ret_to[0] = 0; // (cada app con su propio «atrás»)
	if (i == AP_DL) { // sus tarjetas; la última abre la carpeta de descargas con lo de Archivos
		DLV = DLQ = false;
		DLV_n = -1;
		fsx_mkdirs(DL_DIR);
		util_strlcpy(U.app_root, DL_DIR, sizeof U.app_root);
		return;
	}
	if (i == AP_TITLES) {
		f_load("@titles");
		util_strlcpy(U.app_root, "@titles", sizeof U.app_root);
		return;
	}
	if (i == AP_MUSIC || i == AP_SHARE || i == AP_READER || i == AP_HIST) // su pantalla (ml_bottom, sh_bottom, rl_bottom, hi_bottom)
		return;
	// Archivos: en su última carpeta (no en la de otra app: Descargas, Títulos o sus copias)
	f_load(FILES_LAST[0] ? FILES_LAST : "/");
}

// un icono de aplicación: cuadrado redondeado con el color de la app; elegido, con su borde y su brillo
static void hm_tile(int i, float x, float y, float s, bool sel, bool label, float a)
{
	float r = s * 0.30f;
	// con volumen: su sombra, un degradado de arriba (más luz) abajo y el filo de luz
	draw_shadow(x, y + 2, s, s, r, col_alpha(T.shadow, a));
	if (sel) {
		draw_rrect(x - 4, y - 4, s + 8, s + 8, r + 4, col_alpha(T.accent, 0.22f * a));
		draw_rrect(x - 2, y - 2, s + 4, s + 4, r + 2, col_alpha(T.accent, a));
	}
	ap_icon_body(V.icon_style, i, x, y, s, a);
	// aviso: lo que está en marcha (Actividad) o lo que falta por hacer
	int badge = 0;
	if (i == AP_CONNECT || i == AP_DL)
		for (int k = 0; k < MAX_XFERS; k++)
			badge += V.xfers[k].st == XS_RUNNING && (i == AP_CONNECT) == (V.xfers[k].kind != XF_FETCH);
	if (i == AP_SETTINGS && U.upd.st == UPD_AVAILABLE && U.upd.has_file) // hay una versión nueva de Cloud3DS
		badge = 1;
	if (badge > 0) {
		char b[8];
		snprintf(b, sizeof b, "%d", badge > 9 ? 9 : badge);
		float bw = fmaxf(15, text_width(b, 0.36f) + 8), bx = x + s - bw + 5, by = y - 5;
		u32 bc = T.fill_danger;
		draw_rrect(bx - 2, by - 2, bw + 4, 19, 9.5f, col_alpha(T.bg, a));
		draw_rrect(bx, by, bw, 15, 7.5f, col_alpha(bc, a));
		text_draw_center(b, bx + bw / 2, by + 7.5f - text_lineh(0.36f) / 2, 0.36f, col_alpha(0xFFFFFFFF, a));
	}
	if (label) {
		const char *n = ap_name(i);
		float lw = fminf(text_width(n, 0.36f), s + 22);
		text_draw_clip(n, x + s / 2 - lw / 2, y + s + 4, s + 22, 0.36f, col_alpha(sel ? T.text : T.text2, a));
	}
}

// arriba: la aplicación elegida, en grande, con lo más útil de ella
// abajo de la pantalla de arriba del inicio: lo que suena y lo último que se leía, con su carátula y su portada (si
// hay alguna de las dos). Se abren desde su aplicación
static void rc_pump(void);
static void rc_draw(const RBook *b, float x, float y, float w, float h, float r);
static void hm_widgets(float a, float ymin)
{
	bool mus = mu_on();
	rlib_peek();
	const RBook *lb;
	int n = rlib_lock(&lb), best = -1;
	for (int k = 0; k < n; k++)
		if (lb[k].last && (best < 0 || lb[k].last > lb[best].last))
			best = k;
	static RBook bk;
	if (best >= 0)
		bk = lb[best];
	rlib_unlock();
	int nw = mus + (best >= 0);
	if (!nw || a < 0.05f)
		return;
	const float h = 40, gap = 10, x0 = 24, W = TOP_W - 48, y = fmaxf(170, ymin + 6);
	if (y + h > SCR_H - 26) // (no cabe debajo de lo de la aplicación)
		return;
	float w = nw == 2 ? (W - gap) / 2 : W, x = x0;
	if (mus) {
		mu_sync_cover();
		draw_rrect(x, y, w, h, 10, col_alpha(T.surface, a));
		if (MU.cover.ok)
			draw_texture_round(&MU.cover, x + 5, y + 5, h - 10, h - 10, 5, a);
		else {
			draw_rrect(x + 5, y + 5, h - 10, h - 10, 5, col_alpha(ap_col(AP_MUSIC), 0.2f * a));
			draw_icon(IC_SPEAKER, x + h / 2, y + h / 2, 13, col_alpha(ap_col(AP_MUSIC), a));
		}
		float tx = x + h + 4, tw = w - h - 12;
		text_draw_clip(MU.s.st == MU_PLAY ? _("Ahora suena") : _("En pausa"), tx, y + 5, tw, 0.36f, col_alpha(ap_col(AP_MUSIC), a));
		char t[300];
		snprintf(t, sizeof t, MU.s.artist[0] ? "%s · %s" : "%s", MU.s.title, MU.s.artist);
		text_draw_clip(t, tx, y + 20, tw, TS_SUB, col_alpha(T.text, a));
		x += w + gap;
	}
	if (best >= 0) {
		rc_pump();
		draw_rrect(x, y, w, h, 10, col_alpha(T.surface, a));
		rc_draw(&bk, x + 7, y + 4, 23, h - 8, 2);
		float tx = x + 38, tw = w - 46;
		char l[64], tb[128];
		if (bk.pages > 0)
			snprintf(l, sizeof l, _("Seguir leyendo · %d %%"), (bk.page + 1) * 100 / bk.pages);
		else
			util_strlcpy(l, _("Seguir leyendo"), sizeof l);
		text_draw_clip(l, tx, y + 5, tw, 0.36f, col_alpha(ap_col(AP_READER), a));
		text_draw_clip(rb_title(&bk, tb, sizeof tb), tx, y + 20, tw, TS_SUB, col_alpha(T.text, a));
	}
}

static void hm_top(void)
{
	hm_load(); // (el orden de los iconos)
	draw_screen_bg(TOP_W);
	draw_cloud_glow(80, 104, 52, 0.30f);
	draw_header();
	HM.fade = approach(HM.fade, 1, 8);
	float a = ease_out_cubic(HM.fade);
	if (MU.open) { // la música abierta desde aquí: su pantalla de siempre
		music_top(1);
		toast_draw_top();
		return;
	}
	int i = hm_app(HM.sel);
	const float IX = 24, IY = 46, IS = 112;
	float yo = (1 - a) * 8;
	draw_shadow(IX, IY + 3 + yo, IS, IS, IS * 0.30f, col_alpha(T.shadow, a));
	ap_icon_body(V.icon_style, i, IX, IY + yo, IS, a);
	float tx = IX + IS + 22, tw = TOP_W - tx - 20, y = IY + 2 + yo;
	text_draw_clip(ap_name(i), tx, y, tw, 0.9f, col_alpha(T.text, a));
	y += text_lineh(0.9f) + 4;
	y += text_wrap_lines(ap_desc(i), tw, TS_SUB, 4, tx, y, col_alpha(T.text2, a), true) * text_lineh(TS_SUB) + 10;
	// lo de cada una
	char s1[160] = "", s2[96] = "";
	u32 c1 = T.text3, c2 = T.accent;
	if (i == AP_FILES) {
		u64 fr = 0, tot = 0;
		if (sd_space(&fr, &tot) && tot) {
			float f = 1 - (float)((double)fr / tot);
			draw_rrect(tx, y, tw, 6, 3, col_alpha(T.surface2, a));
			draw_grad_h(tx, y, fmaxf(6, tw * f), 6, col_alpha(T.accent, a), col_alpha(T.accent2, a));
			char fs[24], ts[24];
			util_fmt_size(fs, sizeof fs, fr), util_fmt_size(ts, sizeof ts, tot);
			snprintf(s1, sizeof s1, _("%s libres de %s"), fs, ts);
			y += 12;
		}
	} else if (i == AP_TITLES) {
		if (TI_n) {
			u64 tt = 0;
			for (int k = 0; k < TI_n; k++)
				tt += TI[k].size + TI[k].upd_size + TI[k].dlc_size;
			char z[24];
			util_fmt_size(z, sizeof z, tt);
			snprintf(s1, sizeof s1, TI_n == 1 ? _("1 título · %s") : _("%d títulos · %s"), TI_n, z);
		}
	} else if (i == AP_CLOUD) {
		CloudInfo ci;
		cloud_get(&ci);
		if (ci.st == CLS_ON) {
			if (ci.total) { // el espacio de OneDrive, como la barra de iCloud
				float f = clampf((float)((double)ci.used / ci.total), 0, 1);
				draw_rrect(tx, y, tw, 6, 3, col_alpha(T.surface2, a));
				draw_grad_h(tx, y, fmaxf(6, tw * f), 6, col_alpha(T.accent, a), col_alpha(T.accent2, a));
				char us[24], ts[24];
				util_fmt_size(us, sizeof us, ci.used), util_fmt_size(ts, sizeof ts, ci.total);
				snprintf(s1, sizeof s1, _("%s de %s usados"), us, ts);
				y += 12;
			} else
				snprintf(s1, sizeof s1, "%s", ci.email[0] ? ci.email : ci.name);
			c2 = cl_sync_text(&ci, s2, sizeof s2);
		} else
			util_strlcpy(s1, _("Sin conectar"), sizeof s1);
	} else if (i == AP_CONNECT) {
		int on = online_count(), run = 0;
		for (int k = 0; k < MAX_XFERS; k++)
			run += V.xfers[k].st == XS_RUNNING && V.xfers[k].kind != XF_FETCH;
		if (run)
			snprintf(s1, sizeof s1, run == 1 ? _("1 transferencia en curso") : _("%d transferencias en curso"), run), c1 = T.accent;
		else if (on)
			snprintf(s1, sizeof s1, on == 1 ? _("%d dispositivo conectado") : _("%d dispositivos conectados"), on), c1 = T.ok;
		else
			util_strlcpy(s1, _("Ningún dispositivo conectado"), sizeof s1);
		if (V.ip && !V.srv_off) {
			char url[64];
			url_text(url, sizeof url, false);
			snprintf(s2, sizeof s2, "%s · PIN %s", url, V.pin);
		}
	} else if (i == AP_DL) {
		int run = 0;
		for (int k = 0; k < MAX_XFERS; k++)
			run += V.xfers[k].st == XS_RUNNING && V.xfers[k].kind == XF_FETCH;
		if (run)
			snprintf(s1, sizeof s1, run == 1 ? _("1 descarga en curso") : _("%d descargas en curso"), run), c1 = T.accent;
		const char *cl = clip_text();
		if (!strncasecmp(cl, "http", 4))
			util_strlcpy(s2, _("Hay un enlace en el portapapeles"), sizeof s2);
	}
	if (s1[0])
		text_draw_clip(s1, tx, y, tw, TS_SUB, col_alpha(c1, a)), y += text_lineh(TS_SUB) + 2;
	if (s2[0])
		text_draw_clip(s2, tx, y, tw, TS_SUB, col_alpha(c2, a)), y += text_lineh(TS_SUB);
	hm_widgets(a, y);
	char hint[160];
	if (HM.edit)
		snprintf(hint, sizeof hint, _("Arrastra los iconos o usa %s y la cruceta · %s Listo"), GLYPH_A, GLYPH_B);
	else if (hm_pages() > 1)
		snprintf(hint, sizeof hint, _("%s Abrir · %s Cambiar de página · %s Tamaño de los iconos"), GLYPH_A, "L R", GLYPH_Y);
	else
		snprintf(hint, sizeof hint, _("%s Abrir · %s Tamaño de los iconos · START Salir"), GLYPH_A, GLYPH_Y);
	text_draw_center(hint, TOP_W / 2, SCR_H - 18, 0.36f, T.text3);
	toast_draw_top();
}

// abajo: la barra (dirección, PIN y el tamaño de los iconos) y la cuadrícula, por páginas
static void hm_bottom(void)
{
	hm_load();
	draw_screen_bg(BOT_W);
	bool modal = g_dialog.open || MU.open || QRS.open || U.ins_pend;
	// barra
	draw_rect(0, 0, BOT_W, HM_BAR, T.surface);
	draw_rect(0, HM_BAR - 1, BOT_W, 1, T.divider);
	float x = 8;
	char ip[48] = "", pin[24];
	if (V.ip && !V.srv_off)
		url_text(ip, sizeof ip, false);
	else
		util_strlcpy(ip, V.srv_off ? _("Servidor apagado") : _("Sin red"), sizeof ip);
	float w = text_width(ip, 0.38f) + 28;
	draw_rrect(x, 5, w, 20, 10, T.surface2);
	draw_circle(x + 11, 15, 3.5f, V.ip && !V.srv_off ? T.ok : T.text3);
	text_draw(ip, x + 20, 15 - text_lineh(0.38f) / 2, 0.38f, T.text2);
	x += w + 6;
	if (V.ip && !V.srv_off) {
		snprintf(pin, sizeof pin, "PIN %s", V.pin);
		w = text_width(pin, 0.38f) + 18;
		draw_rrect(x, 5, w, 20, 10, T.surface2);
		text_draw(pin, x + 9, 15 - text_lineh(0.38f) / 2, 0.38f, T.text);
	}
	// el portapapeles: archivos (tocar lleva a Archivos, a pegarlos) o un enlace
	if (FP.mode || CC.mode || clip_text()[0]) {
		char cb[40];
		if (FP.mode || CC.mode)
			snprintf(cb, sizeof cb, "%d", CC.mode ? CC.n : FP.n > 1 ? FP.n : 1);
		else
			util_strlcpy(cb, _("Enlace"), sizeof cb);
		float cw2 = text_width(cb, 0.38f) + 30, cx2 = BOT_W - 70 - cw2;
		if (cx2 > x + 4) {
			draw_rrect(cx2, 5, cw2, 20, 10, col_alpha(T.accent2, 0.22f));
			draw_icon(IC_DUP, cx2 + 12, 15, 11, T.accent2);
			text_draw(cb, cx2 + 22, 15 - text_lineh(0.38f) / 2, 0.38f, T.accent2);
			if (!modal && tap(cx2, 0, cw2, HM_BAR)) {
				if (FP.mode || CC.mode)
					hm_launch(AP_FILES);
				else
					toast_icon(clip_text(), IC_DUP, T.accent2);
			}
		}
	}
	// en modo edición: «Listo» (como en iOS); si no, el tamaño de los iconos
	HM.edit_a = approach(HM.edit_a, HM.edit ? 1 : 0, 12);
	if (HM.edit) {
		const char *dl = _("Listo");
		float dw = text_width(dl, 0.42f) + 24, dx = BOT_W - 8 - dw;
		draw_rrect(dx, 4, dw, 22, 11, touch_in(dx, 0, dw, HM_BAR) ? col_lerp(T.fill, T.text, 0.15f) : T.fill);
		text_draw_center(dl, dx + dw / 2, 15 - text_lineh(0.42f) / 2, 0.42f, T.on_fill);
		if (!modal && tap(dx, 0, dw + 8, HM_BAR))
			hm_edit_end();
	}
	for (int k = 0; k < 2 && !HM.edit; k++) {
		float bx = BOT_W - 64 + k * 30, on = (k == 1) == HM.small;
		draw_rrect(bx, 5, 26, 20, 10, on ? col_alpha(T.accent, 0.25f) : T.surface2);
		u32 ic = on ? T.accent : T.text3;
		if (k == 0)
			draw_rrect_outline(bx + 8, 10, 10, 10, 2.5f, 1.5f, ic);
		else
			for (int q = 0; q < 4; q++)
				draw_rrect(bx + 8 + (q % 2) * 6, 9 + (q / 2) * 6, 4.5f, 4.5f, 1.2f, ic);
		if (!modal && tap(bx, 0, 28, HM_BAR) && HM.small != (k == 1)) {
			HM.small = k == 1;
			HM.page_pos = HM.sel / hm_per_page();
			hm_save();
		}
	}
	// la cuadrícula
	int cols = hm_cols(), rows = hm_rows(), per = hm_per_page(), pages = hm_pages();
	float s = HM.small ? 38 : 50, cw = (BOT_W - 12) / (float)cols, gy = HM.small ? HM_BAR + 14 : HM_BAR + 16, rh = HM.small ? 54 : 80;
	if (!modal && !HM.small && HM.strip) { // en la franja: ← → sus tarjetas (en hm_strip), ↑ de vuelta a los iconos
		if (g_krepeat & KEY_UP)
			HM.strip = false;
		g_krepeat &= ~(KEY_UP | KEY_DOWN);
	} else if (!modal && !HM.small && (g_krepeat & KEY_DOWN) && ((HM.sel % per) / cols == rows - 1 || HM.sel + cols >= AP_N)) {
		HM.strip = true, U.buttons = true; // (de la última fila, abajo: a la franja)
		g_krepeat &= ~KEY_DOWN;
	}
	if (HM.edit && !modal) {
		HM.strip = false;
		if (g_kdown & KEY_A) {
			if (HM.lift_key)
				HM.lift = -1, HM.lift_key = false, hm_save();
			else
				HM.lift = HM.sel, HM.lift_key = true, sfx_play(SFX_LIFT);
			g_kdown &= ~KEY_A;
		}
		if (g_kdown & (KEY_B | KEY_X)) {
			if (HM.lift_key)
				HM.lift = -1, HM.lift_key = false, hm_save();
			else
				hm_edit_end();
			g_kdown &= ~(KEY_B | KEY_X);
		}
	} else if (!modal && !HM.strip && (g_kdown & KEY_X)) { // X: editar el inicio (también manteniendo pulsado un icono)
		HM.edit = true, HM.lift = -1;
		g_kdown &= ~KEY_X;
	}
	if (!modal && !HM.strip) {
		int sel = HM.sel;
		if (g_krepeat & KEY_RIGHT) sel = sel % cols == cols - 1 || sel + 1 >= AP_N ? (sel / per + 1 < pages ? (sel / per + 1) * per + (sel % per) / cols * cols : sel) : sel + 1;
		if (g_krepeat & KEY_LEFT) sel = sel % cols == 0 ? (sel / per > 0 ? (sel / per - 1) * per + (sel % per) / cols * cols + cols - 1 : sel) : sel - 1;
		if (g_krepeat & KEY_DOWN) sel = (sel % per) / cols < rows - 1 && sel + cols < AP_N ? sel + cols : sel;
		if (g_krepeat & KEY_UP) sel = (sel % per) / cols > 0 ? sel - cols : sel;
		if (g_kdown & (KEY_R | KEY_ZR)) sel = (sel / per + 1 < pages) ? (sel / per + 1) * per : sel;
		if (g_kdown & (KEY_L | KEY_ZL)) sel = sel / per > 0 ? (sel / per - 1) * per : sel;
		if (sel >= AP_N) sel = AP_N - 1;
		if (sel != HM.sel && HM.edit && HM.lift_key) // llevando un icono: va con la selección
			hm_move(HM.sel, sel), HM.lift = sel;
		if (sel != HM.sel)
			HM.sel = sel, U.buttons = true;
		if (g_kdown & KEY_Y && !HM.edit) {
			HM.small = !HM.small;
			hm_save();
		}
		// deslizar para cambiar de página
		if (!HM.edit && g_touch.held && g_touch.drag && g_touch.sy > HM_BAR && (HM.small || g_touch.sy < HM_STRIP_Y - 4))
			HM.dragging = true, HM.drag_dx += g_touch.x - g_touch.px;
		if (HM.dragging && !g_touch.held) {
			int pg = HM.sel / per;
			if (HM.drag_dx < -40 && pg + 1 < pages)
				HM.sel = (pg + 1) * per;
			else if (HM.drag_dx > 40 && pg > 0)
				HM.sel = (pg - 1) * per;
			HM.dragging = false, HM.drag_dx = 0;
		}
	}
	int page = HM.sel / per;
	HM.page_pos = approach(HM.page_pos, page, 14);
	float shift = (HM.dragging ? HM.drag_dx : 0) - HM.page_pos * BOT_W;
	// con el dedo, en modo edición: el icono que se lleva sigue al dedo y los demás le hacen sitio
	if (HM.edit && !modal && !HM.lift_key) {
		if (HM.lift >= 0 && g_touch.held) {
			int c = (int)((g_touch.x - 6) / cw), r = (int)((g_touch.y - gy + rh * 0.25f) / rh);
			if (c >= 0 && c < cols && r >= 0 && r < rows) {
				int to = page * per + r * cols + c;
				if (to >= AP_N)
					to = AP_N - 1;
				if (to != HM.lift)
					hm_move(HM.lift, to), HM.lift = to, HM.sel = to;
			}
		} else if (HM.lift >= 0) // lo soltó
			HM.lift = -1, hm_save();
	}
	float lx = 0, ly = 0;
	for (int i = 0; i < AP_N; i++) {
		int p = i / per, k = i % per;
		float tx = 6 + p * BOT_W + (k % cols) * cw + (cw - s) / 2 + shift, ty = gy + (k / cols) * rh;
		if (tx + s < -10 || tx > BOT_W + 10)
			continue;
		// para entrar: mantener pulsado un icono (como en iOS); dentro, tocar uno lo coge
		if (!modal && !HM.edit && long_press(tx - 4, ty - 4, s + 8, s + (HM.small ? 8 : 22)))
			HM.edit = true, HM.lift = i, HM.sel = i, HM.dragging = false, HM.drag_dx = 0, sfx_play(SFX_LIFT);
		else if (!modal && HM.edit && !HM.lift_key && HM.lift < 0 && g_touch.down && touch_in(tx - 4, ty - 4, s + 8, s + 8))
			HM.lift = i, HM.sel = i, sfx_play(SFX_LIFT);
		if (HM.edit && i == HM.lift && !HM.lift_key && g_touch.held) { // se dibuja al final, bajo el dedo
			lx = g_touch.x - s / 2, ly = g_touch.y - s / 2;
			continue;
		}
		float jx = 0, jy = 0;
		if (HM.edit_a > 0.01f && !g_a11y.reduce_motion) { // el temblor
			jx = sinf(g_time * 21 + i * 1.7f) * 1.3f * HM.edit_a;
			jy = cosf(g_time * 17 + i * 2.3f) * 1.0f * HM.edit_a;
		}
		bool up = HM.edit && i == HM.lift && HM.lift_key; // cogido con A: un poco más grande
		float ss = up ? s * 1.12f : s, o = (ss - s) / 2;
		hm_tile(hm_app(i), tx + jx - o, ty + jy - o, ss, i == HM.sel && !HM.strip, !HM.small, 1);
		zm_note(hm_app(i), tx, ty, s);
		if (!modal && !HM.edit && !g_touch.drag && tap(tx - 4, ty - 4, s + 8, s + (HM.small ? 8 : 22))) {
			if (HM.sel == i || HM.small) // (como en el menú de la consola: tocar la elegida la abre)
				hm_launch(hm_app(i));
			HM.sel = i, U.buttons = false;
		}
	}
	if (HM.edit && HM.lift >= 0 && !HM.lift_key && g_touch.held) { // el que se lleva, encima de todo
		draw_shadow(lx + 3, ly + 5, s * 1.15f, s * 1.15f, s * 0.35f, col_alpha(T.shadow, 0.8f));
		hm_tile(hm_app(HM.lift), lx - s * 0.075f, ly - s * 0.075f, s * 1.15f, false, false, 0.92f);
	}
	// pie: páginas o el nombre de la elegida (con los iconos pequeños no se ven los nombres)
	if (HM.small)
		text_draw_center(ap_name(hm_app(HM.sel)), BOT_W / 2, SCR_H - 22, TS_BODY, T.text);
	else if (pages > 1) {
		float dx = BOT_W / 2 - (pages * 10 + 6) / 2.0f;
		for (int p = 0; p < pages; p++) {
			bool on = p == page;
			draw_rrect(dx, SCR_H - 14, on ? 16 : 6, 6, 3, on ? T.accent : T.divider);
			dx += on ? 22 : 12;
		}
	}
	if (!HM.small)
		hm_strip(modal);
	else
		HM.strip = false;
	if (!modal && !HM.strip && !HM.edit && (g_kdown & KEY_A))
		hm_launch(hm_app(HM.sel));
	music_sheet();
	qrs_draw();
	dw_card();
	install_card();
	un_card();
	dialog_draw();
}

// ================================================================ Lector
// La biblioteca (rlib: lo que hay en la SD y por dónde se va) y la lectura (rd_*: MuPDF en su hilo). Al leer, el
// documento ocupa las dos pantallas: en horizontal, una página repartida entre las dos (de arriba abajo); como un
// libro (la consola de lado), una página en cada pantalla, giradas. B cierra; X, las opciones; Y, girar.

enum { RLT_RECENT, RLT_ALL };
static struct {
	bool init;
	int tab;
	List l;
	u32 built;
	int built_tab;
	RBook *lib;              // copia de la biblioteca
	int nlib;
	int *ix, n;              // los documentos a la vista
	bool om, om_just;        // opciones de un documento
	float om_anim;
	int om_sel, om_i;
	bool hm, hm_just;        // opciones de la cabecera
	float hm_anim;
	int hm_sel;
} RL;

static struct {
	bool open;
	char path[256], name[128];
	int ret_app;             // a dónde se vuelve al cerrar
	int st, page, pages;     // st: RD_*
	bool reflow, first;      // first: aún no se colocó en la página guardada
	int saved_page, saved_pages;
	int zoom;                // 0 la página entera (100 %) … RV_ZN − 1 (300 %)
	float pcx, pcy;          // lo que se ve (0-1 en cada sentido de la página)
	bool rtl;                // de derecha a izquierda (manga)
	int em;                  // letra de lo que se recoloca (puntos)
	u32 lgen;
	bool relaying;
	Texture tex;             // la página (girada)
	RdReq have;
	bool has;
	u64 hud_t, save_t;
	bool dirty;
	bool menu, menu_just;
	float menu_anim;
	int menu_sel;
	bool want_page;          // «Ir a la página»: teclado, fuera del dibujo
} RV = {.em = 11};

#define RV_ZN 5 // zoom: 100 % (la página entera) a 300 %
#define RV_CFG APP_DIR "/lector.cfg"
static void rv_cfg_load(void)
{
	static bool done;
	if (done)
		return;
	done = true;
	FILE *f = fopen(RV_CFG, "r");
	char ln[64];
	while (f && fgets(ln, sizeof ln, f)) { // (lo de otras versiones, como «view» u «orient», se ignora)
		if (!strncmp(ln, "rtl=", 4))
			RV.rtl = atoi(ln + 4) != 0;
		else if (!strncmp(ln, "zoom2=", 6))
			RV.zoom = clampf(atoi(ln + 6), 0, RV_ZN - 1);
		else if (!strncmp(ln, "em=", 3))
			RV.em = clampf(atoi(ln + 3), 8, 20);
	}
	if (f)
		fclose(f);
}
static void rv_cfg_save(void)
{
	FILE *f = fopen(RV_CFG, "w");
	if (f)
		fprintf(f, "rtl=%d\nzoom2=%d\nem=%d\n", RV.rtl ? 1 : 0, RV.zoom, RV.em), fclose(f);
}

static const char *rd_kind_name(int k)
{
	static const char *const N[RK_N] = {"PDF", "CBZ", "EPUB", "DOCX", "TXT"};
	return k >= 0 && k < RK_N ? N[k] : "";
}
static IconId rd_kind_icon(int k) { return k == RK_CBZ ? IC_IMAGE : k == RK_EPUB ? IC_BOOK : k == RK_TXT ? IC_NOTE : IC_FILE; }
static u32 rd_kind_col(int k)
{
	return k == RK_PDF ? 0xFF4444EF : k == RK_CBZ ? 0xFFF755A8 : k == RK_EPUB ? T.accent : k == RK_DOCX ? 0xFFF6823B : T.text2;
}

// el nombre que se enseña: el título del documento o el del archivo sin extensión
static const char *rb_title(const RBook *b, char *buf, size_t n)
{
	if (b->title[0])
		return b->title;
	const char *s = strrchr(b->path, '/');
	util_strlcpy(buf, s ? s + 1 : b->path, n);
	char *dot = strrchr(buf, '.');
	if (dot && dot != buf)
		*dot = 0;
	return buf;
}

// orden natural: «Tomo 2» antes que «Tomo 10»
static int nat_cmp(const char *a, const char *b)
{
	while (*a && *b) {
		if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
			while (*a == '0')
				a++;
			while (*b == '0')
				b++;
			const char *ea = a, *eb = b;
			while (isdigit((unsigned char)*ea))
				ea++;
			while (isdigit((unsigned char)*eb))
				eb++;
			if (ea - a != eb - b)
				return (int)((ea - a) - (eb - b));
			int c = strncmp(a, b, ea - a);
			if (c)
				return c;
			a = ea, b = eb;
			continue;
		}
		int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
		if (ca != cb)
			return ca - cb;
		a++, b++;
	}
	return (unsigned char)*a - (unsigned char)*b;
}

static const RBook *RL_SORT;
static int rl_cmp_title(const void *x, const void *y)
{
	char a[128], b[128];
	return nat_cmp(rb_title(&RL_SORT[*(const int *)x], a, sizeof a), rb_title(&RL_SORT[*(const int *)y], b, sizeof b));
}
static int rl_cmp_last(const void *x, const void *y)
{
	const RBook *a = &RL_SORT[*(const int *)x], *b = &RL_SORT[*(const int *)y];
	return a->last < b->last ? 1 : a->last > b->last ? -1 : 0;
}

static void rl_parent(const char *path, char *out, size_t n)
{
	util_strlcpy(out, path, n);
	char *sl = strrchr(out, '/');
	if (sl && sl != out)
		*sl = 0;
	else if (sl)
		sl[1] = 0;
}

// rehace la vista (de la biblioteca, si cambió, y de la pestaña)
static void rl_build(void)
{
	u32 rev = rlib_rev();
	if (RL.lib && rev == RL.built && RL.built_tab == RL.tab)
		return;
	if (!RL.lib && !(RL.lib = malloc(sizeof(RBook) * RLIB_MAX)))
		return;
	if (!RL.ix && !(RL.ix = malloc(sizeof(int) * RLIB_MAX)))
		return;
	const RBook *b;
	int n = rlib_lock(&b);
	if (n)
		memcpy(RL.lib, b, sizeof(RBook) * n);
	rlib_unlock();
	RL.nlib = n;
	RL.built = rev, RL.built_tab = RL.tab;
	RL.n = 0;
	RL_SORT = RL.lib;
	for (int i = 0; i < n; i++)
		if (RL.tab != RLT_RECENT || RL.lib[i].last)
			RL.ix[RL.n++] = i;
	qsort(RL.ix, RL.n, sizeof(int), RL.tab == RLT_RECENT ? rl_cmp_last : rl_cmp_title);
}

static const RBook *rl_selected(void)
{
	List *l = &RL.l;
	return l->sel >= 0 && l->sel < RL.n ? &RL.lib[RL.ix[l->sel]] : NULL;
}

static void rv_open(const char *path, int ret_app);

// ---- portadas: las 24 últimas que se han visto. El hilo del Lector hace una cada vez (rd_cover): se le pide la
// primera que falte de las que se están dibujando, y cuando llega, la siguiente
#define RC_N 24
#define RC_W 112
#define RC_H 158
static struct {
	char path[256];
	Texture tex;
	u32 used;
	u8 st; // 0 libre, 1 esperando, 2 lista, 3 sin portada
} RC[RC_N];
static struct {
	u32 frame;
	int want;    // la que se está pidiendo (-1: ninguna)
	u64 since;
} RCQ = {.want = -1};

static void rc_pump(void)
{
	RCQ.frame++;
	if (RCQ.want < 0) // (la siguiente: la primera que espera, de las que se están viendo)
		for (int i = 0; i < RC_N; i++)
			if (RC[i].st == 1 && RCQ.frame - RC[i].used < 3) {
				RCQ.want = i, RCQ.since = util_ms();
				break;
			}
	if (RCQ.want < 0)
		return;
	int i = RCQ.want;
	if (RC[i].st != 1) {
		RCQ.want = -1;
		return;
	}
	u16 *px;
	int w, h;
	if (rd_cover(RC[i].path, RC_W, RC_H, &px, &w, &h)) {
		RC[i].st = tex_from_rgb565(&RC[i].tex, px, w, h) ? 2 : 3;
		free(px);
		RCQ.want = -1;
	} else if (util_ms() - RCQ.since > 8000) // (no llega: sin portada)
		RC[i].st = 3, RCQ.want = -1;
}

static Texture *rc_get(const char *path)
{
	int lru = -1;
	for (int i = 0; i < RC_N; i++) {
		if (RC[i].st && !strcmp(RC[i].path, path)) {
			RC[i].used = RCQ.frame;
			return RC[i].st == 2 ? &RC[i].tex : NULL;
		}
		if (!RC[i].st)
			lru = lru >= 0 && !RC[lru].st ? lru : i;
		else if (i != RCQ.want && RC[i].used != RCQ.frame && (lru < 0 || (RC[lru].st && RC[i].used < RC[lru].used)))
			lru = i;
	}
	if (lru < 0)
		return NULL;
	tex_free(&RC[lru].tex);
	util_strlcpy(RC[lru].path, path, sizeof RC[0].path);
	RC[lru].st = 1, RC[lru].used = RCQ.frame;
	return NULL;
}

// la portada de un documento en w × h (sin ella: un cuadro con el icono de su tipo)
static void rc_draw(const RBook *b, float x, float y, float w, float h, float r)
{
	Texture *t = rc_get(b->path);
	if (t) {
		draw_texture_round(t, x, y, w, h, r, 1);
		return;
	}
	draw_rrect(x, y, w, h, r, T.surface2);
	draw_icon(rd_kind_icon(b->kind), x + w / 2, y + h / 2, fminf(w, h) * 0.4f, rd_kind_col(b->kind));
}

// arriba, sin nada elegido: la ficha del Lector y cuántos documentos hay de cada tipo
static void rl_top_none(void)
{
	int found, cnt[RK_N] = {0};
	bool sc = rlib_scanning(&found);
	if (!RL.nlib && !sc) {
		app_idle_top(IC_BOOK, _("No hay documentos"), _("Copia PDF, CBZ, EPUB, DOCX o TXT a la SD (por ejemplo, a /Books o a /Manga) y aparecerán aquí."));
		return;
	}
	for (int i = 0; i < RL.nlib; i++)
		if (RL.lib[i].kind < RK_N)
			cnt[RL.lib[i].kind]++;
	const float x = 26, y = BODY_Y + 12, S = 84, tx = x + S + 20, tw = TOP_W - 22 - tx;
	ui_tile(NULL, IC_BOOK, x, y, S, 1);
	text_draw_clip(_("LIBROS"), tx, y + 4, tw, TS_CAPS, T.text3);
	text_draw_clip(_("Tu biblioteca"), tx, y + 17, tw, 0.72f, T.text);
	char l1[96];
	if (sc)
		snprintf(l1, sizeof l1, _("Buscando documentos en la SD… %d"), found);
	else
		snprintf(l1, sizeof l1, RL.nlib == 1 ? _("1 documento en la SD") : _("%d documentos en la SD"), RL.nlib);
	text_draw_clip(l1, tx, y + 17 + text_lineh(0.72f), tw, TS_BODY, T.text2);
	// cuántos de cada tipo, en su tarjeta
	const float cy = y + S + 16, ch = 50, cw = (TOP_W - 2 * x) / RK_N;
	draw_shadow(x, cy + 3, TOP_W - 2 * x, ch, 14, T.shadow);
	draw_surface(x, cy, TOP_W - 2 * x, ch, 14, 1);
	const char *kn[RK_N] = {"PDF", _("MANGA"), "EPUB", "DOCX", "TXT"};
	for (int k = 0; k < RK_N; k++) {
		float mx = x + k * cw + cw / 2;
		char v[16];
		snprintf(v, sizeof v, "%d", cnt[k]);
		text_draw_center(kn[k], mx, cy + 9, TS_CAPS, T.text3);
		text_draw_center(v, mx, cy + 23, 0.52f, T.text);
		if (k)
			draw_rect(x + k * cw, cy + 12, 1, 26, T.divider);
	}
	wrap_center(_("Se lee con la consola girada, como un libro"), TOP_W / 2, cy + ch + 16, TOP_W - 60, TS_SUB, 1, T.text3);
}

// arriba: lo elegido con su portada, el título y, en su tarjeta, por dónde vas (sin botones: todo se hace abajo)
static void rl_top(void)
{
	rl_build();
	rc_pump();
	const RBook *b = rl_selected();
	if (!b) {
		rl_top_none();
		return;
	}
	const float x = 26, y = BODY_Y + 6, CW = 100, CH = 142;
	draw_shadow(x, y + 3, CW, CH, 8, T.shadow);
	rc_draw(b, x, y, CW, CH, 8);
	const float tx = x + CW + 20, tw = TOP_W - 22 - tx;
	float ty = y + 4;
	text_draw_clip(b->last ? _("SEGUIR LEYENDO") : _("SIN EMPEZAR"), tx, ty, tw, TS_CAPS, T.text3);
	ty += 13;
	char tb[128], d[256], sz[24], v[96];
	ty += text_wrap_lines(rb_title(b, tb, sizeof tb), tw, 0.78f, 2, tx, ty, T.text, true) * text_lineh(0.78f) + 2;
	rl_parent(b->path, d, sizeof d);
	text_draw_clip(d, tx, ty, tw, TS_BODY, T.text2);
	ty += text_lineh(TS_BODY) + 8;
	util_fmt_size(sz, sizeof sz, b->size);
	snprintf(v, sizeof v, "%s · %s", rd_kind_name(b->kind), sz);
	float cx = tx + ui_chip(tx, ty, v, rd_kind_icon(b->kind), true, T.text2, 0, true, 1) + 6;
	if (b->last) {
		char when[48];
		util_fmt_when(when, sizeof when, b->last);
		if (cx + ui_chip(0, 0, when, IC_CLOCK, true, 0, 0, false, 1) <= TOP_W - 22)
			ui_chip(cx, ty, when, IC_CLOCK, true, T.text2, 0, true, 1);
	}
	// por dónde vas
	const float ch = 40, cy = SCR_H - 10 - ch, cw = TOP_W - 2 * x;
	draw_shadow(x, cy + 3, cw, ch, 14, T.shadow);
	draw_surface(x, cy, cw, ch, 14, 1);
	if (b->pages > 0 && b->last) {
		snprintf(v, sizeof v, _("Página %d de %d"), b->page + 1, b->pages);
		text_draw_clip(v, x + 14, cy + 7, cw - 80, TS_SUB, T.text2);
		snprintf(v, sizeof v, "%d %%", (b->page + 1) * 100 / b->pages);
		text_draw_right(v, x + cw - 14, cy + 7, TS_SUB, T.text);
		draw_metal_bar(x + 14, cy + 26, cw - 28, 5, (b->page + 1) / (float)b->pages, 1);
	} else {
		if (b->pages > 0)
			snprintf(v, sizeof v, b->pages == 1 ? _("Sin empezar · 1 página") : _("Sin empezar · %d páginas"), b->pages);
		else
			util_strlcpy(v, _("Sin empezar"), sizeof v);
		text_draw_center_clip(v, TOP_W / 2, cy + (ch - text_lineh(TS_SUB)) / 2, cw - 28, TS_SUB, T.text2);
	}
}

static void rl_bottom(void)
{
	if (!RL.init) {
		RL.init = true;
		rlib_init();
		rv_cfg_load();
	}
	rl_build();
	if (!RL.lib)
		return;
	bool sheet = RL.om || RL.hm || g_dialog.open;
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	if (sheet) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	}
	{
		tab_header_w("", false, 0);
		const char *opts[2] = {_("Recientes"), _("Todos")}; // (cada documento dice su carpeta: no hace falta otra pestaña)
		float sw = (BOT_W - 40 - 36) / 2;
		int r = segmented(40, 5, sw * 2, 22, opts, 2, RL.tab, false);
		for (int k = 0; k < 2; k++)
			if (hdr_hit(40 + k * sw, 5, sw, 22))
				r = k;
		if ((g_kdown & (KEY_L | KEY_ZL)) && RL.tab > 0)
			r = RL.tab - 1;
		if ((g_kdown & (KEY_R | KEY_ZR)) && RL.tab < 1)
			r = RL.tab + 1;
		if (r >= 0 && r != RL.tab)
			RL.tab = r, RL.l.sel = 0, RL.l.off = RL.l.target = 0;
		if ((g_kdown & KEY_B) && !g_dialog.open) {
			hm_show();
			return;
		}
	}
	float hx = BOT_W - 24, hy = 16;
	draw_circle(hx, hy, 12, touch_in(hx - 14, hy - 14, 28, 28) ? T.surface2 : T.surface);
	draw_icon(IC_DOTS, hx, hy, 14, T.text2);
	if (hdr_hit(hx - 13, hy - 13, 26, 26))
		RL.hm = RL.hm_just = true, RL.hm_sel = 0;
	rl_build();
	rc_pump();
	List *l = &RL.l;
	int cnt = RL.n;
	const float RH = 44, RL_CAP = 20, CX = 12, CW = BOT_W - 24;
	bool grid = RL.tab == RLT_RECENT; // (lo reciente: las portadas en cuadrícula, con lo leído debajo)
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H;
	if (!grid) { // (con el título de la tarjeta encima)
		static float ys[RLIB_MAX];
		int m = cnt < RLIB_MAX ? cnt : RLIB_MAX;
		for (int i = 0; i < m; i++)
			ys[i] = RL_CAP + i * RH;
		list_update_v(l, m, ys, RH, RL_CAP + m * RH + 8, 0);
		if (l->sel == 0 && U.buttons && (g_krepeat & KEY_UP))
			l->target = 0;
	}
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	if (grid && cnt) {
		const int C = 4;
		const float M = 14, G = 12, CW = (BOT_W - 2 * M - (C - 1) * G) / C, CHC = CW * 1.42f, CH = CHC + 24, TOP = 22;
		int rows = (cnt + C - 1) / C;
		float total = TOP + rows * (CH + 8) + 8 + (mu_bar_shown() ? MU_BAR_H + 6 : 0);
		if (U.buttons && !sheet && !g_dialog.open) {
			u32 k = g_krepeat;
			if ((k & KEY_RIGHT) && l->sel + 1 < cnt)
				l->sel++;
			if ((k & KEY_LEFT) && l->sel > 0)
				l->sel--;
			if ((k & KEY_DOWN) && l->sel + C < cnt)
				l->sel += C;
			else if ((k & KEY_DOWN) && l->sel / C < rows - 1)
				l->sel = cnt - 1;
			if (k & KEY_UP) {
				if (l->sel >= C)
					l->sel -= C;
				else
					hdr_enter();
			}
			if (k & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
				float cy = TOP + (l->sel / C) * (CH + 8);
				if (l->sel < C)
					l->target = 0; // (con su título)
				else if (cy - 8 < l->target)
					l->target = cy - 8;
				if (cy + CH + 8 > l->target + VIEW_H)
					l->target = cy + CH + 8 - VIEW_H;
			}
		}
		if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && !sheet)
			l->target -= g_touch.y - g_touch.py, l->off = l->target;
		l->target = clampf(l->target, 0, fmaxf(0, total - VIEW_H));
		l->off = approach(l->off, l->target, 18);
		text_draw(_("SEGUIR LEYENDO"), 24, VIEW_Y + 4 - l->off, TS_CAPS, T.text3);
		for (int i = 0; i < cnt; i++) {
			float x = M + (i % C) * (CW + G), y = VIEW_Y + TOP + (i / C) * (CH + 8) - l->off;
			if (y + CH < VIEW_Y || y > VIEW_Y + VIEW_H)
				continue;
			const RBook *b = &RL.lib[RL.ix[i]];
			bool foc = U.buttons && l->sel == i, pr = touch_in(x, y, CW, CH) && g_touch.sy >= VIEW_Y;
			draw_shadow(x, y + 2, CW, CHC, 6, T.shadow);
			rc_draw(b, x, y, CW, CHC, 6);
			if (pr)
				draw_rrect(x, y, CW, CHC, 6, 0x30000000);
			if (foc)
				draw_rrect_outline(x - 4, y - 4, CW + 8, CHC + 8, 9, 2, T.accent);
			if (b->pages > 0 && b->page + 1 >= b->pages) { // terminado
				draw_circle(x + CW - 9, y + CHC - 9, 7, T.surface);
				draw_icon(IC_CHECK, x + CW - 9, y + CHC - 9, 9, T.ok);
			}
			char tb[128];
			g_clip_ell = !foc;
			text_draw_clip(rb_title(b, tb, sizeof tb), x, y + CHC + 5, CW, 0.36f, T.text);
			g_clip_ell = false;
			if (b->pages > 0) // lo leído, con el brillo del banner
				draw_metal_bar(x, y + CHC + 7 + text_lineh(0.36f), CW, 3, (b->page + 1) / (float)b->pages, 1);
			if (!sheet && !g_dialog.open && g_touch.sy >= VIEW_Y && tap(x, y, CW, CH)) {
				if (l->sel == i || !U.buttons) // (un toque abre; con la cruceta, A)
					rv_open(b->path, AP_READER);
				l->sel = i;
				break;
			}
		}
		if (!sheet && U.buttons && !g_dialog.open && (g_kdown & KEY_A) && l->sel < cnt)
			rv_open(RL.lib[RL.ix[l->sel]].path, AP_READER);
	}
	if (!cnt) {
		int found;
		bool sc = rlib_scanning(&found);
		if (RL.tab == RLT_RECENT && RL.nlib)
			empty_state(IC_CLOCK, _("Sin lecturas recientes"), _("Aquí aparecerán los documentos que abras, con la página en la que te quedaste. Elige un documento en «Todos»."));
		else
			empty_state(IC_BOOK, sc ? _("Buscando documentos…") : _("No hay documentos"),
			            sc ? _("Se analiza la tarjeta SD. La primera vez puede tardar unos minutos.")
			               : _("Copia PDF, CBZ, EPUB, DOCX o TXT a la SD (por ejemplo, a /Books o a /Manga) y aparecerán aquí."));
	}
	// todos: una tarjeta con una fila por documento (su portada, el título, el tipo y lo leído)
	for (int i = 0; i < (grid ? 0 : cnt); i++) {
		float y = VIEW_Y + RL_CAP + i * RH - l->off;
		if (!i) {
			char hd[48];
			snprintf(hd, sizeof hd, cnt == 1 ? _("1 DOCUMENTO") : _("%d DOCUMENTOS"), cnt);
			text_draw(hd, CX + 12, y - RL_CAP + 4, TS_CAPS, T.text3);
			float h = cnt * RH, top = fmaxf(y, VIEW_Y - 20), bot = fminf(y + h, VIEW_Y + VIEW_H + 20);
			if (bot > top) { // (solo lo que se ve de la tarjeta, que puede ser muy larga)
				draw_shadow(CX, top + 3, CW, bot - top, 14, T.shadow);
				draw_surface(CX, top, CW, bot - top, 14, 1);
			}
		}
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const RBook *b = &RL.lib[RL.ix[i]];
		bool was = l->sel == i;
		bool press = inview && !sheet && touch_in(CX, y, CW, RH), focus = U.buttons && was && !g_dialog.open;
		if (press || focus || (!U.buttons && was))
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (focus)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 2, T.accent);
		else if (i && !press && !was && l->sel != i - 1)
			draw_rect(58, y, CX + CW - 58, 1, col_alpha(T.divider, 0.7f));
		bool t = inview && !sheet && !g_dialog.open && tap(CX, y, CW, RH);
		if (t)
			l->sel = i;
		draw_shadow(CX + 12, y + 7, 22, RH - 14, 3, T.shadow);
		rc_draw(b, CX + 12, y + 6, 22, RH - 12, 3);
		char t1[128], tb[128], sz[24], t2[96];
		util_strlcpy(t1, rb_title(b, tb, sizeof tb), sizeof t1);
		util_fmt_size(sz, sizeof sz, b->size);
		if (b->last && b->pages > 0)
			snprintf(t2, sizeof t2, _("%s · pág. %d de %d"), sz, b->page + 1, b->pages);
		else if (b->pages > 0)
			snprintf(t2, sizeof t2, _("%s · sin empezar"), sz);
		else
			util_strlcpy(t2, sz, sizeof t2);
		const float tx = 58, rx = CX + CW - (was ? 82 : 58);
		g_clip_ell = !was;
		text_draw_clip(t1, tx, y + 6, rx - tx - 4, TS_BODY, T.text);
		g_clip_ell = false;
		// el tipo, en una etiqueta discreta, y el tamaño
		const char *kn = rd_kind_name(b->kind);
		float kw = text_width(kn, 0.30f) + 10;
		draw_rrect(tx, y + 24, kw, 13, 4, col_alpha(T.text, T.dark ? 0.16f : 0.10f));
		text_draw(kn, tx + 5, y + 24 + (13 - text_lineh(0.30f)) / 2, 0.30f, T.text2);
		text_draw_clip(t2, tx + kw + 6, y + 24 + (13 - text_lineh(TS_SUB)) / 2, rx - tx - kw - 10, TS_SUB, T.text3);
		if (b->last && b->pages > 0) // lo leído, en pequeño
			draw_metal_bar(rx + 4, y + RH / 2 - 1.5f, 30, 3, (b->page + 1) / (float)b->pages, 1);
		if (was) { // el elegido: sus opciones
			draw_circle(CX + CW - 20, y + RH / 2, 11, col_alpha(T.accent, 0.22f));
			draw_icon(IC_DOTS, CX + CW - 20, y + RH / 2, 14, T.accent);
		} else
			draw_icon(IC_CHEV_RIGHT, CX + CW - 14, y + RH / 2, 11, T.text3);
		bool open = (t && was) || (!sheet && activate(l, i));
		if (t && was && g_touch.px > CX + CW - 36)
			RL.om = RL.om_just = true, RL.om_sel = 0, RL.om_i = i;
		else if (open)
			rv_open(b->path, AP_READER);
	}
	gfx_clip_off();
	if ((g_kdown & KEY_Y) && cnt && !RL.om)
		RL.om = RL.om_just = true, RL.om_sel = 0, RL.om_i = l->sel;
	if (sheet)
		g_kdown = kd, g_krepeat = kr, g_touch = tc;
	{ // opciones de un documento: su portada, Seguir (o Leer) y Desde el inicio en botones, e Ir a la carpeta
		const RBook *b = RL.om_i >= 0 && RL.om_i < RL.n ? &RL.lib[RL.ix[RL.om_i]] : NULL;
		if (!b)
			RL.om = false;
		RL.om_anim = approach(RL.om_anim, RL.om ? 1 : 0, 16);
		if (RL.om_anim > 0.01f && b) {
			g_sheets_now++;
			float a = ease_out_cubic(RL.om_anim);
			gfx_sheet_note(a);
			gfx_view_unshrink();
			draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.dim, a));
			const float X = 6, W = BOT_W - 12, h = 156, P = 14;
			float y = SCR_H - h - 6 + (1 - a) * 40;
			draw_shadow(X, y + 3, W, h, 22, col_alpha(T.shadow, a));
			draw_surface(X, y, W, h, 22, 1);
			draw_rrect(BOT_W / 2 - 18, y + 6, 36, 4, 2, T.divider);
			char tb[128], sz[24], sub[96];
			draw_shadow(X + P, y + 19, 30, 42, 4, T.shadow);
			rc_draw(b, X + P, y + 18, 30, 42, 4);
			text_draw_clip(rb_title(b, tb, sizeof tb), X + P + 42, y + 20, W - 2 * P - 42, TS_TITLE, T.text);
			util_fmt_size(sz, sizeof sz, b->size);
			if (b->last && b->pages > 0)
				snprintf(sub, sizeof sub, _("%s · %s · página %d de %d"), rd_kind_name(b->kind), sz, b->page + 1, b->pages);
			else
				snprintf(sub, sizeof sub, "%s · %s", rd_kind_name(b->kind), sz);
			text_draw_clip(sub, X + P + 42, y + 42, W - 2 * P - 42, TS_SUB, T.text2);
			if (RL.om) {
				bool fresh = RL.om_just;
				RL.om_just = false;
				// lo que se puede hacer: 0 seguir (o leer), 1 desde el inicio (si ya se empezó), 2 ir a la carpeta
				int acts[3], n = 0;
				acts[n++] = 0;
				if (b->last)
					acts[n++] = 1;
				acts[n++] = 2;
				if (RL.om_sel >= n)
					RL.om_sel = 0;
				if (U.buttons && !fresh) {
					if (g_krepeat & (KEY_DOWN | KEY_RIGHT)) RL.om_sel = (RL.om_sel + 1) % n;
					if (g_krepeat & (KEY_UP | KEY_LEFT)) RL.om_sel = (RL.om_sel + n - 1) % n;
				}
				int run = -1;
				const float by = y + 72, bh = 36, bw = n == 3 ? (W - 2 * P - 8) / 2 : W - 2 * P;
				for (int k = 0; k < n - 1; k++) { // los botones
					float bx = X + P + k * (bw + 8);
					bool prim = k == 0, p = touch_in(bx, by, bw, bh);
					u32 bg = prim ? T.fill : T.surface2, fg = prim ? T.on_fill : T.text;
					draw_button_body(bx, by, bw, bh, 13, bg, p, 1);
					if (!prim)
						draw_rrect_outline(bx, by, bw, bh, 13, 1, col_alpha(fg, 0.22f));
					if (U.buttons && RL.om_sel == k)
						draw_rrect_outline(bx - 3, by - 3, bw + 6, bh + 6, 15, 2, T.accent);
					const char *lab = acts[k] == 1 ? _("Desde el inicio") : b->last ? _("Seguir") : _("Leer");
					text_draw_center_clip(lab, bx + bw / 2, by + (bh - text_lineh(TS_BODY)) / 2, bw - 12, TS_BODY, fg);
					if (!fresh && tap(bx, by, bw, bh))
						run = acts[k];
				}
				{ // ir a la carpeta, como una fila
					float ry = by + bh + 8, rx = X + P - 4, rw = W - 2 * P + 8, rh = 30;
					bool hl = touch_in(rx, ry, rw, rh) || (U.buttons && RL.om_sel == n - 1);
					if (hl)
						draw_rrect(rx, ry, rw, rh, 10, T.surface2);
					if (U.buttons && RL.om_sel == n - 1)
						draw_rrect_outline(rx, ry, rw, rh, 10, 1.5f, T.accent);
					draw_icon(IC_FOLDER, rx + 14, ry + rh / 2, 12, T.text2);
					text_draw_clip(_("Ir a la carpeta"), rx + 28, ry + (rh - text_lineh(TS_BODY)) / 2, rw - 50, TS_BODY, T.text);
					draw_icon(IC_CHEV_RIGHT, rx + rw - 12, ry + rh / 2, 11, T.text3);
					if (!fresh && tap(rx, ry, rw, rh))
						run = 2;
				}
				if (!fresh && U.buttons && (g_kdown & KEY_A))
					run = acts[RL.om_sel];
				if (!fresh && run < 0 && ((g_kdown & (KEY_B | KEY_Y)) || (g_touch.up && !g_touch.drag && g_touch.sy < y)))
					RL.om = false;
				else if (run >= 0)
					RL.om = false;
				g_kdown &= ~(KEY_A | KEY_B | KEY_Y);
				g_touch.up = false;
				if (run >= 0) {
					char path[256];
					util_strlcpy(path, b->path, sizeof path);
					if (run == 1)
						rlib_progress(path, 0, b->pages, NULL);
					if (run <= 1)
						rv_open(path, AP_READER);
					else {
						char d[256];
						rl_parent(path, d, sizeof d);
						hm_launch(AP_FILES);
						f_load(d);
					}
				}
			}
		}
	}
	{ // opciones de la cabecera
		IconId ic[2] = {IC_REFRESH, IC_FOLDER};
		const char *lab[2] = {_("Volver a buscar documentos"), rlib_where() == RLS_ALL ? _("Buscar solo en las carpetas de lectura") : _("Buscar en toda la SD")};
		u32 col[2] = {T.text, T.text};
		int r = sheet_list(&RL.hm, &RL.hm_just, &RL.hm_anim, &RL.hm_sel, ap_name(AP_READER), ic, lab, col, 2);
		if (r == 0) {
			rlib_scan();
			toast_icon(_("Buscando documentos en la SD…"), IC_REFRESH, T.accent);
		} else if (r == 1) {
			rlib_set_where(rlib_where() == RLS_ALL ? RLS_BOOKS : RLS_ALL);
			toast_icon(rlib_where() == RLS_ALL ? _("Buscando en toda la SD…") : _("Buscando solo en las carpetas de lectura…"), IC_REFRESH, T.accent);
		}
	}
}

// ---------------------------------------------------------------- lectura

static void rv_drop_tex(void)
{
	tex_free(&RV.tex), RV.has = false;
}

static void rv_save(void)
{
	if (RV.pages > 0 && !RV.first) {
		char t[96];
		rd_title(t, sizeof t);
		rlib_progress(RV.path, RV.page, RV.pages, t);
	}
	RV.dirty = false, RV.save_t = util_ms();
}

static void rv_open(const char *path, int ret_app)
{
	rv_cfg_load();
	if (RV.open)
		rv_save();
	rv_drop_tex();
	util_strlcpy(RV.path, path, sizeof RV.path);
	const char *s = strrchr(path, '/');
	util_strlcpy(RV.name, s ? s + 1 : path, sizeof RV.name);
	RV.ret_app = ret_app;
	RV.saved_pages = 0;
	RV.saved_page = rlib_last_page(path, &RV.saved_pages);
	RV.page = 0, RV.pages = 0, RV.first = true, RV.relaying = false;
	RV.menu = false, RV.hud_t = util_ms();
	RV.pcx = RV.rtl ? 1 : 0, RV.pcy = 0;
	RV.st = RD_OPENING;
	RV.open = rd_open(path);
	if (!RV.open)
		toast_icon(_("No se pudo abrir el documento"), IC_CLOSE, T.danger);
}

static void rv_close(void)
{
	rv_save();
	rv_cfg_save();
	rd_close();
	rv_drop_tex();
	RV.open = false, RV.menu = false;
	if (RV.ret_app == AP_READER)
		RL.built = 0xFFFFFFFF; // (el progreso cambió)
}

// ---- cómo se lee: con la consola girada a la izquierda (la pantalla de arriba a la izquierda y el Circle Pad abajo).
// La página va en la pantalla de arriba, girada; abajo, el mapa de la página con lo que se ve y, al tocarla, el menú.
// Circle Pad: moverse por la página ampliada. Cruceta (vista así): izquierda y derecha pasan página; arriba y abajo,
// zoom (en lo que se recoloca, el tamaño de la letra). L y R también pasan página
static const float RV_ZF[RV_ZN] = {1, 1.5f, 2, 2.5f, 3};

// ---- la pantalla de abajo, en el sentido en que se lee: un lienzo de RF_W × RF_H girado como la consola
#define RF_W ((float)SCR_H)
#define RF_H ((float)BOT_W)
static void rf_pt(float lx, float ly, float *x, float *y) { *x = BOT_W - ly, *y = lx; }
static void rf_unpt(float x, float y, float *lx, float *ly) { *lx = y, *ly = BOT_W - x; }
static void rf_rect(float lx, float ly, float lw, float lh, float *x, float *y, float *w, float *h)
{
	float x0, y0, x1, y1;
	rf_pt(lx, ly, &x0, &y0);
	rf_pt(lx + lw, ly + lh, &x1, &y1);
	*x = fminf(x0, x1), *y = fminf(y0, y1), *w = fabsf(x1 - x0), *h = fabsf(y1 - y0);
}
static void rf_begin(void)
{
	gfx_view_custom(true);
	C2D_Flush();
	C2D_ViewReset();
	C2D_ViewTranslate(BOT_W, 0), C2D_ViewRotateDegrees(90);
}
static void rf_end(void)
{
	C2D_Flush();
	C2D_ViewReset();
}
typedef struct {
	bool held, up, drag;
	float x, y, sx, sy;
} RfTouch;
static RfTouch rf_touch(void)
{
	RfTouch t = {g_touch.held, g_touch.up, g_touch.drag, 0, 0, 0, 0};
	rf_unpt(g_touch.x, g_touch.y, &t.x, &t.y);
	rf_unpt(g_touch.sx, g_touch.sy, &t.sx, &t.sy);
	return t;
}
static bool rf_in(const RfTouch *t, float x, float y, float w, float h) { return t->x >= x && t->x < x + w && t->y >= y && t->y < y + h; }
static bool rf_tap(const RfTouch *t, float x, float y, float w, float h)
{
	return t->up && !t->drag && rf_in(t, x, y, w, h) && t->sx >= x && t->sx < x + w && t->sy >= y && t->sy < y + h;
}
// la cruceta, vista con la consola girada: su arriba es la derecha de la consola, y su derecha, abajo
#define RK_UP KEY_DRIGHT
#define RK_DOWN KEY_DLEFT
#define RK_LEFT KEY_DUP
#define RK_RIGHT KEY_DDOWN

// lo que se recoloca (TXT, DOCX, EPUB): páginas del tamaño de la pantalla de arriba girada
static void rv_relayout(int keep)
{
	if (!RV.reflow)
		return;
	RV.lgen = rd_layout(SCR_H, TOP_W, (float)RV.em, keep);
	RV.relaying = true;
	rv_drop_tex();
}

// la página, girada para la consola de lado, dentro de la pantalla de arriba y ampliada según el zoom
static void rv_req(int page, RdReq *r)
{
	float f = RV.reflow ? 1 : RV_ZF[RV.zoom];
	r->page = page, r->rot = 90, r->fit = 0;
	r->tw = (int)(TOP_W * f), r->th = (int)(SCR_H * f);
}

static bool rv_req_eq(const RdReq *a, const RdReq *b)
{
	return a->page == b->page && a->tw == b->tw && a->th == b->th && a->rot == b->rot && a->fit == b->fit;
}

static void rv_poll(void)
{
	int pages;
	bool reflow;
	char err[32];
	int st = rd_state(&pages, &reflow, err, sizeof err);
	RV.st = st;
	if (st != RD_OPEN)
		return;
	if (RV.first && !RV.relaying) { // recién abierto: a la página guardada
		RV.reflow = reflow, RV.pages = pages;
		if (reflow) {
			rv_relayout(0);
			return;
		}
		RV.page = RV.saved_page >= 0 && RV.saved_page < pages ? RV.saved_page : 0;
		RV.first = false;
	}
	if (RV.relaying) {
		int pg, np;
		if (!rd_relaid(RV.lgen, &pg, &np))
			return;
		RV.relaying = false, RV.pages = np;
		if (RV.first && RV.saved_page >= 0 && RV.saved_pages > 0) // (de la última vez: la misma parte del texto)
			pg = (int)((float)RV.saved_page / RV.saved_pages * np + 0.5f);
		RV.page = pg < 0 ? 0 : pg >= np ? np - 1 : pg;
		RV.first = false;
	}
	RV.pages = pages > 0 ? pages : RV.pages;
	RdReq r;
	rv_req(RV.page, &r);
	if (!(RV.has && rv_req_eq(&RV.have, &r))) {
		u16 *px;
		int w, h;
		if (rd_get(&r, &px, &w, &h)) {
			tex_from_rgb565(&RV.tex, px, w, h);
			tex_nearest(&RV.tex); // (se dibuja a píxel entero: nítida)
			free(px);
			RV.have = r, RV.has = true;
		}
	}
	// por adelantado: las dos siguientes y la anterior
	int pre[3] = {RV.page + 1, RV.page + 2, RV.page - 1};
	for (int k = 0; k < 3; k++)
		if (pre[k] >= 0 && pre[k] < RV.pages) {
			rv_req(pre[k], &r);
			rd_prefetch(&r);
		}
	if (RV.dirty && util_ms() - RV.save_t > 60000)
		rv_save();
}

static void rv_go(int page)
{
	if (RV.pages <= 0)
		return;
	if (page < 0)
		page = 0;
	if (page >= RV.pages)
		page = RV.pages - 1;
	if (page == RV.page)
		return;
	bool fwd = page > RV.page;
	RV.page = page, RV.dirty = true, RV.hud_t = util_ms();
	// al principio de la siguiente (arriba, por el lado por el que se empieza a leer) o al final de la anterior
	RV.pcy = fwd ? 0 : 1;
	RV.pcx = (fwd != RV.rtl) ? 0 : 1;
}

static void rv_zoom(int d)
{
	if (RV.reflow) { // (en lo que se recoloca: la letra)
		int em = (int)clampf(RV.em + d, 8, 20);
		if (em != RV.em) {
			RV.em = em;
			rv_relayout(RV.page);
			char t[48];
			snprintf(t, sizeof t, _("Letra: %d"), em);
			toast_icon(t, IC_TEXTSIZE, T.accent);
		}
		return;
	}
	int z = RV.zoom + d;
	if (z < 0 || z >= RV_ZN)
		return;
	RV.zoom = z;
	char t[16];
	snprintf(t, sizeof t, "%d %%", (int)(RV_ZF[z] * 100));
	toast_icon(t, IC_SEARCH, T.accent);
}

// el tamaño de la página en el sentido de la lectura y la parte que se ve (en píxeles de la página, enteros)
typedef struct {
	float W, H;   // la página
	float x, y;   // esquina de lo que se ve
	float vw, vh; // lo que se ve
	float dx, dy; // margen (si la página es más pequeña que la pantalla)
} RvView;
static bool rv_view(RvView *v)
{
	if (!RV.has)
		return false;
	const float SW = SCR_H, SH = TOP_W; // (la pantalla de arriba, girada)
	v->W = RV.tex.h, v->H = RV.tex.w;
	v->vw = fminf(v->W, SW), v->vh = fminf(v->H, SH);
	RV.pcx = clampf(RV.pcx, 0, 1), RV.pcy = clampf(RV.pcy, 0, 1);
	v->x = floorf((v->W - v->vw) * RV.pcx), v->y = floorf((v->H - v->vh) * RV.pcy);
	v->dx = floorf((SW - v->vw) / 2), v->dy = floorf((SH - v->vh) / 2);
	return true;
}

static void rv_spinner(float cx, float cy)
{
	float t = osGetTime() / 120.0f;
	for (int i = 0; i < 8; i++) {
		float a = t + i * (float)M_PI / 4;
		draw_circle(cx + 10 * cosf(a), cy + 10 * sinf(a), 1.2f + i * 0.25f, col_alpha(T.text2, 0.2f + i * 0.1f));
	}
}

static void rv_top(void)
{
	rv_poll();
	draw_rect(0, 0, TOP_W, SCR_H, 0xFF151517);
	if (RV.st == RD_ERROR) {
		char e[32];
		rd_state(NULL, NULL, e, sizeof e);
		draw_icon(IC_CLOSE, TOP_W / 2, 90, 30, T.danger);
		text_draw_center(!strcmp(e, "password") ? _("El documento está protegido con contraseña") : _("No se pudo abrir el documento"), TOP_W / 2, 120, TS_TITLE, 0xFFFFFFFF);
		text_draw_center(RV.name, TOP_W / 2, 146, TS_SUB, 0xFFB0B0B0);
		return;
	}
	RvView v;
	if (rv_view(&v)) { // lo que se ve (la textura ya va girada: x = alto − y, y = x)
		float tw = RV.tex.w, th = RV.tex.h;
		float sx = TOP_W - v.dy - v.vh, sy = v.dx, ux = v.H - v.y - v.vh, uy = v.x;
		draw_texture_part(&RV.tex, sx, sy, v.vh, v.vw, ux / tw, uy / th, (ux + v.vh) / tw, (uy + v.vw) / th);
	}
	// cargando (la primera vez o la página nueva aún no está)
	RdReq want;
	rv_req(RV.page, &want);
	bool loading = RV.st == RD_OPENING || RV.relaying || !(RV.has && rv_req_eq(&RV.have, &want));
	if (loading) {
		if (!RV.has) {
			rv_spinner(TOP_W / 2, SCR_H / 2);
		} else {
			draw_rrect(TOP_W - 40, 8, 32, 32, 16, 0xA0000000);
			rv_spinner(TOP_W - 24, 24);
		}
	}
	// al pasar de página: «42 / 180» en una pastilla de cristal abajo de la página, que se va sola
	if (RV.pages > 0 && RV.st != RD_ERROR) {
		float t = (util_ms() - RV.hud_t) / 1000.0f, ha = t < 1.2f ? 1 : t < 1.6f ? 1 - (t - 1.2f) / 0.4f : 0;
		if (ha > 0) {
			char pg[32];
			snprintf(pg, sizeof pg, "%d / %d", RV.page + 1, RV.pages);
			float w = text_width(pg, TS_SUB) + 24, PW = SCR_H, PH = TOP_W; // (girada, como se lee)
			C2D_Flush();
			C2D_ViewReset();
			C2D_ViewTranslate(TOP_W, 0), C2D_ViewRotateDegrees(90);
			draw_rrect(PW / 2 - w / 2, PH - 34, w, 22, 11, col_alpha(0xD81E1E20, ha));
			text_draw_center(pg, PW / 2, PH - 23 - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(0xFFF0F0F0, ha));
			C2D_Flush();
			C2D_ViewReset();
		}
	}
	toast_draw_float();
}

static void rv_menu(void);
static void rv_exit_doc(void)
{
	int ret = RV.ret_app;
	rv_close();
	if (ret != AP_READER && ret != U.app)
		hm_launch(ret);
}

// los controles (en el menú): la tecla y lo que hace
static int rv_legend(const char **key, const char **what)
{
	int n = 0;
	key[n] = _("Cruceta ← →"), what[n++] = _("Pasar página");
	key[n] = _("Cruceta ↑ ↓"), what[n++] = RV.reflow ? _("Tamaño de la letra") : _("Zoom");
	if (!RV.reflow)
		key[n] = _("Circle Pad"), what[n++] = _("Moverte por la página");
	return n;
}

// la barra para ir a otra página (deslizando el dedo: la página se elige al soltar)
#define RVS_X 16.0f
#define RVS_W (RF_W - 32)
#define RVS_Y 262.0f
static struct {
	bool on;
	int pg;
} RVS;
static int rvs_page(float x)
{
	if (RV.pages <= 1)
		return 0;
	float f = clampf((x - RVS_X) / RVS_W, 0, 1);
	return (int)lroundf(f * (RV.pages - 1));
}

// la pantalla de abajo: el documento, la página y el mapa de la página con lo que se ve arriba
static void rv_map(void)
{
	const float W = RF_W, H = RF_H;
	const u32 dim = 0xFF8E8E93;
	int shown = RVS.on ? RVS.pg : RV.page;
	const char *kn = rd_kind_name(rd_kind(RV.path));
	char cap[96];
	if (RV.pages > 0)
		snprintf(cap, sizeof cap, _("%s · PÁGINA %d DE %d"), kn, shown + 1, RV.pages);
	else
		util_strlcpy(cap, kn, sizeof cap);
	text_draw_clip(cap, 12, 10, W - 24, TS_CAPS, dim);
	text_draw_clip(RV.name, 12, 22, W - 24, TS_TITLE, 0xFFF0F0F0);
	// el mapa, en su tarjeta: lo que no se ve arriba, oscurecido
	const float mx = 10, my = 50, mw = W - 20, mh = 198;
	draw_rrect(mx, my, mw, mh, 16, 0xFF1C1C1E);
	draw_rrect_outline(mx, my, mw, mh, 16, 1, 0x1CFFFFFF);
	RvView v;
	if (rv_view(&v)) {
		const float ah = mh - 34;
		float k = fminf((mw - 20) / v.W, ah / v.H), pw2 = floorf(v.W * k), ph = floorf(v.H * k);
		float px = floorf(mx + (mw - pw2) / 2), py = floorf(my + 10 + (ah - ph) / 2);
		rf_end(); // (la miniatura: la textura ya va girada, se dibuja sin girar)
		float sx, sy, sw, sh;
		rf_rect(px, py, pw2, ph, &sx, &sy, &sw, &sh);
		draw_texture(&RV.tex, sx, sy, sw, sh, 1);
		rf_begin();
		if (v.vw < v.W || v.vh < v.H) {
			float vx = px + v.x * k, vy = py + v.y * k, vw = v.vw * k, vh = v.vh * k;
			const u32 sh2 = 0x80000000;
			draw_rect(px, py, pw2, vy - py, sh2);
			draw_rect(px, vy + vh, pw2, py + ph - vy - vh, sh2);
			draw_rect(px, vy, vx - px, vh, sh2);
			draw_rect(vx + vw, vy, px + pw2 - vx - vw, vh, sh2);
			draw_rrect_outline(vx - 1, vy - 1, vw + 2, vh + 2, 3, 2, 0xF0FFFFFF);
		}
	} else if (RV.st == RD_OPEN || RV.st == RD_OPENING)
		rv_spinner(mx + mw / 2, my + mh / 2);
	if (RV.pages > 0) {
		char pc[16];
		snprintf(pc, sizeof pc, "%d %%", (shown + 1) * 100 / RV.pages);
		text_draw_right(pc, mx + mw - 12, my + mh - 20, TS_SUB, dim);
		// la barra de las páginas
		float f = RV.pages > 1 ? shown / (float)(RV.pages - 1) : 1, kx = RVS_X + RVS_W * f;
		draw_rrect(RVS_X, RVS_Y, RVS_W, 5, 2.5f, 0xFF3A3A3C);
		draw_rrect(RVS_X, RVS_Y, fmaxf(5, RVS_W * f), 5, 2.5f, 0xFFE5E5EA);
		draw_circle(kx, RVS_Y + 3.5f, RVS.on ? 9 : 7.5f, 0x50000000);
		draw_circle(kx, RVS_Y + 2.5f, RVS.on ? 8 : 6.5f, 0xFFFFFFFF);
	}
	char hint[96];
	snprintf(hint, sizeof hint, _("Toca para el menú · %s Salir"), GLYPH_B);
	text_draw_center_clip(hint, W / 2, H - 28, W - 20, TS_SUB, dim);
}

static void rv_bottom(void)
{
	draw_rect(0, 0, BOT_W, SCR_H, 0xFF151517);
	RfTouch tc = rf_touch();
	// la barra de las páginas: al deslizar se ve a cuál se iría; al soltar, se va
	bool in_bar = RV.pages > 1 && !RV.menu && !g_dialog.open && RV.st != RD_ERROR && tc.sy >= RVS_Y - 16 && tc.sy <= RVS_Y + 20 &&
	              tc.sx >= RVS_X - 12 && tc.sx <= RVS_X + RVS_W + 12;
	RVS.on = in_bar && tc.held;
	if (RVS.on)
		RVS.pg = rvs_page(tc.x);
	rf_begin();
	if (RV.st != RD_ERROR)
		rv_map();
	if (RV.menu || g_dialog.open) {
		rv_menu();
		rf_end();
		return;
	}
	rf_end();
	if (RV.st == RD_ERROR) {
		if ((g_kdown & KEY_B) || g_touch.up)
			rv_close();
		return;
	}
	if (g_kdown & KEY_B) {
		rv_exit_doc();
		return;
	}
	if (in_bar && tc.up) {
		rv_go(rvs_page(tc.x));
		return;
	}
	if ((tc.up && !tc.drag) || (g_kdown & (KEY_X | KEY_START))) { // tocar la pantalla: el menú
		RV.menu = RV.menu_just = true, RV.menu_sel = 0;
		return;
	}
	if (RV.pages <= 0)
		return;
	// pasar página: la cruceta hacia donde se lee (al revés en el manga) o L y R
	u32 next = KEY_R | KEY_ZR | (RV.rtl ? RK_LEFT : RK_RIGHT), prev = KEY_L | KEY_ZL | (RV.rtl ? RK_RIGHT : RK_LEFT);
	if (g_krepeat & next)
		rv_go(RV.page + 1);
	else if (g_krepeat & prev)
		rv_go(RV.page - 1);
	if (g_kdown & RK_UP)
		rv_zoom(1);
	else if (g_kdown & RK_DOWN)
		rv_zoom(-1);
	// el Circle Pad mueve lo que se ve (girado: su arriba es la derecha de la consola)
	RvView v;
	circlePosition cp;
	hidCircleRead(&cp);
	if (rv_view(&v)) {
		float lx = -cp.dy, ly = -cp.dx; // (en el sentido de la lectura)
		if (fabsf(lx) > 20 && v.W > v.vw)
			RV.pcx += lx / 15.0f / (v.W - v.vw);
		if (fabsf(ly) > 20 && v.H > v.vh)
			RV.pcy += ly / 15.0f / (v.H - v.vh);
	}
}

// el menú, como una hoja que sube: el sentido de lectura, ir a una página, cerrar y los controles.
// Tocar una opción la hace; tocar fuera de la hoja (o B), la cierra
static void rv_menu(void)
{
	RfTouch tc = rf_touch();
	if (g_dialog.open)
		return;
	if (RV.menu_just) {
		RV.menu_just = false, RV.menu_anim = 0;
		tc = (RfTouch){0}; // (el toque que lo abrió no cuenta)
	}
	RV.menu_anim = approach(RV.menu_anim, 1, 14);
	enum { M_RTL, M_PAGE, M_CLOSE };
	int it[3], n = 0;
	it[n++] = M_RTL;
	if (RV.pages > 1)
		it[n++] = M_PAGE;
	it[n++] = M_CLOSE;
	if (g_krepeat & RK_DOWN)
		RV.menu_sel = (RV.menu_sel + 1) % n, U.buttons = true;
	if (g_krepeat & RK_UP)
		RV.menu_sel = (RV.menu_sel + n - 1) % n, U.buttons = true;
	if (RV.menu_sel >= n)
		RV.menu_sel = n - 1;
	const char *lk[4], *lw[4];
	int nl = rv_legend(lk, lw);
	const float W = RF_W, H = RF_H, X = 6, SW = W - 12, IX = 14, IW = W - 28, LR = 18;
	const u32 fg = 0xFFEBEBEB, dim = 0xFF8E8E93, red = col_hex(0xFF453A), acc = T.dark ? T.accent : col_hex(0x0A84FF);
	float h = 18 + 14 + 24 + 12 + (RV.pages > 1 ? 38 : 0) + 32 + 16 + 14 + nl * LR + 8 + 12;
	float a = ease_out_cubic(RV.menu_anim), y = H - h - 4 + (1 - a) * 30;
	draw_rect(0, 0, W, H, col_alpha(0xA0000000, a));
	draw_rrect(X, y, SW, h, 20, col_alpha(0xFF1C1C1E, a));
	draw_rrect_outline(X, y, SW, h, 20, 1, col_alpha(0x1CFFFFFF, a));
	draw_rrect(W / 2 - 18, y + 6, 36, 4, 2, col_alpha(0xFF48484A, a));
	int run = -1, sel = U.buttons ? RV.menu_sel : -1;
	float cy = y + 18;
	// el sentido de lectura, como un control segmentado
	text_draw(_("SENTIDO DE LECTURA"), IX + 4, cy, TS_CAPS, col_alpha(dim, a));
	cy += 14;
	{
		const float hw = IW / 2;
		const char *o[2] = {_("Izq. → der."), _("Manga ←")};
		draw_rrect(IX, cy, IW, 24, 12, col_alpha(0xFF2C2C2E, a));
		draw_rrect(IX + 2 + (RV.rtl ? hw : 0), cy + 2, hw - 4, 20, 10, col_alpha(0xFF4A4A4E, a));
		for (int k = 0; k < 2; k++) {
			bool on = (k == 1) == RV.rtl;
			text_draw_center_clip(o[k], IX + k * hw + hw / 2, cy + 12 - text_lineh(TS_SUB) / 2, hw - 8, TS_SUB, col_alpha(on ? 0xFFFFFFFF : dim, a));
			if (rf_tap(&tc, IX + k * hw, cy - 4, hw, 32))
				RV.rtl = k == 1;
		}
		if (sel == 0)
			draw_rrect_outline(IX - 3, cy - 3, IW + 6, 30, 15, 2, acc);
		if (sel == 0 && (g_kdown & (RK_LEFT | RK_RIGHT)))
			RV.rtl = !RV.rtl;
		cy += 24 + 12;
	}
	for (int i = 1; i < n; i++) {
		if (it[i] == M_PAGE) { // ir a una página
			bool pr = tc.held && rf_in(&tc, IX, cy, IW, 34);
			if (pr || sel == i)
				draw_rrect(IX, cy, IW, 34, 10, col_alpha(0xFF2C2C2E, a));
			if (sel == i)
				draw_rrect_outline(IX, cy, IW, 34, 10, 2, acc);
			draw_icon(IC_LIST, IX + 12, cy + 17, 13, col_alpha(fg, a));
			text_draw_clip(_("Ir a la página…"), IX + 28, cy + 17 - text_lineh(TS_BODY) / 2, IW - 110, TS_BODY, col_alpha(fg, a));
			char pg[32];
			snprintf(pg, sizeof pg, _("%d de %d"), RV.page + 1, RV.pages);
			text_draw_right(pg, IX + IW - 22, cy + 17 - text_lineh(TS_SUB) / 2, TS_SUB, col_alpha(dim, a));
			draw_icon(IC_CHEV_RIGHT, IX + IW - 10, cy + 17, 10, col_alpha(dim, a));
			if (rf_tap(&tc, IX, cy, IW, 34))
				run = M_PAGE;
			cy += 38;
		} else { // cerrar el documento, en rojo
			bool pr = tc.held && rf_in(&tc, IX, cy, IW, 32);
			draw_rrect(IX, cy, IW, 32, 13, col_alpha(red, (pr ? 0.30f : 0.16f) * a));
			draw_rrect_outline(IX, cy, IW, 32, 13, 1, col_alpha(red, 0.32f * a));
			if (sel == i)
				draw_rrect_outline(IX - 3, cy - 3, IW + 6, 38, 15, 2, acc);
			text_draw_center_clip(_("Cerrar el documento"), W / 2, cy + 16 - text_lineh(TS_BODY) / 2, IW - 16, TS_BODY, col_alpha(red, a));
			if (rf_tap(&tc, IX, cy, IW, 32))
				run = M_CLOSE;
			cy += 32 + 16;
		}
	}
	// los controles, en su tarjeta
	text_draw(_("CONTROLES"), IX + 4, cy, TS_CAPS, col_alpha(dim, a));
	cy += 14;
	draw_rrect(IX, cy, IW, nl * LR + 8, 12, col_alpha(0xFF2C2C2E, a));
	for (int i = 0; i < nl; i++) {
		float ry = cy + 4 + i * LR + (LR - text_lineh(TS_SUB)) / 2;
		text_draw_clip(lk[i], IX + 10, ry, IW / 2, TS_SUB, col_alpha(fg, a));
		text_draw_right(lw[i], IX + IW - 10, ry, TS_SUB, col_alpha(dim, a));
	}
	if ((g_kdown & KEY_A) && sel > 0)
		run = it[sel];
	else if ((g_kdown & KEY_A) && sel == 0)
		RV.rtl = !RV.rtl;
	g_kdown &= ~(KEY_A | KEY_X | KEY_START);
	if ((tc.up && !tc.drag && tc.sy < y) || (g_kdown & KEY_B)) { // tocar fuera de la hoja (o B): se cierra
		g_kdown &= ~KEY_B;
		RV.menu = false;
		return;
	}
	if (run < 0)
		return;
	switch (run) {
	case M_PAGE: RV.menu = false, RV.want_page = true; break;
	default: rv_exit_doc();
	}
}

static bool rv_is_open(void) { return RV.open; }

static bool dl_count_cb(const FsxEntry *e, void *u)
{
	(*(int *)u)++;
	DLV_sz += e->dir ? 0 : e->size;
	return true;
}

// la píldora de la derecha de la cabecera (como el orden de la Biblioteca); true si se pulsó
static bool hdr_pill(const char *t, IconId ic, float *xo)
{
	float w = text_width(t, TS_SUB) + 32, x = BOT_W - 8 - w;
	draw_rrect(x, 5, w, 22, 11, touch_in(x, 0, w, VIEW_Y) ? T.surface2 : T.dark ? T.surface2 : 0xFFFFFFFF);
	if (!T.dark)
		draw_rrect_outline(x, 5, w, 22, 11, 1, RGBA(0, 0, 0, 30));
	draw_icon(ic, x + 12, 16, 10, T.text);
	text_draw(t, x + 21, 16 - text_lineh(TS_SUB) / 2, TS_SUB, T.text);
	if (xo)
		*xo = x;
	return !g_dialog.open && hdr_hit(x, 5, w, 22);
}

// una fila suelta en su tarjeta (la que va ahora, lo guardado), resaltada al pulsarla o con la cruceta
static void dl_card(float y, float h, bool focus)
{
	draw_shadow(12, y + 3, BOT_W - 24, h, 14, T.shadow);
	draw_surface(12, y, BOT_W - 24, h, 14, 1);
	if (touch_in(12, y, BOT_W - 24, h) || focus)
		draw_rrect(15, y + 3, BOT_W - 30, h - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
	if (focus)
		draw_rrect_outline(15, y + 3, BOT_W - 30, h - 6, 11, 1.5f, T.accent);
}

// Descargas, abajo: las tres formas de bajar algo (un enlace, un código QR o el enlace copiado), la que va ahora y lo
// ya guardado en /Downloads. La cola, en la píldora de la cabecera (o con X)
static void dl_bottom(void)
{
	tab_header(_("Descargas"), false);
	ds_refresh();
	dlv_count();
	char q[48];
	snprintf(q, sizeof q, _("Cola · %d"), DS.n);
	if (hdr_pill(q, IC_LIST, NULL) || (!g_dialog.open && (g_kdown & KEY_X))) {
		DLQ = true;
		g_kdown &= ~KEY_X;
		return;
	}
	if ((g_kdown & KEY_B) && !g_dialog.open) {
		hm_show();
		return;
	}
	const char *cl = clip_text();
	bool clu = !strncasecmp(cl, "http://", 7) || !strncasecmp(cl, "https://", 8);
	int cur = -1; // la de ahora (la que se baja; si no, la que espera), o la última
	for (int i = 0; i < DS.n; i++)
		if (dl_live(&DS.it[i]) && (cur < 0 || (DS.it[i].st == DL_RUN && DS.it[cur].st != DL_RUN)))
			cur = i;
	bool live = cur >= 0;
	if (!live && DS.n)
		cur = DS.n - 1;
	const DlItem *d = cur >= 0 ? &DS.it[cur] : NULL;
	// la cruceta: ← → entre las tres fichas; ↓ ↑ entre las fichas, la de ahora y lo guardado
	static int sel;
	if (!g_dialog.open && (g_krepeat & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))) {
		bool was = U.buttons;
		U.buttons = true;
		if (was) {
			if ((g_krepeat & KEY_LEFT) && sel > 0 && sel <= 2)
				sel--;
			if ((g_krepeat & KEY_RIGHT) && sel < 2)
				sel++;
			if (g_krepeat & KEY_DOWN)
				sel = sel <= 2 ? (d ? 3 : 4) : 4;
			if ((g_krepeat & KEY_UP) && !(sel <= 2 && hdr_enter()))
				sel = sel == 4 && d ? 3 : sel >= 3 ? 0 : sel;
		}
	}
	if (sel == 3 && !d)
		sel = 4;
	int run = -1;
	bool foc = U.buttons && !g_dialog.open;
	// nueva descarga: tres fichas iguales
	text_draw(_("NUEVA DESCARGA"), 24, VIEW_Y + 1.5f, TS_CAPS, T.text3);
	const IconId tic[3] = {IC_LINK, IC_QR, IC_DUP};
	const char *tl[3] = {_("Enlace"), _("Código QR"), _("Portapapeles")};
	const float tw = (BOT_W - 24 - 16) / 3.0f, ty = VIEW_Y + 13, tH = 58;
	for (int i = 0; i < 3; i++) {
		float x = 12 + i * (tw + 8), a = i == 2 && !clu ? 0.45f : 1;
		bool f = foc && sel == i;
		draw_shadow(x, ty + 3, tw, tH, 14, T.shadow);
		draw_surface(x, ty, tw, tH, 14, 1);
		if (touch_in(x, ty, tw, tH) || f)
			draw_rrect(x + 3, ty + 3, tw - 6, tH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (f)
			draw_rrect_outline(x + 3, ty + 3, tw - 6, tH - 6, 11, 1.5f, T.accent);
		ui_tile(NULL, tic[i], x + tw / 2 - 14, ty + 9, 28, a);
		text_draw_center_clip(tl[i], x + tw / 2, ty + 40, tw - 8, TS_SUB, col_alpha(T.text, a));
		if (!g_dialog.open && tap(x, ty, tw, tH))
			run = i, sel = i;
	}
	// la de ahora (o la última): tocándola, su pantalla de descarga; si ya acabó, la cola
	float y = VIEW_Y + 79;
	text_draw(live || !d ? _("EN CURSO") : _("LA ÚLTIMA"), 24, y + 1.5f, TS_CAPS, T.text3);
	y += 14;
	const float RH = 44;
	dl_card(y, RH, foc && sel == 3);
	if (d) {
		ui_tile(NULL, dl_icon(d), 22, y + 8, 28, 1);
		char st[160];
		u32 sc;
		dl_status(d, st, sizeof st, &sc);
		float pw = 0;
		if (d->st == DL_RUN && d->total) {
			char pc[16];
			snprintf(pc, sizeof pc, "%d %%", (int)(d->done * 100 / d->total));
			pw = text_width(pc, TS_BODY) + 8;
			text_draw_right(pc, BOT_W - 36, y + 5, TS_BODY, T.text2);
		}
		text_draw_clip(d->name[0] ? d->name : d->host, 58, live ? y + 5 : y + 6, BOT_W - 36 - 58 - pw, TS_BODY, T.text);
		if (live) {
			draw_metal_bar(58, y + 23, BOT_W - 36 - 58, 4, d->total ? (float)((double)d->done / d->total) : 0, d->st == DL_PAUSED ? 0.45f : 1);
			text_draw_clip(st, 58, y + 29, BOT_W - 36 - 58, TS_SUB, sc);
		} else
			text_draw_clip(st, 58, y + 23, BOT_W - 36 - 58, TS_SUB, sc);
		draw_icon(IC_CHEV_RIGHT, BOT_W - 26, y + RH / 2, 11, T.text3);
		if (!g_dialog.open && tap(12, y, BOT_W - 24, RH))
			run = 3, sel = 3;
	} else {
		ui_tile(NULL, IC_DOWNLOAD, 22, y + 8, 28, 0.5f);
		text_draw_clip(_("No hay descargas en curso"), 58, y + RH / 2 - text_lineh(TS_BODY) / 2, BOT_W - 36 - 58, TS_BODY, T.text3);
	}
	// lo guardado: /Downloads, como en Archivos
	y += RH + 8;
	text_draw(_("GUARDADO"), 24, y + 1.5f, TS_CAPS, T.text3);
	y += 14;
	dl_card(y, 40, foc && sel == 4);
	ui_tile(NULL, IC_FOLDER, 22, y + 6, 28, 1);
	char cnt[64];
	if (DLV_n == 0)
		util_strlcpy(cnt, _("Sin archivos · /Downloads"), sizeof cnt);
	else
		snprintf(cnt, sizeof cnt, DLV_n == 1 ? _("1 elemento · /Downloads") : _("%d elementos · /Downloads"), DLV_n);
	text_draw_clip(_("Archivos descargados"), 58, y + 4, BOT_W - 36 - 58, TS_BODY, T.text);
	text_draw_clip(cnt, 58, y + 21, BOT_W - 36 - 58, TS_SUB, T.text3);
	draw_icon(IC_CHEV_RIGHT, BOT_W - 26, y + 20, 11, T.text3);
	if (!g_dialog.open && tap(12, y, BOT_W - 24, 40))
		run = 4, sel = 4;
	if (!g_dialog.open && (g_kdown & KEY_A))
		run = sel;
	if (run == 0)
		U.want_dlurl = true;
	else if (run == 1)
		qrs_open();
	else if (run == 2) {
		char url[1024];
		util_strlcpy(url, cl, sizeof url);
		if (!clu)
			toast_icon(_("No hay ningún enlace copiado"), IC_DUP, T.text2);
		else if (dl_add(url, dl_dest_dir(url), "", DLA_INSTALL | DLA_STREAM, G.console, NULL) == 0)
			toast_icon(_("Descargando el enlace del portapapeles"), IC_DOWNLOAD, T.accent);
		else
			toast_icon(_("No se pudo descargar ese enlace"), IC_CLOSE, T.danger);
	} else if (run == 3 && d) {
		if (live)
			dw_show(d);
		else
			DLQ = true;
	} else if (run == 4) {
		g_kdown &= ~(KEY_A | KEY_B);
		fsx_mkdirs(DL_DIR);
		F.ret_from[0] = F.ret_to[0] = 0;
		f_load(DL_DIR);
		DLV = true;
	}
}

// el sello pequeño de una fila: ✓ verde (bajada bien) o ✕ rojo (falló), recortado sobre la tarjeta
static void dl_badge(float cx, float cy, bool ok)
{
	draw_circle(cx, cy, 8.5f, T.dark ? col_hex(0x1C1C1E) : 0xFFFFFFFF);
	draw_circle(cx, cy, 7, ok ? T.ok : T.danger);
	draw_icon(ok ? IC_CHECK : IC_CLOSE, cx, cy, 8, 0xFFFFFFFF);
}

// la cola de descargas: EN MARCHA (las que se bajan, esperan o están en pausa) y TERMINADAS, cada grupo en su
// tarjeta; cada fila con su ficha, cómo va y su barra. A o tocar una: sus opciones (pausar, reanudar, cancelar…)
static void dlq_bottom(void)
{
	tab_header(_("Cola de descargas"), true);
	if (!g_dialog.open && !DS.open && (tap(0, 0, 170, VIEW_Y) || (g_kdown & KEY_B))) {
		DLQ = false;
		return;
	}
	ds_refresh();
	static List l;
	int nd = DS.n;
	if (!nd) {
		empty_state(IC_DOWNLOAD, _("La cola está vacía"), _("Aquí aparecerán las descargas desde un enlace, un código QR o la Nube. Puedes pausarlas, reanudarlas o cancelarlas."));
		return;
	}
	// el orden: primero las que siguen en marcha y luego las terminadas, lo más reciente arriba en cada grupo
	static int ord[DL_MAX];
	static float ry[DL_MAX];
	static signed char rg[DL_MAX];
	int n = 0;
	for (int g = 0; g < 2; g++)
		for (int k = nd - 1; k >= 0; k--)
			if (dl_live(&DS.it[k]) == (g == 0))
				ord[n] = k, rg[n++] = (signed char)g;
	const float RH = 37, CAP = 18, GAP = 8, CX = 12, CW = BOT_W - 24;
	float cy = 4;
	for (int r = 0; r < n; r++) {
		if (!r || rg[r] != rg[r - 1])
			cy += (r ? GAP : 0) + CAP;
		ry[r] = cy, cy += RH;
	}
	float total = cy + 8, vh = VIEW_H, max = fmaxf(0, total + QR_PAD - vh);
	u32 kd = g_kdown, kr = g_krepeat;
	if (DS.open || g_dialog.open)
		g_kdown = g_krepeat = 0;
	if (g_touch.held && g_touch.drag && g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H) {
		l.target -= g_touch.y - g_touch.py;
		l.off = l.target;
	}
	if (l.sel >= n)
		l.sel = n - 1;
	if (U.buttons && !g_dialog.open) {
		if (g_krepeat & KEY_DOWN) l.sel++;
		if ((g_krepeat & KEY_UP) && !(l.sel == 0 && hdr_enter())) l.sel--;
		if (l.sel >= n) l.sel = n - 1;
		if (l.sel < 0) l.sel = 0;
		if (g_krepeat & (KEY_UP | KEY_DOWN)) {
			bool first = !l.sel || rg[l.sel] != rg[l.sel - 1];
			float top = ry[l.sel] - (first ? CAP : 0) - 4;
			if (top < l.target) l.target = top;
			if (ry[l.sel] + RH + 4 > l.target + vh) l.target = ry[l.sel] + RH + 4 - vh;
		}
	}
	l.target = clampf(l.target, 0, max);
	l.off = approach(l.off, l.target, 18);
	const char *gn[2] = {_("EN CURSO"), _("TERMINADAS")};
	gfx_clip(0, VIEW_Y, BOT_W, VIEW_H);
	bool inview = g_touch.sy >= VIEW_Y && g_touch.sy < VIEW_Y + VIEW_H;
	for (int r = 0; r < n; r++) {
		float y = VIEW_Y + ry[r] - l.off;
		bool first = !r || rg[r] != rg[r - 1];
		if (first) { // el título del grupo y su tarjeta
			int last = r;
			while (last + 1 < n && rg[last + 1] == rg[r])
				last++;
			float h = ry[last] + RH - ry[r];
			if (y + h >= VIEW_Y && y - CAP <= VIEW_Y + VIEW_H) {
				text_draw(gn[(int)rg[r]], CX + 12, y - CAP + 2, TS_CAPS, T.text3);
				draw_shadow(CX, y + 3, CW, h, 14, T.shadow);
				draw_surface(CX, y, CW, h, 14, 1);
			}
		}
		if (y + RH < VIEW_Y || y > VIEW_Y + VIEW_H)
			continue;
		const DlItem *d = &DS.it[ord[r]];
		bool press = inview && touch_in(CX, y, CW, RH), focus = U.buttons && r == l.sel && !g_dialog.open;
		if (press || focus)
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (focus)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 2, T.accent);
		bool t = inview && !g_dialog.open && tap(CX, y, CW, RH);
		if (t)
			l.sel = r;
		if (!DS.open && (t || (U.buttons && !g_dialog.open && r == l.sel && (g_kdown & KEY_A)))) {
			DS.id = d->id;
			DS.open = DS.just = true, DS.sel = 0;
		}
		if (!first && !press && !focus && r - 1 != l.sel)
			draw_rect(58, y, CX + CW - 58, 1, col_alpha(T.divider, 0.7f));
		ui_tile(NULL, dl_icon(d), CX + 10, y + (RH - 28) / 2, 28, 1);
		if (d->st == DL_DONE)
			dl_badge(CX + 36, y + RH / 2 + 11, d->hash_ok != 0 || !d->hash[0]);
		else if (d->st == DL_FAIL)
			dl_badge(CX + 36, y + RH / 2 + 11, false);
		u32 sc;
		char st[160];
		dl_status(d, st, sizeof st, &sc);
		bool bar = (d->st == DL_RUN || d->st == DL_PAUSED) && d->total;
		const float TX = 58, TW = CX + CW - 30 - TX;
		g_clip_ell = l.sel != r;
		text_draw_clip(d->name[0] ? d->name : d->host, TX, y + 4, TW, TS_BODY, T.text);
		text_draw_clip(st, TX, bar ? y + 17 : y + 19, TW, TS_SUB, sc);
		g_clip_ell = false;
		if (bar) {
			float f = (float)((double)d->done / d->total);
			if (d->st == DL_RUN)
				draw_metal_bar(TX, y + 32, TW, 3, f, 1);
			else {
				draw_rrect(TX, y + 32, TW, 3, 1.5f, T.surface2);
				draw_rrect(TX, y + 32, fmaxf(3, TW * f), 3, 1.5f, T.text3);
			}
		}
		draw_icon(IC_CHEV_RIGHT, CX + CW - 14, y + RH / 2, 11, T.text3);
	}
	gfx_clip_off();
	g_kdown = kd, g_krepeat = kr;
}

// ---- Archivos descargados (/Downloads): por días como el Historial, con Instalar (o Abrir) y Opciones al pie
static int DLVS; // el orden: 0 recientes (por días), 1 por nombre, 2 por tamaño
static int dlv_cmp(const void *a, const void *b)
{
	const FEnt *x = &F.e[F.v[*(const short *)a].idx], *y = &F.e[F.v[*(const short *)b].idx];
	if (DLVS == 1)
		return strcasecmp(x->name, y->name);
	if (DLVS == 2)
		return x->size < y->size ? 1 : x->size > y->size ? -1 : strcasecmp(x->name, y->name);
	return x->mtime < y->mtime ? 1 : x->mtime > y->mtime ? -1 : strcasecmp(x->name, y->name);
}

// lo que el historial sabe de un archivo de /Downloads (de dónde vino y si se instaló); se busca solo al cambiar
static const HistEnt *dlv_hist(const char *name)
{
	static HistEnt he;
	static char last[128] = "\x01";
	static int last_n = -1;
	static bool found;
	int hn = hist_count();
	if (strcmp(last, name) || hn != last_n) {
		util_strlcpy(last, name, sizeof last);
		last_n = hn;
		found = false;
		for (int i = 0; i < hn && i < HIST_MAX && !found; i++)
			found = hist_get(i, &he) && !strcmp(he.name, name);
	}
	return found ? &he : NULL;
}

// los instalados, para el sello de la lista (se vuelve a mirar cuando cambia la carpeta o el historial)
static bool dlv_installed(int idx)
{
	static u8 inst[F_MAX];
	static u32 key = 0xFFFFFFFF;
	int hn = hist_count();
	u32 k = (u32)F.n * 2654435761u ^ (u32)hn << 20 ^ (u32)(uintptr_t)F.e;
	for (int j = 0; j < F.n && j < F_MAX; j++) // (y los nombres: la carpeta pudo volver a leerse)
		k = k * 31 + (u8)F.e[j].name[0] + ((u8)F.e[j].name[1] << 8);
	if (k != key) {
		key = k;
		memset(inst, 0, sizeof inst);
		static HistEnt he;
		for (int i = 0; i < hn && i < HIST_MAX; i++)
			if (hist_get(i, &he) && he.installed)
				for (int j = 0; j < F.n && j < F_MAX; j++)
					if (!strcmp(F.e[j].name, he.name))
						inst[j] = 1;
	}
	return idx >= 0 && idx < F_MAX && inst[idx];
}

// arriba, el elegido: su ficha (con el sello si se instaló), qué es, cuándo y cuánto, y de qué enlace vino
static void dlv_top(void)
{
	const FEnt *e = f_selected();
	if (!f_app_root() || F.search || MS.on || ZS.open || HS.open || (e && f_is_img(e))) { // (una foto: su vista previa, como en Archivos)
		files_top(1);
		if (!F.trash)
			f_sd_bar(1);
		return;
	}
	if (!e) {
		app_idle_top(IC_FOLDER, _("Archivos descargados"), _("Aquí se guarda lo que descargues desde un enlace, un código QR o la Nube."));
		return;
	}
	const HistEnt *h = e->dir ? NULL : dlv_hist(e->name);
	bool inst = h && h->installed;
	const float ls = text_lineh(TS_SUB), ch = 30 + 2 * ls + 8, fy = SCR_H - 8 - ls, cy = fy - 8 - ch;
	const float S = clampf(cy - 12 - (BODY_Y + 8), 56, 84);
	const float x = 26, y = BODY_Y + fmaxf(4, (cy - 10 - BODY_Y - S) / 2);
	const char *kind = _("CARPETA");
	IconId ic = e->dir ? IC_FOLDER : hi_icon(e->name, &kind);
	ui_tile(NULL, ic, x, y, S, 1);
	if (inst)
		hi_seal(x + S - 2, y + S - 2, 12, T.bg);
	const float tx = x + S + 20, tw = TOP_W - 22 - tx;
	char cap[96];
	snprintf(cap, sizeof cap, "%s · /DOWNLOADS", kind);
	text_draw_clip(cap, tx, y + 2, tw, TS_CAPS, T.text3);
	text_draw_clip(e->name, tx, y + 15, tw, 0.66f, T.text);
	char sz[24], when[48], sub[100];
	util_fmt_size(sz, sizeof sz, e->size);
	if (e->mtime)
		util_fmt_when(when, sizeof when, e->mtime);
	if (e->mtime && !e->dir)
		snprintf(sub, sizeof sub, "%s · %s", when, sz);
	else
		util_strlcpy(sub, e->dir ? (e->mtime ? when : "") : sz, sizeof sub);
	float ly = y + 15 + text_lineh(0.66f);
	text_draw_clip(sub, tx, ly, tw, TS_BODY, T.text2);
	float chy = ly + text_lineh(TS_BODY) + 8, cx = tx;
	if (inst)
		cx += ui_chip(cx, chy, _("Ya instalado"), IC_CHECK, true, T.ok, col_lerp(T.bg, T.ok, 0.16f), true, 1) + 6;
	if (h && h->host[0] && cx + ui_chip(0, 0, h->host, IC_GLOBE, true, 0, 0, false, 1) <= TOP_W - 22)
		ui_chip(cx, chy, h->host, IC_GLOBE, true, T.text2, 0, true, 1);
	// de dónde vino (su enlace) o, si no se sabe, dónde está
	draw_shadow(x, cy + 3, TOP_W - 2 * x, ch, 14, T.shadow);
	draw_surface(x, cy, TOP_W - 2 * x, ch, 14, 1);
	draw_icon(h ? IC_LINK : IC_FOLDER, x + 18, cy + 16, 11, T.text3);
	text_draw(h ? _("ORIGEN") : _("UBICACIÓN"), x + 28, cy + 10, TS_CAPS, T.text3);
	char path[700];
	if (!h)
		snprintf(path, sizeof path, "%s/%s", DL_DIR, e->name);
	text_wrap_lines(h ? h->url : path, TOP_W - 2 * x - 28, TS_SUB, 2, x + 14, cy + 26, T.text, true);
	dlv_count();
	char t[96];
	util_fmt_size(sz, sizeof sz, DLV_sz);
	snprintf(t, sizeof t, _("El contenido de /Downloads ocupa %s"), sz);
	text_draw_center(t, TOP_W / 2, fy, TS_SUB, T.text3);
}

// abajo: la cabecera (atrás y el orden) y la lista; devuelve sin más si se salió
static void dlv_body(void)
{
	tab_header_w(_("Archivos descargados"), true, 170);
	const char *ORD[3] = {_("Recientes"), _("Por nombre"), _("Por tamaño")};
	if (hdr_pill(ORD[DLVS], IC_SORT, NULL) || (U.buttons && !g_dialog.open && (g_kdown & KEY_Y))) {
		DLVS = (DLVS + 1) % 3;
		g_kdown &= ~KEY_Y;
		F.off = F.target = 0;
		sfx_play(SFX_MOVE);
	}
	if (!g_dialog.open && (tap(0, 0, 170, VIEW_Y) || (U.buttons && (g_kdown & KEY_B)))) {
		g_kdown &= ~KEY_B;
		dl_view_close();
		return;
	}
	static short rows[F_MAX];
	static signed char rg[F_MAX];
	static float ry[F_MAX];
	int n = 0;
	for (int i = 0; i < F.nv && n < F_MAX; i++)
		if (F.v[i].kind == FV_ITEM)
			rows[n++] = (short)i;
	if (!n) {
		empty_state(IC_FOLDER, _("Aún no hay descargas"), _("Aquí se guarda lo que descargues desde un enlace, un código QR o la Nube."));
		return;
	}
	qsort(rows, n, sizeof rows[0], dlv_cmp);
	int cur = -1;
	for (int r = 0; r < n; r++)
		if (rows[r] == F.sel)
			cur = r;
	if (cur < 0)
		cur = 0, F.sel = rows[0];
	// los grupos: por días (HOY, AYER, ESTA SEMANA, ANTES) en «Recientes»; en los otros órdenes, uno solo
	const float RH = 36, CAP = 18, GAP = 8, CX = 12, CW = BOT_W - 24, Y0 = VIEW_Y, BY = SCR_H - 46, vh = BY - 6 - Y0;
	long today = (long)(time(NULL) / 86400);
	float cy = 4;
	for (int r = 0; r < n; r++) {
		const FEnt *e = &F.e[F.v[rows[r]].idx];
		long d = e->mtime ? today - (long)(e->mtime / 86400) : 99;
		rg[r] = DLVS ? -1 : (signed char)(d <= 0 ? 0 : d == 1 ? 1 : d < 7 ? 2 : 3);
		if (!r || rg[r] != rg[r - 1])
			cy += (r ? GAP : 0) + (rg[r] >= 0 ? CAP : 0);
		ry[r] = cy, cy += RH;
	}
	float total = cy + 8, max = fmaxf(0, total - vh);
	if (g_touch.held && g_touch.drag && g_touch.sy >= Y0 && g_touch.sy < BY) {
		F.target -= g_touch.y - g_touch.py;
		F.off = F.target;
	}
	if (U.buttons && !g_dialog.open) {
		int was = cur;
		if (g_krepeat & KEY_DOWN)
			cur = cur + 1 < n ? cur + 1 : cur;
		if ((g_krepeat & KEY_UP) && !(cur == 0 && hdr_enter()))
			cur = cur > 0 ? cur - 1 : 0;
		if (cur != was) {
			F.sel = rows[cur];
			bool first = !cur || rg[cur] != rg[cur - 1];
			float top = ry[cur] - (first && rg[cur] >= 0 ? CAP : 0) - 4;
			if (top < F.target)
				F.target = top;
			if (ry[cur] + RH + 4 > F.target + vh)
				F.target = ry[cur] + RH + 4 - vh;
		}
	}
	F.target = clampf(F.target, 0, max);
	F.off = approach(F.off, F.target, 18);
	const char *gn[4] = {_("HOY"), _("AYER"), _("ESTA SEMANA"), _("ANTES")};
	gfx_clip(0, Y0, BOT_W, BY - Y0);
	bool inview = g_touch.sy >= Y0 && g_touch.sy < BY;
	int open = -1;
	bool opts = false;
	for (int r = 0; r < n; r++) {
		float y = Y0 + ry[r] - F.off;
		bool first = !r || rg[r] != rg[r - 1];
		if (first) {
			int last = r;
			while (last + 1 < n && rg[last + 1] == rg[r])
				last++;
			float h = ry[last] + RH - ry[r];
			if (y + h >= Y0 && y - CAP <= BY) {
				if (rg[r] >= 0)
					text_draw(gn[(int)rg[r]], CX + 12, y - CAP + 2, TS_CAPS, T.text3);
				draw_shadow(CX, y + 3, CW, h, 14, T.shadow);
				draw_surface(CX, y, CW, h, 14, 1);
			}
		}
		if (y + RH < Y0 || y > BY)
			continue;
		int idx = F.v[rows[r]].idx;
		const FEnt *e = &F.e[idx];
		bool on = r == cur, press = inview && touch_in(CX, y, CW, RH);
		if (press || on)
			draw_rrect(CX + 3, y + 3, CW - 6, RH - 6, 11, col_alpha(T.text, T.dark ? 0.10f : 0.055f));
		if (on)
			draw_rrect_outline(CX + 3, y + 3, CW - 6, RH - 6, 11, 1.5f, U.buttons ? T.accent : col_alpha(T.text, 0.25f));
		if (!first && !on && !press && r - 1 != cur)
			draw_rect(56, y, CX + CW - 56, 1, col_alpha(T.divider, 0.7f));
		ui_tile(NULL, e->dir ? IC_FOLDER : hi_icon(e->name, NULL), CX + 10, y + (RH - 26) / 2, 26, 1);
		if (!e->dir && dlv_installed(idx))
			dl_badge(CX + 34, y + RH / 2 + 11, true);
		char sz[24], when[48], sub[100];
		util_fmt_size(sz, sizeof sz, e->size);
		if (!e->mtime)
			when[0] = 0;
		else if (rg[r] == 0 || rg[r] == 1) {
			time_t ts = (time_t)e->mtime;
			struct tm tm;
			gmtime_r(&ts, &tm);
			snprintf(when, sizeof when, "%02d:%02d", tm.tm_hour, tm.tm_min);
		} else
			util_fmt_when(when, sizeof when, e->mtime);
		if (e->dir)
			util_strlcpy(sub, when, sizeof sub);
		else
			snprintf(sub, sizeof sub, when[0] ? "%s · %s" : "%s", sz, when);
		float sw = text_width(sub, TS_SUB);
		g_clip_ell = !on;
		text_draw_clip(e->name, 56, y + RH / 2 - text_lineh(TS_BODY) / 2, CX + CW - 12 - 56 - sw - 10, TS_BODY, T.text);
		g_clip_ell = false;
		text_draw_right(sub, CX + CW - 12, y + RH / 2 - text_lineh(TS_SUB) / 2, TS_SUB, T.text3);
		if (inview && !g_dialog.open && tap(CX, y, CW, RH)) { // tocar elige; tocar el elegido, lo abre
			if (on)
				open = rows[r];
			else
				cur = r, F.sel = rows[r];
		}
	}
	gfx_clip_off();
	// al pie: Instalar (un .cia) o Abrir, y Opciones
	draw_grad_v(0, BY - 16, BOT_W, 16, col_alpha(T.bg, 0), T.bg);
	draw_rect(0, BY, BOT_W, SCR_H - BY, T.bg);
	draw_rect(0, BY - 1, BOT_W, 1, col_alpha(T.divider, 0.8f));
	const FEnt *se = &F.e[F.v[F.sel].idx];
	const float bw = (BOT_W - 32 - 10) / 2;
	if (lb_btn(16, BY + 4, bw, 36, GLYPH_A, !se->dir && is_cia_ext(f_ext(se->name)) ? _("Instalar") : _("Abrir"), T.on_fill, T.fill))
		open = F.sel;
	opts |= lb_btn(16 + bw + 10, BY + 4, bw, 36, GLYPH_X, _("Opciones"), T.text, T.surface2);
	if (U.buttons && !g_dialog.open) {
		if (g_kdown & KEY_A)
			open = F.sel;
		opts |= (g_kdown & KEY_X) != 0;
		g_kdown &= ~(KEY_A | KEY_X);
	}
	if (opts)
		f_menu_open();
	else if (open >= 0) {
		F.sel = open;
		f_open_item(open);
	}
}

// de lo descargado, atrás: a las tarjetas de Descargas
static void dl_view_close(void)
{
	DLV = false;
	DLV_n = -1;
	ms_end();
}

// ------------------------------------------------------------ Centro de control (como en iOS)
// Se baja deslizando desde la esquina de arriba a la derecha de la pantalla táctil (o con L y R a la vez, sin tocar la
// pantalla). Solo dentro de Cloud3DS: la 3DS no deja poner nada encima del sistema. El volumen va con su deslizador
// físico y la temperatura o el uso del procesador no se pueden leer, así que no están.

static struct {
	bool open, pulling, n3ds_known, n3ds, fast;
	float anim, pull;
	int sel;
	bool focus;            // con la cruceta: se ve el contorno
	u32 kd, kr;            // la entrada de esta vuelta (lo de debajo no recibe nada)
	Touch t;
	u64 sd_free, sd_tot, sd_at;
	u32 dl_rev;
	int dl_run, dl_paused;
	GfxBlur bt, bb;        // las dos pantallas, difuminadas (si no hay memoria de vídeo, un velo)
	bool blur_fail;        // (no cupo: hasta que se cierre, no se vuelve a probar)
	float wx_a;            // el tiempo, apareciendo al llegar
	float sid_a;           // arriba, en lugar del tiempo: lo que se escucha y lo reconocido
	int sid_prev;          // (el estado de la vuelta anterior)
	bool sid_mine;         // lo empezó el centro de control
	Texture sid_tex;
	u32 sid_tex_rev;
} CCP = {.fast = true, .sel = CC_SERVER};

typedef struct {
	float x, y, w, h;
} CcRect;

// arriba los cuatro botones y lo que suena; luego las descargas, reconocer canciones y el tema; abajo el brillo y el
// almacenamiento (las dos con una barra fina en el mismo sitio)
#define CC_M  12.0f
#define CC_G  8.0f
#define CC_Y1 12.0f
#define CC_H1 100.0f
#define CC_H2 50.0f
#define CC_BW ((BOT_W - 2 * CC_M - CC_G) / 2) // 144
#define CC_Q  ((CC_BW - CC_G) / 2)            // 68
static CcRect cc_rect(int i)
{
	const float y2 = CC_Y1 + CC_H1 + CC_G, y3 = y2 + CC_H2 + CC_G, x2 = CC_M + CC_BW + CC_G;
	switch (i) {
	case CC_SERVER: return (CcRect){CC_M, CC_Y1, CC_BW / 2, CC_H1 / 2};
	case CC_QR:     return (CcRect){CC_M + CC_BW / 2, CC_Y1, CC_BW / 2, CC_H1 / 2};
	case CC_FAST:   return (CcRect){CC_M, CC_Y1 + CC_H1 / 2, CC_BW / 2, CC_H1 / 2};
	case CC_SOUND:  return (CcRect){CC_M + CC_BW / 2, CC_Y1 + CC_H1 / 2, CC_BW / 2, CC_H1 / 2};
	case CC_PLAYER: return (CcRect){x2, CC_Y1, CC_BW, CC_H1};
	case CC_DL:     return (CcRect){CC_M, y2, CC_BW, CC_H2};
	case CC_SONG:   return (CcRect){x2, y2, CC_Q, CC_H2};
	case CC_THEME:  return (CcRect){x2 + CC_Q + CC_G, y2, CC_Q, CC_H2};
	case CC_BRIGHT: return (CcRect){CC_M, y3, CC_BW, CC_H2};
	default:        return (CcRect){x2, y3, CC_BW, CC_H2}; // CC_SD
	}
}

// Ajustes → Centro de control: los que no salen dejan su hueco (como en iOS)
static bool cc_vis(int i)
{
	return i >= CC_N || !(V.cc_hide & (1u << i));
}

static bool cc_can_open(void)
{
	return U.splash < 0 && !guard_on() && !UR.on && !g_dialog.open && !U.want_pin;
}

static void cc_show(bool on)
{
	if (on == CCP.open)
		return;
	CCP.open = on;
	CCP.pulling = false;
	if (on) {
		CCP.sd_at = 0, CCP.dl_rev = ~dl_rev();
		if (!CCP.n3ds_known)
			APT_CheckNew3DS(&CCP.n3ds), CCP.n3ds_known = true;
		for (int k = 0; k < CC_N && !cc_vis(CCP.sel); k++)
			CCP.sel = (CCP.sel + 1) % CC_N;
		wx_want();
	} else if (sid_state() != SID_LISTEN)
		sid_ack(), CCP.sid_mine = false; // (lo reconocido ya se vio)
	sfx_play(on ? SFX_LIFT : SFX_BACK);
}

static bool cc_in(const Touch *t, CcRect r)
{
	return t->x >= r.x && t->x < r.x + r.w && t->y >= r.y && t->y < r.y + r.h;
}
static bool cc_tap(CcRect r)
{
	const Touch *t = &CCP.t;
	return t->up && !t->drag && t->sx >= r.x && t->sx < r.x + r.w && t->sy >= r.y && t->sy < r.y + r.h;
}

// lo que se reconoce con el centro de control ya cerrado: llega como notificación
static void cc_sid_tick(void)
{
	int st = sid_state();
	if (CCP.sid_prev == SID_LISTEN && st != SID_LISTEN && CCP.sid_mine && !CCP.open) {
		SidSong so;
		if (st == SID_DONE && sid_last(&so, NULL, NULL, NULL)) {
			char b[200];
			if (so.artist[0])
				snprintf(b, sizeof b, "%s · %s", so.title, so.artist);
			else
				util_strlcpy(b, so.title, sizeof b);
			nt_post(NA_MUSIC, IC_MIC, _("Canción reconocida"), b);
		} else if (st == SID_NONE)
			nt_post(NA_MUSIC, IC_MIC, _("No se encontró la canción"), _("Acércala al altavoz e inténtalo de nuevo."));
		else if (st == SID_NOMIC || st == SID_NONET)
			nt_post(NA_MUSIC, IC_MIC, _("No se pudo reconocer la canción"),
			        st == SID_NOMIC ? _("No se pudo usar el micrófono.") : _("Comprueba la conexión a internet."));
		sid_ack();
		CCP.sid_mine = false;
		st = sid_state();
	}
	CCP.sid_prev = st;
}

// cada vuelta, antes que nada: abrirlo (el gesto o L+R) y, abierto, quedarse con la entrada
static void cc_input(void)
{
	slp_tick();
	cc_sid_tick();
	if (!CCP.open && (!cc_can_open() || nt_is_open())) {
		CCP.pulling = false;
		return;
	}
	bool lr = (g_kheld & KEY_L) && (g_kheld & KEY_R) && (g_kdown & (KEY_L | KEY_R));
	if (!CCP.open) {
		if (lr) {
			cc_show(true);
			CCP.focus = true;
			g_kdown = g_kheld = g_krepeat = 0;
			return;
		}
		// desde el borde de arriba, a la derecha: hacia abajo (un toque ahí sigue siendo de lo de debajo)
		if (g_touch.held && g_touch.sy <= 18 && g_touch.sx >= BOT_W - 120 && g_touch.y - g_touch.sy >= 10)
			CCP.pulling = true;
		if (!CCP.pulling)
			return;
		CCP.pull = clampf((g_touch.y - g_touch.sy) / 140.0f, 0, 1);
		if (g_touch.up || !g_touch.held) {
			CCP.pulling = false;
			if (CCP.pull > 0.3f)
				cc_show(true), CCP.focus = false;
		}
		memset(&g_touch, 0, sizeof g_touch);
		return;
	}
	CCP.kd = g_kdown, CCP.kr = g_krepeat, CCP.t = g_touch;
	g_kdown = g_kheld = g_krepeat = 0;
	memset(&g_touch, 0, sizeof g_touch);
	if (!cc_can_open() || (CCP.kd & (KEY_B | KEY_START | KEY_SELECT)) || lr) {
		cc_show(false);
		return;
	}
	wx_want(); // (cada 15 minutos, si sigue abierto)
	// hacia arriba en cualquier sitio (menos en el brillo), se cierra
	const Touch *t = &CCP.t;
	if (t->up && t->drag && t->sy - t->y > 30 && !cc_in(&(Touch){.x = t->sx, .y = t->sy}, cc_rect(CC_BRIGHT)))
		cc_show(false);
}

// con la cruceta: al más cercano en esa dirección
static void cc_nav(void)
{
	int dx = (CCP.kr & KEY_RIGHT) ? 1 : (CCP.kr & KEY_LEFT) ? -1 : 0, dy = (CCP.kr & KEY_DOWN) ? 1 : (CCP.kr & KEY_UP) ? -1 : 0;
	if (CCP.sel == CC_BRIGHT && dx) { // en el brillo, izquierda y derecha lo cambian (del todo a la derecha: se sale)
		int lv = lcd_level();
		CCP.focus = true;
		if (!(dx > 0 && lv >= 5)) {
			lcd_set_level(lv + dx);
			return;
		}
	}
	if (!dx && !dy)
		return;
	CCP.focus = true;
	CcRect a = cc_rect(CCP.sel);
	float ax = a.x + a.w / 2, ay = a.y + a.h / 2, best = 1e9f;
	int to = CCP.sel;
	for (int i = 0; i <= CC_SD; i++) {
		if (i == CCP.sel || !cc_vis(i))
			continue;
		CcRect b = cc_rect(i);
		float bx = b.x + b.w / 2 - ax, by = b.y + b.h / 2 - ay;
		float along = dx ? bx * dx : by * dy, across = dx ? fabsf(by) : fabsf(bx);
		if (along <= 4)
			continue;
		float d = along + across * 2;
		if (d < best)
			best = d, to = i;
	}
	if (to != CCP.sel)
		CCP.sel = to, sfx_play(SFX_MOVE);
}

static bool cc_on(int i)
{
	switch (i) {
	case CC_SERVER: return !V.srv_off;
	case CC_FAST: return CCP.n3ds ? CCP.fast : V.a11y_motion;
	case CC_SOUND: return V.a11y_sounds;
	case CC_SONG: return sid_state() == SID_LISTEN;
	case CC_THEME: return !V.light;
	default: return false;
	}
}

static void cc_music(void) // a Música (con lo que suena delante)
{
	cc_show(false);
	if (U.app != AP_MUSIC || hm_is_open())
		hm_launch(AP_MUSIC);
}

static void cc_do(int i)
{
	switch (i) {
	case CC_SERVER: srv_set(V.srv_off); break;
	case CC_QR:
		cc_show(false);
		qrs_open();
		break;
	case CC_FAST:
		if (CCP.n3ds) {
			CCP.fast = !CCP.fast;
			osSetSpeedupEnable(CCP.fast);
			toast_icon(CCP.fast ? _("Modo rápido: 804 MHz") : _("Modo ahorro: 268 MHz"), IC_BOLT, CCP.fast ? T.accent : T.text3);
		} else
			a11y_flag(&G.a11y_motion);
		break;
	case CC_SOUND: a11y_flag(&G.a11y_sounds); break;
	case CC_PLAYER:
		if (mu_on())
			music_toggle();
		else
			cc_music();
		break;
	case CC_SONG:
		if (sid_state() == SID_LISTEN)
			sid_cancel();
		else {
			sid_ack();
			sid_start(true);
			CCP.sid_mine = true;
		}
		break;
	case CC_SD:
		cc_show(false);
		hm_launch(AP_FILES);
		break;
	case CC_THEME:
		set_flag(&G.light);
		theme_set(!V.light);
		break;
	case CC_DL: {
		static DlItem it[DL_MAX];
		int n = dl_list(it, DL_MAX);
		if (CCP.dl_run)
			for (int k = 0; k < n; k++) {
				if (it[k].st == DL_RUN || it[k].st == DL_QUEUED)
					dl_op(it[k].id, DL_PAUSE);
			}
		else if (CCP.dl_paused)
			for (int k = 0; k < n; k++) {
				if (it[k].st == DL_PAUSED)
					dl_op(it[k].id, DL_RESUME);
			}
		else {
			cc_show(false);
			hm_launch(AP_HIST);
		}
		break;
	}
	}
}

static void cc_focus_ring(CcRect r, float rad, float a)
{
	if (CCP.focus && U.buttons)
		draw_rrect_outline(r.x - 2, r.y - 2, r.w + 4, r.h + 4, rad + 2, 2, col_alpha(T.accent, a));
}

// una pieza de cristal: blanca y translúcida sobre lo difuminado (encendida: del color del texto, maciza)
static void cc_glass(CcRect r, float rad, float a, bool on)
{
	if (on) {
		draw_rrect(r.x, r.y, r.w, r.h, rad, col_alpha(T.fill, a));
		return;
	}
	draw_rrect(r.x, r.y, r.w, r.h, rad, col_alpha(0xFFFFFFFF, a * (T.dark ? 0.12f : 0.6f)));
	draw_rrect_outline(r.x, r.y, r.w, r.h, rad, 0.8f, col_alpha(0xFFFFFFFF, a * (T.dark ? 0.16f : 0.82f)));
}
// el sol y la luna (el brillo, el tema y el tiempo)
static void cc_sun(float cx, float cy, float s, u32 c)
{
	draw_circle(cx, cy, s * 0.22f, c);
	for (int k = 0; k < 8; k++) {
		float an = k * (float)M_PI / 4, co = cosf(an), si = sinf(an);
		draw_line(cx + co * s * 0.34f, cy + si * s * 0.34f, cx + co * s * 0.48f, cy + si * s * 0.48f, fmaxf(1.2f, s * 0.075f), c);
	}
}
static void cc_moon(float cx, float cy, float s, u32 c, u32 bg)
{
	float r = s * 0.42f;
	draw_circle(cx, cy, r, c);
	draw_circle(cx + r * 0.75f, cy - r * 0.35f, r, bg);
}
// una nota musical (sin canción)
static void cc_note(float cx, float cy, u32 c)
{
	draw_circle(cx - 3.5f, cy + 4, 3.4f, c);
	draw_circle(cx + 5.5f, cy + 2, 3.4f, c);
	draw_rect(cx - 0.6f, cy - 8, 1.5f, 12, c);
	draw_rect(cx + 8.4f, cy - 10, 1.5f, 12, c);
	draw_tri(cx - 0.6f, cy - 8, cx + 9.9f, cy - 10.5f, cx + 9.9f, cy - 7, c);
	draw_tri(cx - 0.6f, cy - 8, cx + 9.9f, cy - 7, cx - 0.6f, cy - 4.6f, c);
}
// anterior y siguiente: dos triángulos y una barra
static void cc_skip(float cx, float cy, float s, bool fwd, u32 c)
{
	float f = fwd ? 1 : -1;
	for (int o = -5; o <= 1; o += 6)
		draw_tri(cx + o * f * s, cy - 5.5f * s, cx + o * f * s, cy + 5.5f * s, cx + (o + 6) * f * s, cy, c);
	draw_rect(cx + (fwd ? 7 * s : -8.6f * s), cy - 5.5f * s, 1.6f * s, 11 * s, c);
}

// una tarjeta SD (el almacenamiento): el contorno con la esquina cortada y sus contactos
static void cc_sdcard(float cx, float cy, float s, u32 c)
{
	float w = s * 0.62f, h = s * 0.8f, x0 = cx - w / 2, y0 = cy - h / 2, x1 = x0 + w, y1 = y0 + h, k = w * 0.32f, lw = fmaxf(1.2f, s * 0.08f);
	draw_line(x0, y0, x1 - k, y0, lw, c);
	draw_line(x1 - k, y0, x1, y0 + k, lw, c);
	draw_line(x1, y0 + k, x1, y1, lw, c);
	draw_line(x1, y1, x0, y1, lw, c);
	draw_line(x0, y1, x0, y0, lw, c);
	for (int j = 0; j < 3; j++)
		draw_rect(x0 + w * 0.2f + j * w * 0.2f, y0 + h * 0.16f, lw, h * 0.22f, c);
}

// el cuadro de lo que suena (o, sin nada, a Música)
static void cc_player(CcRect d, float a, bool tap_ok, CcRect r)
{
	cc_glass(d, 22, a, false);
	if (!mu_on()) {
		float cx = d.x + d.w / 2;
		draw_circle(cx, d.y + 32, 18, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.15f : 0.09f)));
		cc_note(cx, d.y + 32, col_alpha(T.text, a));
		text_draw_center_clip(_("No se está reproduciendo nada"), cx, d.y + 58, d.w - 12, TS_SUB, col_alpha(T.text, a));
		text_draw_center_clip(_("Toca para abrir Música"), cx, d.y + 74, d.w - 12, TS_SUB, col_alpha(T.text3, a));
		if (tap_ok && cc_tap(r))
			CCP.sel = CC_PLAYER, cc_music();
		return;
	}
	mu_sync_cover();
	float cs = 36, cx0 = d.x + 12, cy0 = d.y + 14;
	if (MU.cover.ok)
		draw_texture_round(&MU.cover, cx0, cy0, cs, cs, 7, a);
	else {
		draw_rrect(cx0, cy0, cs, cs, 7, col_alpha(T.surface2, a));
		cc_note(cx0 + cs / 2, cy0 + cs / 2, col_alpha(MU_ACC, a));
	}
	float tx = d.x + 56, tw = d.w - 56 - 12;
	text_draw_clip(MU.s.title[0] ? MU.s.title : MU.s.name, tx, d.y + 16, tw, TS_SUB, col_alpha(T.text, a));
	if (MU.s.artist[0])
		text_draw_clip(MU.s.artist, tx, d.y + 31, tw, TS_SUB, col_alpha(T.text2, a));
	float bw = d.w - 24, f = MU.s.dur_ms ? clampf((float)mu_pos() / MU.s.dur_ms, 0, 1) : 0;
	draw_rrect(d.x + 12, d.y + 60, bw, 3, 1.5f, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.2f : 0.12f)));
	if (f > 0)
		draw_rrect(d.x + 12, d.y + 60, fmaxf(3, bw * f), 3, 1.5f, col_alpha(MU_ACC, a));
	// anterior, pausa y siguiente
	float cy = d.y + 82, mx = d.x + d.w / 2;
	const float bx[3] = {mx - 40, mx, mx + 40};
	for (int k = 0; k < 3; k++) {
		bool p = CCP.t.held && CCP.t.x >= bx[k] - 18 && CCP.t.x < bx[k] + 18 && CCP.t.y >= cy - 16 + (r.y - d.y) && CCP.t.y < cy + 14 + (r.y - d.y);
		u32 c = col_alpha(T.text, a * (p ? 0.5f : 1));
		if (k == 1)
			mu_icon(bx[k], cy, 17, MU.s.st == MU_PLAY, c);
		else
			cc_skip(bx[k], cy, 1, k == 2, c);
	}
	if (!tap_ok)
		return;
	float oy = r.y - d.y; // (los toques van en el sitio del panel ya bajado)
	if (cc_tap((CcRect){bx[0] - 20, cy - 16 + oy, 40, 32}))
		CCP.sel = CC_PLAYER, music_prev();
	else if (cc_tap((CcRect){bx[1] - 20, cy - 16 + oy, 40, 32}))
		CCP.sel = CC_PLAYER, music_toggle();
	else if (cc_tap((CcRect){bx[2] - 20, cy - 16 + oy, 40, 32}))
		CCP.sel = CC_PLAYER, music_next();
	else if (cc_tap((CcRect){r.x, r.y, r.w, 58})) // (la carátula y el nombre: a Música)
		CCP.sel = CC_PLAYER, cc_music();
}

// una vez por fotograma, antes de dibujar: cuánto se ve
static float cc_step(void)
{
	float target = CCP.pulling ? CCP.pull : CCP.open ? 1 : 0;
	CCP.anim = CCP.pulling ? CCP.pull : approach(CCP.anim, target, g_a11y.reduce_motion ? 40 : 14);
	return CCP.anim >= 0.01f ? CCP.anim : 0;
}

// el tiempo: su icono (sol o luna, con nube, lluvia, nieve o rayo)
static void cc_wx_icon(int kind, bool day, float cx, float cy, float s, float a)
{
	u32 sun = col_alpha(RGBA(255, 176, 32, 255), a), wh = col_alpha(0xFFFFFFFF, a), gr = col_alpha(T.dark ? 0xFFD1D1D6 : 0xFFAEAEB2, a);
	u32 cl = kind == WX_STORM || kind == WX_RAIN ? gr : wh;
	bool cloud = kind != WX_CLEAR, small = kind == WX_PARTLY;
	if (kind == WX_CLEAR || kind == WX_PARTLY) {
		float ox = small ? -s * 0.18f : 0, oy = small ? -s * 0.18f : 0, ss = small ? s * 0.85f : s;
		if (day)
			cc_sun(cx + ox, cy + oy, ss, sun);
		else
			cc_moon(cx + ox, cy + oy, ss * 0.8f, col_alpha(0xFFE5E5EA, a), col_alpha(T.dark ? 0xFF1C1C1E : 0xFFDCDCE2, a));
	}
	if (cloud) {
		float k = s / 26, x = cx + (small ? 4 : 0) * k, y = cy + (small ? 5 : 0) * k;
		draw_circle(x - 5 * k, y + 1 * k, 5.5f * k, cl);
		draw_circle(x + 1 * k, y - 3 * k, 7.5f * k, cl);
		draw_circle(x + 7 * k, y + 1.5f * k, 5 * k, cl);
		draw_rrect(x - 10.5f * k, y + 1 * k, 22.5f * k, 6.5f * k, 3.2f * k, cl);
		float by = y + 11 * k;
		if (kind == WX_RAIN || kind == WX_DRIZZLE)
			for (int j = 0; j < 3; j++)
				draw_line(x - 5 * k + j * 5 * k, by, x - 6.5f * k + j * 5 * k, by + (kind == WX_RAIN ? 5 : 3) * k, 1.4f * k, col_alpha(RGBA(90, 170, 255, 255), a));
		else if (kind == WX_SNOW)
			for (int j = 0; j < 3; j++)
				draw_circle(x - 5 * k + j * 5 * k, by + 2 * k, 1.4f * k, wh);
		else if (kind == WX_STORM)
			draw_tri(x + 1 * k, by - 1 * k, x - 3 * k, by + 5 * k, x + 1.5f * k, by + 4 * k, sun),
			    draw_tri(x + 1.5f * k, by + 3 * k, x + 3 * k, by + 3 * k, x - 1 * k, by + 9 * k, sun);
		else if (kind == WX_FOG)
			for (int j = 0; j < 2; j++)
				draw_rrect(x - 9 * k + j * 3 * k, by + j * 3.5f * k, 16 * k, 1.6f * k, 0.8f * k, gr);
	}
}

static const char *wx_name(int code)
{
	if (code == 0) return _("Despejado");
	if (code == 1) return _("Casi despejado");
	if (code == 2) return _("Parcialmente nublado");
	if (code == 3) return _("Nublado");
	if (code == 45 || code == 48) return _("Niebla");
	if (code >= 51 && code <= 57) return _("Llovizna");
	if (code == 61 || code == 80) return _("Lluvia ligera");
	if (code == 65 || code == 82) return _("Lluvia fuerte");
	if (code >= 61 && code <= 67) return _("Lluvia");
	if (code == 81) return _("Chubascos");
	if ((code >= 71 && code <= 77) || code == 85 || code == 86) return _("Nieve");
	if (code >= 96) return _("Tormenta con granizo");
	if (code >= 95) return _("Tormenta");
	return _("Lluvia");
}

// arriba a la izquierda, mientras se reconoce una canción desde el centro de control: la onda y, al acabar, la canción
static void cc_top_song(int st, float LX, float oy, float a)
{
	const float W = TOP_W / 2 - LX - 14;
	u32 pink = col_alpha(SID_ACC, a);
	if (st == SID_LISTEN) {
		text_draw_clip(_("Escuchando…"), LX, 60 + oy, W, TS_SUB, pink);
		float lv = sid_level(), t = (float)(util_ms() % 100000) / 1000.0f;
		const int N = 15;
		float bw = 4, gap = (W - bw) / (N - 1);
		for (int k = 0; k < N; k++) {
			float h = 6;
			if (!g_a11y.reduce_motion)
				h = 6 + 40 * fminf(1, lv * (0.35f + 0.65f * fabsf(sinf(t * 5.3f + k * 0.9f) * cosf(t * 2.1f + k * 0.4f))));
			draw_rrect(LX + k * gap, 104 + oy - h / 2, bw, h, bw / 2, col_alpha(T.text, a * 0.85f));
		}
		draw_rrect(LX, 138 + oy, W, 3, 1.5f, col_alpha(T.text3, a * 0.3f));
		draw_rrect(LX, 138 + oy, fmaxf(3, W * sid_progress()), 3, 1.5f, pink);
		text_draw_clip(_("Acércala al altavoz"), LX, 150 + oy, W, TS_SUB, col_alpha(T.text3, a));
		return;
	}
	if (st == SID_DONE) {
		SidSong so;
		const u8 *rgba;
		int w = 0, h = 0;
		if (!sid_last(&so, &rgba, &w, &h))
			return;
		if (CCP.sid_tex_rev != sid_rev()) {
			CCP.sid_tex_rev = sid_rev();
			if (rgba)
				tex_from_rgba(&CCP.sid_tex, rgba, w, h);
			else if (CCP.sid_tex.ok)
				tex_free(&CCP.sid_tex);
		}
		const float CS = 56, y0 = 62 + oy;
		if (CCP.sid_tex.ok && rgba)
			draw_texture_round(&CCP.sid_tex, LX, y0, CS, CS, 8, a);
		else {
			draw_rrect(LX, y0, CS, CS, 8, col_alpha(T.surface2, a));
			sid_wave(LX + CS / 2, y0 + CS / 2, 22, 0, pink);
		}
		float tx = LX + CS + 10, tw = W - CS - 10;
		text_draw_clip(_("Reconocida"), tx, y0 + 2, tw, TS_SUB, pink);
		text_draw_clip(so.title, tx, y0 + 18, tw, TS_BODY, col_alpha(T.text, a));
		text_draw_clip(so.artist, tx, y0 + 37, tw, TS_SUB, col_alpha(T.text2, a));
		char al[128] = "";
		if (so.album[0] && so.year[0])
			snprintf(al, sizeof al, "%s · %s", so.album, so.year);
		else
			util_strlcpy(al, so.album[0] ? so.album : so.year, sizeof al);
		if (al[0])
			text_draw_clip(al, LX, y0 + CS + 12, W, TS_SUB, col_alpha(T.text3, a));
		draw_circle(LX + 6, 167 + oy + 6, 6, col_alpha(RGBA(52, 199, 89, 255), a));
		draw_icon(IC_CHECK, LX + 6, 167 + oy + 6, 8, col_alpha(0xFFFFFFFF, a));
		text_draw_clip(_("Guardada en Reconocidas"), LX + 17, 166 + oy, W - 17, TS_SUB, col_alpha(T.text2, a));
		return;
	}
	const char *t1 = st == SID_NONE ? _("No se encontró la canción") : _("No se pudo reconocer la canción");
	const char *t2 = st == SID_NONE ? _("Acércala al altavoz e inténtalo de nuevo.") : st == SID_NOMIC ? _("No se pudo usar el micrófono.") : _("Comprueba la conexión a internet.");
	sid_wave(LX + 14, 100 + oy, 24, 0, col_alpha(T.text3, a));
	text_draw_clip(t1, LX, 124 + oy, W, TS_SUB, col_alpha(T.text, a));
	text_draw_clip(t2, LX, 141 + oy, W, TS_SUB, col_alpha(T.text3, a));
}

// arriba, con el centro de control: lo de debajo difuminado y, encima, la hora y el tiempo de la zona (solo se mira)
static void cc_top(float vis)
{
	float e = ease_out_cubic(vis), a = e;
	gfx_blur_end(&CCP.bt, g_top, e);
	draw_rect(0, 0, TOP_W, SCR_H, col_alpha(T.bg, e * (CCP.bt.ok ? (T.dark ? 0.47f : 0.41f) : 0.94f)));
	float oy = g_a11y.reduce_motion ? 0 : -(1 - e) * 14;
	// arriba a la derecha: el Wi-Fi y la batería
	{
		bool chg = false;
		int pct = util_battery(&chg);
		char bp[16];
		snprintf(bp, sizeof bp, "%d %%", pct < 0 ? 0 : pct);
		float rx = TOP_W - 14;
		text_draw_right(bp, rx, 5 + oy, TS_HDR, col_alpha(T.text, a));
		rx -= text_width(bp, TS_HDR) + 6;
		if (a > 0.99f)
			draw_battery(rx - 22, 7 + oy, pct, chg);
		rx -= 22 + 10;
		if (a > 0.99f)
			draw_wifi(rx - 7, 17 + oy, V.ip ? osGetWifiStrength() : -1);
	}
	// la hora y la fecha; con el tiempo, cada uno a un lado de una raya fina, juntos en el centro
	WxInfo w;
	wx_get(&w);
	int sst = sid_state();
	bool song = CCP.sid_mine && sst != SID_IDLE; // (reconociendo una canción: eso, en lugar del tiempo)
	CCP.sid_a = approach(CCP.sid_a, song ? 1 : 0, 6);
	CCP.wx_a = approach(CCP.wx_a, w.ok && !song && CCP.sid_a < 0.05f ? 1 : 0, 6);
	float side = fmaxf(CCP.wx_a, CCP.sid_a);
	float wa = a * CCP.wx_a, sh = (1 - side); // (sin el tiempo, la hora se queda en el centro)
	char clk[8], day[64];
	util_fmt_now(clk, sizeof clk);
	util_fmt_today_long(day, sizeof day);
	const float RX = 356, LX = 46, TY = 71 + oy;
	float tw = round_digits_width(clk, 50), dw = text_width(day, TS_BODY);
	float rx = RX + sh * (TOP_W / 2 + fmaxf(tw, dw) / 2 - RX); // (de la derecha al centro)
	draw_round_digits(clk, rx, TY, 50, 1, col_alpha(T.text, a));
	text_draw_right(day, rx - 2, 148 + oy, TS_BODY, col_alpha(T.text2, a));
	if (side * a >= 0.01f)
		draw_rect(TOP_W / 2 - 0.3f, 70 + oy, 0.6f, 110, col_alpha(T.text3, a * side * 0.35f));
	if (CCP.sid_a >= 0.01f)
		cc_top_song(sst, LX, oy, a * CCP.sid_a);
	if (wa < 0.01f)
		return;
	draw_icon(IC_PIN, LX + 4, 66 + oy, 10, col_alpha(T.text2, wa));
	text_draw_clip(w.city, LX + 12, 60 + oy, TOP_W / 2 - LX - 22, TS_SUB, col_alpha(T.text2, wa));
	char tp[16];
	snprintf(tp, sizeof tp, "%d\xc2\xb0", (int)lroundf(w.temp));
	float pw = draw_round_digits(tp, LX, 79 + oy, 37, -1, col_alpha(T.text, wa));
	cc_wx_icon(w.kind, w.day, LX + pw + 20, 97 + oy, 22, wa);
	text_draw_clip(wx_name(w.code), LX, 148 + oy, TOP_W / 2 - LX - 14, TS_BODY, col_alpha(T.text2, wa));
	char mm[48];
	snprintf(mm, sizeof mm, _("Máx %d°  ·  Mín %d°"), (int)lroundf(w.tmax), (int)lroundf(w.tmin));
	text_draw_clip(mm, LX, 167 + oy, TOP_W / 2 - LX - 14, TS_SUB, col_alpha(T.text3, wa));
}

static void cc_draw(float vis)
{
	if (vis <= 0)
		return;
	float e = ease_out_cubic(vis), a = e;
	gfx_blur_end(&CCP.bb, g_bot, e);
	gfx_clip_off();
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.bg, e * (CCP.bb.ok ? (T.dark ? 0.43f : 0.37f) : 0.94f)));
	float oy = g_a11y.reduce_motion ? 0 : -(1 - e) * 36;
	if (!CCP.open && !CCP.pulling) // cerrándose: sin tocar nada
		memset(&CCP.t, 0, sizeof CCP.t), CCP.kd = CCP.kr = 0;
	if (CCP.open) {
		cc_nav();
		if ((CCP.kd & KEY_A) && cc_vis(CCP.sel))
			cc_do(CCP.sel), CCP.focus = true;
		if (CCP.t.down)
			CCP.focus = false;
	}
	const bool tap_ok = CCP.open;
	// arriba a la izquierda: los cuatro botones redondos, solo con su icono
	CcRect blk = {CC_M, CC_Y1 + oy, CC_BW, CC_H1};
	if (cc_vis(CC_SERVER) || cc_vis(CC_QR) || cc_vis(CC_FAST) || cc_vis(CC_SOUND))
		cc_glass(blk, 22, a, false);
	for (int i = CC_SERVER; i <= CC_SOUND; i++) {
		if (!cc_vis(i))
			continue;
		CcRect r = cc_rect(i);
		IconId ic = i == CC_SERVER ? (V.srv_off ? IC_WIFI_OFF : IC_WIFI) : i == CC_QR ? IC_QR : i == CC_FAST ? (CCP.n3ds ? IC_BOLT : IC_SPARK) : IC_SPEAKER;
		float cx = CC_M + CC_BW / 2 + (i == CC_SERVER || i == CC_FAST ? -34 : 34), cy = CC_Y1 + 27 + (i >= CC_FAST ? 46 : 0) + oy;
		bool on = cc_on(i), p = CCP.t.held && cc_in(&CCP.t, r);
		float k = p && !g_a11y.reduce_motion ? 0.9f : 1;
		draw_circle(cx, cy, 17 * k, on ? col_alpha(T.fill, a) : col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.15f : 0.09f)));
		draw_icon(ic, cx, cy, 15 * k, col_alpha(on ? T.on_fill : T.text, a));
		if (CCP.sel == i)
			cc_focus_ring((CcRect){cx - 19, cy - 19, 38, 38}, 19, a);
		if (tap_ok && cc_tap(r))
			CCP.sel = i, cc_do(i);
	}
	// arriba a la derecha: lo que suena
	if (cc_vis(CC_PLAYER)) {
		CcRect r = cc_rect(CC_PLAYER), d = r;
		d.y += oy;
		cc_player(d, a, tap_ok, r);
		if (CCP.sel == CC_PLAYER)
			cc_focus_ring(d, 22, a);
	}
	// reconocer canciones (y el tema)
	if (cc_vis(CC_SONG)) {
		CcRect r = cc_rect(CC_SONG), d = r;
		d.y += oy;
		int st = sid_state();
		bool on = st == SID_LISTEN;
		float cx = d.x + d.w / 2, cy = d.y + d.h / 2;
		if (on) {
			draw_rrect(d.x, d.y, d.w, d.h, 18, col_alpha(SID_ACC, a));
			if (!g_a11y.reduce_motion) // (unas ondas que salen del centro)
				for (int k = 0; k < 2; k++) {
					float ph = fmodf(util_ms() / 1400.0f + k * 0.5f, 1);
					draw_ring(cx, cy, 10 + ph * 22, 1.4f, col_alpha(0xFFFFFFFF, a * (1 - ph) * 0.55f));
				}
		} else
			cc_glass(d, 18, a, false);
		sid_wave(cx, cy, 24, on ? fmaxf(0.15f, sid_level()) : 0, col_alpha(on ? 0xFFFFFFFF : T.text, a));
		if (st == SID_DONE && CCP.sid_mine) { // reconocida: una marca verde en la esquina
			draw_circle(d.x + d.w - 9, d.y + 9, 7, col_alpha(RGBA(52, 199, 89, 255), a));
			draw_icon(IC_CHECK, d.x + d.w - 9, d.y + 9, 9, col_alpha(0xFFFFFFFF, a));
		}
		if (CCP.sel == CC_SONG)
			cc_focus_ring(d, 18, a);
		if (tap_ok && cc_tap(r))
			CCP.sel = CC_SONG, cc_do(CC_SONG);
	}
	if (cc_vis(CC_THEME)) {
		CcRect r = cc_rect(CC_THEME), d = r;
		d.y += oy;
		bool on = cc_on(CC_THEME);
		cc_glass(d, 18, a, on);
		if (on)
			cc_moon(d.x + d.w / 2, d.y + d.h / 2, 20, col_alpha(T.on_fill, a), col_alpha(T.fill, a));
		else
			cc_sun(d.x + d.w / 2, d.y + d.h / 2, 20, col_alpha(T.text, a));
		if (CCP.sel == CC_THEME)
			cc_focus_ring(d, 18, a);
		if (tap_ok && cc_tap(r))
			CCP.sel = CC_THEME, cc_do(CC_THEME);
	}
	// las descargas: cuántas van y pausar o seguir todas
	if (cc_vis(CC_DL)) {
		if (CCP.dl_rev != dl_rev()) {
			static DlItem it[DL_MAX];
			CCP.dl_rev = dl_rev();
			int n = dl_list(it, DL_MAX);
			CCP.dl_run = CCP.dl_paused = 0;
			for (int k = 0; k < n; k++)
				CCP.dl_run += it[k].st == DL_RUN || it[k].st == DL_QUEUED, CCP.dl_paused += it[k].st == DL_PAUSED;
		}
		CcRect r = cc_rect(CC_DL), d = r;
		d.y += oy;
		cc_glass(d, 18, a, false);
		float cy = d.y + d.h / 2;
		draw_circle(d.x + 23, cy, 14, CCP.dl_run ? col_alpha(T.fill, a) : col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.15f : 0.09f)));
		draw_icon(CCP.dl_run ? IC_DOWNLOAD : CCP.dl_paused ? IC_STOP : IC_CLOCK, d.x + 23, cy, 13, col_alpha(CCP.dl_run ? T.on_fill : T.text, a));
		char l1[48], l2[48];
		if (CCP.dl_run) {
			snprintf(l1, sizeof l1, _("%d descargando"), CCP.dl_run);
			util_strlcpy(l2, _("Toca para pausar"), sizeof l2);
		} else if (CCP.dl_paused) {
			snprintf(l1, sizeof l1, _("En pausa · %d"), CCP.dl_paused);
			util_strlcpy(l2, _("Toca para reanudar"), sizeof l2);
		} else {
			util_strlcpy(l1, _("Sin descargas"), sizeof l1);
			util_strlcpy(l2, _("Abrir Enlaces"), sizeof l2);
		}
		text_draw_clip(l1, d.x + 44, cy - text_lineh(TS_SUB) - 1, d.w - 50, TS_SUB, col_alpha(T.text, a));
		text_draw_clip(l2, d.x + 44, cy + 1, d.w - 50, TS_SUB, col_alpha(T.text2, a));
		if (CCP.sel == CC_DL)
			cc_focus_ring(d, 18, a);
		if (tap_ok && cc_tap(r))
			CCP.sel = CC_DL, cc_do(CC_DL);
	}
	// abajo, el brillo y el almacenamiento: su icono y su nombre arriba, y una barra fina en el mismo sitio
	if (cc_vis(CC_BRIGHT)) {
		CcRect r = cc_rect(CC_BRIGHT), d = r;
		d.y += oy;
		int lv = lcd_level();
		static float shown;
		shown = g_a11y.reduce_motion ? lv : approach(shown ? shown : lv, lv, 18);
		cc_glass(d, 18, a, false);
		cc_sun(d.x + 21, d.y + 16, 16, col_alpha(T.text2, a));
		text_draw(_("Brillo"), d.x + 33, d.y + 9, TS_SUB, col_alpha(T.text, a));
		float f = (shown - 1) / 4.0f, bw = d.w - 28, by = d.y + d.h - 15;
		draw_rrect(d.x + 14, by, bw, 5, 2.5f, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.2f : 0.12f)));
		draw_rrect(d.x + 14, by, fmaxf(5, bw * (0.1f + f * 0.9f)), 5, 2.5f, col_alpha(T.fill, a));
		if (CCP.sel == CC_BRIGHT)
			cc_focus_ring(d, 18, a);
		// arrastrando (o tocando) a lo ancho de la pieza
		if (tap_ok && CCP.t.held && CCP.t.sx >= r.x && CCP.t.sx < r.x + r.w && CCP.t.sy >= r.y && CCP.t.sy < r.y + r.h) {
			CCP.sel = CC_BRIGHT;
			float k = clampf((CCP.t.x - (r.x + 14)) / bw, 0, 1);
			int nl = 1 + (int)lroundf(k * 4);
			if (nl != lv)
				lcd_set_level(nl), sfx_play(SFX_MOVE);
		}
	}
	{
		u64 now = util_ms();
		if (CCP.open && now - CCP.sd_at > 3000)
			fsx_space(&CCP.sd_free, &CCP.sd_tot), CCP.sd_at = now;
		CcRect r = cc_rect(CC_SD), d = r;
		d.y += oy;
		cc_glass(d, 18, a, false);
		cc_sdcard(d.x + 21, d.y + 16, 16, col_alpha(T.text2, a));
		text_draw_clip(_("Almacenamiento"), d.x + 33, d.y + 9, d.w - 33 - 12, TS_SUB, col_alpha(T.text, a));
		float f = CCP.sd_tot ? 1 - (float)((double)CCP.sd_free / CCP.sd_tot) : 0, bw = d.w - 28, by = d.y + d.h - 15;
		draw_rrect(d.x + 14, by, bw, 5, 2.5f, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.2f : 0.12f)));
		if (f > 0)
			draw_rrect(d.x + 14, by, fmaxf(5, bw * f), 5, 2.5f, col_alpha(f > 0.9f ? T.warn : T.fill, a));
		if (CCP.sel == CC_SD)
			cc_focus_ring(d, 18, a);
		if (tap_ok && cc_tap(r)) // (el detalle, en Archivos)
			CCP.sel = CC_SD, cc_do(CC_SD);
	}
	// el asa: desliza hacia arriba (o B) para cerrar
	draw_rrect(BOT_W / 2 - 18, SCR_H - 7 + oy * 0.2f, 36, 4, 2, col_alpha(T.text2, a));
}


// ------------------------------------------------------------ Notificaciones (como en iOS)
// Lo que pasa mientras se hace otra cosa (una descarga que acaba, una versión nueva, algo recibido…) baja arriba como
// una tira, se queda unos segundos y se encoge hacia la campanita de la cabecera, que cuenta las que no se han visto.
// Se guardan en un panel que se baja desde la esquina de arriba a la izquierda de la pantalla táctil (o con L y abajo),
// como el centro de control por la derecha; arriba, mientras, la hora y el tiempo. Se guardan en la SD.

#define NT_MAX 40
#define NT_FILE APP_DIR "/notificaciones.dat"
#define NB_IN 0.4f   // la tira baja
#define NB_HOLD 4.4f // y se queda hasta aquí
#define NB_OUT 0.45f // luego se encoge hacia la campanita

typedef struct {
	u32 id;
	s8 src, ic; // NA_*; ic: un icono propio en una ficha (-1: el de la app)
	bool seen;
	u64 at; // segundos (util_unix_now)
	char title[64], body[128];
	float k, sx; // en el panel: cuánto se ve (al borrarse se va a 0) y lo deslizado a la izquierda
	bool gone;
	float gone_at; // (Borrar todo: unas detrás de otras)
} Ntf;

static struct {
	Ntf n[NT_MAX];
	int cnt;
	u32 next;
	int unseen;
	bool dirty, loaded;
	float dirty_t, pop;
	struct {
		Ntf n;
		float t;
		bool on;
	} nb[2]; // la tira de delante y la de detrás (si llega otra mientras se ve una)
} NT;

static struct {
	bool open, pulling, focus;
	float anim, pull, ot, scroll, s0;
	int sel, exp_src, mode, hit; // mode: 0 nada, 1 desplazando, 2 deslizando una tarjeta
	u32 kd, kr;
	Touch t;
} NTP = {.exp_src = -1, .hit = -1};

enum { NR_MUSIC, NR_CAP, NR_LESS, NR_CARD, NR_STACK };
typedef struct {
	u8 kind;
	s8 src;
	int ni, more; // NR_CARD / NR_STACK: la notificación (la más nueva del montón) y cuántas más hay
	const char *cap;
	float y, h;
} NRow;
#define NR_MAX (NT_MAX * 2 + 8)
static NRow NR[NR_MAX];
static int NRn;

static const char *nt_app_name(int src)
{
	switch (src) {
	case NA_DL: return _("Descargas");
	case NA_TITLES: return ap_name(AP_TITLES);
	case NA_UPD: return "i3DS";
	case NA_SHARE: return _("Compartir");
	case NA_CLOUD: return _("Nube");
	case NA_MUSIC: return _("Música");
	default: return _("Sistema");
	}
}
static int nt_app(int src)
{
	switch (src) {
	case NA_DL: return AP_DL;
	case NA_TITLES: return AP_TITLES;
	case NA_SHARE: return AP_SHARE;
	case NA_CLOUD: return AP_CLOUD;
	case NA_MUSIC: return AP_MUSIC;
	default: return AP_SETTINGS;
	}
}

static bool nt_is_open(void)
{
	return NTP.open || NTP.anim >= 0.01f;
}

static void nt_save(void)
{
	NT.dirty = false;
	FILE *f = fopen(NT_FILE, "wb");
	if (!f)
		return;
	u32 hd[2] = {0x3146544E, 0}; // «NTF1»
	for (int i = 0; i < NT.cnt; i++)
		hd[1] += !NT.n[i].gone;
	fwrite(hd, sizeof hd, 1, f);
	for (int i = 0; i < NT.cnt; i++) {
		if (NT.n[i].gone)
			continue;
		Ntf c = NT.n[i];
		c.k = 1, c.sx = 0;
		fwrite(&c, sizeof c, 1, f);
	}
	fclose(f);
}
static void nt_load(void)
{
	NT.loaded = true;
	FILE *f = fopen(NT_FILE, "rb");
	if (!f)
		return;
	u32 hd[2];
	if (fread(hd, sizeof hd, 1, f) == 1 && hd[0] == 0x3146544E)
		for (u32 i = 0; i < hd[1] && NT.cnt < NT_MAX; i++) {
			Ntf c;
			if (fread(&c, sizeof c, 1, f) != 1)
				break;
			c.title[sizeof c.title - 1] = c.body[sizeof c.body - 1] = 0;
			c.k = 1, c.sx = 0, c.gone = false;
			NT.n[NT.cnt++] = c;
			NT.next = c.id > NT.next ? c.id : NT.next;
			NT.unseen += !c.seen;
		}
	fclose(f);
}
static void nt_touch_file(void)
{
	NT.dirty = true;
	NT.dirty_t = g_time;
}

static void nt_remove(int i)
{
	if (i < 0 || i >= NT.cnt)
		return;
	NT.unseen -= !NT.n[i].seen;
	memmove(&NT.n[i], &NT.n[i + 1], (NT.cnt - i - 1) * sizeof NT.n[0]);
	NT.cnt--;
	nt_touch_file();
}

// la tira llegó a la campanita (o se quitó): ya cuenta en la cabecera
static void nb_land(int s)
{
	if (!NT.nb[s].on)
		return;
	NT.nb[s].on = false;
	NT.pop = 1;
}

static void nb_push(const Ntf *n)
{
	if (NT.nb[0].on && NT.nb[0].t < NB_HOLD) { // se ve otra: esa pasa detrás
		nb_land(1);
		NT.nb[1] = NT.nb[0];
	} else
		nb_land(0);
	NT.nb[0].n = *n, NT.nb[0].t = 0, NT.nb[0].on = true;
}

// un aviso nuevo: se guarda y, si el panel no está abierto, baja como una tira
static void nt_post(int src, int ic, const char *title, const char *body)
{
	if (!NT.loaded)
		nt_load();
	if (src == NA_UPD) // (la misma versión nueva no se avisa dos veces, aunque se abra la app otra vez)
		for (int i = 0; i < NT.cnt; i++)
			if (NT.n[i].src == NA_UPD && !strcmp(NT.n[i].title, title))
				return;
	if (NT.cnt == NT_MAX)
		nt_remove(0);
	news_feed_add(src, title, body); // (también a la campanita de la web)
	Ntf *n = &NT.n[NT.cnt++];
	memset(n, 0, sizeof *n);
	n->id = ++NT.next, n->src = src, n->ic = ic, n->at = util_unix_now(), n->k = 1;
	util_strlcpy(n->title, title, sizeof n->title);
	util_strlcpy(n->body, body ? body : "", sizeof n->body);
	if (NTP.open)
		n->seen = true;
	else {
		NT.unseen++;
		nb_push(n);
	}
	nt_touch_file();
}

// lo que la cabecera enseña: las no vistas, menos las que aún bajan como tira
static int nt_hdr_count(float *pop)
{
	*pop = NT.pop;
	int c = NT.unseen - NT.nb[0].on - NT.nb[1].on;
	return c < 0 ? 0 : c;
}

static void nt_ago(u64 at, char *out, size_t n)
{
	u64 now = util_unix_now();
	u64 d = now > at ? now - at : 0;
	if (d < 60)
		util_strlcpy(out, _("ahora"), n);
	else if (d < 3600)
		snprintf(out, n, _("%d min"), (int)(d / 60));
	else if (d < 86400 && at / 86400 == now / 86400)
		snprintf(out, n, _("%d h"), (int)(d / 3600));
	else
		util_fmt_when(out, n, at);
}

// el icono de la app: su ficha del inicio (o el logo, o un símbolo en una ficha gris)
static void nt_icon(const Ntf *n, float x, float y, float s, float a)
{
	if (n->src == NA_UPD)
		draw_mark(x + s / 2, y + s / 2, s, a);
	else if (n->ic >= 0) {
		draw_rrect(x, y, s, s, s * 0.3f, col_alpha(T.dark ? col_hex(0x3A3A3C) : 0xFFFFFFFF, a));
		if (!T.dark)
			draw_rrect_outline(x, y, s, s, s * 0.3f, 0.8f, col_alpha(RGBA(0, 0, 0, 26), a));
		draw_icon((IconId)n->ic, x + s / 2, y + s / 2, s * 0.56f, col_alpha(T.text, a));
	} else
		ap_icon_body(V.icon_style, nt_app(n->src), x, y, s, a);
}

// el cristal: arriba, casi macizo (no hay difuminado); en el panel, translúcido sobre lo difuminado
static float g_nt_ca = 1; // (lo de dentro de la tarjeta, mientras la isla se abre)
static void nt_glass(float x, float y, float w, float h, float r, float a, bool top)
{
	if (r > h / 2)
		r = h / 2;
	if (top) {
		draw_shadow(x, y + 3, w, h, r, col_alpha(T.shadow, a));
		draw_rrect(x, y, w, h, r, col_alpha(T.dark ? RGBA(44, 44, 48, 255) : RGBA(250, 250, 252, 255), a * 0.97f));
	} else
		draw_rrect(x, y, w, h, r, col_alpha(T.dark ? RGBA(62, 62, 66, 255) : 0xFFFFFFFF, a * (T.dark ? 0.84f : 0.88f)));
	draw_rrect_outline(x, y, w, h, r, 0.8f, col_alpha(0xFFFFFFFF, a * (T.dark ? 0.16f : 0.86f)));
}

// una tarjeta: el icono, la app y cuándo arriba, el título y una línea (s: a escala, para la tira que se encoge)
static void nt_card(const Ntf *n, float x, float y, float w, float h, float s, float a, bool top, int more, bool sel)
{
	nt_glass(x, y, w, h, 16 * s, a, top);
	float ta = a * g_nt_ca * clampf((s - 0.45f) / 0.3f, 0, 1); // (muy pequeña, solo el cristal)
	if (ta < 0.01f)
		return;
	float ic = 30 * s, ix = x + 10 * s;
	nt_icon(n, ix, y + (h - ic) / 2, ic, ta);
	float tx = ix + ic + 10 * s, tw = x + w - 12 * s - tx;
	char cap[48], when[32];
	util_strlcpy(cap, nt_app_name(n->src), sizeof cap);
	if (n->src != NA_UPD)
		f_upper(cap);
	if (top)
		util_strlcpy(when, _("ahora"), sizeof when);
	else
		nt_ago(n->at, when, sizeof when);
	float ww = text_width(when, TS_SUB * s);
	text_draw_clip(cap, tx, y + 6 * s, tw - ww - 8 * s, TS_CAPS * s, col_alpha(T.text3, ta));
	text_draw_right(when, x + w - 12 * s, y + 5 * s, TS_SUB * s, col_alpha(T.text3, ta));
	text_draw_clip(n->title, tx, y + 17 * s, tw, TS_BODY * s, col_alpha(T.text, ta));
	float bw = tw;
	if (more) {
		char m[24];
		snprintf(m, sizeof m, _("%d más"), more);
		float mw = text_width(m, TS_SUB);
		text_draw_right(m, x + w - 12, y + h - 16, TS_SUB, col_alpha(T.text3, ta));
		bw -= mw + 8;
	}
	if (n->body[0])
		text_draw_clip(n->body, tx, y + 33 * s, bw, TS_SUB * s, col_alpha(T.text2, ta));
	if (sel)
		draw_rrect_outline(x - 2, y - 2, w + 4, h + 4, 18, 2, col_alpha(T.text, a));
}

// ---- arriba: las tiras

static void nb_draw_one(int s, float t, float a0, bool behind)
{
	const Ntf *n = &NT.nb[s].n;
	const float W = TOP_W - 24, H = 52;
	bool hdr = g_bell_t == g_time && g_bell_x > 0; // (en las pantallas sin cabecera: se va hacia arriba)
	float x = 12, y = 6, sc = 1, a = a0;
	if (g_a11y.reduce_motion) {
		a *= fminf(clampf(t / 0.2f, 0, 1), clampf((NB_HOLD + NB_OUT - t) / 0.3f, 0, 1));
	} else if (t < NB_IN && !behind) {
		// como la isla de iOS: una pastilla arriba en el centro que se ensancha hasta ser la tarjeta
		float p = t / NB_IN, e = ease_out_back(clampf((p - 0.12f) / 0.88f, 0, 1));
		float w = 84 + (W - 84) * e, h = 22 + (H - 22) * e;
		x = TOP_W / 2 - w / 2, y = 6;
		a *= fminf(1, p * 4);
		g_nt_ca = clampf((e - 0.55f) / 0.4f, 0, 1);
		gfx_clip(x, y, w, h);
		nt_card(n, x, y, w, h, 1, a, true, 0, false);
		gfx_clip_off();
		g_nt_ca = 1;
		return;
	} else if (t < NB_IN) {
		float p = t / NB_IN;
		y = 6;
		a *= clampf((p - 0.6f) / 0.4f, 0, 1);
	} else if (t > NB_HOLD) {
		float e = clampf((t - NB_HOLD) / NB_OUT, 0, 1);
		e *= e;
		if (hdr) {
			sc = 1 - 0.85f * e;
			float cx = TOP_W / 2 + (g_bell_x - TOP_W / 2) * e, cy = 32 + (11 - 32) * e;
			x = cx - W * sc / 2, y = cy - H * sc / 2;
			a *= 1 - 0.9f * e;
		} else
			y = 6 - 66 * e, a *= 1 - e;
	}
	if (behind) { // la de detrás: más estrecha y un poco más abajo, solo el cristal
		nt_glass(x + 12 * sc, y + 10 * sc, (W - 24) * sc, H * sc, 16 * sc, a * 0.9f, true);
		return;
	}
	nt_card(n, x, y, W * sc, H * sc, sc, a, true, 0, false);
}

static void nt_draw_top(void)
{
	NT.pop = approach(NT.pop, 0, 5);
	if (!NT.nb[0].on)
		return;
	NT.nb[0].t += g_dt;
	float t = NT.nb[0].t;
	if (t >= NB_HOLD + NB_OUT) {
		nb_land(1), nb_land(0);
		return;
	}
	if (NT.nb[1].on)
		nb_draw_one(1, t, 1, true);
	nb_draw_one(0, t, 1, false);
}

// ---- abajo: el panel
static bool nt_can_open(void)
{
	return cc_can_open() && !CCP.open && CCP.anim < 0.01f;
}

static void nt_show(bool on)
{
	if (on == NTP.open)
		return;
	NTP.open = on;
	NTP.pulling = false;
	if (on) {
		for (int i = 0; i < NT.cnt; i++)
			NT.n[i].seen = true;
		if (NT.unseen)
			NT.unseen = 0, nt_touch_file();
		NT.nb[0].on = NT.nb[1].on = false;
		NTP.ot = 0, NTP.scroll = 0, NTP.sel = -1, NTP.exp_src = -1, NTP.mode = 0;
		wx_want();
	}
	sfx_play(on ? SFX_LIFT : SFX_BACK);
}

// cada vuelta: abrirlo (desde arriba a la izquierda, o L y abajo) y, abierto, quedarse con la entrada
static void nt_input(void)
{
	if (!NT.loaded)
		nt_load();
	if (!NTP.open && !nt_can_open()) {
		NTP.pulling = false;
		return;
	}
	bool ld = (g_kheld & KEY_L) && (g_kdown & KEY_DOWN);
	if (!NTP.open) {
		if (ld) {
			nt_show(true);
			NTP.focus = true;
			g_kdown = g_kheld = g_krepeat = 0;
			return;
		}
		if (g_touch.held && g_touch.sy <= 18 && g_touch.sx <= 120 && g_touch.y - g_touch.sy >= 10)
			NTP.pulling = true;
		if (!NTP.pulling)
			return;
		NTP.pull = clampf((g_touch.y - g_touch.sy) / 140.0f, 0, 1);
		if (g_touch.up || !g_touch.held) {
			NTP.pulling = false;
			if (NTP.pull > 0.3f)
				nt_show(true), NTP.focus = false;
		}
		memset(&g_touch, 0, sizeof g_touch);
		return;
	}
	NTP.kd = g_kdown, NTP.kr = g_krepeat, NTP.t = g_touch;
	g_kdown = g_kheld = g_krepeat = 0;
	memset(&g_touch, 0, sizeof g_touch);
	if (!cc_can_open() || (NTP.kd & (KEY_B | KEY_START | KEY_SELECT)) || ld)
		nt_show(false);
	else
		wx_want();
}

static float nt_step(void)
{
	float target = NTP.pulling ? NTP.pull : NTP.open ? 1 : 0;
	NTP.anim = NTP.pulling ? NTP.pull : approach(NTP.anim, target, g_a11y.reduce_motion ? 40 : 14);
	if (NTP.open)
		NTP.ot += g_dt;
	return NTP.anim >= 0.01f ? NTP.anim : 0;
}

// la memoria del difuminado (la usan el centro de control y el panel de notificaciones), solo mientras alguno se ve.
// Se pide y se suelta antes de empezar el fotograma: citro3d no deja borrar una textura de dibujo a mitad de uno
static void blur_mem(void)
{
	bool want = CCP.open || CCP.pulling || CCP.anim >= 0.01f || NTP.open || NTP.pulling || NTP.anim >= 0.01f;
	if (want && !CCP.blur_fail) {
		if (!gfx_blur_init(&CCP.bt) || !gfx_blur_init(&CCP.bb))
			gfx_blur_free(&CCP.bt), gfx_blur_free(&CCP.bb), CCP.blur_fail = true;
	} else if (!want) {
		if (CCP.bt.ok || CCP.bb.ok)
			gfx_blur_free(&CCP.bt), gfx_blur_free(&CCP.bb);
		CCP.blur_fail = false;
	}
}

static bool nt_today(u64 at)
{
	return at / 86400 == util_unix_now() / 86400;
}

// las filas del panel: lo que suena, y por día (hoy y antes) las notificaciones juntas por app, la más nueva delante
static void nt_rows(void)
{
	NRn = 0;
	float y = 0;
#define NR_ADD(k, s, i, m, c, hh) (NR[NRn] = (NRow){k, s, i, m, c, y, hh}, y += hh, NRn++)
	if (mu_on())
		NR_ADD(NR_MUSIC, -1, -1, 0, NULL, 56);
	for (int sec = 0; sec < 2; sec++) {
		bool any = false, done[NA_N] = {0};
		for (int i = NT.cnt - 1; i >= 0; i--) {
			const Ntf *n = &NT.n[i];
			if (nt_today(n->at) != (sec == 0) || done[n->src])
				continue;
			done[n->src] = true;
			if (!any) {
				any = true;
				NR_ADD(NR_CAP, -1, -1, 0, sec == 0 ? _("Hoy") : _("Antes"), 18);
			}
			int members[NT_MAX], m = 0;
			for (int j = i; j >= 0; j--)
				if (NT.n[j].src == n->src && nt_today(NT.n[j].at) == (sec == 0))
					members[m++] = j;
			float k0 = NT.n[members[0]].k;
			if (NTP.exp_src == n->src && m > 1) {
				NR_ADD(NR_LESS, n->src, -1, 0, nt_app_name(n->src), 26);
				for (int q = 0; q < m; q++)
					NR_ADD(NR_CARD, n->src, members[q], 0, NULL, 58 * NT.n[members[q]].k);
			} else if (m > 1) {
				int p = m - 1 > 2 ? 2 : m - 1;
				NR_ADD(NR_STACK, n->src, members[0], m - 1, NULL, (50 + 5 * p + 4 + 8) * k0);
			} else
				NR_ADD(NR_CARD, n->src, members[0], 0, NULL, 58 * k0);
		}
	}
#undef NR_ADD
}

static bool nr_sel_ok(int i)
{
	return i >= 0 && i < NRn && NR[i].kind != NR_CAP;
}

// borrar una tarjeta (o todo su montón)
static void nt_kill_row(int r)
{
	if (r < 0 || r >= NRn)
		return;
	if (NR[r].kind == NR_CARD)
		NT.n[NR[r].ni].gone = true, NT.n[NR[r].ni].gone_at = g_time;
	else if (NR[r].kind == NR_STACK) {
		bool today = nt_today(NT.n[NR[r].ni].at);
		for (int i = 0; i < NT.cnt; i++)
			if (NT.n[i].src == NR[r].src && nt_today(NT.n[i].at) == today)
				NT.n[i].gone = true, NT.n[i].gone_at = g_time;
	}
	sfx_play(SFX_BACK);
}

static void nt_clear_all(void)
{
	for (int i = 0, k = 0; i < NT.cnt; i++)
		if (!NT.n[i].gone)
			NT.n[i].gone = true, NT.n[i].gone_at = g_time + (g_a11y.reduce_motion ? 0 : 0.04f * k++);
	NTP.exp_src = -1;
	sfx_play(SFX_BACK);
}

// tocar una notificación: se va a donde pasó (y se quita)
static void nt_open_item(int i)
{
	Ntf n = NT.n[i];
	nt_remove(i);
	nt_show(false);
	switch (n.src) {
	case NA_UPD:
		hm_launch(AP_SETTINGS);
		set_open(PAGE_UPDATE, 0);
		break;
	case NA_SHARE: sh_open_in_files(SHARE_RECV_DIR); break;
	case NA_SYS:
		if (n.ic == IC_ARCHIVE)
			hm_launch(AP_FILES);
		break;
	default: hm_launch(nt_app(n.src)); break;
	}
}

static void nt_activate(int r)
{
	if (!nr_sel_ok(r))
		return;
	switch (NR[r].kind) {
	case NR_MUSIC: music_toggle(); break;
	case NR_LESS: NTP.exp_src = -1, sfx_play(SFX_BACK); break;
	case NR_STACK: NTP.exp_src = NR[r].src, sfx_play(SFX_OK); break;
	default: nt_open_item(NR[r].ni); break;
	}
}

#define NT_Y0 40.0f
static int nt_row_at(float y)
{
	for (int i = 0; i < NRn; i++)
		if (y >= NT_Y0 - NTP.scroll + NR[i].y && y < NT_Y0 - NTP.scroll + NR[i].y + NR[i].h)
			return i;
	return -1;
}

static void nt_music(float y, float a, bool tap_ok)
{
	nt_glass(12, y, 296, 46, 16, a, false);
	mu_sync_cover();
	if (MU.cover.ok)
		draw_texture_round(&MU.cover, 22, y + 7, 32, 32, 7, a);
	else {
		draw_rrect(22, y + 7, 32, 32, 7, col_alpha(T.surface2, a));
		cc_note(38, y + 23, col_alpha(MU_ACC, a));
	}
	char cap[32];
	util_strlcpy(cap, _("Ahora suena"), sizeof cap);
	f_upper(cap);
	text_draw_clip(cap, 64, y + 7, 180, TS_CAPS, col_alpha(T.text3, a));
	const char *ti = MU.s.title[0] ? MU.s.title : MU.s.name;
	text_draw_clip(ti, 64, y + 17, 176, TS_BODY, col_alpha(T.text, a));
	float tw = text_width(ti, TS_BODY);
	if (MU.s.artist[0] && tw < 150)
		text_draw_clip(MU.s.artist, 64 + tw + 8, y + 19, 176 - tw - 8, TS_SUB, col_alpha(T.text2, a));
	float f = MU.s.dur_ms ? clampf((float)mu_pos() / MU.s.dur_ms, 0, 1) : 0;
	draw_rrect(64, y + 37, 176, 3, 1.5f, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.2f : 0.12f)));
	if (f > 0)
		draw_rrect(64, y + 37, fmaxf(3, 176 * f), 3, 1.5f, col_alpha(MU_ACC, a));
	mu_icon(262, y + 23, 16, MU.s.st == MU_PLAY, col_alpha(T.text, a));
	cc_skip(290, y + 23, 0.8f, true, col_alpha(T.text, a));
	const Touch *t = &NTP.t;
	if (!tap_ok || !t->up || t->drag || t->sy < y || t->sy >= y + 46)
		return;
	if (t->sx >= 248 && t->sx < 276)
		music_toggle();
	else if (t->sx >= 276)
		music_next();
	else {
		nt_show(false);
		if (U.app != AP_MUSIC || hm_is_open())
			hm_launch(AP_MUSIC);
	}
}

// una píldora de cristal con su texto; true si se toca
static bool nt_pill(float rx, float y, float h, const char *lab, float a, bool tap_ok)
{
	float w = text_width(lab, TS_SUB) + 22, x = rx - w;
	nt_glass(x, y, w, h, h / 2, a, false);
	text_draw_center_clip(lab, x + w / 2, y + (h - text_lineh(TS_SUB)) / 2, w - 8, TS_SUB, col_alpha(T.text, a));
	const Touch *t = &NTP.t;
	return tap_ok && t->up && !t->drag && t->sx >= x - 4 && t->sx < x + w + 4 && t->sy >= y - 4 && t->sy < y + h + 4;
}

static void nt_draw(float vis)
{
	// lo que se borró: se desliza y se cierra su hueco; ya del todo, fuera
	for (int i = NT.cnt - 1; i >= 0; i--) {
		Ntf *n = &NT.n[i];
		if (n->gone && g_time >= n->gone_at) {
			n->sx = approach(n->sx, -(float)BOT_W, g_a11y.reduce_motion ? 40 : 12);
			if (n->sx < -BOT_W * 0.6f || g_a11y.reduce_motion)
				n->k = approach(n->k, 0, g_a11y.reduce_motion ? 40 : 16);
			if (n->k < 0.02f)
				nt_remove(i);
		} else if (!(NTP.mode == 2 && NTP.hit >= 0 && NTP.hit < NRn && NR[NTP.hit].ni == i))
			n->sx = approach(n->sx, 0, 18);
	}
	if (NT.dirty && g_time - NT.dirty_t > 2 && !xfer_active())
		nt_save();
	if (vis <= 0) {
		NTP.mode = 0;
		return;
	}
	float e = ease_out_cubic(vis), a = e;
	gfx_blur_end(&CCP.bb, g_bot, e);
	gfx_clip_off();
	draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.bg, e * (CCP.bb.ok ? (T.dark ? 0.5f : 0.45f) : 0.94f)));
	float oy = g_a11y.reduce_motion ? 0 : -(1 - e) * 36;
	if (!NTP.open && !NTP.pulling)
		memset(&NTP.t, 0, sizeof NTP.t), NTP.kd = NTP.kr = 0;
	const bool tap_ok = NTP.open;
	nt_rows();
	float total = NRn ? NR[NRn - 1].y + NR[NRn - 1].h : 0, maxs = fmaxf(0, total - (SCR_H - NT_Y0) + 12);
	// la cruceta: de fila en fila (las etiquetas no), A abre, X borra, Y borra todo
	if (NTP.open) {
		int dy = (NTP.kr & KEY_DOWN) ? 1 : (NTP.kr & KEY_UP) ? -1 : 0;
		if (dy) {
			NTP.focus = true;
			int s = NTP.sel;
			if (!nr_sel_ok(s))
				s = dy > 0 ? -1 : NRn;
			for (int q = s + dy; q >= 0 && q < NRn; q += dy)
				if (nr_sel_ok(q)) {
					NTP.sel = q, sfx_play(SFX_MOVE);
					break;
				}
		}
		if (NTP.focus && !nr_sel_ok(NTP.sel))
			for (int q = 0; q < NRn; q++)
				if (nr_sel_ok(q)) {
					NTP.sel = q;
					break;
				}
		if ((NTP.kd & KEY_A) && nr_sel_ok(NTP.sel))
			nt_activate(NTP.sel);
		else if ((NTP.kd & KEY_X) && nr_sel_ok(NTP.sel) && (NR[NTP.sel].kind == NR_CARD || NR[NTP.sel].kind == NR_STACK))
			nt_kill_row(NTP.sel);
		else if ((NTP.kd & KEY_Y) && NT.cnt)
			nt_clear_all();
		if (dy && nr_sel_ok(NTP.sel)) { // que se vea la elegida
			float ry = NR[NTP.sel].y, rh = NR[NTP.sel].h;
			if (ry < NTP.scroll + 4)
				NTP.scroll = fmaxf(0, ry - 4);
			else if (ry + rh > NTP.scroll + SCR_H - NT_Y0 - 14)
				NTP.scroll = ry + rh - (SCR_H - NT_Y0 - 14);
		}
		if (NTP.t.down)
			NTP.focus = false;
	}
	// el dedo: arriba y abajo desplaza, a la izquierda sobre una tarjeta la borra, un toque la abre
	const Touch *t = &NTP.t;
	if (tap_ok) {
		if (t->down)
			NTP.mode = 0, NTP.s0 = NTP.scroll, NTP.hit = t->sy >= NT_Y0 ? nt_row_at(t->sy) : -1;
		if (t->held && t->drag && NTP.mode == 0) {
			int dx = t->x - t->sx, dyy = t->y - t->sy;
			bool card = NTP.hit >= 0 && (NR[NTP.hit].kind == NR_CARD || NR[NTP.hit].kind == NR_STACK);
			NTP.mode = card && dx < 0 && abs(dx) > abs(dyy) ? 2 : 1;
		}
		if (t->held && NTP.mode == 1)
			NTP.scroll = clampf(NTP.s0 - (t->y - t->sy), 0, maxs);
		if (t->held && NTP.mode == 2 && NTP.hit < NRn) {
			float d = fminf(0, (float)(t->x - t->sx));
			NT.n[NR[NTP.hit].ni].sx = d;
			if (NR[NTP.hit].kind == NR_STACK) // (el montón entero)
				for (int i = 0; i < NT.cnt; i++)
					if (NT.n[i].src == NR[NTP.hit].src && nt_today(NT.n[i].at) == nt_today(NT.n[NR[NTP.hit].ni].at))
						NT.n[i].sx = d;
		}
		if (t->up) {
			if (NTP.mode == 2 && NTP.hit >= 0 && NTP.hit < NRn && t->x - t->sx < -90)
				nt_kill_row(NTP.hit);
			else if (NTP.mode == 1 && t->sy - t->y > 30 && (t->sy >= SCR_H - 22 || maxs < 1 || NTP.s0 >= maxs - 1))
				nt_show(false); // hacia arriba desde la raya de abajo (o sin nada más que ver): se cierra
			NTP.mode = 0;
		}
	}
	nt_rows(); // (lo de arriba puede haber quitado alguna)
	total = NRn ? NR[NRn - 1].y + NR[NRn - 1].h : 0, maxs = fmaxf(0, total - (SCR_H - NT_Y0) + 12);
	NTP.scroll = clampf(NTP.scroll, 0, maxs);
	// la cabecera: el título y «Borrar todo»
	text_draw(_("Notificaciones"), 14, 9 + oy, TS_TITLE, col_alpha(T.text, a));
	if (NT.cnt) {
		char lab[48];
		snprintf(lab, sizeof lab, NTP.focus && U.buttons ? "%s %s" : "%s%s", NTP.focus && U.buttons ? GLYPH_Y : "", _("Borrar todo"));
		if (nt_pill(BOT_W - 14, 8 + oy, 24, lab, a, tap_ok))
			nt_clear_all();
	}
	// las filas
	gfx_clip(0, NT_Y0 - 2, BOT_W, SCR_H - NT_Y0 + 2);
	int vi = 0;
	for (int i = 0; i < NRn; i++) {
		NRow *r = &NR[i];
		float y = NT_Y0 - NTP.scroll + r->y + oy;
		if (y > SCR_H || y + r->h < NT_Y0 - 60)
			continue;
		// al abrir, unas detrás de otras: se aclaran y suben un poco
		float st = g_a11y.reduce_motion ? 1 : ease_out_cubic(clampf((NTP.ot - vi++ * 0.04f) / 0.25f, 0, 1));
		float ra = a * (NTP.open ? st : 1);
		y += (1 - (NTP.open ? st : 1)) * 10;
		bool sel = NTP.focus && U.buttons && NTP.sel == i;
		switch (r->kind) {
		case NR_MUSIC:
			nt_music(y, ra, tap_ok && NTP.mode == 0);
			if (sel)
				draw_rrect_outline(10, y - 2, 300, 50, 18, 2, col_alpha(T.text, ra));
			break;
		case NR_CAP: {
			char c[32];
			util_strlcpy(c, r->cap, sizeof c);
			f_upper(c);
			text_draw(c, 20, y + 2, TS_CAPS, col_alpha(T.text2, ra));
			break;
		}
		case NR_LESS: {
			char c[48];
			util_strlcpy(c, r->cap, sizeof c);
			if (r->src != NA_UPD)
				f_upper(c);
			text_draw(c, 20, y + 7, TS_CAPS, col_alpha(T.text2, ra));
			if (nt_pill(BOT_W - 14, y + 2, 20, _("Mostrar menos"), ra, tap_ok && NTP.mode == 0))
				NTP.exp_src = -1, sfx_play(SFX_BACK);
			if (sel)
				draw_rrect_outline(BOT_W - 14 - text_width(_("Mostrar menos"), TS_SUB) - 24, y, text_width(_("Mostrar menos"), TS_SUB) + 26, 24, 12, 2, col_alpha(T.text, ra));
			break;
		}
		default: {
			Ntf *n = &NT.n[r->ni];
			float k = n->k, ca = ra * fminf(1, k * 1.5f);
			if (k < 0.05f)
				break;
			const float x = 12, w = BOT_W - 24, h = 50;
			int peek = r->kind == NR_STACK ? (r->more > 2 ? 2 : r->more) : 0;
			// detrás, lo que se ha deslizado deja ver el rojo de «Borrar»
			if (n->sx < -1) {
				draw_rrect(x, y, w, h, 16, col_alpha(T.fill_danger, ca));
				float bx = x + w - fminf(40, -n->sx / 2);
				draw_icon(IC_TRASH, bx, y + 18, 14, col_alpha(0xFFFFFFFF, ca));
				text_draw_center(_("Borrar"), bx, y + 28, TS_SUB, col_alpha(0xFFFFFFFF, ca));
			}
			float cx = x + n->sx;
			for (int q = peek; q > 0; q--) // los de debajo del montón asoman
				nt_glass(cx + 8 * q, y + h - 10 + 5 * q, w - 16 * q, 14, 10, ca, false);
			nt_card(n, cx, y, w, h, 1, ca, false, r->kind == NR_STACK ? r->more : 0, sel);
			if (tap_ok && NTP.mode == 0 && t->up && !t->drag && t->sy >= y && t->sy < y + h && t->sy >= NT_Y0) {
				bool stack = r->kind == NR_STACK;
				nt_activate(i);
				if (!stack) // (se abrió y se quitó: las filas de después ya no valen)
					i = NRn;
			}
			break;
		}
		}
	}
	gfx_clip_off();
	if (maxs > 0) { // la barra de desplazamiento
		float vh = SCR_H - NT_Y0, bh = fmaxf(20, vh * vh / (total + 12)), by = NT_Y0 + (vh - bh) * (NTP.scroll / maxs);
		draw_rrect(BOT_W - 5, by + oy, 3, bh, 1.5f, col_alpha(T.text3, a * 0.7f));
	}
	if (!NT.cnt && !mu_on()) { // sin avisos
		float cy = 102 + oy;
		draw_circle(BOT_W / 2, cy, 24, col_alpha(T.dark ? 0xFFFFFFFF : 0xFF000000, a * (T.dark ? 0.15f : 0.08f)));
		draw_icon(IC_BELL, BOT_W / 2, cy, 24, col_alpha(T.text, a));
		text_draw_center(_("Sin notificaciones"), BOT_W / 2, cy + 34, TS_BODY, col_alpha(T.text, a));
		text_draw_center(_("Aquí se guardan las notificaciones recibidas"), BOT_W / 2, cy + 52, TS_SUB, col_alpha(T.text3, a));
	}
	draw_rrect(BOT_W / 2 - 18, SCR_H - 7 + oy, 36, 4, 2, col_alpha(T.text2, a)); // la raya de abajo: hacia arriba, se cierra
}

// ---- de dónde salen: lo que se comprueba cada poco (la batería, la SD y la nube)
static void nt_poll(void)
{
	static float bat_t = -10, sd_t = -30, cl_t = -10;
	static bool bat_warned, sd_warned, cl_fail;
	if (g_time - bat_t > 5 || g_time < bat_t) {
		bat_t = g_time;
		bool chg = false;
		int pct = util_battery(&chg);
		if (pct >= 0 && !chg && pct <= 10 && !bat_warned) {
			char b[80];
			snprintf(b, sizeof b, _("Queda un %d %%. Conecta el cargador."), pct);
			nt_post(NA_SYS, IC_BOLT, _("Batería baja"), b);
			bat_warned = true;
		} else if (chg || pct >= 20)
			bat_warned = false;
	}
	if (g_time - sd_t > 60 || g_time < sd_t) {
		sd_t = g_time;
		u64 fr = 0, tot = 0;
		if (fsx_space(&fr, &tot) && tot) {
			if (fr < 500ull << 20 && !sd_warned) {
				char s[24], b[80];
				util_fmt_size(s, sizeof s, fr);
				snprintf(b, sizeof b, _("Quedan %s libres"), s);
				nt_post(NA_SYS, IC_ARCHIVE, _("SD casi llena"), b);
				sd_warned = true;
			} else if (fr > 1024ull << 20)
				sd_warned = false;
		}
	}
	if (g_time - cl_t > 1 || g_time < cl_t) {
		cl_t = g_time;
		static CloudInfo ci;
		cloud_get(&ci);
		bool f = ci.st == CLS_ON && ci.sync_fail;
		if (f && !cl_fail)
			nt_post(NA_CLOUD, -1, _("No se pudo subir"), ci.sync_name[0] ? ci.sync_name : NULL);
		cl_fail = f;
	}
}

static void draw_bottom(void)
{
	gfx_target(g_bot, T.bg);
	gfx_sheet_frame(); // (con una hoja abierta, lo de detrás se encoge)
	g_clip_ell = false;
	g_sheets_now = 0;
	if ((U.app == AP_MUSIC && !hm_is_open()) || MU.open) // (en Música o con el reproductor: el Circle Pad recorre la canción)
		mu_scrub();
	else
		SEEK.on = false;
	if (U.splash >= 0) {
		splash_bot(1);
		return;
	}
	if (UN.anim > 0.99f || un_screen()) {
		un_card();
		return;
	}
	if (DW.anim > 0.99f) {
		dw_card();
		dialog_draw();
		return;
	}
	if (U.soon) {
		soon_bottom();
		return;
	}
	if (br_is_open()) {
		br_bottom();
		dialog_draw();
		return;
	}
	if (rv_is_open()) {
		rv_bottom();
		dialog_draw();
		return;
	}
	if (CLU.open) {
		cl_open_poll();
		// encima de la nube: abriendo un archivo, la hoja del ZIP o el reproductor; lo de debajo no recibe nada
		bool over = CLU.info.opening || ZS.open || MU.open || (VW.cloud && VW.kind && (CLU.om || g_dialog.open));
		u32 kd = g_kdown, kr = g_krepeat;
		Touch tc = g_touch;
		if (over) {
			g_kdown = g_krepeat = 0;
			memset(&g_touch, 0, sizeof g_touch);
		}
		hdr_frame(!over && !CLU.om && !CLU.hm && !CLU.mo && !(VW.cloud && VW.kind));
		if (VW.cloud && VW.kind) {
			vw_bottom();
			if (over)
				g_kdown = kd, g_krepeat = kr, g_touch = tc;
			cl_options();
		} else {
			cl_bottom();
			if (over)
				g_kdown = kd, g_krepeat = kr, g_touch = tc;
		}
		zs_draw();
		music_sheet();
		cl_open_overlay();
		qa_draw();
		dialog_draw();
		return;
	}
	if (hm_is_open()) {
		hm_bottom();
		if (U.fade > 0) {
			draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.bg, U.fade));
			splash_bot(U.fade);
		}
		return;
	}
	// con un menú, la tarjeta de instalar o el visor encima, lo de debajo (pestaña y barra) no recibe nada
	u32 kd = g_kdown, kr = g_krepeat;
	Touch tc = g_touch;
	bool viewer = U.tab == TAB_FILES && VW.kind;
	bool overlay = QA.open || DVS.open || UL.open || FM.open || PM.open || TY.open || VS.open || MA.open || MC.open || sx_is_open() || TS.open || HS.open || XS.open || ZS.open || DS.open || QRS.open || TT.open || TT.rs_open || MU.open || U.ins_pend || viewer;
	if (overlay) {
		g_kdown = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
	} else if (mu_bar_shown() && tc.sy >= SCR_H - TABBAR_H - MU_BAR_H - 4 && tc.sy < SCR_H - TABBAR_H) // la barrita de la música: lo de debajo no se toca
		memset(&g_touch, 0, sizeof g_touch);
	hdr_frame(!overlay);
	if (viewer) {
		if (!FM.open && !TY.open && !U.ins_pend && !g_dialog.open)
			g_kdown = kd, g_krepeat = kr, g_touch = tc;
		vw_bottom();
	} else if (U.app == AP_MUSIC)
		ml_bottom();
	else if (U.app == AP_SHARE)
		sh_bottom();
	else if (U.app == AP_CONNECT && ox_is_open())
		ox_bottom();
	else if (U.app == AP_HIST)
		hi_bottom();
	else if (U.app == AP_READER)
		rl_bottom();
	else if (U.app == AP_DL && !DLV && DLQ)
		dlq_bottom();
	else if (U.app == AP_DL && !DLV)
		dl_bottom();
	else if (U.tab == TAB_FILES) {
		tab_files();
		f_pick_bar();
	} else if (U.tab == TAB_ACTIVITY)
		tab_activity();
	else if (U.tab == TAB_DEVICES)
		tab_devices();
	else {
		set_frame();
		settings_engine();
	}
	bool lf = g_touch.long_fired; // una pulsación larga ya usada no vuelve a contar al soltar
	g_kdown = kd, g_krepeat = kr, g_touch = tc, g_touch.long_fired |= lf;
	if (U.nav_eat) { // lo que llevó a otra carpeta no sigue en las hojas y barras de después
		g_kdown &= ~(KEY_A | KEY_B | KEY_X | KEY_Y);
		g_touch.up = false;
	}
	U.nav_eat = false;
	if (!overlay && !g_dialog.open)
		music_bar(); // con la entrada de verdad (lo de debajo no la recibió)
	if (U.tab == TAB_FILES) {
		f_menu();
		pm_draw();
		ty_draw();
		vs_draw();
		ma_draw();
		mc_draw();
		sx_draw();
		ts_draw();
		hs_draw();
		xs_draw();
		zs_draw();
		tt_draw();
	}
	ds_draw();
	if (U.tab == TAB_DEVICES)
		dvs_draw();
	if (U.tab == TAB_SETTINGS)
		ul_draw();
	music_sheet();
	qa_draw();
	qrs_draw();
	dw_card();
	install_card();
	un_card();
	dialog_draw();
	if (U.fade > 0) {
		draw_rect(0, 0, BOT_W, SCR_H, col_alpha(T.bg, U.fade));
		splash_bot(U.fade);
	}
}

// ------------------------------------------------------------ lógica
static void handle_dialog(int ctx, bool ok)
{
	WHERE("contestar un diálogo");
	if (ctx == DLG_SHTRUST) { // el escudo de Compartir: marcar o quitar una consola de las de confianza
		if (ok)
			share_set_trusted(SH.trust_peer, SH.trust_on);
		return;
	}
	if (ctx == DLG_SHARE) { // otra consola: vincularse o que le envíe una app (también al decir que no)
		share_answer(U.dlg_arg, ok);
		return;
	}
	if (!ok)
		return;
	if (ctx == DLG_RESET) {
		set_reset();
		return;
	}
	if (ctx == DLG_TXTDISCARD) {
		vw_close();
		return;
	}
	if (ctx == DLG_TXTOVER) {
		vw_save(true);
		return;
	}
	state_lock();
	if (ctx == DLG_REVOKE) {
		device_revoke(U.dlg_arg);
	} else if (ctx == DLG_NEWPIN) {
		pin_regen();
	} else if (ctx == DLG_CLEAR) {
		G.hist_n = G.hist_head = 0;
		G.dirty_cfg = true;
	} else if (ctx == DLG_EXIT) {
		U.quit = true;
	} else if (ctx == DLG_UPDATE) {
		upd_install();
	} else if (ctx == DLG_FDELMULTI) {
		for (int i = 0; i < F.n; i++) {
			if (!ms_has(F.e[i].name))
				continue;
			char full[700];
			f_full(i, full, sizeof full);
			if (trash_put(full, G.console, (u8)mark_get(full)) == 0) {
				mark_deleted(full);
				event_add(EV_DELETE, F.e[i].name, G.console, 0);
			}
		}
	} else if (ctx == DLG_CLDEL) {
		if (U.dlg_arg >= 0 && U.dlg_arg < CLU.n) {
			if (VW.cloud && VW.kind && !strcmp(VW.citem.id, CLU.it[U.dlg_arg].id))
				vw_close(); // (el que se estaba viendo)
			cloud_delete(&CLU.it[U.dlg_arg]);
		}
	} else if (ctx == DLG_SCDEL) { // SoundCloud: la lista propia abierta
		scl_list_delete(SCV.mine);
		SCV.view = SV_HOME;
		toast_icon(_("Lista eliminada"), IC_TRASH, T.text2);
	} else if (ctx == DLG_MLDEL) { // canciones: una (del_path) o todas las sin datos
		int done = 0;
		if (ML.del_path[0]) {
			if (trash_put(ML.del_path, G.console, 0) == 0)
				mlib_forget(ML.del_path), done++;
		} else
			for (int k = 0; k < ML.n; k++) {
				char p[256];
				util_strlcpy(p, ML.lib[ML.ix[k]].path, sizeof p);
				if (trash_put(p, G.console, 0) == 0)
					mlib_forget(p), done++;
			}
		char m[64];
		snprintf(m, sizeof m, done == 1 ? _("1 canción a la papelera") : _("%d canciones a la papelera"), done);
		toast_icon(m, IC_TRASH, T.text2);
	} else if (ctx == DLG_CLDELN) {
		for (int i = 0; i < CLU.n; i++)
			if (CLU.ms && CLU.mark[i])
				cloud_delete(&CLU.it[i]);
		CLU.ms = false;
	} else if (ctx == DLG_CLOUT) {
		cloud_disconnect();
		toast_icon(_("OneDrive desconectado"), IC_LOGOUT, T.text2);
	} else if (ctx == DLG_RESTORE) {
		if (U.dlg_arg >= 0 && U.dlg_arg < TI_n)
			tt_restore(&TI[U.dlg_arg]);
	} else if (ctx == DLG_HISTCLEAR) {
		hist_clear_done();
		toast_icon(_("Descargados borrados"), IC_TRASH, T.text2);
	} else if (ctx == DLG_NODEV) {
		hm_launch(AP_CONNECT);
	} else if (ctx == DLG_UPDRESTART) {
		aptSetChainloaderToSelf(); // vuelve a abrir Cloud3DS, ya con la versión nueva
		U.quit = true;
	} else if (ctx == DLG_UPDFILE) {
		if (U.dlg_arg >= 0 && U.dlg_arg < UL.n)
			upd_install_file(UL.f[U.dlg_arg].path);
	} else if (ctx == DLG_DLINSECURE) {
		dl_op((u32)U.dlg_arg, DL_INSECURE);
	} else if (ctx == DLG_UNINSTALL && U.dlg_arg >= 0 && U.dlg_arg < TI_n) {
		const TitleInfo *t = &TI[U.dlg_arg];
		if (t->size + t->upd_size + t->dlc_size >= (1ull << 30)) { // lo grande se confirma dos veces
			char msg[200];
			snprintf(msg, sizeof msg, _("«%s» ocupa más de 1 GB y tendrías que volver a descargarlo o instalarlo. Esta acción no se puede deshacer."), t->title);
			dialog_open(DLG_UNINSTALL2, _("¿Continuar?"), msg, _("Desinstalar"), true);
		} else
			ctx = DLG_UNINSTALL2;
	}
	if ((ctx == DLG_UNUPD || ctx == DLG_UNDLC || ctx == DLG_EXTDEL) && U.dlg_arg >= 0 && U.dlg_arg < TI_n && !UN.busy) {
		ctx = DLG_UNINSTALL2; // (la misma pantalla de espera, con lo suyo)
		UN.kind = g_dialog.ctx == DLG_UNUPD ? UN_UPD : g_dialog.ctx == DLG_UNDLC ? UN_DLC : UN_EXT;
	} else if (ctx == DLG_UNINSTALL2)
		UN.kind = UN_ALL;
	if (ctx == DLG_UNINSTALL2 && U.dlg_arg >= 0 && U.dlg_arg < TI_n && !UN.busy) {
		const TitleInfo *t = &TI[U.dlg_arg];
		UN.tid = t->tid;
		util_strlcpy(UN.name, t->title, sizeof UN.name);
		UN.size[0] = t->size, UN.size[1] = t->upd_size, UN.size[2] = t->dlc_size;
		UN.has[0] = true, UN.has[1] = t->has_upd || t->upd_size, UN.has[2] = t->dlc > 0;
		u16 *px = malloc(48 * 48 * 2);
		if (px && title_icon(t->tid, px))
			tex_from_rgb565(&UN.icon, px, 48, 48);
		else
			tex_free(&UN.icon);
		free(px);
		UN.part = UN.kind == UN_UPD ? 1 : UN.kind == UN_DLC ? 2 : UN.kind == UN_EXT ? 3 : 0, UN.done = false, UN.t0 = util_ms();
		UN.ti = *t;
		if (UN.kind == UN_EXT)
			UN.size[0] = TT.ext > 0 ? (u64)TT.ext : 0;
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		UN.thr = threadCreate(un_thread, NULL, 32 * 1024, prio + 1, -2, false);
		if (UN.thr)
			UN.busy = true; // (la pantalla de espera bloquea HOME)
		else
			toast_icon(_("No se pudo desinstalar"), IC_CLOSE, T.danger);
	} else if (ctx == DLG_TRASHEMPTY) {
		trash_empty();
		G.fsrev++;
	} else if (ctx == DLG_TRASHDEL) {
		const FEnt *e = f_selected();
		if (e)
			trash_purge(e->tid);
		G.fsrev++;
	} else if (ctx == DLG_FDELETE) {
		char full[700];
		f_full(FM.idx, full, sizeof full);
		if (trash_put(full, G.console, (u8)mark_get(full)) == 0) {
			mark_deleted(full);
			event_add(EV_DELETE, F.e[FM.idx].name, G.console, 0);
		}
	}
	G.rev++;
	memcpy(&V, &G, sizeof G);
	s_hist_n = V.hist_n;
	s_hist_head = V.hist_head;
	state_unlock();
	if (ctx == DLG_NEWPIN)
		toast_icon(_("Nuevo PIN y código QR generados"), IC_KEY, T.accent2);
	if (ctx == DLG_FDELMULTI)
		ms_end();
	if (ctx == DLG_FDELETE || ctx == DLG_FDELMULTI || ctx == DLG_TRASHEMPTY || ctx == DLG_TRASHDEL)
		f_reload();

}

static void watch_events(void)
{
	static u32 fs_seen;
	if (V.fsrev != fs_seen) { // algo cambió en la SD (desde la web o aquí): la carpeta abierta se vuelve a leer
		fs_seen = V.fsrev;
		F.need_reload = true;
	}
	if (V.hist_n == s_hist_n && V.hist_head == s_hist_head)
		return;
	if (s_events_seen && V.hist_n > 0) {
		const Event *e = ev(0);
		char msg[160];
		if (e->kind == EV_PAIRED) {
			snprintf(msg, sizeof msg, _("Vinculado: %s"), e->device);
			toast_icon(msg, IC_LINK, T.accent2);
		} else if (e->kind == EV_PIN_LOCK) {
			toast_icon(_("Acceso bloqueado por intentos fallidos"), IC_LOCK, T.warn);
		} else if (e->kind == EV_DELETE) {
			snprintf(msg, sizeof msg, _("Eliminado: %s"), e->name);
			toast_icon(msg, IC_TRASH, T.danger);
		} else if (e->kind == EV_UPLOAD_FAIL) {
			snprintf(msg, sizeof msg, _("Transferencia incompleta: %s"), e->name);
			toast_icon(msg, IC_CLOSE, T.danger);
		} else if (e->kind == EV_INSTALL) {
			snprintf(msg, sizeof msg, _("Instalado: %s"), e->name);
			toast_icon(msg, IC_CHECK, T.ok);
		}
		// el texto abierto en la consola se cambió desde otro dispositivo: si aquí no hay cambios, se recarga
		if ((e->kind == EV_EDIT || e->kind == EV_UPLOAD) && VW.kind == VW_TXT && !VW.cloud && !VW.doc.dirty && strcmp(e->device, V.console) &&
		    !strcmp(e->name, F.e[VW.idx].name)) {
			int cur = VW.cur, top = VW.top;
			vw_load(VW.idx);
			VW.cur = cur, VW.top = top;
			toast_icon(_("Actualizado desde otro dispositivo"), IC_REFRESH, T.accent);
		}
	}
	s_hist_n = V.hist_n;
	s_hist_head = V.hist_head;
}

// una descarga terminó, bien o mal: su sonido y, con la tapa cerrada, la luz de notificación (una que se instala al
// terminar avisa con el resultado de la instalación)
static void dl_notify_poll(void)
{
	static u32 rev;
	static bool primed;
	static struct {
		u32 id;
		int st;
	} prev[DL_MAX];
	static int pn;
	static DlItem it[DL_MAX];
	u32 r = dl_rev();
	if (r == rev && primed)
		return;
	rev = r;
	int n = dl_list(it, DL_MAX);
	for (int i = 0; i < n && primed; i++) {
		int was = -1;
		for (int k = 0; k < pn; k++)
			if (prev[k].id == it[i].id)
				was = prev[k].st;
		if (was != DL_RUN || it[i].st == was)
			continue;
		if (it[i].st == DL_DONE && !it[i].installed && !(it[i].after_done && (it[i].after & DLA_INSTALL))) {
			bool ok = !it[i].err[0] && it[i].hash_ok != 0;
			sfx_play(ok ? SFX_DONE : SFX_ERROR);
			led_finished(ok);
			char b[160], sz[24];
			util_fmt_size(sz, sizeof sz, it[i].total ? it[i].total : it[i].done);
			snprintf(b, sizeof b, "%s · %s", it[i].name[0] ? it[i].name : it[i].host, sz);
			nt_post(NA_DL, -1, ok ? _("Descarga terminada") : _("La comprobación no coincide"), b);
		} else if (it[i].st == DL_FAIL && !(it[i].tries < DL_RETRIES && (!strcmp(it[i].err, "offline") || !strcmp(it[i].err, "net")))) {
			sfx_play(SFX_ERROR); // (no si va a reintentarlo sola)
			led_finished(false);
			char b[200];
			snprintf(b, sizeof b, "%s: %s", it[i].name[0] ? it[i].name : it[i].host, dl_err_text(it[i].err));
			nt_post(NA_DL, -1, _("No se pudo descargar"), b);
		}
	}
	pn = 0;
	for (int i = 0; i < n; i++)
		prev[pn].id = it[i].id, prev[pn++].st = it[i].st;
	primed = true;
}

static void lid_and_sleep(void)
{
	u8 open = 1;
	PTMU_GetShellState(&open);
	// con música sigue con la tapa cerrada (también en pausa, para poder reanudarla con L o R sin abrirla)
	bool dl_work = dl_active() > 0; // descargas en cola o bajando (también esperando a reintentar)
	// Ajustes → Música: si no tiene que seguir sonando, al cerrar la tapa se pausa y la consola puede dormirse
	static bool was_open = true;
	if (!open && was_open && !V.mu_lid && music_playing())
		music_toggle();
	was_open = open;
	bool lid_music = open || V.mu_lid;
	bool working = xfer_active() > 0 || upd_busy() || ins_busy() || dl_work;
	// como 3dsDL: sigue despierta 30 s tras lo último, para que entre una descarga de la cola y la siguiente (o un
	// reintento) no se duerma a medias
	static u64 last_work;
	u64 now = osGetTime();
	if (working)
		last_work = now;
	bool busy = working || (last_work && now - last_work < 30000) || (lid_music && (music_playing() || (!open && mu_on())));
	aptSetSleepAllowed(!busy);
	led_update(!open, working);
	music_lid(!open && V.mu_lid);
	// con música de SoundCloud o descargando, el Wi-Fi no se suelta al cerrar la tapa: el modo exclusivo de
	// infraestructura de NDM, bloqueado, impide que el sistema lo apague (y que se ponga a buscar StreetPass); al
	// parar (o al abrir la tapa, si solo era por las descargas), se devuelve
	static int wifi_held; // 0 no, 1 retenido, 2 no se pudo (no se reintenta en cada vuelta)
	bool want_wifi = (lid_music && mu_on() && !strncmp(MU.s.name, "sc:", 3)) || (!open && dl_work);
	if (want_wifi && !wifi_held) {
		wifi_held = 2;
		if (R_SUCCEEDED(ndmuInit())) {
			Result r1 = NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE), r2 = NDMU_LockState();
			util_log("Wi-Fi retenido con la tapa cerrada (%s): %08lX %08lX", dl_work ? "descargas" : "música", (unsigned long)r1, (unsigned long)r2);
			wifi_held = 1;
		}
	} else if (!want_wifi && wifi_held) {
		if (wifi_held == 1) {
			NDMU_UnlockState();
			NDMU_LeaveExclusiveState();
			ndmuExit();
		}
		wifi_held = 0;
	}
	if (!open && mu_on()) { // tapa cerrada: L o R una vez, pausa o sigue; dos veces L, la anterior; dos veces R, la siguiente
		static u32 tap_key;
		static u64 tap_at;
		u64 now = osGetTime();
		u32 tap = hidKeysDown() & (KEY_L | KEY_R);
		if (tap == (KEY_L | KEY_R))
			tap = KEY_R;
		if (tap) {
			if (tap_key == tap && now - tap_at <= 400) {
				if (tap == KEY_L)
					music_prev();
				else
					music_next();
				tap_key = 0;
			} else {
				if (tap_key)
					music_toggle();
				tap_key = tap, tap_at = now;
			}
		} else if (tap_key && now - tap_at > 400) {
			music_toggle();
			tap_key = 0;
		}
	}
	// tapa cerrada transfiriendo o con música: apaga la luz y sigue
	bool want_off = busy && !open;
	if (want_off != U.lid_off) {
		if (R_SUCCEEDED(gspLcdInit())) {
			if (want_off)
				GSPLCD_PowerOffAllBacklights();
			else
				GSPLCD_PowerOnAllBacklights();
			gspLcdExit();
		}
		if (!want_off)
			lcd_reapply(); // (la de arriba, apagada desde el centro de control, sigue apagada)
		U.lid_off = want_off;
	}
}

// salir siempre pregunta; si hay transferencias lo dice bien claro (y se actualiza mientras está abierto)
static void exit_text(char *msg, size_t n, bool *danger)
{
	const Xfer *x = NULL;
	int cnt = 0;
	for (int i = 0; i < MAX_XFERS; i++)
		if (V.xfers[i].st == XS_RUNNING && cnt++ == 0)
			x = &V.xfers[i];
	*danger = cnt > 0;
	if (!cnt) {
		util_strlcpy(msg, _("Tu nube dejará de estar disponible en el móvil y en el PC hasta que vuelvas a abrir i3DS."), n);
		return;
	}
	char name[64];
	util_strlcpy(name, x->name, sizeof name);
	int pct = x->total ? (int)((double)x->done * 100 / x->total) : 0;
	const char *dir = x->kind == XF_UPLOAD ? _("recibiendo") : x->kind == XF_COPY ? _("copiando") : x->kind == XF_INSTALL ? _("instalando") : x->kind == XF_ZIP ? _("comprimiendo") : x->kind == XF_UNZIP ? _("descomprimiendo") : x->kind == XF_FETCH ? _("descargando") : _("enviando");
	if (cnt == 1)
		snprintf(msg, n, _("Hay 1 transferencia en curso (%s «%s», %d%%). Si sales, se cancelará."), dir, name, pct);
	else
		snprintf(msg, n, _("Hay %d transferencias en curso (%s «%s», %d%%, y %d más). Si sales, se cancelarán."), cnt, dir,
		         name, pct, cnt - 1);
}

static void ask_exit(void)
{
	if (upd_busy() || ins_busy()) {
		toast_icon(upd_busy() ? _("Espera a que termine la actualización") : _("Espera a que termine la instalación"), IC_DOWNLOAD, T.warn);
		return;
	}
	char msg[300];
	bool danger;
	exit_text(msg, sizeof msg, &danger);
	dialog_open(DLG_EXIT, _("¿Salir de i3DS?"), msg, _("Salir"), danger);
}

static void exit_refresh(void)
{
	if (!g_dialog.open || g_dialog.ctx != DLG_EXIT)
		return;
	exit_text(g_dialog.msg, sizeof g_dialog.msg, &g_dialog.danger);
}

static void update(void)
{
	// presentación: unos 2 s, o hasta pulsar algo (a partir de medio segundo)
	if (U.splash >= 0) {
		float was = U.splash;
		U.splash += g_dt;
		if (was < 0.78f && U.splash >= 0.78f)
			sfx_play(SFX_HELLO); // con el guiño del logo (solo si los sonidos están activados)
		if (U.splash > 1.5f || (U.splash > 0.3f && ((g_kdown & ~KEY_TOUCH) || g_touch.down))) {
			U.splash = -1;
			U.fade = 1;
		}
		return;
	}
	un_poll();
	dw_poll();
	tl_poll();
	static bool home_blocked, was_g;
	bool g = guard_on();
	if (was_g && !g && UN.ins_mode) // acabó una instalación: su resultado
		un_result_install();
	if (g && !was_g && !UN.busy) // empieza una instalación: desde ahora cuenta su tiempo
		UN.t0 = util_ms();
	was_g = g;
	if (un_result_input())
		return;
	if (g != home_blocked) // HOME a mitad de instalar o borrar sería peligroso
		aptSetHomeAllowed(!g), home_blocked = g;
	if (g) { // nada de debajo responde hasta que termine (tampoco al dibujar)
		// salvo cancelar una descarga que se instala según llega: AM descarta lo instalado a medias
		static bool cancel_sent;
		if (!ins_streaming())
			cancel_sent = false;
		else if (!UN.busy && !cancel_sent && ((g_kdown & KEY_B) || (g_touch.up && !g_touch.drag && g_touch.sy > SCR_H - 64))) {
			dl_cancel_current();
			cancel_sent = true;
			toast_icon(_("Cancelando la descarga…"), IC_CLOSE, T.text2);
		}
		g_kdown = g_kheld = g_krepeat = 0;
		memset(&g_touch, 0, sizeof g_touch);
		return;
	}
	if (dw_input()) // la pantalla de descarga: Minimizar, Cancelar o Aceptar
		return;
	if (U.fade > 0)
		U.fade = fmaxf(0, U.fade - g_dt * 3.5f);
	// la ventana del QR no se queda: en cuanto se hace otra cosa, vuelve a la tira
	if (!V.qr_min && ((g_kdown & ~KEY_TOUCH) || g_touch.down || U.ins_pend || V.srv_off || QA.open || CLU.open || br_is_open()))
		qr_show(false);
	if (g_kdown & ~KEY_TOUCH)
		U.buttons = true;
	if (g_touch.down)
		U.buttons = false;
	if (ZQ.want) {
		ZQ.want = false;
		char def[256], nm[256];
		if (ZQ.n == 1) { // «carpeta.zip» o «archivo.zip» (sin su extensión)
			util_strlcpy(def, ZQ.names[0], sizeof def - 4);
			char *dot = strrchr(def, '.');
			bool dir = false;
			u64 sz;
			char full[800];
			snprintf(full, sizeof full, "%s%s%s", ZQ.base, strcmp(ZQ.base, "/") ? "/" : "", ZQ.names[0]);
			fsx_stat(full, &dir, &sz);
			if (dot && dot != def && !dir)
				*dot = 0;
		} else {
			const char *b = strrchr(ZQ.base, '/');
			util_strlcpy(def, b && b[1] ? b + 1 : "i3DS", sizeof def - 4);
		}
		strcat(def, ".zip");
		if (kb_input(_("Nombre del ZIP"), def, nm, sizeof nm - 4, false, false) && nm[0]) {
			size_t l = strlen(nm);
			if (l < 4 || strcasecmp(nm + l - 4, ".zip"))
				strcat(nm, ".zip");
			if (strpbrk(nm, "\\/:*?\"<>|"))
				toast_icon(_("El nombre no es válido"), IC_CLOSE, T.danger);
			else {
				int r = zipjob_create(ZQ.base, ZQ.names, ZQ.n, nm, G.console);
				if (r != ZIP_OK)
					toast_icon(zip_err_text(r), IC_CLOSE, T.danger);
				else {
					toast_icon(_("Comprimiendo…"), IC_ARCHIVE, T.warn);
					ms_end();
					f_build_view();
				}
			}
		}
	}
	{ // un ZIP terminó: se dice cómo fue
		static u32 seen;
		ZipJob zj;
		zipjob_get(&zj);
		if (zj.id != seen && (zj.st == ZJ_DONE || zj.st == ZJ_FAIL)) {
			seen = zj.id;
			const char *nm = strrchr(zj.result, '/');
			char msg[300];
			if (zj.st == ZJ_DONE)
				snprintf(msg, sizeof msg, zj.create ? _("ZIP creado: %s") : _("Extraído en %s"), zj.create && nm ? nm + 1 : zj.result);
			toast_icon(zj.st == ZJ_DONE ? msg : zip_err_text(zj.err), zj.st == ZJ_DONE ? IC_CHECK : IC_CLOSE, zj.st == ZJ_DONE ? T.ok : T.danger);
			F.need_reload = true;
		}
	}
	{ // una captura nueva llegó a la web: a los pocos segundos, a cuántos dispositivos
		static u32 seen_rev;
		static u64 at;
		if (V.shot_rev != seen_rev) {
			seen_rev = V.shot_rev;
			at = osGetTime() + 3500;
		}
		if (at && osGetTime() >= at) {
			at = 0;
			if (V.shot_seen > 0) {
				char m[80];
				snprintf(m, sizeof m, V.shot_seen == 1 ? _("Captura enviada a 1 dispositivo") : _("Captura enviada a %d dispositivos"), V.shot_seen);
				toast_icon(m, IC_CAMERA, T.accent);
			}
		}
	}
	hash_get(&HJ);
	if (HJ.st == HASH_DONE && HJ.id != HS.seen) { // terminó: si no se está mirando, un aviso
		HS.seen = HJ.id;
		if (!HS.open || U.tab != TAB_FILES)
			toast_icon(_("MD5 y SHA-256 listos"), IC_SHIELD, T.ok);
	}
	if (HS.want_cmp) {
		HS.want_cmp = false;
		char v[160];
		if (kb_input(_("Pega o escribe el MD5 o el SHA-256 esperado"), "", v, sizeof v, false, false) && v[0]) {
			int r = hash_compare(&HJ, v);
			if (r == HCHK_NONE)
				toast_icon(_("No es un MD5 (32 caracteres) ni un SHA-256 (64 caracteres)"), IC_CLOSE, T.warn);
			else {
				HS.cmp = r;
				toast_icon(r == HCHK_OK ? _("Coincide") : _("No coincide"), r == HCHK_OK ? IC_CHECK : IC_CLOSE, r == HCHK_OK ? T.ok : T.danger);
			}
		}
	}
	{ // escribir desde el PC: abrir el documento, aplicar lo que llega y publicar cómo queda
		char lp[700];
		if (live_take_open(lp, sizeof lp)) {
			if (VW.kind == VW_TXT && strcmp(VW.path, lp) && vw_dirty()) {
				toast_icon(_("Guarda o cierra el documento abierto para escribir desde el PC"), IC_NOTE, T.warn);
				live_publish(lp, "", 0, false, false);
			} else if (VW.kind != VW_TXT || strcmp(VW.path, lp)) {
				char dir[700], nm[256];
				util_strlcpy(dir, lp, sizeof dir);
				char *sl = strrchr(dir, '/');
				util_strlcpy(nm, sl ? sl + 1 : lp, sizeof nm);
				if (sl == dir)
					dir[1] = 0;
				else if (sl)
					*sl = 0;
				if (VW.kind)
					vw_close();
				U.tab = TAB_FILES;
				f_load(dir);
				for (int i = 0; i < F.nv; i++)
					if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
						F.sel = i;
						vw_load(F.v[i].idx);
					}
			}
		}
		static int sig_pos = -1, sig_n = -1, sig_cur = -1, sig_saved = -2;
		static char sig_path[700];
		if (live_active(NULL, 0)) {
			bool here = VW.kind == VW_TXT && VW.doc.ro == TXT_RW && !VW.prot;
			LiveOp op;
			while (live_pop(&op)) {
				if (here && op.i == -1 && op.cur >= 0 && op.cur < VW.doc.n) // solo se movió el cursor
					VW.cur = op.cur;
				else if (here && op.i >= 0 && op.i <= VW.doc.n && op.d >= 0 && op.i + op.d <= VW.doc.n && (op.text || VW.doc.n - op.d >= 1)) {
					txt_splice(&VW.doc, op.i, op.d, op.text);
					VW.cur = op.cur < 0 ? 0 : op.cur >= VW.doc.n ? VW.doc.n - 1 : op.cur;
					VW.hlv = 0;
					if (VW.cur < VW.top || VW.cur >= VW.top + 10) // que se vea por dónde va
						VW.top = VW.cur > 3 ? VW.cur - 3 : 0;
				}
				free(op.text);
			}
			if (here && live_want_save())
				vw_save(false);
			if (VW.kind == VW_TXT && (VW.doc.pos != sig_pos || VW.doc.n != sig_n || VW.cur != sig_cur || VW.doc.saved != sig_saved ||
			                          strcmp(sig_path, VW.path))) {
				sig_pos = VW.doc.pos, sig_n = VW.doc.n, sig_cur = VW.cur, sig_saved = VW.doc.saved;
				util_strlcpy(sig_path, VW.path, sizeof sig_path);
				char *t = txt_join(&VW.doc, 0, VW.doc.n);
				if (t)
					live_publish(VW.path, t, VW.cur, VW.doc.dirty, here);
				free(t);
			} else if (VW.kind != VW_TXT && sig_n != -2) { // se cerró en la consola
				sig_n = -2, sig_path[0] = 0;
				char lp2[700], who[4];
				(void)who;
				u32 rv;
				int cr;
				bool dd, ok2;
				free(live_get(0xFFFFFFFF, &rv, &cr, &dd, &ok2, lp2, sizeof lp2));
				live_publish(lp2, "", 0, false, false);
			}
		} else
			sig_n = -1;
	}
	music_get(&MU.s);
	if (U.want_netname) {
		U.want_netname = false;
		char nm[48];
		if (kb_input(_("Nombre en la red (letras, números y guiones)"), V.net_name, nm, 41, false, false) && nm[0]) {
			for (char *p = nm; *p; p++) // en la red, en minúsculas y con guiones en vez de espacios
				*p = *p == ' ' ? '-' : (char)tolower((unsigned char)*p);
			if (!remote_name_ok(nm))
				toast_icon(_("Solo letras sin acentos, números y guiones"), IC_CLOSE, T.danger);
			else {
				state_lock();
				util_strlcpy(G.net_name, nm, sizeof G.net_name);
				state_unlock();
				remote_changed();
				char m[96];
				snprintf(m, sizeof m, _("Nombre en la red: %s.local"), nm);
				toast_icon(m, IC_CHECK, T.ok);
			}
		}
	}
	if (U.want_web) { // el navegador aún no está listo: su pantalla de «próximamente»
		U.want_web = false;
		U.soon = true;
	}
	if (RV.want_page) { // Lector: ir a una página
		RV.want_page = false;
		char t[16], ini[16];
		snprintf(ini, sizeof ini, "%d", RV.page + 1);
		if (kb_input(_("Número de página"), ini, t, sizeof t, false, false) && t[0])
			rv_go(atoi(t) - 1);
	}
	hi_tick();
	hi_keyboards();
	if (U.want_dlurl) {
		U.want_dlurl = false;
		char url[1024];
		const char *cl = clip_text(); // (un enlace copiado, por ejemplo en el Navegador)
		bool clu = !strncasecmp(cl, "http://", 7) || !strncasecmp(cl, "https://", 8);
		if (kb_input(_("Enlace para descargar (https://…)"), clu ? cl : "https://", url, sizeof url, false, false) && url[0]) {
			if (dl_add(url, dl_dest_dir(url), "", DLA_INSTALL | DLA_STREAM, G.console, NULL) == 0)
				toast_icon(_("Descargando en Descargas (/Downloads)"), IC_GLOBE, T.accent);
			else
				toast_icon(_("El enlace no es válido"), IC_CLOSE, T.danger);
		}
	}
	if (U.want_sclist) {
		int w = U.want_sclist;
		U.want_sclist = 0;
		char nm[64];
		if (kb_input(w == 2 ? _("Nombre de la lista") : _("Nombre de la lista nueva"), w == 2 ? SCV.list_title : "", nm, sizeof nm, false, false) && nm[0]) {
			if (w == 2) {
				if (scl_list_rename(SCV.mine, nm))
					util_strlcpy(SCV.list_title, nm, sizeof SCV.list_title);
			} else {
				int k = scl_list_new(nm);
				if (k < 0)
					toast_icon(_("No se pueden crear más listas"), IC_CLOSE, T.danger);
				else if (SCV.am_t.id[0]) {
					scl_add(k, &SCV.am_t);
					char m[160];
					snprintf(m, sizeof m, _("Añadida a «%s»"), nm);
					toast_icon(m, IC_CHECK, T.ok);
				} else {
					char m[160];
					snprintf(m, sizeof m, _("Lista «%s» creada"), nm);
					toast_icon(m, IC_CHECK, T.ok);
				}
			}
		}
		SCV.am_t.id[0] = 0;
	}
	if (U.want_scq) {
		U.want_scq = false;
		char q[128];
		if (kb_input(_("Buscar en SoundCloud"), SCV.q, q, sizeof q, false, false) && q[0])
			sc_go(q);
	}
	if (U.want_search) {
		U.want_search = false;
		char q[128];
		if (kb_input(_("Buscar en esta carpeta y sus subcarpetas"), SR.q, q, sizeof q, false, false) && q[0])
			sr_start(q);
	}
	if (U.want_tnew) {
		U.want_tnew = false;
		char nm[128], dst[700];
		if (kb_input(_("Nombre del documento"), "", nm, sizeof nm - 4, false, false) && nm[0]) {
			if (!strchr(nm, '.')) // sin extensión: .txt
				strcat(nm, ".txt");
			snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
			bool d;
			u64 sz;
			char sd[720];
			snprintf(sd, sizeof sd, "sdmc:%s", dst);
			FILE *f = NULL;
			if (strpbrk(nm, "\\/:*?\"<>|") || nm[strlen(nm) - 1] == '.' || nm[strlen(nm) - 1] == ' ')
				toast_icon(_("El nombre no es válido"), IC_CLOSE, T.danger);
			else if (fsx_stat(dst, &d, &sz) == 0)
				toast_icon(_("Ya existe un archivo con ese nombre"), IC_CLOSE, T.danger);
			else if (!(f = fopen(sd, "wb")))
				toast_icon(_("No se pudo crear el documento"), IC_CLOSE, T.danger);
			else {
				fclose(f);
				state_lock();
				event_add(EV_CREATE, nm, G.console, 0);
				state_unlock();
				f_reload_keep();
				for (int i = 0; i < F.nv; i++) // queda elegido y se abre para escribir
					if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm)) {
						F.sel = i;
						vw_load(F.v[i].idx);
					}
			}
		}
		return;
	}
	if (U.want_fnew) {
		U.want_fnew = false;
		char nm[128], dst[700];
		if (kb_input(_("Nombre de la carpeta"), "", nm, sizeof nm, false, false) && nm[0]) {
			bool d;
			u64 sz;
			snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
			if (strpbrk(nm, "\\/:*?\"<>|") || nm[strlen(nm) - 1] == '.' || nm[strlen(nm) - 1] == ' ')
				toast_icon(_("El nombre no es válido"), IC_CLOSE, T.danger);
			else if (fsx_stat(dst, &d, &sz) == 0)
				toast_icon(_("Ya existe un archivo con ese nombre"), IC_CLOSE, T.danger);
			else if (fsx_mkdirs(dst) < 0)
				toast_icon(_("No se pudo crear la carpeta"), IC_CLOSE, T.danger);
			else {
				state_lock();
				event_add(EV_MKDIR, nm, G.console, 0);
				state_unlock();
				f_reload_keep();
				for (int i = 0; i < F.nv; i++) // queda elegida la carpeta nueva
					if (F.v[i].kind == FV_ITEM && !strcmp(F.e[F.v[i].idx].name, nm))
						F.sel = i;
			}
		}
		return;
	}
	cq_tick();
	sc_dl_tick();
	cloud_watch(CLU.open && !vw_cloud_open()); // (la Nube a la vista: lo que cambie en OneDrive, al momento)
	static u64 trash_next;
	if (osGetTime() >= trash_next) { // lo de más de unos días se va solo; basta mirarlo cada hora
		trash_next = osGetTime() + 3600 * 1000ull;
		trash_expire();
	}
	if (U.want_txt) {
		int m = U.want_txt;
		U.want_txt = 0;
		if (VW.kind != VW_TXT)
			return;
		const char *ln = VW.doc.ln[VW.cur];
		int chars = 0;
		for (const char *p = ln; *p; p++)
			chars += ((u8)*p & 0xC0) != 0x80;
		if (m == 4) { // buscar: desde la línea siguiente, dando la vuelta; sin distinguir mayúsculas
			char q[128];
			if (!kb_input(_("Buscar en el texto"), VW.find, q, sizeof q, false, false) || !q[0])
				return;
			util_strlcpy(VW.find, q, sizeof VW.find);
			for (int k = 1; k <= VW.doc.n; k++) {
				int i = (VW.cur + k) % VW.doc.n;
				const char *h = VW.doc.ln[i];
				for (; *h; h++)
					if (!strncasecmp(h, q, strlen(q)))
						break;
				if (*h) {
					VW.cur = i;
					return;
				}
			}
			toast_icon(_("No se encontró"), IC_SEARCH, T.text3);
			return;
		}
		if ((m == 1 || m == 3) && chars > 2000) { // el teclado del sistema no admite más
			toast_icon(_("Esta línea es demasiado larga para el teclado"), IC_CLOSE, T.warn);
			return;
		}
		char *buf = malloc(8192);
		char hint[48];
		if (!buf)
			return;
		if (m == 1) {
			snprintf(hint, sizeof hint, _("Línea %d"), VW.cur + 1);
			if (kb_input(hint, ln, buf, 8192, true, false) && !txt_set(&VW.doc, VW.cur, buf))
				toast_icon(_("No hay memoria suficiente para abrir este archivo"), IC_CLOSE, T.danger);
		} else if (m == 3) {
			// varias líneas de una vez: desde la elegida, las que quepan en el teclado (hasta 1800 caracteres)
			int cnt = 0, tot = 0;
			while (VW.cur + cnt < VW.doc.n && cnt < 40) {
				int c = 1;
				for (const char *p = VW.doc.ln[VW.cur + cnt]; *p; p++)
					c += ((u8)*p & 0xC0) != 0x80;
				if (cnt && tot + c > 1800)
					break;
				tot += c, cnt++;
			}
			char *blk = txt_join(&VW.doc, VW.cur, cnt);
			snprintf(hint, sizeof hint, _("Líneas %d a %d"), VW.cur + 1, VW.cur + cnt);
			if (blk && kb_input(hint, blk, buf, 8192, true, false) && strcmp(blk, buf) && !txt_replace(&VW.doc, VW.cur, cnt, buf))
				toast_icon(_("No hay memoria suficiente para abrir este archivo"), IC_CLOSE, T.danger);
			free(blk);
		} else if (kb_input(_("Línea nueva"), "", buf, 8192, true, false)) {
			if (txt_insert(&VW.doc, VW.cur + 1, buf))
				VW.cur++;
		}
		VW.hlv = 0;
		free(buf);
		return;
	}
	if (U.want_frename) {
		U.want_frename = false;
		char nm[128], full[700], dst[1100];
		const FEnt *e = &F.e[FM.idx];
		f_full(FM.idx, full, sizeof full);
		if (kb_input(_("Nuevo nombre"), e->name, nm, sizeof nm, false, false) && nm[0] && strcmp(nm, e->name)) {
			if (strpbrk(nm, "\\/:*?\"<>|") || nm[strlen(nm) - 1] == '.' || nm[strlen(nm) - 1] == ' ') {
				toast_icon(_("El nombre no es válido"), IC_CLOSE, T.danger);
				return;
			}
			snprintf(dst, sizeof dst, "%s%s%s", F.path, strcmp(F.path, "/") ? "/" : "", nm);
			bool d;
			u64 sz;
			char a[1100], b[1200];
			snprintf(a, sizeof a, "sdmc:%s", full);
			snprintf(b, sizeof b, "sdmc:%s", dst);
			if (strcasecmp(full, dst) && fsx_stat(dst, &d, &sz) == 0)
				toast_icon(_("Ya existe un archivo con ese nombre"), IC_CLOSE, T.danger);
			else if (rename(a, b) != 0)
				toast_icon(_("No se pudo renombrar"), IC_CLOSE, T.danger);
			else {
				state_lock();
				mark_moved(full, dst);
				event_add(EV_RENAME, nm, G.console, 0);
				G.rev++;
				state_unlock();
				f_reload();
			}
		}
		return;
	}
	if (SH.want_ip) { // Compartir: añadir una consola por su IP
		SH.want_ip = false;
		char ip[32];
		if (kb_input(_("IP de la otra consola (se muestra en su app Móvil y PC)"), "192.168.", ip, sizeof ip, false, false) && ip[0]) {
			if (share_add_ip(ip))
				toast_icon(_("Conectando con esa IP…"), IC_DEVICES, T.accent);
			else
				toast_icon(_("Esa IP no es válida"), IC_CLOSE, T.danger);
		}
		return;
	}
	if (CLU.want_ren || CLU.want_mkdir) { // la nube: cambiar el nombre o carpeta nueva
		int i = CLU.want_ren - 1;
		bool mk = CLU.want_mkdir;
		CLU.want_ren = 0, CLU.want_mkdir = false;
		char nm[160];
		if (mk) {
			if (kb_input(_("Nombre de la carpeta nueva"), _("Carpeta nueva"), nm, sizeof nm, false, false) && nm[0] && !strpbrk(nm, "/\\:*?\"<>|")) {
				cloud_mkdir(cl_parent(), nm);
				toast_icon(_("Creando la carpeta en OneDrive"), IC_FOLDER, T.accent);
			}
		} else if (i >= 0 && i < CLU.n) {
			CloudItem it = CLU.it[i];
			if (kb_input(_("Nombre nuevo"), it.name, nm, sizeof nm, false, false) && nm[0] && strcmp(nm, it.name)) {
				if (strpbrk(nm, "/\\:*?\"<>|"))
					toast_icon(_("El nombre no puede llevar / \\ : * ? \" < > |"), IC_CLOSE, T.danger);
				else {
					cloud_rename(&it, nm);
					toast_icon(_("Cambiando el nombre en OneDrive"), IC_PEN, T.accent);
				}
			}
		}
		return;
	}
	if (U.want_rename >= 0) {
		int i = U.want_rename;
		U.want_rename = -1;
		char nm[48];
		// vacío: vuelve al nombre automático (el de la red o el modelo)
		if (V.dev[i].used && kb_input(_("Nombre del dispositivo (déjalo vacío para usar el nombre automático)"), V.dev[i].named == NAME_CUSTOM ? V.dev[i].name : "",
		                              nm, sizeof nm, false, false)) {
			state_lock();
			if (G.dev[i].used && !strcmp(G.dev[i].token, V.dev[i].token))
				device_rename(i, nm);
			memcpy(&V, &G, sizeof G);
			state_unlock();
			toast_icon(_("Nombre guardado"), IC_PEN, T.accent2);
		}
		return;
	}
	if (U.want_pin) {
		U.want_pin = false;
		char pin[8];
		if (kb_pin(_("PIN de 4 cifras"), pin, sizeof pin)) {
			state_lock();
			bool ok = pin_set(pin);
			memcpy(&V, &G, sizeof G);
			state_unlock();
			if (ok)
				toast_icon(_("PIN guardado"), IC_KEY, T.accent2);
		}
		return;
	}
	if (install_input())
		return;
	exit_refresh();
	int d = dialog_update();
	if (d >= 0) {
		handle_dialog(g_dialog.ctx, d == 1);
		return;
	}
	if (g_dialog.open)
		return;
	br_poll(); // el navegador cerrado a media carga: se suelta al acabar
	if (CLU.open && (g_kdown & KEY_SELECT) && !CLU.om && !CLU.hm && !CLU.mo && !(vw_cloud_open() && VW.kind == VW_TXT)) { // la nube también: SELECT, al inicio
		if (vw_cloud_open()) // (en el editor, SELECT es «Bloque»)
			vw_close();
		CLU.open = false;
		hm_show();
		return;
	}
	if (br_is_open() || CLU.open || rv_is_open()) // el navegador, la nube y el Lector usan todos los botones (L/R, START…)
		return;
	if (!hm_is_open() && !ox_is_open() && U.app == AP_CONNECT && (U.tab == TAB_ACTIVITY || U.tab == TAB_DEVICES) && (g_kdown & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)))
		U.tab = U.tab == TAB_ACTIVITY ? TAB_DEVICES : TAB_ACTIVITY;
	if (hm_is_open()) { // el inicio usa los suyos (L/R, la cruceta, A, Y); START, salir
		if ((g_kdown & KEY_START) && HM.edit) // editando el inicio, START es «Listo»
			hm_edit_end();
		else if ((g_kdown & KEY_START) && !MU.open && !QRS.open)
			ask_exit();
		return;
	}
	// en el editor de texto, L y R no cambian de pestaña: R edita varias líneas y B cierra
	bool editor = VW.kind == VW_TXT && U.tab == TAB_FILES;
	// atrás: de una subpágina a Ajustes (y la pantalla de arriba vuelve al QR)
	if (U.page != PAGE_MAIN && ((g_kdown & KEY_B) || tap(0, 0, 170, VIEW_Y))) {
		set_back();
	}
	if ((g_kdown & KEY_START) && !(U.tab == TAB_FILES && VW.kind == VW_TXT)) // en el editor, START guarda
		ask_exit();
	if ((g_kdown & KEY_SELECT) && !editor) { // SELECT: al inicio
		QA.open = false;
		hm_show();
	}
}

static aptHookCookie hook;

static void apt_hook(APT_HookType t, void *p)
{
	(void)p;
	if (t == APTHOOK_ONWAKEUP)
		server_restart();
}

static void load_console_name(void)
{
	u16 name[0x10] = {0};
	char n8[48] = "";
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetConfigInfoBlk2(0x1C, 0x000A0000, name);
		cfguExit();
	}
	util_utf16_to_utf8(n8, sizeof n8, name, 10);
	if (n8[0])
		snprintf(G.console, sizeof G.console, "3DS · %s", n8);
	else
		util_strlcpy(G.console, "Nintendo 3DS", sizeof G.console);
}

static void titles_reload(void)
{
	tw_forget();
	tl_start();
}

// cada vuelta: la lista nueva, cuando llega; no mientras haya algo abierto que apunte a uno de la anterior
static void tl_poll(void)
{
	if (!TL.run || !TL.done || g_dialog.open || TT.open || TT.rs_open || UN.busy)
		return;
	if (TL.thr) {
		threadJoin(TL.thr, U64_MAX);
		threadFree(TL.thr);
		TL.thr = NULL;
	}
	TL.run = false;
	const TitleInfo *s = tt_selected();
	u64 keep = s ? s->tid : 0;
	free(TI);
	TI = TL.res, TI_n = TL.n < 0 ? 0 : TL.n;
	TI_play_ok = TL.play_ok;
	TL.res = NULL;
	if (TL.again) {
		TL.again = false;
		tl_start();
	}
	if (!F.titles)
		return;
	ti_fill();
	for (int i = 0; keep && i < F.nv; i++)
		if (F.v[i].kind == FV_ITEM && F.e[F.v[i].idx].tid < (u32)TI_n && TI[F.e[F.v[i].idx].tid].tid == keep)
			F.sel = i;
	if (F.sel >= F.nv)
		F.sel = F.nv - 1;
	if (F.sel < 0)
		F.sel = 0;
	F.target = fminf(F.target, fmaxf(0, F.total - VIEW_H));
	F.info_for = -1;
}

int main(int argc, char **argv)
{
	osSetSpeedupEnable(true);
	romfsInit();
	ptmuInit();
	util_battery_init();
	led_init();
	lcd_init();
	gfx_init();
	state_init();
	config_load();
	i18n_apply(G.lang);
	a11y_apply();
	theme_set(!G.light);
	load_console_name();
	fsx_init();
	trash_init();
	aptHook(&hook, apt_hook, NULL);
	tl_start(); // la lista de títulos, ya en su hilo: al abrir Títulos está lista
	hidSetRepeatParameters(18, 5);

	server_set_enabled(!G.srv_off); // apagado desde Ajustes: se queda apagado al volver a abrir
	server_start();
	upd_init(argc > 0 ? argv[0] : NULL);
	hist_init(); // (antes que las descargas: cada una que acaba se apunta aquí)
	dl_init(); // después de upd_init, que prepara curl
	cloud_init(); // usa el servicio HTTP que arranca dl_init
	ins_init();
	share_init(); // (contesta a otras consolas aunque no se abra Compartir)
	ot_init();    // (abrir otra 3DS desde Conectar)
	news_init();  // los avisos en el menú HOME (y buscar actualizaciones cada 6 horas)
	if (G.upd_auto)
		upd_check();
	U.splash = 0;
	U.qr_anim = G.qr_min ? 0 : 1;
	U.tab = TAB_ACTIVITY; // se abre como siempre, en Actividad
	U.want_rename = -1;

	u64 last_save = util_ms();
	wd_start();
	for (;;) {
		WHERE("aptMainLoop (HOME o reposo)");
		g_wd_pause = true; // (en HOME o en reposo no se dibuja: no es quedarse parada)
		bool run = aptMainLoop();
		g_wd_pause = false;
		if (!run || U.quit)
			break;
		g_frames++;
		g_app_now = hm_is_open() ? -1 : U.app;
		WHERE("leer botones");
		input_update();
		sfx_input(g_kdown, g_krepeat, g_touch.up && !g_touch.drag && !g_touch.long_fired);
		gfx_tick();

		// la copia se rehace si algo cambió, durante las transferencias y cada segundo
		// (para que «conectado ahora» esté al día)
		u64 now = util_ms();
		bool dirty = false;
		WHERE("copiar el estado (espera al servidor)");
		// con la pantalla de espera, sin esperar a otro hilo: si el estado está ocupado, se copia en la vuelta siguiente
		// (sin esperar nunca más de la cuenta a otro hilo: si el estado está ocupado, se dibuja con la copia de antes y se
		// copia en la vuelta siguiente; solo si lleva medio segundo sin poder, se espera)
		if (state_trylock() || (!guard_on() && now - s_copy_t > 500 && (state_lock(), true))) {
			if (G.rev != s_rev || xfer_active() || now - s_copy_t > 1000) {
				memcpy(&V, &G, sizeof G);
				s_rev = G.rev;
				s_copy_t = now;
			}
			dirty = G.dirty_cfg;
			state_unlock();
		}

		WHERE("avisos");
		watch_events();
		s_events_seen = true;
		int upd_was = U.upd.st;
		WHERE("actualizaciones");
		upd_get(&U.upd);
		// actualizada desde un archivo o desde GitHub: se ofrece reiniciar ya (si se abrió como CIA)
		if (U.upd.st == UPD_DONE && upd_was != UPD_DONE)
			un_result_self();
		static int ins_tick;
		WHERE("cola de instalación");
		if (U.ins_pend || ins_busy() || ++ins_tick % 20 == 0) { // la cola solo se copia entera cuando hace falta
			int before = U.ins_pend;
			ins_refresh();
			if (U.ins_pend > before && before == 0)
				U.buttons = true; // se decide con A, X o B
		}
		if (U.upd.st == UPD_AVAILABLE && U.upd_seen != U.upd.rev && !(U.tab == TAB_SETTINGS && U.page == PAGE_UPDATE)) {
			char ttl[64];
			snprintf(ttl, sizeof ttl, _("i3DS %s ya está disponible"), U.upd.latest);
			nt_post(NA_UPD, -1, ttl, _("Instálala desde Ajustes → Actualizaciones."));
		}
		if (U.upd.st == UPD_AVAILABLE)
			U.upd_seen = U.upd.rev;
		WHERE("tapa y reposo");
		lid_and_sleep();
		dl_notify_poll();
		WHERE("Compartir: avisos");
		sh_prompts();
		WHERE("centro de control");
		cc_input();
		nt_input();
		nt_poll();
		WHERE("update");
		update();

		blur_mem();
		WHERE("empezar a dibujar");
		gfx_frame_begin();
		float ntv = nt_step(), ccv = cc_step(); // (con el centro de control o las notificaciones, las dos pantallas se dibujan en una textura y se difuminan)
		float bv = fmaxf(ccv, ntv);
		WHERE("pantalla de arriba");
		if (bv > 0)
			gfx_blur_begin(&CCP.bt, g_top);
		draw_top();
		if (bv > 0)
			cc_top(bv); // (arriba, con los dos: la hora y el tiempo)
		nt_draw_top(); // (las tiras de aviso, encima de todo)
		WHERE("pantalla de abajo");
		if (bv > 0)
			gfx_blur_begin(&CCP.bb, g_bot);
		draw_bottom();
		gfx_view_unshrink();
		zm_draw(); // (abrir o cerrar una app desde su icono)
		cc_draw(ccv); // (encima de todo, en la de abajo)
		nt_draw(ntv);
		WHERE("terminar de dibujar");
		gfx_frame_end();

		if (dirty && now - last_save > 3000 && !xfer_active() && !guard_on()) {
			WHERE("guardar la configuración");
			state_lock();
			config_save();
			state_unlock();
			last_save = now;
		}
	}

	wd_stop();
	if (NT.dirty)
		nt_save();
	if (UN.busy) { // apagando a mitad de desinstalar: se espera a que AM termine
		threadJoin(UN.thr, U64_MAX);
		threadFree(UN.thr);
		aptSetHomeAllowed(true);
	}
	br_exit();
	cloud_exit();
	wx_exit();
	sid_exit();
	sfx_exit(); // (antes de music_exit, que apaga el audio)
	music_exit();
	sc_exit();
	mlib_exit();
	ot_exit();
	news_exit(); // (antes que lo que vigila)
	share_exit();
	dl_exit();
	ops_exit();
	th_exit();
	tw_exit();
	if (TL.thr) {
		threadJoin(TL.thr, U64_MAX);
		threadFree(TL.thr);
	}
	ins_exit();
	upd_exit();
	tex_free(&U.ins_icon);
	server_stop();
	state_lock();
	config_save();
	state_unlock();
	if (U.lid_off && R_SUCCEEDED(gspLcdInit())) {
		GSPLCD_PowerOnAllBacklights();
		gspLcdExit();
	}
	aptUnhook(&hook);
	fsx_exit();
	gfx_exit();
	lcd_exit(); // (el brillo de la consola y su pantalla de arriba, como estaban)
	led_exit(); // (la luz de notificación vuelve a ser del sistema)
	util_battery_exit();
	ptmuExit();
	romfsExit();
	return 0;
}
