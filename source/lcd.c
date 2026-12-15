/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#include "lcd.h"
#include "util.h"

#include <string.h>

static struct {
	int level;       /* el de Cloud3DS (0: no se ha tocado) */
	int sys_level;   /* el de la consola (1-5), si se pudo leer de su configuración */
	u32 sys_raw[2];  /* el brillo exacto de cada pantalla (New 3DS), para devolverlo tal cual */
	bool have_raw, top_off, away;
	aptHookCookie cookie;
	bool hooked;
} C;

static bool with_lcd(void)
{
	return R_SUCCEEDED(gspLcdInit());
}

/* lo que tenía la consola: el nivel de su configuración (cfg:s o cfg:i; con cfg:u no se puede leer) y, en New 3DS,
 * el brillo exacto de cada pantalla (en la 3DS antigua, GetBrightness no hace nada) */
static void read_system(void)
{
	u8 b[2] = {0};
	if (R_SUCCEEDED(cfguInit())) {
		if (R_SUCCEEDED(CFG_GetConfigInfoBlk8(sizeof b, 0x50001, b)) && b[1] >= 1 && b[1] <= 5)
			C.sys_level = b[1];
		cfguExit();
	}
	if (with_lcd()) {
		u32 t = 0, w = 0;
		C.have_raw = R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_TOP, &t)) && R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_BOTTOM, &w)) &&
		             t >= 0x10 && t <= 0xAC && w >= 0x10 && w <= 0xAC;
		C.sys_raw[0] = t, C.sys_raw[1] = w;
		gspLcdExit();
	}
	util_log("brillo de la consola: nivel %d, exacto %s (%lu, %lu)", C.sys_level, C.have_raw ? "sí" : "no", (unsigned long)C.sys_raw[0],
	         (unsigned long)C.sys_raw[1]);
}

/* devuelve la consola como estaba (al ir al menú HOME, al dormir o al salir) */
static void give_back(void)
{
	if (!with_lcd())
		return;
	if (C.level) {
		if (C.have_raw) {
			GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_TOP, C.sys_raw[0]);
			GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_BOTTOM, C.sys_raw[1]);
		} else if (C.sys_level)
			GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, C.sys_level);
	}
	if (C.top_off)
		GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_TOP);
	gspLcdExit();
}

void lcd_reapply(void)
{
	if ((!C.level && !C.top_off) || C.away || !with_lcd())
		return;
	if (C.level)
		GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, C.level);
	if (C.top_off)
		GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_TOP);
	gspLcdExit();
}

static void on_apt(APT_HookType h, void *u)
{
	(void)u;
	if (h == APTHOOK_ONSUSPEND || h == APTHOOK_ONSLEEP || h == APTHOOK_ONEXIT) {
		give_back();
		C.away = true;
	} else if (h == APTHOOK_ONRESTORE || h == APTHOOK_ONWAKEUP) {
		C.away = false;
		lcd_reapply();
	}
}

void lcd_init(void)
{
	memset(&C, 0, sizeof C);
	read_system();
	aptHook(&C.cookie, on_apt, NULL);
	C.hooked = true;
}

void lcd_exit(void)
{
	if (C.hooked)
		aptUnhook(&C.cookie);
	C.hooked = false;
	if (!C.away)
		give_back();
	C.level = 0, C.top_off = false;
}

int lcd_level(void)
{
	return C.level ? C.level : C.sys_level ? C.sys_level : 3;
}

void lcd_set_level(int level)
{
	if (level < 1)
		level = 1;
	if (level > 5)
		level = 5;
	if (level == lcd_level() && C.level)
		return;
	C.level = level;
	if (!C.away && with_lcd()) {
		GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, level);
		gspLcdExit();
	}
}

bool lcd_top_off(void)
{
	return C.top_off;
}

void lcd_set_top_off(bool off)
{
	C.top_off = off;
	if (!C.away && with_lcd()) {
		if (off)
			GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_TOP);
		else
			GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_TOP);
		gspLcdExit();
	}
}
