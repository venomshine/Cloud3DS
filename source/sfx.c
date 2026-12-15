/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "sfx.h"
#include "music.h"

#include <math.h>
#include <string.h>

#define RATE  22050
#define LANES 2   /* dos canales por sonido, por turnos: uno que se repite no corta al anterior (eso hace «clac») */
#define CH0   16  /* la música usa el 0 */
#define MOVE_GAP_MS 55 /* con la cruceta mantenida, el tic no se vuelve un zumbido */

static struct {
	bool on, up, tried;
	s16 *pcm[SFX_COUNT];
	u32 n[SFX_COUNT];
	ndspWaveBuf wb[SFX_COUNT][LANES];
	int next[SFX_COUNT];
	u64 last_move;
} S;

/* un tono que baja de volumen enseguida: f0 → f1 Hz en ms milisegundos */
static void synth(int k, float f0, float f1, float ms, float vol)
{
	u32 n = (u32)(RATE * ms / 1000);
	s16 *p = linearAlloc(n * sizeof(s16));
	if (!p)
		return;
	float ph = 0;
	for (u32 i = 0; i < n; i++) {
		float t = (float)i / n;
		float f = f0 + (f1 - f0) * t;
		ph += 2 * (float)M_PI * f / RATE;
		float att = fminf(1, i / (RATE * 0.002f)); /* 2 ms de subida: sin chasquido al empezar */
		float env = att * expf(-5.5f * t) * (1 - t);
		float v = sinf(ph) + 0.25f * sinf(2 * ph); /* un poco de segundo armónico: suena a «toque», no a pitido */
		p[i] = (s16)(v * env * vol * 32767 / 1.25f);
	}
	DSP_FlushDataCache(p, n * sizeof(s16));
	S.pcm[k] = p;
	S.n[k] = n;
}

static bool start(void)
{
	if (S.tried)
		return S.up;
	S.tried = true;
	if (!music_audio_up())
		return false;
	synth(SFX_MOVE, 2400, 2100, 14, 0.16f);
	synth(SFX_OK, 880, 1320, 55, 0.22f);
	synth(SFX_BACK, 760, 480, 55, 0.20f);
	synth(SFX_LIFT, 520, 780, 70, 0.20f);
	float mix[12] = {0};
	mix[0] = mix[1] = 1;
	for (int k = 0; k < SFX_COUNT; k++)
		for (int l = 0; l < LANES; l++) {
			int ch = CH0 + k * LANES + l;
			ndspChnReset(ch);
			ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
			ndspChnSetRate(ch, RATE);
			ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
			ndspChnSetMix(ch, mix);
			ndspWaveBuf *w = &S.wb[k][l];
			memset(w, 0, sizeof *w);
			w->data_pcm16 = S.pcm[k];
			w->nsamples = S.n[k];
			w->status = NDSP_WBUF_DONE;
		}
	return S.up = true;
}

void sfx_enable(bool on)
{
	S.on = on;
	if (on)
		start();
}

void sfx_play(int k)
{
	if (!S.on || !S.up || k < 0 || k >= SFX_COUNT || !S.pcm[k])
		return;
	if (k == SFX_MOVE) {
		u64 now = osGetTime();
		if (now - S.last_move < MOVE_GAP_MS)
			return;
		S.last_move = now;
	}
	int l = S.next[k];
	S.next[k] = (l + 1) % LANES;
	int ch = CH0 + k * LANES + l;
	ndspWaveBuf *w = &S.wb[k][l];
	if (w->status == NDSP_WBUF_QUEUED || w->status == NDSP_WBUF_PLAYING)
		ndspChnWaveBufClear(ch);
	w->status = NDSP_WBUF_FREE;
	ndspChnWaveBufAdd(ch, w);
}

void sfx_input(u32 kdown, u32 krepeat, bool tapped)
{
	if (!S.on)
		return;
	if (kdown & KEY_B)
		sfx_play(SFX_BACK);
	else if ((kdown & KEY_A) || tapped)
		sfx_play(SFX_OK);
	else if (krepeat & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))
		sfx_play(SFX_MOVE);
}

void sfx_exit(void)
{
	if (S.up)
		for (int c = 0; c < SFX_COUNT * LANES; c++)
			ndspChnWaveBufClear(CH0 + c);
	for (int k = 0; k < SFX_COUNT; k++)
		if (S.pcm[k])
			linearFree(S.pcm[k]);
	memset(&S, 0, sizeof S);
}
