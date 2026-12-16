/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* Reproductor de música: MP3, OGG (Vorbis) y WAV, en su propio hilo, así
 * sigue sonando mientras se usa el resto (y con la tapa cerrada). La carpeta
 * es la lista. El audio usa el firmware DSP de la consola si está en
 * /3ds/dspfirm.cdc y, si no, OpenDSP (libre), que va dentro de la app.
 * Una ruta «sc:<id>» es una canción de SoundCloud (sc.h), en streaming. */

enum { MU_OFF, MU_PLAY, MU_PAUSE, MU_ERROR };
enum { MR_OFF, MR_ALL, MR_ONE };

typedef struct {
	int  st;
	char dir[512], name[256];
	char title[128], artist[128];
	int  idx, n;          /* cuál de la lista y cuántas hay */
	u32  pos_ms, dur_ms;
	bool shuffle;
	int  repeat;          /* MR_* */
	float level;          /* 0-1: lo fuerte que suena ahora (para la onda) */
	u32  track;           /* cambia con cada canción (la carátula) */
	u32  cover_rev;       /* cambia cuando llega la carátula (SoundCloud: después de empezar) */
	char err[32];         /* «no_dsp», «bad_file»… */
	bool loading;         /* SoundCloud: esperando a que llegue el audio */
	int  left;            /* cuántas quedan por sonar después de esta */
} MusicState;

bool music_is_audio(const char *name);
/* enciende el audio (ndsp) si aún no lo está, con el mismo firmware que la música; desde el hilo principal */
bool music_audio_up(void);
/* empieza por start, con names (de dir) como lista. Con dir "", names son rutas enteras (de carpetas distintas) */
bool music_play(const char *dir, char (*names)[256], int n, int start);
/* añadir al final de la lista que suena, sin cortarla (las que ya estén, no); cuántas se añadieron */
int  music_append(char (*names)[256], int n);
void music_toggle(void);
void music_next(void);
void music_prev(void);
void music_stop(void);
void music_seek(u32 ms); /* ir a esa parte de la canción */
void music_shuffle(void);
void music_set_shuffle(bool on); /* para la próxima lista (music_play): sin reordenar la que suena */
void music_repeat(void);
void music_get(MusicState *s);
bool music_playing(void);  /* sonando (no en pausa) */
/* la que sonará después (su nombre en la lista); false si no hay (la última, o repetir una) */
bool music_next_name(char *out, size_t n);
/* las que sonarán después, en orden (como mucho max); cuántas */
int  music_queue(char (*out)[256], int max);
/* la carátula de la canción actual, si la trae (RGBA, malloc); *track dice de cuál */
bool music_cover(u8 **rgba, int *w, int *h, u32 *track);
/* ecualizador: el preset (MU_EQ_*), guardado en la SD; se aplica desde el siguiente búfer */
enum { MU_EQ_NORMAL, MU_EQ_BASS, MU_EQ_ROCK, MU_EQ_POP, MU_EQ_ELECTRONIC, MU_EQ_HIPHOP, MU_EQ_VOCAL, MU_EQ_ACOUSTIC, MU_EQ_CUSTOM, MU_EQ_N };
int  music_eq(void);
void music_set_eq(int preset);
/* el personalizado: cinco bandas de -12 a +12 dB (se oye al momento; music_eq_save lo guarda) */
void music_eq_custom(s8 out[5]);
void music_set_eq_custom(const s8 g[5]);
void music_eq_save(void);
void music_eq_gains(int preset, s8 out[5]); /* las de cualquier preset (para dibujarlas) */
/* cada vuelta: con la tapa cerrada y música, el DSP despierto y, sin auriculares, la salida por los altavoces */
void music_lid(bool closed);
void music_exit(void);
