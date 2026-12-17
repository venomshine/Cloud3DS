/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* La huella de un trozo de audio, en el formato que entiende el servicio de reconocimiento de canciones.
 * Es el mismo método que SongRec (GPL-3, https://github.com/marin-m/SongRec): audio mono de 16 kHz en trozos de
 * 128 muestras, una FFT de 2048 por trozo y, de cada una, los picos de cuatro bandas de frecuencia. */

typedef struct SongSig SongSig;

SongSig *songsig_new(void);
void songsig_free(SongSig *s);
/* más audio (16 bits con signo, mono, 16 000 Hz); lo que no llega a 128 muestras se guarda para la próxima vez */
void songsig_feed(SongSig *s, const int16_t *pcm, size_t n);
/* segundos de audio procesados y picos encontrados hasta ahora */
float songsig_seconds(const SongSig *s);
int songsig_peaks(const SongSig *s);
/* la huella de todo lo procesado, como «data:audio/vnd.shazam.sig;base64,…» (malloc; NULL si no hay memoria) */
char *songsig_uri(const SongSig *s);
