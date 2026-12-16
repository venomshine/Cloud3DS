/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include "app.h"

/* El tiempo de la zona (arriba, con el centro de control abierto). La 3DS no tiene GPS: el sitio se saca de la
 * dirección IP de la conexión (la ciudad del proveedor de internet, más o menos) y el tiempo, de Open-Meteo (sin
 * clave). Solo se pide al abrir el centro de control, y como mucho cada 15 minutos; sin Wi-Fi, no hay. */

enum { WX_CLEAR, WX_PARTLY, WX_CLOUD, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_STORM };

typedef struct {
	bool ok;          /* hay datos (de hace menos de una hora) */
	char city[48];
	float temp, tmax, tmin;
	int code;         /* el código WMO de Open-Meteo */
	int kind;         /* WX_* */
	bool day;
	u32 rev;          /* cambia al llegar datos nuevos */
} WxInfo;

void wx_want(void);       /* pedirlo si hace falta (desde el hilo principal; no espera) */
void wx_get(WxInfo *out);
void wx_exit(void);
