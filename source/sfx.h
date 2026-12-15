/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include <3ds.h>

/* Sonidos de la interfaz (Ajustes › Accesibilidad): clics suaves al moverse,
 * al confirmar y al volver, y un aviso al terminar algo (bien o mal), sintetizados
 * al arrancar (no hay archivos de audio).
 * Usan sus propios canales de ndsp, así que conviven con la música. */

enum { SFX_MOVE, SFX_OK, SFX_BACK, SFX_LIFT,
       SFX_DONE,  /* dos notas que suben: algo terminó bien (una descarga, una instalación) */
       SFX_ERROR, /* dos notas graves: algo no salió */
       SFX_HELLO, /* el arpegio de «Cielo» (el sonido del banner), corto: al abrir la app, con el guiño del logo */
       SFX_COUNT };

void sfx_enable(bool on);   /* al arrancar y al cambiar el ajuste; la primera vez enciende el audio */
void sfx_play(int which);
/* cada vuelta, después de leer la entrada: cruceta, A, B y toques */
void sfx_input(u32 kdown, u32 krepeat, bool tapped);
void sfx_exit(void);        /* antes de music_exit (que apaga ndsp) */
