/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include <3ds.h>

/* La luz de notificación con la tapa cerrada, como en 3dsDL: azul que respira mientras descarga o instala, dos
 * pulsos verdes si todo terminó bien, tres parpadeos rojos si algo falló. Con la tapa abierta no enseña nada (lo
 * dicen las pantallas) y nunca borra una luz que puso el sistema (solo cambia cuando hay algo nuestro que enseñar). */

void led_init(void);
void led_exit(void);
void led_update(bool lid_closed, bool working); /* cada vuelta, en el hilo principal */
void led_finished(bool ok);                     /* terminó algo (una descarga, una instalación) */
