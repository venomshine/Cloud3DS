/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "led.h"
#include "util.h"

#include <math.h>
#include <string.h>

enum { LS_OFF, LS_WORK, LS_DONE, LS_FAIL };
#define FRAMES 32
#define LINGER_MS 1500 /* entre una descarga de la cola y la siguiente, sigue «trabajando» (sin parpadeos) */

static struct {
	bool lid, worked;
	int shown, outcome; /* lo que enseña; cómo fue lo que terminó con la tapa cerrada (LS_DONE / LS_FAIL / LS_OFF) */
	u64 last_work;
	aptHookCookie cookie;
	bool hooked;
} L;

/* ms en los ticks del MCU (512 por segundo), nunca 0 */
static u8 ticks(u32 ms)
{
	u32 c = 512u * ms / 1000u, v = c < 2 ? 1 : c - 1;
	return v > 255 ? 255 : (u8)v;
}

static void pattern(MCU_InfoLedPattern *p, int what)
{
	memset(p, 0, sizeof *p);
	u8 r = 0, g = 0, b = 0;
	float lit[FRAMES];
	switch (what) {
	case LS_WORK: // una respiración lenta cada 3 s, sin llegar a apagarse
		p->animation.ticksPerFrame = p->animation.frameTransitionDelay = ticks(94);
		r = 0, g = 100, b = 200; // (el azul de la luz pesa mucho más que el rojo: con algo de verde se lee como azul)
		for (int i = 0; i < FRAMES; i++)
			lit[i] = 0.06f + 0.94f * (1 - cosf(2 * (float)M_PI * i / FRAMES)) / 2;
		break;
	case LS_DONE: // dos pulsos suaves y una pausa
		p->animation.ticksPerFrame = ticks(63), p->animation.frameTransitionDelay = ticks(31), p->animation.numLastFrameRepeats = 24;
		g = 220;
		for (int i = 0; i < FRAMES; i++)
			lit[i] = i == 1 || i == 2 || i == 5 || i == 6;
		break;
	case LS_FAIL: // tres parpadeos cortos y una pausa (no el parpadeo seguido de la batería baja)
		p->animation.ticksPerFrame = ticks(63), p->animation.frameTransitionDelay = ticks(8), p->animation.numLastFrameRepeats = 8;
		r = 255;
		for (int i = 0; i < FRAMES; i++)
			lit[i] = i < 12 && i % 4 < 2;
		break;
	default: // apagada, quieta
		p->animation.ticksPerFrame = 1, p->animation.numLastFrameRepeats = 0xFF;
		return;
	}
	for (int i = 0; i < FRAMES; i++) {
		p->redPattern[i] = (u8)lroundf(r * lit[i]);
		p->greenPattern[i] = (u8)lroundf(g * lit[i]);
		p->bluePattern[i] = (u8)lroundf(b * lit[i]);
	}
}

static void show(int what)
{
	if (what == L.shown || !util_mcu())
		return;
	MCU_InfoLedPattern p;
	pattern(&p, what);
	if (R_SUCCEEDED(MCUHWC_SetInfoLedPattern(&p)))
		L.shown = what;
}

/* el menú HOME, el modo reposo y al salir: la luz vuelve a ser del sistema */
static void on_apt(APT_HookType h, void *u)
{
	(void)u;
	if (h == APTHOOK_ONSUSPEND || h == APTHOOK_ONSLEEP || h == APTHOOK_ONEXIT)
		show(LS_OFF);
}

void led_init(void)
{
	memset(&L, 0, sizeof L);
	aptHook(&L.cookie, on_apt, NULL);
	L.hooked = true;
}

void led_exit(void)
{
	if (L.hooked)
		aptUnhook(&L.cookie);
	L.hooked = false;
	show(LS_OFF);
}

void led_finished(bool ok)
{
	if (!L.lid) // con la tapa abierta ya lo dicen las pantallas
		return;
	if (!ok)
		L.outcome = LS_FAIL;
	else if (L.outcome == LS_OFF)
		L.outcome = LS_DONE; // (un fallo se queda por encima de lo que vaya bien después, hasta abrir la tapa)
}

void led_update(bool lid_closed, bool working)
{
	u64 now = osGetTime();
	if (!lid_closed)
		L.outcome = LS_OFF;
	L.lid = lid_closed;
	if (working)
		L.worked = true, L.last_work = now;
	int want = LS_OFF;
	if (lid_closed) {
		if (working || (L.worked && now - L.last_work < LINGER_MS))
			want = LS_WORK;
		else
			want = L.outcome;
	}
	show(want);
}
