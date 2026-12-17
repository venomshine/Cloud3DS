/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 *
 * El algoritmo y el formato de la huella siguen a SongRec (GPL-3), de Marin M.: https://github.com/marin-m/SongRec
 */
#include "songsig.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define NBIN 1025
#define MAXP 2048 // picos por banda (de sobra para 12 segundos)

typedef struct {
	uint32_t pass;
	uint16_t mag, bin;
} Peak;

struct SongSig {
	int16_t ring[2048];
	int ring_i;
	int16_t pend[128];
	int npend;
	float win[2048];
	float re[2048], im[2048];
	float cosv[1024], sinv[1024];
	uint16_t rev[2048];
	float fft[256][NBIN];
	float spread[256][NBIN];
	uint8_t fft_i, spread_i;
	uint32_t done; // trozos procesados
	uint32_t samples;
	Peak peaks[4][MAXP];
	int np[4];
};

SongSig *songsig_new(void)
{
	SongSig *s = calloc(1, sizeof *s);
	if (!s)
		return NULL;
	// la ventana de Hann de 2050 puntos sin los ceros de los extremos
	for (int i = 0; i < 2048; i++)
		s->win[i] = (float)(0.5 - 0.5 * cos(2 * M_PI * (i + 1) / 2049.0));
	for (int i = 0; i < 1024; i++)
		s->cosv[i] = (float)cos(-2 * M_PI * i / 2048.0), s->sinv[i] = (float)sin(-2 * M_PI * i / 2048.0);
	for (int i = 0; i < 2048; i++) {
		int r = 0;
		for (int b = 0; b < 11; b++)
			r |= ((i >> b) & 1) << (10 - b);
		s->rev[i] = (uint16_t)r;
	}
	return s;
}

void songsig_free(SongSig *s)
{
	free(s);
}

// FFT compleja de 2048 (radix 2, sin recursión) sobre re/im
static void fft2048(SongSig *s)
{
	float *re = s->re, *im = s->im;
	for (int i = 0; i < 2048; i++) {
		int j = s->rev[i];
		if (j > i) {
			float t = re[i];
			re[i] = re[j], re[j] = t;
			t = im[i];
			im[i] = im[j], im[j] = t;
		}
	}
	for (int len = 2; len <= 2048; len <<= 1) {
		int half = len >> 1, step = 2048 / len;
		for (int i = 0; i < 2048; i += len)
			for (int k = 0; k < half; k++) {
				float wr = s->cosv[k * step], wi = s->sinv[k * step];
				int a = i + k, b = a + half;
				float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
				re[b] = re[a] - xr, im[b] = im[a] - xi;
				re[a] += xr, im[a] += xi;
			}
	}
}

static void do_fft(SongSig *s, const int16_t *b)
{
	memcpy(s->ring + s->ring_i, b, 128 * sizeof *b);
	s->ring_i = (s->ring_i + 128) & 2047;
	for (int i = 0; i < 2048; i++)
		s->re[i] = s->ring[(i + s->ring_i) & 2047] * s->win[i], s->im[i] = 0;
	fft2048(s);
	float *o = s->fft[s->fft_i];
	for (int i = 0; i < NBIN; i++) {
		float v = (s->re[i] * s->re[i] + s->im[i] * s->im[i]) / (float)(1 << 17);
		o[i] = v > 1e-10f ? v : 1e-10f;
	}
	s->fft_i++;
}

static void do_spread(SongSig *s)
{
	const float *src = s->fft[(uint8_t)(s->fft_i - 1)];
	float *sp = s->spread[s->spread_i];
	memcpy(sp, src, sizeof s->spread[0]);
	for (int p = 0; p <= 1022; p++) {
		float m = sp[p];
		if (sp[p + 1] > m)
			m = sp[p + 1];
		if (sp[p + 2] > m)
			m = sp[p + 2];
		sp[p] = m;
	}
	static const int back[3] = {1, 3, 6};
	for (int k = 0; k < 3; k++) {
		float *f = s->spread[(uint8_t)(s->spread_i - back[k])];
		for (int p = 0; p < NBIN; p++)
			if (sp[p] > f[p])
				f[p] = sp[p];
	}
	s->spread_i++;
}

static float lmag(float v)
{
	return logf(v > 1.0f / 64 ? v : 1.0f / 64) * 1477.3f + 6144.0f;
}

static void do_peaks(SongSig *s)
{
	const float *f46 = s->fft[(uint8_t)(s->fft_i - 46)];
	const float *f49 = s->spread[(uint8_t)(s->spread_i - 49)];
	static const int nb[8] = {-10, -7, -4, -3, 1, 2, 5, 8};
	static const int other[14] = {-53, -45, 165, 172, 179, 186, 193, 200, 214, 221, 228, 235, 242, 249};
	for (int bin = 10; bin <= 1014; bin++) {
		float v = f46[bin];
		if (!(v >= 1.0f / 64 && v >= f49[bin - 1]))
			continue;
		float mx = 0;
		for (int k = 0; k < 8; k++)
			if (f49[bin + nb[k]] > mx)
				mx = f49[bin + nb[k]];
		if (!(v > mx))
			continue;
		for (int k = 0; k < 14; k++) {
			float o = s->spread[(uint8_t)((int)s->spread_i + other[k])][bin - 1];
			if (o > mx)
				mx = o;
		}
		if (!(v > mx))
			continue;
		float m = lmag(v), mb = lmag(f46[bin - 1]), ma = lmag(f46[bin + 1]);
		float v1 = m * 2 - mb - ma, v2 = (ma - mb) * 32 / v1;
		uint16_t cbin = (uint16_t)(int)(bin * 64 + v2);
		float hz = cbin * (16000.0f / 2 / 1024 / 64);
		int band = hz < 250 ? -1 : hz < 520 ? 0 : hz < 1450 ? 1 : hz < 3500 ? 2 : hz <= 5500 ? 3 : -1;
		if (band < 0 || s->np[band] >= MAXP)
			continue;
		s->peaks[band][s->np[band]++] = (Peak){s->done - 46, (uint16_t)m, cbin};
	}
}

static void chunk(SongSig *s, const int16_t *b)
{
	do_fft(s, b);
	do_spread(s);
	s->done++;
	s->samples += 128;
	if (s->done >= 46)
		do_peaks(s);
}

void songsig_feed(SongSig *s, const int16_t *pcm, size_t n)
{
	while (n) {
		size_t k = 128 - s->npend;
		if (k > n)
			k = n;
		memcpy(s->pend + s->npend, pcm, k * sizeof *pcm);
		s->npend += (int)k, pcm += k, n -= k;
		if (s->npend == 128)
			chunk(s, s->pend), s->npend = 0;
	}
}

float songsig_seconds(const SongSig *s)
{
	return s->samples / 16000.0f;
}

int songsig_peaks(const SongSig *s)
{
	return s->np[0] + s->np[1] + s->np[2] + s->np[3];
}

static void w32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}

char *songsig_uri(const SongSig *s)
{
	size_t cap = 56;
	for (int b = 0; b < 4; b++)
		cap += 8 + (size_t)s->np[b] * 10 + 4;
	uint8_t *buf = calloc(1, cap);
	if (!buf)
		return NULL;
	w32(buf + 0, 0xcafe2580);
	w32(buf + 12, 0x94119c00);
	w32(buf + 28, 3u << 27); // 16 000 Hz
	w32(buf + 40, s->samples + (uint32_t)(16000 * 0.24f));
	w32(buf + 44, (15u << 19) + 0x40000);
	w32(buf + 48, 0x40000000);
	size_t at = 56;
	for (int b = 0; b < 4; b++) {
		if (!s->np[b])
			continue;
		size_t hd = at, len = 0;
		at += 8;
		uint32_t pass = 0;
		for (int i = 0; i < s->np[b]; i++) {
			const Peak *p = &s->peaks[b][i];
			if (p->pass - pass >= 255) {
				buf[at++] = 0xff;
				w32(buf + at, p->pass);
				at += 4;
				pass = p->pass;
			}
			buf[at++] = (uint8_t)(p->pass - pass);
			buf[at++] = (uint8_t)p->mag, buf[at++] = (uint8_t)(p->mag >> 8);
			buf[at++] = (uint8_t)p->bin, buf[at++] = (uint8_t)(p->bin >> 8);
			pass = p->pass;
		}
		len = at - hd - 8;
		w32(buf + hd, 0x60030040 + b);
		w32(buf + hd + 4, (uint32_t)len);
		while ((at - hd - 8) % 4)
			buf[at++] = 0;
	}
	w32(buf + 8, (uint32_t)(at - 48));
	w32(buf + 52, (uint32_t)(at - 48));
	w32(buf + 4, (uint32_t)crc32(0, buf + 8, (uInt)(at - 8)));
	static const char PRE[] = "data:audio/vnd.shazam.sig;base64,";
	static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char *out = malloc(sizeof PRE + (at + 2) / 3 * 4 + 1);
	if (out) {
		char *o = out + sizeof PRE - 1;
		memcpy(out, PRE, sizeof PRE - 1);
		for (size_t i = 0; i < at; i += 3) {
			uint32_t v = (uint32_t)buf[i] << 16 | (i + 1 < at ? (uint32_t)buf[i + 1] << 8 : 0) | (i + 2 < at ? buf[i + 2] : 0);
			*o++ = T[v >> 18 & 63], *o++ = T[v >> 12 & 63];
			*o++ = i + 1 < at ? T[v >> 6 & 63] : '=';
			*o++ = i + 2 < at ? T[v & 63] : '=';
		}
		*o = 0;
	}
	free(buf);
	return out;
}
