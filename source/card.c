/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "card.h"
#include "qrcodegen.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb/stb_truetype.h"
#pragma GCC diagnostic pop
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#ifndef CARD_FONT_DIR
#define CARD_FONT_DIR "romfs:/fonts"
#endif

/* ---- el lienzo: RGBA en memoria, todo con bordes suaves (la cobertura de cada píxel por su distancia al borde) */
typedef struct {
	u8 *px;
	int w, h;
} Cv;

static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static inline void blend(Cv *c, int x, int y, u32 rgb, float a)
{
	if (a <= 0.003f || x < 0 || y < 0 || x >= c->w || y >= c->h)
		return;
	u8 *p = c->px + ((size_t)y * c->w + x) * 4;
	float r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
	p[0] = (u8)(p[0] + (r - p[0]) * a + 0.5f);
	p[1] = (u8)(p[1] + (g - p[1]) * a + 0.5f);
	p[2] = (u8)(p[2] + (b - p[2]) * a + 0.5f);
	p[3] = 255;
}

/* distancia con signo a un rectángulo de esquinas redondas (negativa dentro) */
static float sd_rrect(float px, float py, float x, float y, float w, float h, float r)
{
	float cx = x + w / 2, cy = y + h / 2;
	float qx = fabsf(px - cx) - (w / 2 - r), qy = fabsf(py - cy) - (h / 2 - r);
	float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
	float in = qx > qy ? qx : qy;
	return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static void fill_rrect(Cv *c, float x, float y, float w, float h, float r, u32 rgb, float a)
{
	int x0 = (int)floorf(x) - 1, y0 = (int)floorf(y) - 1, x1 = (int)ceilf(x + w) + 1, y1 = (int)ceilf(y + h) + 1;
	for (int yy = y0; yy < y1; yy++)
		for (int xx = x0; xx < x1; xx++) {
			float d = sd_rrect(xx + 0.5f, yy + 0.5f, x, y, w, h, r);
			if (d < 0.5f)
				blend(c, xx, yy, rgb, a * clamp01(0.5f - d));
		}
}

static void stroke_rrect(Cv *c, float x, float y, float w, float h, float r, float lw, u32 rgb, float a)
{
	int x0 = (int)floorf(x) - 2, y0 = (int)floorf(y) - 2, x1 = (int)ceilf(x + w) + 2, y1 = (int)ceilf(y + h) + 2;
	for (int yy = y0; yy < y1; yy++)
		for (int xx = x0; xx < x1; xx++) {
			float d = fabsf(sd_rrect(xx + 0.5f, yy + 0.5f, x + lw / 2, y + lw / 2, w - lw, h - lw, r - lw / 2));
			if (d < lw / 2 + 0.5f)
				blend(c, xx, yy, rgb, a * clamp01(lw / 2 + 0.5f - d));
		}
}

/* sombra suave debajo de una tarjeta */
static void shadow_rrect(Cv *c, float x, float y, float w, float h, float r, float blur, float dy, float a)
{
	y += dy;
	int x0 = (int)(x - blur) - 1, y0 = (int)(y - blur) - 1, x1 = (int)(x + w + blur) + 1, y1 = (int)(y + h + blur) + 1;
	for (int yy = y0; yy < y1; yy++)
		for (int xx = x0; xx < x1; xx++) {
			float d = sd_rrect(xx + 0.5f, yy + 0.5f, x, y, w, h, r);
			float t = clamp01(0.5f - d / (2 * blur));
			blend(c, xx, yy, 0, a * t * t * (3 - 2 * t));
		}
}

static void fill_circle(Cv *c, float cx, float cy, float r, u32 rgb, float a)
{
	fill_rrect(c, cx - r, cy - r, 2 * r, 2 * r, r, rgb, a);
}

/* ---- texto: Liberation Sans (la de la app), con stb_truetype */
static stbtt_fontinfo s_font[2];
static u8 *s_ttf[2];

static bool font_load(void)
{
	static const char *const name[2] = {CARD_FONT_DIR "/LiberationSans-Regular.ttf", CARD_FONT_DIR "/LiberationSans-Bold.ttf"};
	for (int i = 0; i < 2; i++) {
		if (s_ttf[i])
			continue;
		FILE *f = fopen(name[i], "rb");
		if (!f)
			return false;
		fseek(f, 0, SEEK_END);
		long l = ftell(f);
		fseek(f, 0, SEEK_SET);
		u8 *b = l > 0 ? malloc(l) : NULL;
		bool ok = b && fread(b, 1, l, f) == (size_t)l;
		fclose(f);
		if (!ok || !stbtt_InitFont(&s_font[i], b, stbtt_GetFontOffsetForIndex(b, 0))) {
			free(b);
			return false;
		}
		s_ttf[i] = b;
	}
	return true;
}

static int utf8_next(const char **s)
{
	const u8 *p = (const u8 *)*s;
	int c = *p++, n = 0;
	if (c >= 0xF0)
		c &= 7, n = 3;
	else if (c >= 0xE0)
		c &= 15, n = 2;
	else if (c >= 0xC0)
		c &= 31, n = 1;
	while (n-- && (*p & 0xC0) == 0x80)
		c = c << 6 | (*p++ & 63);
	*s = (const char *)p;
	return c;
}

static float text_w(int bold, float px, const char *s)
{
	stbtt_fontinfo *f = &s_font[bold];
	float sc = stbtt_ScaleForPixelHeight(f, px), w = 0;
	int prev = 0;
	while (*s) {
		int cp = utf8_next(&s), adv, lsb;
		stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
		if (prev)
			w += sc * stbtt_GetCodepointKernAdvance(f, prev, cp);
		w += sc * adv;
		prev = cp;
	}
	return w;
}

/* y: la parte de arriba de la línea */
static void text_draw(Cv *c, int bold, float px, float x, float y, const char *s, u32 rgb, float a)
{
	stbtt_fontinfo *f = &s_font[bold];
	float sc = stbtt_ScaleForPixelHeight(f, px);
	int asc, desc, gap;
	stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
	float base = y + asc * sc;
	int prev = 0;
	static u8 g[160 * 160];
	while (*s) {
		int cp = utf8_next(&s), adv, lsb;
		if (prev)
			x += sc * stbtt_GetCodepointKernAdvance(f, prev, cp);
		stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
		int x0, y0, x1, y1;
		float fx = x - floorf(x);
		stbtt_GetCodepointBitmapBoxSubpixel(f, cp, sc, sc, fx, 0, &x0, &y0, &x1, &y1);
		int gw = x1 - x0, gh = y1 - y0;
		if (gw > 0 && gh > 0 && gw <= 160 && gh <= 160) {
			stbtt_MakeCodepointBitmapSubpixel(f, g, gw, gh, gw, sc, sc, fx, 0, cp);
			int ox = (int)floorf(x) + x0, oy = (int)floorf(base) + y0;
			for (int j = 0; j < gh; j++)
				for (int i = 0; i < gw; i++)
					if (g[j * gw + i])
						blend(c, ox + i, oy + j, rgb, a * g[j * gw + i] / 255.0f);
		}
		x += sc * adv;
		prev = cp;
	}
}

/* un texto en hasta maxl líneas de ancho w (cortando por palabras; la última con «…» si no cabe); devuelve las líneas */
static int text_wrap(Cv *c, int bold, float px, float x, float y, float w, float lh, int maxl, const char *s, u32 rgb, float a)
{
	char line[256], word[256];
	int nl = 0;
	bool cut = false;
	line[0] = 0;
	const char *p = s;
	while (*p && nl < maxl) {
		while (*p == ' ')
			p++;
		size_t k = strcspn(p, " ");
		if (k >= sizeof word)
			k = sizeof word - 1;
		memcpy(word, p, k), word[k] = 0;
		p += k;
		char t[512];
		snprintf(t, sizeof t, "%s%s%s", line, line[0] ? " " : "", word);
		if (text_w(bold, px, t) <= w || !line[0]) {
			size_t tl = strlen(t);
			if (tl >= sizeof line)
				tl = sizeof line - 1;
			memcpy(line, t, tl), line[tl] = 0;
			// una palabra sola más ancha que la línea (un nombre de archivo largo): se parte por letras
			while (text_w(bold, px, line) > w && nl < maxl - 1) {
				size_t pos = strlen(line);
				char head[256];
				do {
					do
						pos--;
					while (pos && (line[pos] & 0xC0) == 0x80);
					memcpy(head, line, pos), head[pos] = 0;
				} while (pos && text_w(bold, px, head) > w);
				if (!pos)
					break;
				text_draw(c, bold, px, x, y + nl * lh, head, rgb, a);
				nl++;
				memmove(line, line + pos, strlen(line + pos) + 1);
			}
			continue;
		}
		if (nl == maxl - 1) {
			cut = true;
			break;
		}
		text_draw(c, bold, px, x, y + nl * lh, line, rgb, a);
		nl++;
		snprintf(line, sizeof line, "%s", word);
	}
	if (line[0] && nl < maxl) {
		bool more = cut || *p != 0;
		if (more || text_w(bold, px, line) > w) { // no cabe todo: «…» al final
			char t[300];
			size_t l = strlen(line);
			for (;;) {
				snprintf(t, sizeof t, "%.*s…", (int)l, line);
				if (text_w(bold, px, t) <= w || !l)
					break;
				do
					l--;
				while (l && (line[l] & 0xC0) == 0x80);
			}
			text_draw(c, bold, px, x, y + nl * lh, t, rgb, a);
		} else
			text_draw(c, bold, px, x, y + nl * lh, line, rgb, a);
		nl++;
	}
	return nl;
}

/* ---- el logo de i3DS, como en la web (el mismo dibujo de 48 × 48): la ficha blanca y la consola negra */
static void logo(Cv *c, float x, float y, float s)
{
	float k = s / 48;
#define LX(v) (x + (v) * k)
#define LY(v) (y + (v) * k)
	const u32 W = 0xF7F7F9, B = 0x111111;
	fill_rrect(c, LX(0), LY(0), 48 * k, 48 * k, 10.5f * k, 0xC8C8CE, 1);
	fill_rrect(c, LX(0.6f), LY(0.6f), 46.8f * k, 46.8f * k, 10 * k, W, 1);
	fill_rrect(c, LX(9.6f), LY(24.52f), 28.8f * k, 13.3f * k, 3.74f * k, B, 1);
	fill_rrect(c, LX(9.6f), LY(24.52f), 28.8f * k, 9.56f * k, 0, B, 1);
	fill_rrect(c, LX(10.9f), LY(22.15f), 26.2f * k, 4.39f * k, 1.58f * k, W, 1);
	fill_rrect(c, LX(9.6f), LY(10.18f), 28.8f * k, 12.76f * k, 3.74f * k, B, 1);
	fill_rrect(c, LX(9.6f), LY(13.92f), 28.8f * k, 9.02f * k, 0, B, 1);
	fill_rrect(c, LX(12.48f), LY(22.15f), 23.04f * k, 2.81f * k, 0.79f * k, B, 1);
	fill_circle(c, LX(37.32f), LY(11.26f), 4.32f * k, W, 1);
#undef LX
#undef LY
}

/* ---- el QR: negro sobre blanco, con corrección alta y el logo en el centro */
static bool qr(Cv *c, const char *url, float x, float y, float s, float r)
{
	static uint8_t q[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
	bool hi = qrcodegen_encodeText(url, tmp, q, qrcodegen_Ecc_HIGH, 2, 40, qrcodegen_Mask_AUTO, true);
	if (!hi && !qrcodegen_encodeText(url, tmp, q, qrcodegen_Ecc_LOW, 2, 40, qrcodegen_Mask_AUTO, true))
		return false;
	fill_rrect(c, x, y, s, s, r, 0xFFFFFF, 1);
	int n = qrcodegen_getSize(q);
	float pad = s * 0.075f, m = (s - 2 * pad) / n;
	int h0 = hi ? (int)(n * 0.36f) : n, h1 = hi ? n - h0 : n;
	const u32 ink = 0x111111;
	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++) {
			bool finder = (i < 7 && j < 7) || (i >= n - 7 && j < 7) || (i < 7 && j >= n - 7);
			if (finder || (i >= h0 && i < h1 && j >= h0 && j < h1) || !qrcodegen_getModule(q, i, j))
				continue;
			fill_rrect(c, x + pad + i * m + m * 0.06f, y + pad + j * m + m * 0.06f, m * 0.88f, m * 0.88f, m * 0.3f, ink, 1);
		}
	// los tres ojos, algo redondeados (no mucho: los lectores los buscan cuadrados)
	const int E[3][2] = {{0, 0}, {n - 7, 0}, {0, n - 7}};
	for (int e = 0; e < 3; e++) {
		float ex = x + pad + E[e][0] * m, ey = y + pad + E[e][1] * m;
		fill_rrect(c, ex, ey, 7 * m, 7 * m, 0.5f * m, ink, 1);
		fill_rrect(c, ex + m, ey + m, 5 * m, 5 * m, 0.3f * m, 0xFFFFFF, 1);
		fill_rrect(c, ex + 2 * m, ey + 2 * m, 3 * m, 3 * m, 0.2f * m, ink, 1);
	}
	if (hi) {
		float hs = (h1 - h0) * m * 0.92f, cx = x + pad + (h0 + h1) / 2.0f * m;
		logo(c, cx - hs / 2, y + pad + (h0 + h1) / 2.0f * m - hs / 2, hs);
	}
	return true;
}

u8 *card_render(const CardInfo *ci, int w, int h)
{
	if (!font_load())
		return NULL;
	Cv c = {malloc((size_t)w * h * 4), w, h};
	if (!c.px)
		return NULL;
	const float s = w / 600.0f;
	const bool dk = ci->dark;
	const u32 bg = dk ? 0x000000 : 0xF2F2F7, surf = dk ? 0x1C1C1E : 0xFFFFFF, text = dk ? 0xFFFFFF : 0x000000,
	          t2 = dk ? 0xAEAEB2 : 0x48484D, t3 = dk ? 0x98989F : 0x636366, div = dk ? 0x38383A : 0xC6C6C8;
	// el fondo, con un brillo suave arriba a la izquierda (como el cristal de la app)
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			u8 *p = c.px + ((size_t)y * w + x) * 4;
			float dx = (x - 0.25f * w) / (0.75f * w), dy = (y + 0.05f * h) / (0.8f * h), d = sqrtf(dx * dx + dy * dy);
			float g = clamp01(1 - d);
			g = g * g * (dk ? 0.10f : 0.65f);
			p[0] = (u8)(((bg >> 16) & 255) + (255 - ((bg >> 16) & 255)) * g);
			p[1] = (u8)(((bg >> 8) & 255) + (255 - ((bg >> 8) & 255)) * g);
			p[2] = (u8)((bg & 255) + (255 - (bg & 255)) * g);
			p[3] = 255;
		}
	// cabecera: el logo y «i3DS»; a la derecha, la fecha
	logo(&c, 26 * s, 26 * s, 28 * s);
	text_draw(&c, 0, 25 * s, 62 * s, 26 * s, "i3DS", text, 1);
	float dw = text_w(0, 13 * s, ci->date);
	text_draw(&c, 0, 13 * s, w - 30 * s - dw, 33 * s, ci->date, t3, 1);
	// el QR
	const float Q = 316 * s, qx = 28 * s, qy = 74 * s;
	shadow_rrect(&c, qx, qy, Q, Q, 26 * s, 10 * s, 4 * s, dk ? 0.5f : 0.12f);
	qr(&c, ci->url, qx, qy, Q, 26 * s);
	if (!dk)
		stroke_rrect(&c, qx, qy, Q, Q, 26 * s, 1 * s, 0x000000, 0.08f);
	// a la derecha, qué es, en su tarjeta
	const float px = qx + Q + 16 * s, pw = w - 28 * s - px;
	shadow_rrect(&c, px, qy, pw, Q, 22 * s, 8 * s, 3 * s, dk ? 0.4f : 0.08f);
	fill_rrect(&c, px, qy, pw, Q, 22 * s, surf, 1);
	if (dk)
		stroke_rrect(&c, px, qy, pw, Q, 22 * s, 1 * s, 0xFFFFFF, 0.10f);
	const float tx = px + 20 * s, tw = pw - 40 * s;
	float y = qy + 22 * s;
	text_draw(&c, 1, 11 * s, tx, y, ci->kind, t3, 1);
	y += 22 * s;
	int nl = text_wrap(&c, 0, 30 * s, tx, y, tw, 33 * s, 3, ci->title, text, 1);
	y += nl * 33 * s + 8 * s;
	if (ci->file && ci->file[0]) {
		nl = text_wrap(&c, 0, 14 * s, tx, y, tw, 17 * s, 2, ci->file, t2, 1);
		y += nl * 17 * s + 4 * s;
	}
	text_wrap(&c, 0, 14 * s, tx, y, tw, 17 * s, 2, ci->meta, t2, 1);
	// abajo: qué hacer con él
	const float hy = qy + Q - 20 * s - 3 * 16 * s;
	fill_rrect(&c, tx, hy - 12 * s, tw, 1 * s, 0, div, 1);
	text_wrap(&c, 0, 13 * s, tx, hy, tw, 16 * s, 3, ci->hint, t2, 1);
	// el pie
	float fw = text_w(0, 12 * s, ci->foot);
	text_draw(&c, 0, 12 * s, (w - fw) / 2, h - 32 * s, ci->foot, t3, 1);
	return c.px;
}

/* ---- PNG: RGB de 8 bits, cada fila sin filtro, comprimido con zlib */
static void be32w(u8 *p, u32 v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }

static bool chunk(FILE *f, const char *type, const u8 *data, u32 n)
{
	u8 hd[8];
	be32w(hd, n);
	memcpy(hd + 4, type, 4);
	uLong crc = crc32(0, hd + 4, 4);
	if (n)
		crc = crc32(crc, data, n);
	u8 cr[4];
	be32w(cr, (u32)crc);
	return fwrite(hd, 1, 8, f) == 8 && (!n || fwrite(data, 1, n, f) == n) && fwrite(cr, 1, 4, f) == 4;
}

bool card_save_png(const u8 *rgba, int w, int h, const char *path)
{
	// fila a fila (sin copiar la imagen entera: en la 3DS la memoria va justa); lo comprimido, en un búfer que crece
	z_stream zs;
	memset(&zs, 0, sizeof zs);
	if (deflateInit(&zs, 6) != Z_OK)
		return false;
	u8 *row = malloc((size_t)w * 3 + 1), *z = NULL;
	size_t zn = 0, zcap = 0;
	bool ok = row != NULL;
	for (int y = 0; ok && y <= h; y++) {
		if (y < h) {
			u8 *o = row;
			*o++ = 0; // sin filtro
			const u8 *s = rgba + (size_t)y * w * 4;
			for (int x = 0; x < w; x++, s += 4)
				*o++ = s[0], *o++ = s[1], *o++ = s[2];
			zs.next_in = row, zs.avail_in = (uInt)(w * 3 + 1);
		} else
			zs.next_in = NULL, zs.avail_in = 0;
		int fl = y < h ? Z_NO_FLUSH : Z_FINISH, r;
		do {
			if (zcap - zn < 16384) {
				size_t nc = zcap ? zcap * 2 : 256 * 1024;
				u8 *nz = realloc(z, nc);
				if (!nz) {
					ok = false;
					break;
				}
				z = nz, zcap = nc;
			}
			zs.next_out = z + zn, zs.avail_out = (uInt)(zcap - zn);
			r = deflate(&zs, fl);
			zn = zcap - zs.avail_out;
			if (r == Z_STREAM_ERROR) {
				ok = false;
				break;
			}
		} while (zs.avail_out == 0 || (fl == Z_FINISH && r != Z_STREAM_END));
	}
	deflateEnd(&zs);
	free(row);
	FILE *f = ok ? fopen(path, "wb") : NULL;
	if (f) {
		static const u8 sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
		u8 ih[13];
		be32w(ih, w), be32w(ih + 4, h);
		ih[8] = 8, ih[9] = 2, ih[10] = ih[11] = ih[12] = 0;
		ok = fwrite(sig, 1, 8, f) == 8 && chunk(f, "IHDR", ih, 13) && chunk(f, "IDAT", z, (u32)zn) && chunk(f, "IEND", NULL, 0);
		ok = fclose(f) == 0 && ok;
	} else
		ok = false;
	free(z);
	return ok;
}
