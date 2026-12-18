/*
 * Cloud3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
// Cloud3DS - motor gráfico (citro2d) : formas, degradados, texto y utilidades
#pragma once
#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

typedef struct {
    u32 bg, bg2, surface, surface2, pill, pill_hi, text, text2, text3;
    u32 accent, accent_soft, divider, code_bg, code_text, user_bubble, user_text;
    u32 danger, ok, link, dim, quote_bar;
    u32 warn, accent2, shadow;
    u32 fill, fill_ok, fill_danger; // fondo de los botones rellenos (fill_ok y fill_danger, con texto blanco encima: 4,5:1 o más)
    u32 on_fill;                    // lo que va encima de fill y de accent (la tinta del banner, al revés)
    bool dark;
} Theme;

/* Accesibilidad (Ajustes › Accesibilidad). gfx la aplica al dibujar el texto y al animar */
typedef struct {
    int text;           // tamaño del texto: 0 normal, 1 grande, 2 muy grande
    bool bold;          // texto en negrita
    bool contrast;      // aumentar el contraste
    bool reduce_motion; // reducir el movimiento
    bool shapes;        // formas de botón (contorno en los botones de solo texto)
} A11y;
extern A11y g_a11y;
void a11y_set(const A11y *a);   // aplica las opciones (y vuelve a poner el tema)
float a11y_anim(float speed);   // velocidad de una animación de adorno: 0 con Reducir movimiento

extern Theme T;
extern C3D_RenderTarget *g_top, *g_bot;
extern float g_time;   // segundos desde el arranque
extern float g_dt;     // delta de frame

void gfx_init(void);
void gfx_exit(void);
void theme_set(bool dark);
void gfx_tick(void);          // calcula g_dt (antes de la lógica)
void gfx_frame_begin(void);   // empieza a dibujar (después de la lógica)
void gfx_frame_end(void);
void gfx_target(C3D_RenderTarget *t, u32 clear);
void gfx_resume(C3D_RenderTarget *t);               // seguir dibujando en una pantalla (sin borrarla)
/* una textura en la que se dibuja (el navegador guarda ahí su página para no repintarla cada fotograma) */
typedef struct { C3D_Tex tex; C3D_RenderTarget *rt; Tex3DS_SubTexture sub; C2D_Image img; int w, h; bool ok; } GfxRT;
bool gfx_rt_init(GfxRT *r, int w, int h);
/* el búfer de órdenes de la GPU va muy lleno en este fotograma: lo que no sea de la interfaz, mejor no */
bool gfx_cmd_busy(void);
void gfx_rt_free(GfxRT *r);
void gfx_rt_begin(GfxRT *r, u32 clear);             // dibujar en ella (luego gfx_resume a la pantalla)
void gfx_rt_draw(GfxRT *r, float x, float y);
/* que lo que se dibuje en esa pantalla (g_top o g_bot) vaya a la textura to (NULL: otra vez a la pantalla) */
void gfx_redirect(C3D_RenderTarget *screen, C3D_RenderTarget *to);
/* una pantalla difuminada (el cristal del centro de control): entre begin y end se dibuja como siempre y end la
   pone en la pantalla, nítida y, encima, difuminada en la medida amount (0-1) */
typedef struct { GfxRT full, mid, tiny; bool ok; } GfxBlur;
bool gfx_blur_init(GfxBlur *b);
void gfx_blur_free(GfxBlur *b);
void gfx_blur_begin(GfxBlur *b, C3D_RenderTarget *screen);
void gfx_blur_end(GfxBlur *b, C3D_RenderTarget *screen, float amount);
void gfx_clip(float x, float y, float w, float h);   // solo se dibuja dentro del rectángulo
void gfx_clip_off(void);

// color
static inline u32 RGBA(u8 r, u8 g, u8 b, u8 a) { return C2D_Color32(r, g, b, a); }
u32 col_alpha(u32 c, float a);     // multiplica alfa
u32 col_lerp(u32 a, u32 b, float t);
u32 col_hex(u32 rgb);              // 0xRRGGBB -> opaco
u32 col_on(u32 bg);                // blanco o negro: el que mejor se lee sobre bg

// formas
void draw_rect(float x, float y, float w, float h, u32 c);
void draw_rrect(float x, float y, float w, float h, float r, u32 c);
void draw_rrect_border(float x, float y, float w, float h, float r, float bw, u32 border, u32 fill);
void draw_rrect_outline(float x, float y, float w, float h, float r, float th, u32 c);
void draw_grad_h(float x, float y, float w, float h, u32 c0, u32 c1);
void draw_shadow(float x, float y, float w, float h, float r, u32 c);  // sombra difusa (en capas) del rectángulo
void draw_rrect_vgrad(float x, float y, float w, float h, float r, u32 top, u32 bot);
void draw_sheen(float x, float y, float w, float r, float a);            // el filo de luz de arriba
void draw_screen_bg(float w);
// la pantalla de abajo encogida detrás de una hoja (como en iOS)
void gfx_sheet_note(float k);   // una hoja abierta en k (0..1) en este fotograma
void gfx_sheet_frame(void);     // al empezar a dibujar la de abajo
void gfx_view_unshrink(void);   // antes del velo de la hoja (y al terminar la pantalla)
void gfx_view_set(float px, float py, float s, float tx, float ty); // dibujar encogido (minimizar)
void gfx_view_end(float r, u32 col);
void gfx_view_custom(bool on);  // hay otra transformación puesta (el lector girado)
void draw_surface(float x, float y, float w, float h, float r, float a); // una tarjeta (T.surface) con volumen
void draw_button_body(float x, float y, float w, float h, float r, u32 bg, bool pressed, float a);                                            // el fondo, con su degradado
void draw_grad_v(float x, float y, float w, float h, u32 c0, u32 c1);
void draw_grad4(float x, float y, float w, float h, u32 tl, u32 tr, u32 bl, u32 br);
void draw_circle(float x, float y, float r, u32 c);
void draw_ring(float x, float y, float r, float th, u32 c);
void draw_arc(float x, float y, float r, float th, float a0, float a1, u32 c);
void draw_line(float x0, float y0, float x1, float y1, float th, u32 c);
void draw_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c);
void draw_sparkle(float cx, float cy, float r, float rot, float alpha);
void draw_sparkle_mono(float cx, float cy, float r, float rot, u32 c);
void draw_shimmer_bar(float x, float y, float w, float h, float phase);
/* el estilo del banner: la baldosa de un icono con volumen, y la barra y el anillo que se llenan con su brillo metálico */
void draw_tile_body(float x, float y, float s, float a);
void draw_metal_bar(float x, float y, float w, float h, float f, float a);
void draw_metal_ring(float cx, float cy, float r, float th, float f, float a); /* f < 0: no se sabe cuánto (gira) */
void draw_glow_disc(float cx, float cy, float r, u32 top, u32 bot, float a);  /* un círculo con degradado y su halo */
u32  brand_grad(float t);         // degradado de la marca: azul cielo -> violeta, t en [0,1]
void draw_cloud(float cx, float cy, float r, float alpha);       // logo (imagen suavizada), centrado en (cx, cy)
// logo de i3DS: el icono entero o sus piezas (fondo, mitad de arriba sin y con el corte, mitad de abajo, resplandor)
typedef enum { MARK_BG, MARK_TOP, MARK_TOPB, MARK_BOT, MARK_GLOW } MarkPart;
void draw_mark(float cx, float cy, float size, float alpha);
void draw_mark_part(MarkPart part, float cx, float cy, float size, float alpha);
void draw_cloud_glow(float cx, float cy, float r, float alpha);  // resplandor con la forma del logo
void draw_halo(float cx, float cy, float radius, float alpha);   // halo radial suave
void draw_halo_col(float cx, float cy, float radius, u32 col); // halo del color col
/* cifras redondeadas de trazo fino (la hora y la temperatura): «0-9», «:», «°» y «-»; y arriba, cap su altura;
   align -1 izquierda, 0 centro, 1 derecha. Devuelven el ancho */
float draw_round_digits(const char *s, float x, float y, float cap, int align, u32 col);
float round_digits_width(const char *s, float cap);

// texto (fuente del sistema)
float text_lineh(float scale);
float glyph_w(u32 cp, float scale);
float text_width(const char *s, float scale);
float text_width_n(const char *s, int n, float scale);
void  text_draw(const char *s, float x, float y, float scale, u32 c);
void  text_draw_n(const char *s, int n, float x, float y, float scale, u32 c);
void  text_draw_center(const char *s, float cx, float y, float scale, u32 c);
void  text_draw_right(const char *s, float rx, float y, float scale, u32 c);
void  text_draw_clip(const char *s, float x, float y, float maxw, float scale, u32 c);
/* si no cabe: g_clip_ell = «…» (filas no marcadas de una lista); si no, se desplaza para leerlo entero */
extern bool g_clip_ell;
void  text_draw_ticker(const char *s, float x, float y, float maxw, float scale, u32 c, float t);
float text_ticker_time(const char *s, float maxw, float scale); /* segundos de una pasada (0 si cabe) */
void  text_draw_grad(const char *s, float x, float y, float scale, float phase, float alpha);
int   text_wrap_lines(const char *s, float maxw, float scale, int maxlines, float x, float y, u32 c, bool draw);

// utf8
u32 utf8_next(const char **p);
int utf8_len(u8 c);

// animación
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float ease_out_cubic(float t);
float ease_in_out(float t);
float ease_out_back(float t);
float approach(float v, float target, float speed);   // suavizado exponencial
// un muelle como los de iOS: response es lo que tarda (s) y damping cuánto rebota (1 = nada)
typedef struct { float x, v; } Spring;
#define SPR_SUAVE  0.50f, 1.00f
#define SPR_RAPIDO 0.30f, 0.82f
#define SPR_REBOTE 0.55f, 0.62f
float spring_step(Spring *s, float target, float response, float damping);
void spring_set(Spring *s, float x);

// texturas
typedef struct { C3D_Tex tex; Tex3DS_SubTexture sub; C2D_Image img; int w, h; bool ok; } Texture;
bool tex_from_rgba(Texture *t, const u8 *rgba, int w, int h);   // w,h <= 1024
bool tex_from_rgb565(Texture *t, const u16 *px, int w, int h);  // reutilizable (cámara)
void tex_nearest(Texture *t);
void tex_free(Texture *t);
void draw_texture(Texture *t, float x, float y, float w, float h, float alpha);
void draw_texture_round(Texture *t, float x, float y, float w, float h, float r, float alpha); /* esquinas redondas (r ≥ w/2: círculo) */
void draw_texture_tint(Texture *t, float x, float y, float w, float h, u32 col);
void draw_texture_part(Texture *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1);
void draw_texture_part_a(Texture *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, float alpha);
