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
#include <stdint.h>

#define APP_NAME     "i3DS"
#define APP_VERSION  "1.2.0"
#define APP_DIR      "sdmc:/3ds/i3DS"
#define APP_DIR_OLD  "sdmc:/3ds/Cloud3DS" /* la de antes: al abrir se pasa lo que tenga a APP_DIR (state.c) */
#define DL_DIR       "/Downloads" /* todo lo descargado (enlaces, QR, la nube, el navegador, FBI): la app Descargas */
#define CONFIG_PATH  APP_DIR "/config.json"
#define LOG_PATH     APP_DIR "/net.log"

#define LINK_GITHUB  "https://github.com/venomshine"
#define LINK_DISCORD "https://discord.com/invite/yVKp8JwV4e"
#define LINK_KOFI    "https://ko-fi.com/venomshine"
#define LINK_ISSUES  "https://github.com/venomshine/Cloud3DS/issues/new" /* informar de un problema */

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
