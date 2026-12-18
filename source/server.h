/*
 * Cloud3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Servidor HTTP de la consola: página web + API de archivos.
 * Corre en su propio hilo; publica su estado en G (state.h). */

void server_start(void);
void server_stop(void);
void server_restart(void); /* p. ej. al despertar de la suspensión */
/* apagado: deja de escuchar y de anunciarse (cloud3ds.local); la red sigue para la nube y las descargas */
void server_set_enabled(bool on);

/* Archivos → «Enviar a dispositivos»: lo que la consola le manda a un móvil o PC (su token). La web de ese dispositivo
 * lo ve al mirar si hay novedades y ofrece descargarlo. names: los nombres, uno por línea, dentro de dir */
void server_inbox_set(const char *tok, const char *dir, const char *names);
