/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
#pragma once

#include <3ds.h>

/* El brillo de las pantallas y apagar la de arriba, para el centro de control. Lo que se cambia aquí es solo mientras
 * Cloud3DS está abierta: al ir al menú HOME o al salir, vuelve el brillo que tenía la consola (y la pantalla de arriba
 * se enciende); al volver, se pone otra vez el de Cloud3DS. */

void lcd_init(void);
void lcd_exit(void);
int  lcd_level(void);           /* 1 a 5, como el ajuste de brillo del menú HOME */
void lcd_set_level(int level);  /* 1 a 5 */
bool lcd_top_off(void);
void lcd_set_top_off(bool off); /* apaga (o enciende) la luz de la pantalla de arriba */
void lcd_reapply(void);         /* tras encender todas las luces (al abrir la tapa) */
