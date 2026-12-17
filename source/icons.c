/*
 * Cloud3DS - tu nube local para Nintendo 3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
// Cloud3DS - íconos vectoriales dibujados con primitivas
#include "icons.h"
#include "gfx.h"
#include <math.h>

// un trazo con las puntas redondeadas (así las esquinas casan sin huecos); con transparencia, sin ellas, para que no
// se vean puntos más oscuros donde se solapan
static void ln(float x0, float y0, float x1, float y1, float th, u32 c) {
    draw_line(x0, y0, x1, y1, th, c);
    if (((c >> 24) & 0xFF) >= 0xF0 && th > 1.4f) {
        draw_circle(x0, y0, th * 0.5f, c);
        draw_circle(x1, y1, th * 0.5f, c);
    }
}
#define L(x0, y0, x1, y1) ln(cx + (x0) * k, cy + (y0) * k, cx + (x1) * k, cy + (y1) * k, th, c)

void draw_icon(IconId id, float cx, float cy, float s, u32 c) {
    float k = s / 24.0f;         // diseñados en una rejilla de 24x24 centrada en 0
    float th = 2.0f * k;
    if (th < 1.2f) th = 1.2f;
    switch (id) {
    case IC_MENU:
        L(-8, -6, 8, -6); L(-8, 0, 8, 0); L(-8, 6, 8, 6);
        break;
    case IC_PLUS:
        L(-7, 0, 7, 0); L(0, -7, 0, 7);
        break;
    case IC_SEND:
        draw_tri(cx - 8 * k, cy - 8 * k, cx + 9 * k, cy, cx - 3 * k, cy, c);
        draw_tri(cx - 8 * k, cy + 8 * k, cx + 9 * k, cy, cx - 3 * k, cy, c);
        break;
    case IC_MIC:
        draw_rrect(cx - 3.5f * k, cy - 10 * k, 7 * k, 13 * k, 3.5f * k, c);
        draw_arc(cx, cy - 1 * k, 7 * k, th, 0, (float)M_PI, c);
        L(0, 6, 0, 10); L(-4, 10, 4, 10);
        break;
    case IC_CAMERA:
        draw_rrect_outline(cx - 10 * k, cy - 6 * k, 20 * k, 15 * k, 3 * k, th, c);
        draw_rect(cx - 4 * k, cy - 9 * k, 8 * k, 3 * k, c);
        draw_ring(cx, cy + 1.5f * k, 4 * k, th, c);
        break;
    case IC_GLOBE:
        draw_ring(cx, cy, 9 * k, th, c);
        L(-9, 0, 9, 0);
        draw_arc(cx + 9 * k, cy, 12.7f * k, th * 0.8f, (float)(M_PI * 0.75), (float)(M_PI * 1.25), c);
        draw_arc(cx - 9 * k, cy, 12.7f * k, th * 0.8f, (float)(-M_PI * 0.25), (float)(M_PI * 0.25), c);
        break;
    case IC_IMAGE:
        draw_rrect_outline(cx - 10 * k, cy - 8 * k, 20 * k, 16 * k, 2 * k, th, c);
        draw_tri(cx - 8 * k, cy + 6 * k, cx - 2 * k, cy - 2 * k, cx + 4 * k, cy + 6 * k, c);
        draw_tri(cx + 1 * k, cy + 6 * k, cx + 4 * k, cy + 1 * k, cx + 8 * k, cy + 6 * k, c);
        draw_circle(cx + 4 * k, cy - 3 * k, 1.8f * k, c);
        break;
    case IC_GEAR: {
        draw_ring(cx, cy, 6.2f * k, th, c);
        draw_ring(cx, cy, 2.6f * k, th * 0.9f, c);
        for (int i = 0; i < 8; i++) {
            float a = i * (float)M_PI / 4 + (float)M_PI / 8;
            draw_line(cx + cosf(a) * 6.6f * k, cy + sinf(a) * 6.6f * k, cx + cosf(a) * 9.6f * k, cy + sinf(a) * 9.6f * k, th * 1.9f, c);
        }
        break;
    }
    case IC_TRASH:
        L(-9, -6, 9, -6); L(-3, -6, -3, -9); L(-3, -9, 3, -9); L(3, -9, 3, -6);
        L(-6.5f, -6, -5.5f, 9); L(6.5f, -6, 5.5f, 9); L(-5.5f, 9, 5.5f, 9);
        L(-2.2f, -2, -2, 5.5f); L(2.2f, -2, 2, 5.5f);
        break;
    case IC_PIN:
        draw_tri(cx - 6 * k, cy - 9 * k, cx + 6 * k, cy - 9 * k, cx, cy - 3 * k, c);
        draw_rect(cx - 3 * k, cy - 9 * k, 6 * k, 8 * k, c);
        L(-7, -1, 7, -1); L(0, -1, 0, 10);
        break;
    case IC_EDIT: case IC_PEN:
        L(-7, 7, 6, -6);
        draw_tri(cx - 9 * k, cy + 9 * k, cx - 8 * k, cy + 4 * k, cx - 4 * k, cy + 8 * k, c);
        L(4, -8, 8, -4);
        break;
    case IC_CHAT:
        draw_rrect_outline(cx - 9 * k, cy - 8 * k, 18 * k, 13 * k, 4 * k, th, c);
        draw_tri(cx - 5 * k, cy + 4 * k, cx - 1 * k, cy + 4 * k, cx - 6 * k, cy + 9 * k, c);
        break;
    case IC_STOP:
        draw_rrect(cx - 6 * k, cy - 6 * k, 12 * k, 12 * k, 2 * k, c);
        break;
    case IC_CHEV_DOWN: L(-6, -3, 0, 3); L(0, 3, 6, -3); break;
    case IC_UP: L(-6, 3, 0, -3); L(0, -3, 6, 3); break;
    case IC_DOWN: L(-6, -3, 0, 3); L(0, 3, 6, -3); break;
    case IC_CHEV_RIGHT: L(-3, -6, 3, 0); L(3, 0, -3, 6); break;
    case IC_CHEV_LEFT: L(3, -6, -3, 0); L(-3, 0, 3, 6); break;
    case IC_CHECK: L(-7, 0, -2, 5); L(-2, 5, 8, -6); break;
    case IC_CLOSE: L(-6, -6, 6, 6); L(-6, 6, 6, -6); break;
    case IC_BULB:
        draw_ring(cx, cy - 3 * k, 6.5f * k, th, c);
        L(-3, 5, 3, 5); L(-2, 8, 2, 8);
        L(-3, 3, -3, 5); L(3, 3, 3, 5);
        break;
    case IC_CLOCK:
        draw_ring(cx, cy, 9 * k, th, c);
        L(0, -5, 0, 0); L(0, 0, 3.5f, 2.5f);
        break;
    case IC_REFRESH:
        draw_arc(cx, cy, 8 * k, th, (float)(-M_PI * 0.3), (float)(M_PI * 1.5), c);
        draw_tri(cx + 4 * k, cy - 10 * k, cx + 10 * k, cy - 6 * k, cx + 3 * k, cy - 3 * k, c);
        break;
    case IC_QR:
        draw_rrect_outline(cx - 10 * k, cy - 10 * k, 8 * k, 8 * k, 1, th, c);
        draw_rrect_outline(cx + 2 * k, cy - 10 * k, 8 * k, 8 * k, 1, th, c);
        draw_rrect_outline(cx - 10 * k, cy + 2 * k, 8 * k, 8 * k, 1, th, c);
        draw_rect(cx + 3 * k, cy + 3 * k, 3 * k, 3 * k, c);
        draw_rect(cx + 7 * k, cy + 7 * k, 3 * k, 3 * k, c);
        draw_rect(cx + 7 * k, cy + 2 * k, 3 * k, 2 * k, c);
        break;
    case IC_SPEAKER:
        draw_rect(cx - 9 * k, cy - 3 * k, 5 * k, 6 * k, c);
        draw_tri(cx - 6 * k, cy, cx + 1 * k, cy - 8 * k, cx + 1 * k, cy + 8 * k, c);
        draw_arc(cx + 1 * k, cy, 5 * k, th, (float)(-M_PI / 4), (float)(M_PI / 4), c);
        draw_arc(cx + 1 * k, cy, 9 * k, th, (float)(-M_PI / 4), (float)(M_PI / 4), c);
        break;
    case IC_SEARCH:
        draw_ring(cx - 2 * k, cy - 2 * k, 6 * k, th, c);
        L(3, 3, 9, 9);
        break;
    case IC_GEM:
        draw_tri(cx - 9 * k, cy - 3 * k, cx + 9 * k, cy - 3 * k, cx, cy + 9 * k, c);
        draw_tri(cx - 5 * k, cy - 8 * k, cx + 5 * k, cy - 8 * k, cx - 9 * k, cy - 3 * k, c);
        draw_tri(cx + 5 * k, cy - 8 * k, cx + 9 * k, cy - 3 * k, cx - 9 * k, cy - 3 * k, c);
        break;
    case IC_USER:
        draw_ring(cx, cy - 4 * k, 4 * k, th, c);
        draw_arc(cx, cy + 10 * k, 8 * k, th, (float)M_PI, (float)(2 * M_PI), c);
        break;
    case IC_KEY:
        draw_ring(cx - 5 * k, cy, 4 * k, th, c);
        L(-1, 0, 9, 0); L(6, 0, 6, 4); L(9, 0, 9, 3);
        break;
    case IC_BOLT:
        draw_tri(cx + 2 * k, cy - 10 * k, cx - 6 * k, cy + 2 * k, cx + 1 * k, cy + 1 * k, c);
        draw_tri(cx - 1 * k, cy - 1 * k, cx + 6 * k, cy - 2 * k, cx - 2 * k, cy + 10 * k, c);
        break;
    case IC_BOOK:
        L(0, -5, -9, -7); L(-9, -7, -9, 6); L(-9, 6, 0, 8); // libro abierto: dos páginas y el lomo
        L(0, -5, 9, -7); L(9, -7, 9, 6); L(9, 6, 0, 8);
        L(0, -5, 0, 8);
        break;
    case IC_MAP:
        draw_ring(cx, cy - 3 * k, 5 * k, th, c);
        draw_tri(cx - 4.5f * k, cy - 1 * k, cx + 4.5f * k, cy - 1 * k, cx, cy + 9 * k, c);
        draw_circle(cx, cy - 3 * k, 1.8f * k, c);
        break;
    case IC_CODE:
        L(-4, -6, -9, 0); L(-9, 0, -4, 6); L(4, -6, 9, 0); L(9, 0, 4, 6); L(2, -8, -2, 8);
        break;
    case IC_INFO:
        draw_ring(cx, cy, 9 * k, th, c);
        L(0, -1, 0, 5); draw_circle(cx, cy - 4.5f * k, 1.4f * k, c);
        break;
    case IC_LOGOUT:
        L(-8, -8, -8, 8); L(-8, -8, 0, -8); L(-8, 8, 0, 8);
        L(-3, 0, 9, 0); L(5, -4, 9, 0); L(5, 4, 9, 0);
        break;
    case IC_PALETTE:
        draw_ring(cx, cy, 9 * k, th, c);
        draw_circle(cx - 4 * k, cy - 3 * k, 1.8f * k, c);
        draw_circle(cx + 1 * k, cy - 5 * k, 1.8f * k, c);
        draw_circle(cx + 5 * k, cy - 1 * k, 1.8f * k, c);
        break;
    case IC_TEXTSIZE:
        L(-9, 7, -5, -7); L(-5, -7, -1, 7); L(-7.5f, 2, -2.5f, 2);
        L(2, 7, 5, -2); L(5, -2, 8, 7);
        break;
    case IC_NOTE:
        draw_rrect_outline(cx - 8 * k, cy - 9 * k, 16 * k, 18 * k, 2 * k, th, c);
        L(-4, -4, 4, -4); L(-4, 0, 4, 0); L(-4, 4, 1, 4);
        break;
    case IC_WIFI:
        draw_arc(cx, cy + 7 * k, 14 * k, th, (float)(-M_PI * 0.75), (float)(-M_PI * 0.25), c);
        draw_arc(cx, cy + 7 * k, 9 * k, th, (float)(-M_PI * 0.75), (float)(-M_PI * 0.25), c);
        draw_circle(cx, cy + 6 * k, 2 * k, c);
        break;
    case IC_SPARK:
        draw_sparkle_mono(cx, cy, 10 * k, 0, c);
        break;
    case IC_FLIP:
        draw_arc(cx, cy, 8 * k, th, (float)(M_PI * 0.1), (float)(M_PI * 0.9), c);
        draw_arc(cx, cy, 8 * k, th, (float)(M_PI * 1.1), (float)(M_PI * 1.9), c);
        draw_tri(cx - 10 * k, cy - 2 * k, cx - 5 * k, cy - 2 * k, cx - 7.5f * k, cy + 2 * k, c);
        draw_tri(cx + 10 * k, cy + 2 * k, cx + 5 * k, cy + 2 * k, cx + 7.5f * k, cy - 2 * k, c);
        break;
    case IC_STAR:
        for (int i = 0; i < 10; i++) { // el contorno: puntas y entrantes
            float a = (float)(-M_PI / 2 + i * M_PI / 5), b = (float)(a + M_PI / 5);
            float ra = i % 2 ? 4.2f : 9.5f, rb = i % 2 ? 9.5f : 4.2f;
            ln(cx + cosf(a) * ra * k, cy + 1 * k + sinf(a) * ra * k, cx + cosf(b) * rb * k, cy + 1 * k + sinf(b) * rb * k, th, c);
        }
        break;
    case IC_LINK:
        draw_rrect_outline(cx - 10 * k, cy - 4 * k, 11 * k, 8 * k, 4 * k, th, c);
        draw_rrect_outline(cx - 1 * k, cy - 4 * k, 11 * k, 8 * k, 4 * k, th, c);
        break;
    case IC_CLOUD:
        draw_arc(cx - 5 * k, cy + 2 * k, 4.5f * k, th, (float)(M_PI * 0.5), (float)(M_PI * 1.42), c);
        draw_arc(cx + 0.5f * k, cy - 1.5f * k, 6 * k, th, (float)(M_PI * 1.08), (float)(M_PI * 1.93), c);
        draw_arc(cx + 6 * k, cy + 2.5f * k, 4 * k, th, (float)(-M_PI * 0.62), (float)(M_PI * 0.5), c);
        L(-5, 6.5f, 6, 6.5f);
        break;
    case IC_FOLDER:
        draw_rrect_outline(cx - 10 * k, cy - 5 * k, 20 * k, 14 * k, 2.5f * k, th, c);
        L(-10, -4, -10, -7.5f); L(-9, -8.5f, -3.5f, -8.5f); L(-3.5f, -8.5f, -1.5f, -5.5f);
        draw_arc(cx - 9 * k, cy - 7.5f * k, 1 * k, th, (float)M_PI, (float)(M_PI * 1.5), c);
        break;
    case IC_UPLOAD:
        L(0, 3, 0, -9); L(-4.5f, -4.5f, 0, -9); L(0, -9, 4.5f, -4.5f); L(-9, 4, -9, 9); L(-9, 9, 9, 9); L(9, 9, 9, 4);
        break;
    case IC_DOWNLOAD:
        L(0, -9, 0, 3); L(-4.5f, -1.5f, 0, 3); L(0, 3, 4.5f, -1.5f); L(-9, 4, -9, 9); L(-9, 9, 9, 9); L(9, 9, 9, 4);
        break;
    case IC_PHONE:
        draw_rrect_outline(cx - 6 * k, cy - 10 * k, 12 * k, 20 * k, 2.5f * k, th, c);
        L(-2, 7, 2, 7);
        break;
    case IC_TABLET:
        draw_rrect_outline(cx - 8 * k, cy - 10 * k, 16 * k, 20 * k, 2.5f * k, th, c);
        L(-2, 7, 2, 7);
        break;
    case IC_LAPTOP:
        draw_rrect_outline(cx - 8 * k, cy - 8 * k, 16 * k, 12 * k, 1.5f * k, th, c);
        L(-11, 8, 11, 8);
        break;
    case IC_DEVICES:
        draw_rrect_outline(cx - 10 * k, cy - 8 * k, 14 * k, 11 * k, 1.5f * k, th, c);
        L(-6, 7, 0, 7);
        draw_rrect_outline(cx + 4 * k, cy - 3 * k, 7 * k, 12 * k, 1.5f * k, th, c);
        break;
    case IC_LOCK:
        draw_rrect_outline(cx - 7 * k, cy - 2 * k, 14 * k, 11 * k, 2 * k, th, c);
        draw_arc(cx, cy - 4 * k, 4.5f * k, th, (float)M_PI, (float)(2 * M_PI), c);
        L(-4.5f, -4, -4.5f, -2); L(4.5f, -4, 4.5f, -2);
        break;
    case IC_WIFI_OFF:
        draw_arc(cx, cy + 7 * k, 14 * k, th, (float)(-M_PI * 0.75), (float)(-M_PI * 0.25), c);
        draw_arc(cx, cy + 7 * k, 9 * k, th, (float)(-M_PI * 0.75), (float)(-M_PI * 0.25), c);
        draw_circle(cx, cy + 6 * k, 2 * k, c);
        L(-9, -9, 9, 9);
        break;
    case IC_POWER:
        draw_arc(cx, cy + 1 * k, 8 * k, th, (float)(-M_PI * 0.3), (float)(M_PI * 1.3), c);
        L(0, -10, 0, -1);
        break;
    case IC_SHIELD:
        L(0, -10, 8, -7); L(8, -7, 7, 2); L(7, 2, 0, 10);
        L(0, -10, -8, -7); L(-8, -7, -7, 2); L(-7, 2, 0, 10);
        break;
    case IC_HEART:
        draw_circle(cx - 4 * k, cy - 2 * k, 4.5f * k, c);
        draw_circle(cx + 4 * k, cy - 2 * k, 4.5f * k, c);
        draw_tri(cx - 8.3f * k, cy, cx + 8.3f * k, cy, cx, cy + 9 * k, c);
        break;
    case IC_FILE: // hoja con la esquina doblada
        L(-6, -9, 2, -9); L(2, -9, 7, -4); L(7, -4, 7, 9); L(7, 9, -6, 9); L(-6, 9, -6, -9);
        L(2, -9, 2, -4); L(2, -4, 7, -4);
        break;
    case IC_ARCHIVE: // caja con cremallera
        draw_rrect_outline(cx - 8 * k, cy - 9 * k, 16 * k, 18 * k, 2 * k, th, c);
        for (int i = 0; i < 4; i++)
            draw_rect(cx + (i % 2 ? 0 : -2) * k, cy + (-8 + i * 2.5f) * k, 2 * k, 1.6f * k, c);
        draw_rrect(cx - 2 * k, cy + 2 * k, 4 * k, 4 * k, 1 * k, c);
        break;
    case IC_GAMEPAD: // mando: cruceta y dos botones
        draw_rrect_outline(cx - 10 * k, cy - 6 * k, 20 * k, 12 * k, 5 * k, th, c);
        L(-6, 0, -2, 0); L(-4, -2, -4, 2);
        draw_circle(cx + 3 * k, cy + 1 * k, 1.4f * k, c);
        draw_circle(cx + 6 * k, cy - 1.5f * k, 1.4f * k, c);
        break;
    case IC_FONT: // «A» con su barra
        L(-7, 8, 0, -8); L(0, -8, 7, 8); L(-4, 2, 4, 2);
        break;
    case IC_SORT: // líneas de mayor a menor y una flecha
        L(-9, -6, 3, -6); L(-9, 0, 0, 0); L(-9, 6, -3, 6);
        L(7, -7, 7, 7); L(7, 7, 4, 4); L(7, 7, 10, 4);
        break;
    case IC_GRID: // cuatro cuadros
        for (int i = 0; i < 4; i++)
            draw_rrect_outline(cx + (i % 2 ? 1.5f : -8.5f) * k, cy + (i / 2 ? 1.5f : -8.5f) * k, 7 * k, 7 * k, 1.5f * k, th, c);
        break;
    case IC_UNDO: // arco abierto arriba con la punta de flecha a la izquierda
        draw_arc(cx, cy + 2 * k, 7 * k, th, (float)(-M_PI * 0.25), (float)M_PI, c);
        draw_tri(cx - 7 * k, cy - 5 * k, cx - 11 * k, cy + 1 * k, cx - 3 * k, cy + 1 * k, c);
        break;
    case IC_REDO: // lo mismo, al revés
        draw_arc(cx, cy + 2 * k, 7 * k, th, 0, (float)(M_PI * 1.25), c);
        draw_tri(cx + 7 * k, cy - 5 * k, cx + 3 * k, cy + 1 * k, cx + 11 * k, cy + 1 * k, c);
        break;
    case IC_DUP: // dos hojas, una sobre otra
        draw_rrect_outline(cx - 8 * k, cy - 4 * k, 11 * k, 13 * k, 2 * k, th, c);
        draw_rrect_outline(cx - 3 * k, cy - 9 * k, 11 * k, 13 * k, 2 * k, th, c);
        break;
    case IC_FEATHER: { // pluma: el contorno de la hoja y el cañón que la atraviesa
        static const float LX[] = {-4, -3, 0, 4, 8}, LY[] = {5, 0, -5, -8, -9};
        static const float RX[] = {-4, 1, 5, 7, 8}, RY[] = {5, 3, -1, -5, -9};
        for (int i = 0; i < 4; i++) {
            L(LX[i], LY[i], LX[i + 1], LY[i + 1]);
            L(RX[i], RY[i], RX[i + 1], RY[i + 1]);
        }
        L(-9, 10, 6, -7);
        break;
    }
    case IC_BELL: // la campanita, rellena: la cúpula, la falda que se abre, el borde y el badajo
        draw_circle(cx, cy - 2.5f * k, 6 * k, c);
        draw_rect(cx - 6 * k, cy - 2.5f * k, 12 * k, 5 * k, c);
        draw_tri(cx - 6 * k, cy + 2.5f * k, cx + 6 * k, cy + 2.5f * k, cx + 8 * k, cy + 6 * k, c);
        draw_tri(cx - 6 * k, cy + 2.5f * k, cx + 8 * k, cy + 6 * k, cx - 8 * k, cy + 6 * k, c);
        draw_rrect(cx - 9 * k, cy + 5.5f * k, 18 * k, 2.2f * k, 1.1f * k, c);
        draw_circle(cx, cy + 9 * k, 2.2f * k, c);
        draw_circle(cx, cy - 8.8f * k, 1.3f * k, c);
        break;
    case IC_HOME: // la casita del menú HOME, rellena: el tejado y la casa
        draw_tri(cx - 10 * k, cy - 1 * k, cx, cy - 10 * k, cx + 10 * k, cy - 1 * k, c);
        draw_rrect(cx - 7 * k, cy - 2 * k, 14 * k, 11 * k, 1.5f * k, c);
        break;
    case IC_3DS: { // la consola, con el logo de la app: un cuadrado redondeado con dos huecos, uno encima de otro
        float f = 18.0f / 14.0f, o = -9;
        draw_rrect_outline(cx + o * k, cy + o * k, 18 * k, 18 * k, 4 * f * k, 2.5f * f * k, c);
        draw_rect(cx + (o + 2.5f * f) * k, cy + (o + 6.5f * f) * k, 9 * f * k, 1 * f * k, c);
        break;
    }
    case IC_DOTS: // tres puntos en vertical
        for (int i = -1; i <= 1; i++)
            draw_circle(cx, cy + i * 6 * k, 1.9f * k, c);
        break;
    case IC_LIST: // filas con su punto
        for (int i = -1; i <= 1; i++) {
            draw_circle(cx - 7 * k, cy + i * 6 * k, 1.6f * k, c);
            L(-3, i * 6, 9, i * 6);
        }
        break;
    }
}

// ---------------------------------------------------------------- iconos de las aplicaciones
#define P(x, y) (cx + (x) * k), (cy + (y) * k)
static void quad(float cx, float cy, float k, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, u32 c) {
    draw_tri(P(x0, y0), P(x1, y1), P(x2, y2), c);
    draw_tri(P(x0, y0), P(x2, y2), P(x3, y3), c);
}
static void seg(float cx, float cy, float k, float x0, float y0, float x1, float y1, float w, u32 c) {
    draw_line(P(x0, y0), P(x1, y1), w * k, c);
    draw_circle(P(x0, y0), w * k * 0.5f, c);
    draw_circle(P(x1, y1), w * k * 0.5f, c);
}
#define R(x, y, w, h, r, col) draw_rrect(cx + (x) * k, cy + (y) * k, (w) * k, (h) * k, (r) * k, col)
#define C(x, y, r, col) draw_circle(P(x, y), (r) * k, col)

void draw_app_glyph(AppGlyph g, float cx, float cy, float s, u32 c, u32 hole) {
    float k = s / 24.0f; // en una rejilla de 24x24 centrada en 0, como los demás
    u32 sec = col_alpha(c, 0.45f); // el segundo tono
    switch (g) {
    case AG_FILES: // carpeta: la parte de atrás (con su pestaña) más clara, la de delante entera
        R(-10.5f, -9.5f, 9, 5, 1.8f, sec);
        R(-10.5f, -7.5f, 21, 15.5f, 2.6f, sec);
        R(-10.5f, -4, 21, 12.5f, 2.6f, c);
        R(-8, -2.2f, 16, 1.1f, 0.55f, col_alpha(hole, 0.35f)); // el filo de la tapa
        break;
    case AG_TITLES: // mando, con su cruceta y sus botones calados
        R(-11, -6.5f, 22, 11, 5.5f, c);
        C(-7, 3.2f, 4.3f, c);
        C(7, 3.2f, 4.3f, c);
        R(-8.7f, -1.7f, 5.4f, 1.9f, 0.6f, hole);
        R(-6.95f, -3.45f, 1.9f, 5.4f, 0.6f, hole);
        C(5, 0.7f, 1.3f, hole);
        C(7.7f, -1.8f, 1.3f, hole);
        R(-1.7f, -3.9f, 3.4f, 1.2f, 0.6f, col_alpha(hole, 0.7f));
        break;
    case AG_CONNECT: // portátil: el marco entero, la pantalla a dos tonos y la base con su muesca
        R(-8.5f, -8, 17, 12.5f, 2, c);
        R(-7, -6.5f, 14, 9.5f, 0.9f, hole);
        R(-7, -6.5f, 14, 9.5f, 0.9f, col_alpha(c, 0.30f));
        R(-11, 5.2f, 22, 2.8f, 1.4f, c);
        R(-2.2f, 5.2f, 4.4f, 1.1f, 0.55f, hole);
        break;
    case AG_DL: // círculo con la flecha calada
        C(0, 0, 10, c);
        seg(cx, cy, k, 0, -5.2f, 0, 4.2f, 2.4f, hole);
        seg(cx, cy, k, -4.3f, 0.2f, 0, 4.5f, 2.4f, hole);
        seg(cx, cy, k, 0, 4.5f, 4.3f, 0.2f, 2.4f, hole);
        break;
    case AG_CLOUD: // nube rellena con una de fondo más clara
        C(-3.5f, -3.5f, 4.5f, sec);
        C(-5, 2, 4.8f, c);
        C(1, -2.2f, 6.2f, c);
        C(6.4f, 1.8f, 4.4f, c);
        R(-9.8f, 0.6f, 20.6f, 6.2f, 3.1f, c);
        break;
    case AG_HIST: { // reloj relleno: marcas y agujas caladas
        C(0, 0, 10, c);
        for (int i = 0; i < 12; i++) {
            float a = i * (float)M_PI / 6, r = i % 3 ? 0.55f : 0.9f;
            C(cosf(a) * 7.6f, sinf(a) * 7.6f, r, i % 3 ? col_alpha(hole, 0.6f) : hole);
        }
        seg(cx, cy, k, 0, 0, 0, -5.4f, 2, hole);
        seg(cx, cy, k, 0, 0, 3.8f, 2.6f, 2, hole);
        break;
    }
    case AG_MUSIC: // corchea doble
        C(-5.2f, 6, 3.3f, c);
        C(5.8f, 4, 3.3f, c);
        R(-3.9f, -5.6f, 2, 11.6f, 0.6f, c);
        R(7.1f, -7.6f, 2, 11.6f, 0.6f, c);
        quad(cx, cy, k, -3.9f, -5.6f, 9.1f, -8.4f, 9.1f, -4.6f, -3.9f, -1.8f, c);
        break;
    case AG_READER: // libro abierto: dos páginas con sus líneas de texto
        quad(cx, cy, k, -1.1f, -6, -10.5f, -8, -10.5f, 6.5f, -1.1f, 8.3f, c);
        quad(cx, cy, k, 1.1f, -6, 10.5f, -8, 10.5f, 6.5f, 1.1f, 8.3f, c);
        for (int i = 0; i < 3; i++) {
            float y = -4.4f + i * 3.2f;
            seg(cx, cy, k, -8.6f, y, -3, y + 1.1f, 1.1f, col_alpha(hole, 0.8f));
            seg(cx, cy, k, 8.6f, y, 3, y + 1.1f, 1.1f, col_alpha(hole, 0.8f));
        }
        break;
    case AG_SHARE: { // como AirDrop: un círculo con ondas caladas que salen del centro y una cuña abierta abajo
        const float g0 = (float)M_PI / 2 + 0.55f, g1 = (float)M_PI / 2 + 2 * (float)M_PI - 0.55f;
        C(0, 0, 10.5f, c);
        draw_arc(cx, cy, 7.4f * k, 1.5f * k, g0, g1, hole);
        draw_arc(cx, cy, 4.4f * k, 1.5f * k, g0, g1, hole);
        draw_tri(P(0, 1), P(-4.6f, 10.6f), P(4.6f, 10.6f), hole);
        C(0, 0, 1.9f, hole);
        break;
    }
    case AG_SETTINGS: { // engranaje relleno con su agujero
        C(0, 0, 7.6f, c);
        for (int i = 0; i < 8; i++) {
            float a = i * (float)M_PI / 4 + (float)M_PI / 8, ca = cosf(a), sa = sinf(a), w0 = 2.1f, w1 = 1.5f;
            quad(cx, cy, k, ca * 6 - sa * w0, sa * 6 + ca * w0, ca * 10.2f - sa * w1, sa * 10.2f + ca * w1,
                 ca * 10.2f + sa * w1, sa * 10.2f - ca * w1, ca * 6 + sa * w0, sa * 6 - ca * w0, c);
        }
        C(0, 0, 5.2f, col_alpha(hole, 0.25f));
        C(0, 0, 3.1f, hole);
        break;
    }
    default:
        break;
    }
}

// un ícono girado ang radianes sobre su centro (el de actualizar, mientras busca)
void draw_icon_rot(IconId id, float cx, float cy, float s, u32 c, float ang) {
    if (g_a11y.reduce_motion || fabsf(ang) < 0.001f) {
        draw_icon(id, cx, cy, s, c);
        return;
    }
    C2D_Flush();
    C2D_ViewTranslate(cx, cy), C2D_ViewRotate(ang), C2D_ViewTranslate(-cx, -cy);
    draw_icon(id, cx, cy, s, c);
    C2D_Flush();
    C2D_ViewTranslate(cx, cy), C2D_ViewRotate(-ang), C2D_ViewTranslate(-cx, -cy);
}
