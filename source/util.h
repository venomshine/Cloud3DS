/*
 * i3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/i3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"
#include <stddef.h>

/* Tiempo */
u64  util_ms(void);                       /* milisegundos desde el arranque */
void util_fmt_today(char *out, size_t n); /* «sáb 18 oct», «Sat, Oct 18», «10/18(土)» */
void util_fmt_now(char *out, size_t n);   /* «14:30» */
void util_fmt_today_long(char *out, size_t n); /* «miércoles, 16 de diciembre» */
void util_fmt_hm(char *out, size_t n, u64 unix_s);
void util_fmt_when(char *out, size_t n, u64 unix_s); /* "Hoy 14:30", "Ayer", "15 oct" */
u64  util_unix_now(void);

/* Tamaños y velocidades */
void util_fmt_size(char *out, size_t n, u64 bytes);
void util_fmt_speed(char *out, size_t n, u64 bytes_per_s);
void util_fmt_eta(char *out, size_t n, u64 secs);

/* Batería y Wi-Fi */
void util_battery_init(void);
void util_battery_exit(void);
bool util_mcu(void);            /* hay acceso a mcu::HWC (la batería exacta y la luz de notificación) */
/* ptm está leyendo el registro de actividad (titles_playtime): entonces no contesta a nada más, y la interfaz,
 * si le preguntaba por la tapa o la batería, se quedaba parada esperándole */
extern volatile bool g_ptm_busy;
int  util_battery(bool *charging); /* porcentaje 0-100, cacheado 5 s */
u32  util_ip(void);                /* 0 si no hay Wi-Fi */
int  util_wifi_status(void);       /* ACU_GetStatus: 1 sin conexión, 3 conectado; -1 si no se pudo leer */

/* Cadenas */
void util_rand_bytes(void *buf, size_t n);
void util_rand_hex(char *out, int nchars);
size_t util_strlcpy(char *dst, const char *src, size_t n);
int  util_url_decode(char *s);    /* en el sitio; -1 si mal formado */
void util_utf16_to_utf8(char *out, size_t n, const u16 *in, size_t max_in);
bool util_utf8_valid(const char *s);

/* Registro de diagnóstico en la SD */
/* la ruta para abrirla: las de la SD («/…») con «sdmc:» delante; las que ya traen su disco («nube:/…»), tal cual */
void util_sdpath(char *out, size_t n, const char *path);
void util_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* vigilante de la interfaz: si deja de dibujar más de medio segundo, lo apunta en el registro con dónde estaba
 * (g_where, que la interfaz va poniendo) y cuánto duró. g_wd_pause: esperas que no cuentan (HOME, reposo, teclado) */
extern volatile const char *g_where;
extern volatile bool g_wd_pause;
extern volatile u32 g_frames;
#define WHERE(s) (g_where = (s))
void wd_start(void);
void wd_stop(void);

/* base64 (también la variante de URL) a bytes; out con sitio para n*3/4. Devuelve cuántos */
size_t util_b64_decode(const char *in, size_t n, u8 *out);

/* portapapeles de texto, común a todas las aplicaciones (un enlace copiado en el Navegador se pega en Descargar…) */
void clip_set_text(const char *s);
const char *clip_text(void);   /* "" si está vacío */
