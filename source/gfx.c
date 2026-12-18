/*
 * Cloud3DS
 * Copyright (C) 2026 VENOMSHiNE - https://github.com/venomshine/Cloud3DS
 *
 * Software libre bajo la GNU General Public License v3 con términos adicionales
 * de atribución (sección 7). Consulta LICENSE y NOTICE.md.
 */
// Cloud3DS - motor gráfico
#include "gfx.h"
#include "i18n.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

Theme T;
C3D_RenderTarget *g_top, *g_bot;
float g_time = 0, g_dt = 1.0f / 60.0f;

static C2D_TextBuf s_tbuf;
static float s_cw[0x800];        // cache de anchos (escala 1) para BMP básico
static bool  s_cw_ok[0x800];
// caché para el resto de caracteres (kanji, kana…): buscar un glifo en la fuente del sistema es lento
typedef struct { u32 cp; float w; signed char miss; bool wok; } GlyphC;
static GlyphC s_gc[4096];
static GlyphC *gcache(u32 cp) {
    unsigned h = (cp * 2654435761u) >> 20;           // 12 bits
    for (int i = 0; i < 16; i++) {
        GlyphC *g = &s_gc[(h + i) & 4095];
        if (g->cp == cp) return g;
        if (g->cp == 0) { g->cp = cp; g->miss = -1; g->wok = false; return g; }
    }
    GlyphC *g = &s_gc[h & 4095];                     // tabla llena en esa zona: se reutiliza
    g->cp = cp; g->miss = -1; g->wok = false;
    return g;
}
static float s_lineFeed = 30.0f;
static u64   s_last_ms;

#define Z 0.5f

static C2D_SpriteSheet s_sprites;   // logo, resplandor y halo (romfs:/gfx/sprites.t3x)
static void sprites_load(void);

// colores propios de Cloud3DS (azul marino, tarjetas, azul cielo y violeta)
A11y g_a11y;

/* paleta inspirada en los colores del sistema de iOS (variantes accesibles): el texto secundario y los colores de
   estado llegan a 4,5:1 sobre su fondo; con «Aumentar contraste», todos se acercan al texto principal */
void theme_set(bool dark) {
    bool hc = g_a11y.contrast;
    T.dark = dark;
    if (dark) {
        T.bg = col_hex(0x000000);       T.bg2 = col_hex(0x111113);
        T.surface = col_hex(0x1C1C1E);  T.surface2 = col_hex(0x2C2C2E);
        T.pill = col_hex(0x1C1C1E);     T.pill_hi = col_hex(0x3A3A3C);
        T.text = col_hex(0xFFFFFF);
        T.text2 = col_hex(hc ? 0xD1D1D6 : 0xAEAEB2);
        T.text3 = col_hex(hc ? 0xC7C7CC : 0x98989F);
        T.divider = col_hex(hc ? 0x636366 : 0x38383A);
        T.dim = RGBA(0, 0, 0, 150);     T.shadow = RGBA(0, 0, 0, 70);
        T.accent = col_hex(0xF5F5F7);   T.accent2 = col_hex(hc ? 0xD1D1D6 : 0xAEAEB2); // como el banner, al revés: tinta blanca
        T.ok = col_hex(0x30D158);       T.warn = col_hex(0xFF9F0A);   T.danger = col_hex(hc ? 0xFF8A84 : 0xFF6961);
    } else {
        T.bg = col_hex(0xF2F2F7);       T.bg2 = col_hex(0xE5E5EA);
        T.surface = col_hex(0xFFFFFF);  T.surface2 = col_hex(0xE5E5EA);
        T.pill = col_hex(0xFFFFFF);     T.pill_hi = col_hex(0xD1D1D6);
        T.text = col_hex(0x000000);
        T.text2 = col_hex(hc ? 0x2C2C2E : 0x48484D);
        T.text3 = col_hex(hc ? 0x3A3A3C : 0x636366);
        T.divider = col_hex(hc ? 0x8E8E93 : 0xC6C6C8);
        T.dim = RGBA(0, 0, 0, 100);     T.shadow = RGBA(0, 0, 0, 40);
        T.accent = col_hex(0x111111);   T.accent2 = col_hex(hc ? 0x3A3A3C : 0x636366); // como el banner: tinta negra
        T.ok = col_hex(0x007D27);       T.warn = col_hex(0xA05A00);   T.danger = col_hex(0xD70015);
    }
    T.fill = dark ? col_hex(0xF2F2F7) : col_hex(0x1C1C1E); T.on_fill = dark ? col_hex(0x111111) : col_hex(0xFFFFFF);
    T.fill_ok = col_hex(0x248A3D); T.fill_danger = col_hex(0xC0262D);
    T.accent_soft = col_alpha(T.accent, dark ? 0.22f : 0.14f);
    T.link = T.accent;             T.quote_bar = T.divider;
    T.code_bg = T.bg2;             T.code_text = T.text;          T.user_bubble = T.surface2; T.user_text = T.text;
}

void a11y_set(const A11y *a) {
    g_a11y = *a;
    if (g_a11y.text < 0) g_a11y.text = 0;
    if (g_a11y.text > 2) g_a11y.text = 2;
    theme_set(T.dark);
}

float a11y_anim(float speed) { return g_a11y.reduce_motion ? 0 : speed; }

void gfx_init(void) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4); // (1 MB: las páginas web con mucho texto piden muchas órdenes)
    C2D_Init(20000); // el navegador pinta su página (más grande que la pantalla) de una vez
    C2D_Prepare();
    g_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    g_bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    fontEnsureMapped();
    s_tbuf = C2D_TextBufNew(9000);
    FINF_s *fi = C2D_FontGetInfo(NULL);
    if (fi) s_lineFeed = fi->lineFeed;
    s_last_ms = osGetTime();
    theme_set(true);
    sprites_load();
#ifdef G3_FONTDBG
    { void font_debug(void); font_debug(); }
#endif
}

void gfx_exit(void) {
    if (s_sprites) C2D_SpriteSheetFree(s_sprites);
    C2D_TextBufDelete(s_tbuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void gfx_tick(void) {
    u64 now = osGetTime();
    float dt = (now - s_last_ms) / 1000.0f;
    s_last_ms = now;
    if (dt <= 0) dt = 1.0f / 60.0f;
    if (dt > 0.1f) dt = 0.1f;
    g_dt = dt;
    g_time += dt;
}

void gfx_frame_begin(void) {
    C2D_TextBufClear(s_tbuf);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void gfx_frame_end(void) { C3D_FrameEnd(0); }

static C3D_RenderTarget *s_cur;
// lo que va a una pantalla puede ir a una textura (el centro de control la difumina): s_cur sigue siendo la pantalla
static C3D_RenderTarget *s_redir_top, *s_redir_bot;
static bool s_redirected;
static C3D_RenderTarget *redir(C3D_RenderTarget *t) {
    C3D_RenderTarget *r = t == g_top ? s_redir_top : t == g_bot ? s_redir_bot : NULL;
    return r ? r : t;
}
void gfx_redirect(C3D_RenderTarget *screen, C3D_RenderTarget *to) {
    if (screen == g_top) s_redir_top = to;
    else if (screen == g_bot) s_redir_bot = to;
}

void gfx_target(C3D_RenderTarget *t, u32 clear) {
    C3D_RenderTarget *r = redir(t);
    C2D_TargetClear(r, clear);
    C2D_SceneBegin(r);
    s_cur = t;
    s_redirected = r != t;
    if (clear == T.bg) // (las pantallas: con su degradado suave, no planas)
        draw_screen_bg(t->linked ? t->frameBuf.height : t->frameBuf.width);
}

void gfx_resume(C3D_RenderTarget *t) {
    C3D_RenderTarget *r = redir(t);
    C2D_SceneBegin(r);
    s_cur = t;
    s_redirected = r != t;
}

// ------------------------------------------------------------ dibujar en una textura
bool gfx_rt_init(GfxRT *r, int w, int h) {
    memset(r, 0, sizeof *r);
    if (!C3D_TexInitVRAM(&r->tex, w, h, GPU_RGBA8)) return false;
    r->rt = C3D_RenderTargetCreateFromTex(&r->tex, GPU_TEXFACE_2D, 0, -1);
    if (!r->rt) { C3D_TexDelete(&r->tex); return false; }
    C3D_TexSetFilter(&r->tex, GPU_NEAREST, GPU_NEAREST);
    r->sub = (Tex3DS_SubTexture){(u16)w, (u16)h, 0.0f, 1.0f, 1.0f, 0.0f};
    r->img.tex = &r->tex;
    r->img.subtex = &r->sub;
    r->w = w, r->h = h;
    r->ok = true;
    return true;
}

void gfx_rt_free(GfxRT *r) {
    if (!r->ok) return;
    C3D_RenderTargetDelete(r->rt);
    C3D_TexDelete(&r->tex);
    r->ok = false;
}

void gfx_rt_begin(GfxRT *r, u32 clear) { gfx_target(r->rt, clear); }

void gfx_rt_draw(GfxRT *r, float x, float y) { C2D_DrawImageAt(r->img, x, y, Z, NULL, 1, 1); }

// ------------------------------------------------------------ difuminar una pantalla (el cristal del centro de control)
// Se dibuja en una textura, se reduce a un cuarto y luego a la mitad (cada vez, cuatro copias desplazadas que se
// mezclan a partes iguales) y se estira con el filtro lineal: queda como un desenfoque fuerte, casi gratis
static void img_at(C2D_Image im, float x, float y, float s, float a) {
    C2D_ImageTint t;
    C2D_AlphaImageTint(&t, a);
    C2D_DrawImageAt(im, x, y, Z, a < 0.999f ? &t : NULL, s, s);
}
static void taps(C2D_Image im, float s, float o) {
    static const float D[4][2] = {{-1, -1}, {1, 1}, {1, -1}, {-1, 1}};
    for (int k = 0; k < 4; k++)
        img_at(im, D[k][0] * o, D[k][1] * o, s, 1.0f / (k + 1));
}
bool gfx_blur_init(GfxBlur *b) {
    if (b->ok) return true;
    if (!gfx_rt_init(&b->full, 512, 256)) return false;
    if (!gfx_rt_init(&b->mid, 128, 64)) { gfx_rt_free(&b->full); return false; }
    if (!gfx_rt_init(&b->tiny, 64, 32)) { gfx_rt_free(&b->mid); gfx_rt_free(&b->full); return false; }
    C3D_TexSetFilter(&b->full.tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilter(&b->mid.tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilter(&b->tiny.tex, GPU_LINEAR, GPU_LINEAR);
    b->ok = true;
    return true;
}
void gfx_blur_free(GfxBlur *b) {
    if (!b->ok) return;
    gfx_rt_free(&b->tiny), gfx_rt_free(&b->mid), gfx_rt_free(&b->full);
    b->ok = false;
}
void gfx_blur_begin(GfxBlur *b, C3D_RenderTarget *screen) {
    if (b->ok) gfx_redirect(screen, b->full.rt);
}
void gfx_blur_end(GfxBlur *b, C3D_RenderTarget *screen, float amount) {
    gfx_redirect(screen, NULL);
    if (!b->ok) return;
    gfx_rt_begin(&b->mid, 0);
    taps(b->full.img, 0.25f, 0.5f);
    gfx_rt_begin(&b->tiny, 0);
    taps(b->mid.img, 0.5f, 0.5f);
    gfx_target(screen, 0);
    if (amount < 0.999f) img_at(b->full.img, 0, 0, 1, 1);
    if (amount > 0.001f) { // (tres capas un poco desplazadas, para que no se vean los cuadros de la reducida)
        img_at(b->tiny.img, 0, 0, 8, amount);
        img_at(b->tiny.img, -3, -2, 8, amount * 0.5f);
        img_at(b->tiny.img, 3, 2, 8, amount * 0.33f);
    }
}

// ------------------------------------------------------------ la pantalla de abajo se encoge detrás de una hoja
// Como en iOS: lo que queda detrás de una hoja se hace un poco más pequeño, con las esquinas redondeadas sobre negro.
// Las hojas avisan de cuánto están abiertas (gfx_sheet_note); el fotograma siguiente empieza encogido y la hoja
// vuelve a la escala normal antes de dibujar su velo (gfx_view_unshrink)
static float s_sk_prev, s_sk_now;
static bool s_shrunk;
static float s_vs = 1, s_vpx, s_vpy, s_vty, s_vtx;
static void vmap(float *x, float *y) {
    *x = s_vpx + (*x - s_vpx) * s_vs + s_vtx;
    *y = s_vpy + (*y - s_vpy) * s_vs + s_vty;
}
void gfx_sheet_note(float k) {
    if (k > s_sk_now) s_sk_now = k;
}
void gfx_view_custom(bool on) { // (otra transformación por medio, como el lector girado: se deja estar)
    if (on) s_shrunk = false;
}
void gfx_sheet_frame(void) {
    s_sk_prev = s_sk_now, s_sk_now = 0;
    float k = clampf(s_sk_prev, 0, 1);
    if (k < 0.002f || g_a11y.reduce_motion || s_redirected)
        return;
    draw_rect(0, 0, BOT_W, SCR_H, 0xFF000000);
    s_vs = 1 - 0.075f * k, s_vpx = BOT_W / 2.0f, s_vpy = SCR_H / 2.0f, s_vty = 4 * k, s_vtx = 0;
    C2D_Flush();
    C2D_ViewReset();
    C2D_ViewTranslate(s_vpx, s_vpy + s_vty), C2D_ViewScale(s_vs, s_vs), C2D_ViewTranslate(-s_vpx, -s_vpy);
    s_shrunk = true;
    draw_screen_bg(BOT_W);
}
static void corner_mask(float px, float py, float dx, float dy, float r, u32 c) {
    float ox = px + dx * r, oy = py + dy * r, a0 = atan2f(-dy, 0) , a1 = atan2f(0, -dx);
    // (el arco va de la vertical a la horizontal por el lado de la esquina)
    if (fabsf(a1 - a0) > (float)M_PI) a1 += a1 < a0 ? 2 * (float)M_PI : -2 * (float)M_PI;
    const int N = 6;
    for (int i = 0; i < N; i++) {
        float t0 = a0 + (a1 - a0) * i / N, t1 = a0 + (a1 - a0) * (i + 1) / N;
        draw_tri(px, py, ox + cosf(t0) * r, oy + sinf(t0) * r, ox + cosf(t1) * r, oy + sinf(t1) * r, c);
    }
}
void gfx_view_unshrink(void) {
    if (!s_shrunk) return;
    s_shrunk = false;
    C2D_Flush();
    C2D_ViewReset();
    float x0 = 0, y0 = 0, x1 = BOT_W, y1 = SCR_H;
    vmap(&x0, &y0), vmap(&x1, &y1);
    float r = 14 * clampf(s_sk_prev, 0, 1);
    if (r > 0.5f) {
        corner_mask(x0, y0, 1, 1, r, 0xFF000000);
        corner_mask(x1, y0, -1, 1, r, 0xFF000000);
        corner_mask(x0, y1, 1, -1, r, 0xFF000000);
        corner_mask(x1, y1, -1, -1, r, 0xFF000000);
    }
}

// recorte rectangular (coordenadas de pantalla; el framebuffer de la 3DS está girado 90°)
// el recorte que está puesto (para que un texto que se desplaza recorte dentro de él y luego lo devuelva)
static struct { bool on; float x, y, w, h; } s_clipr;
static void scissor(float x, float y, float w, float h);
// la pantalla de abajo dibujada a otra escala y en otro sitio (minimizar una app): lo de después, y su recorte, también
void gfx_view_set(float px, float py, float s, float tx, float ty) {
    C2D_Flush();
    s_vs = s, s_vpx = px, s_vpy = py, s_vtx = tx, s_vty = ty;
    C2D_ViewReset();
    C2D_ViewTranslate(px + tx, py + ty), C2D_ViewScale(s, s), C2D_ViewTranslate(-px, -py);
    s_shrunk = true;
    if (s_clipr.on) scissor(s_clipr.x, s_clipr.y, s_clipr.w, s_clipr.h);
}
// vuelve a la escala normal; r > 0: las esquinas de lo encogido, redondeadas sobre col
void gfx_view_end(float r, u32 col) {
    if (!s_shrunk) return;
    s_shrunk = false;
    C2D_Flush();
    C2D_ViewReset();
    if (s_clipr.on) scissor(s_clipr.x, s_clipr.y, s_clipr.w, s_clipr.h);
    float x0 = 0, y0 = 0, x1 = BOT_W, y1 = SCR_H;
    vmap(&x0, &y0), vmap(&x1, &y1);
    if (r > 0.5f) {
        corner_mask(x0, y0, 1, 1, r, col);
        corner_mask(x1, y0, -1, 1, r, col);
        corner_mask(x0, y1, 1, -1, r, col);
        corner_mask(x1, y1, -1, -1, r, col);
    }
}

void gfx_clip(float x, float y, float w, float h) {
    s_clipr.on = true, s_clipr.x = x, s_clipr.y = y, s_clipr.w = w, s_clipr.h = h;
    scissor(x, y, w, h);
}
static void scissor(float x, float y, float w, float h) {
    C2D_Flush();
    if (s_redirected) { // (en la textura que se difumina, sin recortar: no está girada como la pantalla y no se nota)
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        return;
    }
    if (s_shrunk) { // (lo de detrás de una hoja está encogido: el recorte también)
        float x0 = x, y0 = y, x1 = x + w, y1 = y + h;
        vmap(&x0, &y0), vmap(&x1, &y1);
        x = x0, y = y0, w = x1 - x0, h = y1 - y0;
    }
    int sw = s_cur == g_top ? TOP_W : BOT_W;
    int l = 240 - (int)(y + h), t = sw - (int)(x + w), r = 240 - (int)y, b = sw - (int)x;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > 240) r = 240;
    if (b > sw) b = sw;
    if (r < l) r = l;
    if (b < t) b = t;
    C3D_SetScissor(GPU_SCISSOR_NORMAL, l, t, r, b);
}

void gfx_clip_off(void) {
    s_clipr.on = false;
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}

// ---------------------------------------------------------------- color
u32 col_alpha(u32 c, float a) {
    a = clampf(a, 0, 1);
    u32 al = (u32)(((c >> 24) & 0xFF) * a);
    return (c & 0x00FFFFFF) | (al << 24);
}
u32 col_lerp(u32 a, u32 b, float t) {
    t = clampf(t, 0, 1);
    u32 r = 0;
    for (int i = 0; i < 32; i += 8) {
        float ca = (a >> i) & 0xFF, cb = (b >> i) & 0xFF;
        r |= ((u32)(ca + (cb - ca) * t) & 0xFF) << i;
    }
    return r;
}
u32 col_hex(u32 rgb) { return C2D_Color32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 0xFF); }

static float lin(u32 v) { float c = v / 255.0f; return c <= 0.03928f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
u32 col_on(u32 bg) {
    // texto sobre un fondo de color: blanco o negro, el que más contraste dé (WCAG)
    float L = 0.2126f * lin(bg & 0xFF) + 0.7152f * lin((bg >> 8) & 0xFF) + 0.0722f * lin((bg >> 16) & 0xFF);
    return (1.05f / (L + 0.05f)) >= ((L + 0.05f) / 0.05f) ? 0xFFFFFFFF : 0xFF000000;
}

u32 brand_grad(float t) {
    // el brillo metálico del banner (cíclico): la tinta, un gris plata y vuelta; en oscuro, al revés
    static const u32 dk[4] = {0xFFFFFF, 0x8E8E93, 0xE5E5EA, 0xFFFFFF}, lt[4] = {0x111111, 0x8E8E93, 0x3A3A3C, 0x111111};
    const u32 *stops = T.dark ? dk : lt;
    t = t - floorf(t);
    float f = t * 3.0f;
    int i = (int)f; if (i > 2) i = 2;
    return col_lerp(col_hex(stops[i]), col_hex(stops[i + 1]), f - i);
}

// ---------------------------------------------------------------- formas
static bool cmd_room(void);

void draw_rect(float x, float y, float w, float h, u32 c) {
    if (!cmd_room()) return;
    if (w <= 0 || h <= 0) return;
    C2D_DrawRectSolid(x, y, Z, w, h, c);
}

static void corner_fan(float cx, float cy, float r, float a0, u32 c) {
    // a0 es siempre un múltiplo de 90°: con la tabla de un cuarto de vuelta, sin senos ni cosenos en cada esquina
    // (se dibujan muchísimas: cada tarjeta, botón, sombra y fila)
    enum { N = 6 };
    static const float CS[N + 1] = {1.0f, 0.96592583f, 0.86602540f, 0.70710678f, 0.5f, 0.25881905f, 0.0f};
    int q = (int)lroundf(a0 / (float)M_PI_2) & 3;
    float px = 0, py = 0;
    for (int i = 0; i <= N; i++) {
        float co = CS[i], si = CS[N - i], dx, dy;
        switch (q) {
        case 0: dx = co, dy = si; break;
        case 1: dx = -si, dy = co; break;
        case 2: dx = -co, dy = -si; break;
        default: dx = si, dy = -co; break;
        }
        float nx = cx + dx * r, ny = cy + dy * r;
        if (i)
            C2D_DrawTriangle(cx, cy, c, px, py, c, nx, ny, c, Z);
        px = nx, py = ny;
    }
}

void draw_rrect(float x, float y, float w, float h, float r, u32 c) {
    if (!cmd_room()) return;
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1) { draw_rect(x, y, w, h, c); return; }
    C2D_DrawRectSolid(x + r, y, Z, w - 2 * r, h, c);
    C2D_DrawRectSolid(x, y + r, Z, r, h - 2 * r, c);
    C2D_DrawRectSolid(x + w - r, y + r, Z, r, h - 2 * r, c);
    corner_fan(x + r, y + r, r, (float)M_PI, c);
    corner_fan(x + w - r, y + r, r, (float)(M_PI * 1.5), c);
    corner_fan(x + w - r, y + h - r, r, 0, c);
    corner_fan(x + r, y + h - r, r, (float)M_PI_2, c);
}

void draw_rrect_border(float x, float y, float w, float h, float r, float bw, u32 border, u32 fill) {
    draw_rrect(x, y, w, h, r, border);
    draw_rrect(x + bw, y + bw, w - 2 * bw, h - 2 * bw, r - bw > 0 ? r - bw : 0, fill);
}

void draw_rrect_outline(float x, float y, float w, float h, float r, float th, u32 c) {
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    float o = th / 2;
    draw_line(x + r, y + o, x + w - r, y + o, th, c);
    draw_line(x + r, y + h - o, x + w - r, y + h - o, th, c);
    draw_line(x + o, y + r, x + o, y + h - r, th, c);
    draw_line(x + w - o, y + r, x + w - o, y + h - r, th, c);
    if (r > o) {
        draw_arc(x + r, y + r, r - o, th, (float)M_PI, (float)(M_PI * 1.5), c);
        draw_arc(x + w - r, y + r, r - o, th, (float)(M_PI * 1.5), (float)(M_PI * 2), c);
        draw_arc(x + w - r, y + h - r, r - o, th, 0, (float)M_PI_2, c);
        draw_arc(x + r, y + h - r, r - o, th, (float)M_PI_2, (float)M_PI, c);
    }
}

/* profundidad (como en 3dsDL, a la manera de iOS): sombra difusa en capas en lugar de una mancha dura, rectángulos
 * redondeados con degradado de arriba abajo, un filo de luz arriba y el fondo de la pantalla con un degradado suave */
void draw_shadow(float x, float y, float w, float h, float r, u32 c) {
    const int L = 4;
    u32 a0 = (c >> 24) & 0xFF;
    for (int i = L; i >= 1; i--) {
        float g = i * 1.2f;
        u32 cc = (c & 0x00FFFFFF) | ((u32)(a0 * (T.dark ? 0.32f : 0.42f)) << 24);
        draw_rrect(x - g, y - g * 0.5f, w + 2 * g, h + 2 * g, r + g, cc);
    }
}

void draw_rrect_vgrad(float x, float y, float w, float h, float r, u32 top, u32 bot) {
    if (!cmd_room()) return;
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1) { draw_grad_v(x, y, w, h, top, bot); return; }
    u32 ct = col_lerp(top, bot, r / h), cb = col_lerp(top, bot, 1 - r / h);
    C2D_DrawRectangle(x + r, y, Z, w - 2 * r, h, top, top, bot, bot);
    C2D_DrawRectangle(x, y + r, Z, r, h - 2 * r, ct, ct, cb, cb);
    C2D_DrawRectangle(x + w - r, y + r, Z, r, h - 2 * r, ct, ct, cb, cb);
    corner_fan(x + r, y + r, r, (float)M_PI, ct);
    corner_fan(x + w - r, y + r, r, (float)(M_PI * 1.5), ct);
    corner_fan(x + w - r, y + h - r, r, 0, cb);
    corner_fan(x + r, y + h - r, r, (float)M_PI_2, cb);
}

void draw_sheen(float x, float y, float w, float r, float a) {
    if (w <= 2 * r) return;
    draw_rect(x + r * 0.8f, y + 0.5f, w - r * 1.6f, 1, RGBA(255, 255, 255, (u8)(255 * a * (T.dark ? 0.10f : 0.75f))));
}

// el cuerpo de un botón: con su sombra (no apretado), su degradado, su filo de luz; apretado, se hunde un poco
// cada botón recuerda su muelle por su sitio en la pantalla: al apretarlo se encoge y al soltarlo rebota
static struct { int key; float seen; Spring s; } g_press[16];
static float press_scale(float x, float y, bool pressed) {
    int key = ((int)x << 12) ^ (int)y, free = 0;
    float old = 1e9f;
    for (int i = 0; i < 16; i++) {
        if (g_press[i].key == key && g_time - g_press[i].seen < 0.5f) {
            g_press[i].seen = g_time;
            return spring_step(&g_press[i].s, pressed ? 0.94f : 1.0f, SPR_REBOTE);
        }
        if (g_press[i].seen < old) { old = g_press[i].seen; free = i; }
    }
    if (!pressed) return 1; // sin tocar, no ocupa sitio
    g_press[free].key = key;
    g_press[free].seen = g_time;
    spring_set(&g_press[free].s, 1);
    return spring_step(&g_press[free].s, 0.94f, SPR_REBOTE);
}

void draw_button_body(float x, float y, float w, float h, float r, u32 bg, bool pressed, float a) {
    bool solid = ((bg >> 24) & 0xFF) > 200;
    float sc = press_scale(x, y, pressed);
    if (sc != 1) {
        float nw = w * sc, nh = h * sc;
        x += (w - nw) / 2;
        y += (h - nh) / 2;
        w = nw;
        h = nh;
    }
    if (pressed) {
        bg = col_lerp(bg, T.text, 0.15f);
    } else if (solid)
        draw_shadow(x, y + 2, w, h, r, col_alpha(T.shadow, a));
    if (!solid) {
        draw_rrect(x, y, w, h, r, col_alpha(bg, a));
        return;
    }
    u32 top = col_lerp(bg, 0xFFFFFFFF, pressed ? 0.02f : 0.10f), bot = col_lerp(bg, 0xFF000000, pressed ? 0.04f : 0.10f);
    draw_rrect_vgrad(x, y, w, h, r, col_alpha(top, a), col_alpha(bot, a));
    if (!pressed)
        draw_rect(x + r * 0.8f, y + 0.6f, w - r * 1.6f, 1, RGBA(255, 255, 255, (u8)(255 * a * 0.22f)));
}

// una tarjeta: su color con un poco más de luz arriba que abajo y el filo de luz
void draw_surface(float x, float y, float w, float h, float r, float a) {
    draw_rrect_vgrad(x, y, w, h, r, col_alpha(T.surface, a), col_alpha(col_lerp(T.surface, T.bg, T.dark ? 0.45f : 0.30f), a));
    draw_sheen(x, y, w, r, a);
    // el filo fino del banner: la tarjeta se recorta limpia sobre el fondo
    draw_rrect_outline(x, y, w, h, r, 1, T.dark ? RGBA(255, 255, 255, (u8)(18 * a)) : RGBA(0, 0, 0, (u8)(14 * a)));
}

void draw_screen_bg(float w) {
    u32 top = T.dark ? col_hex(0x16161A) : col_hex(0xFBFBFD), bot = T.dark ? col_hex(0x000000) : col_hex(0xE6E6EC);
    draw_grad_v(0, 0, w, 240, top, bot);
}

void draw_grad_h(float x, float y, float w, float h, u32 c0, u32 c1) {
    C2D_DrawRectangle(x, y, Z, w, h, c0, c1, c0, c1);
}
void draw_grad_v(float x, float y, float w, float h, u32 c0, u32 c1) {
    C2D_DrawRectangle(x, y, Z, w, h, c0, c0, c1, c1);
}
void draw_grad4(float x, float y, float w, float h, u32 tl, u32 tr, u32 bl, u32 br) {
    C2D_DrawRectangle(x, y, Z, w, h, tl, tr, bl, br);
}

void draw_circle(float x, float y, float r, u32 c) { C2D_DrawCircleSolid(x, y, Z, r, c); }

void draw_arc(float x, float y, float r, float th, float a0, float a1, u32 c) {
    int n = (int)(fabsf(a1 - a0) * r / 3.0f) + 4;
    if (n > 48) n = 48;
    float ri = r - th / 2, ro = r + th / 2;
    for (int i = 0; i < n; i++) {
        float t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        float c0 = cosf(t0), s0 = sinf(t0), c1 = cosf(t1), s1 = sinf(t1);
        C2D_DrawTriangle(x + c0 * ri, y + s0 * ri, c, x + c0 * ro, y + s0 * ro, c, x + c1 * ro, y + s1 * ro, c, Z);
        C2D_DrawTriangle(x + c0 * ri, y + s0 * ri, c, x + c1 * ro, y + s1 * ro, c, x + c1 * ri, y + s1 * ri, c, Z);
    }
}
void draw_ring(float x, float y, float r, float th, u32 c) { draw_arc(x, y, r, th, 0, (float)(2 * M_PI), c); }

void draw_line(float x0, float y0, float x1, float y1, float th, u32 c) {
    C2D_DrawLine(x0, y0, c, x1, y1, c, th, Z);
}
void draw_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c) {
    C2D_DrawTriangle(x0, y0, c, x1, y1, c, x2, y2, c, Z);
}

// Destello de 4 puntas (curva tipo astroide), con degradado por vértice
static void sparkle_impl(float cx, float cy, float r, float rot, float alpha, bool grad, u32 mono) {
    const int N = 40;
    float pxp = 0, pyp = 0; u32 pc = 0;
    u32 center = grad ? col_alpha(T.text, alpha) : mono;
    float cr = cosf(rot), sr = sinf(rot);
    for (int i = 0; i <= N; i++) {
        float t = (float)(2 * M_PI) * i / N;
        float ct = cosf(t), st = sinf(t);
        float x = (ct >= 0 ? 1 : -1) * powf(fabsf(ct), 2.6f);
        float y = (st >= 0 ? 1 : -1) * powf(fabsf(st), 2.6f);
        float px = cx + (x * cr - y * sr) * r;
        float py = cy + (x * sr + y * cr) * r;
        u32 c = grad ? col_alpha(brand_grad((float)i / N * 0.75f + g_time * 0.05f), alpha) : mono;
        if (i > 0) C2D_DrawTriangle(cx, cy, center, pxp, pyp, pc, px, py, c, Z);
        pxp = px; pyp = py; pc = c;
    }
}
void draw_sparkle(float cx, float cy, float r, float rot, float alpha) { sparkle_impl(cx, cy, r, rot, alpha, true, 0); }

// logo de Cloud3DS: imágenes suavizadas generadas en el PC (tools/gen_art.py), no figuras.
// Están centradas en la caja real de la nube, así que (cx, cy) es su centro visual.
enum { SPR_LOGO256, SPR_LOGO128, SPR_LOGO64, SPR_LOGO32, SPR_GLOW, SPR_HALO,
       SPR_MARK128, SPR_MARK64, SPR_MARK32, SPR_MK_BG, // (las piezas del logo de i3DS siguen a SPR_MK_BG en el orden de MarkPart)
       SPR_RD0 = SPR_MK_BG + 5 }; // las cifras redondeadas: 0…9, «:», «°» y «−»

static void sprites_load(void) {
    s_sprites = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
    if (!s_sprites) return;
    C2D_Image im = C2D_SpriteSheetGetImage(s_sprites, 0);
    C3D_TexSetFilter(im.tex, GPU_LINEAR, GPU_LINEAR);   // escalado suave
}

static void sprite_at(int idx, float cx, float cy, float size, float alpha) {
    if (!s_sprites || alpha <= 0.003f || size <= 0.5f) return;
    C2D_Image im = C2D_SpriteSheetGetImage(s_sprites, idx);
    float sc = size / im.subtex->width;
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint, clampf(alpha, 0, 1));
    C2D_DrawImageAt(im, cx - size / 2, cy - size / 2, Z, &tint, sc, sc);
}

// r: «radio» de la nube; su caja mide 1.7r de ancho y 1.24r de alto
void draw_cloud(float cx, float cy, float r, float alpha) {
    float size = 1.86f * r;                      // la nube ocupa el 91 % del ancho de la imagen
    int idx = size > 128 ? SPR_LOGO256 : size > 64 ? SPR_LOGO128 : size > 32 ? SPR_LOGO64 : SPR_LOGO32;
    sprite_at(idx, cx, cy, size, alpha);
}

// logo de i3DS (tools/gen_brand.py --sprites): el icono entero, centrado en (cx, cy) y de size píxeles de lado
void draw_mark(float cx, float cy, float size, float alpha) {
    int idx = size > 64 ? SPR_MARK128 : size > 32 ? SPR_MARK64 : SPR_MARK32;
    sprite_at(idx, cx, cy, size, alpha);
}
// una pieza del logo, a la misma escala que draw_mark: así encajan unas sobre otras (la presentación)
void draw_mark_part(MarkPart part, float cx, float cy, float size, float alpha) {
    sprite_at(SPR_MK_BG + part, cx, cy, size, alpha);
}

// ------------------------------------------------------------ las cifras redondeadas (tools/gen_digits.py)
#define RD_PX  112.0f  // el tamaño al que se dibujaron
#define RD_PAD 6.5f    // lo que sobra a cada lado y por arriba
#define RD_CAP 82.5f   // lo alto de una cifra
static int rd_idx(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c == ':' ? 10 : (unsigned char)c == 0xB0 ? 11 : c == '-' ? 12 : -1; // («°» en UTF-8: C2 B0)
}
float round_digits_width(const char *s, float cap) {
    if (!s_sprites) return 0;
    float k = cap / RD_CAP, w = 0;
    for (; *s; s++) {
        int i = rd_idx(*s);
        if (i < 0) continue;
        C2D_Image im = C2D_SpriteSheetGetImage(s_sprites, SPR_RD0 + i);
        w += (im.subtex->width - 2 * RD_PAD) * k;
    }
    return w;
}
// las cifras que cambian ruedan: la vieja sube y se apaga mientras la nueva entra desde abajo (la hora, la temperatura)
static struct { int key; float seen, t; char cur[16], old[16]; } g_roll[6];
float draw_round_digits(const char *s, float x, float y, float cap, int align, u32 col) {
    float w = round_digits_width(s, cap);
    if (!w || !(col >> 24)) return w;
    float k = cap / RD_CAP;
    // su hueco por su sitio en la pantalla (antes de alinear: el ancho cambia con las cifras)
    int key = ((int)x << 12) ^ (int)y ^ ((int)cap << 24), slot = -1;
    x -= align > 0 ? w : align == 0 ? w / 2 : 0;
    float oldest = 1e9f;
    for (int i = 0; i < 6; i++) {
        if (g_roll[i].key == key && g_time - g_roll[i].seen < 0.5f) { slot = i; break; }
        if (g_roll[i].seen < oldest) { oldest = g_roll[i].seen; slot = i; }
    }
    if (g_roll[slot].key != key || g_time - g_roll[slot].seen >= 0.5f) {
        g_roll[slot].key = key;
        g_roll[slot].t = 1;
        snprintf(g_roll[slot].cur, sizeof g_roll[slot].cur, "%s", s);
        g_roll[slot].old[0] = 0;
    } else if (strcmp(g_roll[slot].cur, s)) {
        memcpy(g_roll[slot].old, g_roll[slot].cur, sizeof g_roll[slot].old);
        snprintf(g_roll[slot].cur, sizeof g_roll[slot].cur, "%s", s);
        g_roll[slot].t = g_a11y.reduce_motion ? 1 : 0;
    }
    g_roll[slot].seen = g_time;
    if (g_roll[slot].t < 1) g_roll[slot].t = fminf(1, g_roll[slot].t + g_dt / 0.38f);
    float e = ease_out_cubic(g_roll[slot].t), dy = cap * 0.45f;
    bool roll = e < 1 && strlen(g_roll[slot].old) == strlen(s);
    C2D_ImageTint tint;
    for (int n = 0; s[n]; n++) {
        int i = rd_idx(s[n]);
        if (i < 0) continue;
        C2D_Image im = C2D_SpriteSheetGetImage(s_sprites, SPR_RD0 + i);
        int j = roll ? rd_idx(g_roll[slot].old[n]) : -1;
        if (roll && j >= 0 && g_roll[slot].old[n] != s[n]) {
            C2D_Image om = C2D_SpriteSheetGetImage(s_sprites, SPR_RD0 + j);
            C2D_PlainImageTint(&tint, col_alpha(col, 1 - e), 1.0f);
            C2D_DrawImageAt(om, x - RD_PAD * k, y - RD_PAD * k - dy * e, Z, &tint, k, k);
            C2D_PlainImageTint(&tint, col_alpha(col, e), 1.0f);
            C2D_DrawImageAt(im, x - RD_PAD * k, y - RD_PAD * k + dy * (1 - e), Z, &tint, k, k);
        } else {
            C2D_PlainImageTint(&tint, col, 1.0f);
            C2D_DrawImageAt(im, x - RD_PAD * k, y - RD_PAD * k, Z, &tint, k, k);
        }
        x += (im.subtex->width - 2 * RD_PAD) * k;
    }
    return w;
}

void draw_cloud_glow(float cx, float cy, float r, float alpha) { sprite_at(SPR_GLOW, cx, cy, 3.2f * r, alpha); }
void draw_halo(float cx, float cy, float radius, float alpha) { sprite_at(SPR_HALO, cx, cy, 2 * radius, alpha); }
// el mismo halo, del color col (con su alfa): luces de color suaves (la aurora de Música)
void draw_halo_col(float cx, float cy, float radius, u32 col) {
    if (!s_sprites || radius <= 0.5f || !(col >> 24)) return;
    C2D_Image im = C2D_SpriteSheetGetImage(s_sprites, SPR_HALO);
    float size = 2 * radius, sc = size / im.subtex->width;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, col, 1.0f);
    C2D_DrawImageAt(im, cx - size / 2, cy - size / 2, Z, &tint, sc, sc);
}
void draw_sparkle_mono(float cx, float cy, float r, float rot, u32 c) { sparkle_impl(cx, cy, r, rot, 1, false, c); }

// ---------------------------------------------------------------- el estilo del banner
// la baldosa de un icono, como las del banner: sombra difusa, degradado de arriba abajo, el filo fino y la luz de arriba
void draw_tile_body(float x, float y, float s, float a) {
    float r = s * 0.27f;
    draw_shadow(x, y + s * 0.04f, s, s, r, col_alpha(T.shadow, a));
    u32 top = T.dark ? col_hex(0x3A3A3C) : col_hex(0xFFFFFF), bot = T.dark ? col_hex(0x1C1C1E) : col_hex(0xE8E8EE);
    draw_rrect_vgrad(x, y, s, s, r, col_alpha(top, a), col_alpha(bot, a));
    draw_rrect_outline(x, y, s, s, r, 1, T.dark ? RGBA(255, 255, 255, (u8)(30 * a)) : RGBA(0, 0, 0, (u8)(22 * a)));
    if (T.dark)
        draw_sheen(x, y, s, r, a * 3);
}

static float metal_phase(void) { return g_a11y.reduce_motion ? 0 : g_time * 0.06f; }

// la barra que se llena con el brillo metálico del banner (el de la barra del espacio de la SD)
void draw_metal_bar(float x, float y, float w, float h, float f, float a) {
    float r = h / 2;
    draw_rrect(x, y, w, h, r, col_alpha(T.surface2, a));
    f = clampf(f, 0, 1);
    float fw = fmaxf(h, w * f), ph = metal_phase();
    const int N = 10;
    float x0 = x + r, x1 = x + fw - r;
    draw_circle(x + r, y + r, r, col_alpha(brand_grad(ph), a));
    draw_circle(x1 > x0 ? x1 : x0, y + r, r, col_alpha(brand_grad(ph + 0.75f * (fw - r) / fw), a));
    if (x1 <= x0) return;
    for (int i = 0; i < N; i++) {
        float sx = x0 + (x1 - x0) * i / N, ex = x0 + (x1 - x0) * (i + 1) / N;
        u32 c0 = col_alpha(brand_grad(ph + 0.75f * (sx - x) / fw), a), c1 = col_alpha(brand_grad(ph + 0.75f * (ex - x) / fw), a);
        draw_grad_h(sx, y, ex - sx + 0.5f, h, c0, c1);
    }
}

// el anillo que se llena alrededor del icono, con el mismo brillo; sin saber cuánto falta, un trozo que gira
void draw_metal_ring(float cx, float cy, float r, float th, float f, float a) {
    draw_ring(cx, cy, r, th, col_alpha(T.surface2, a));
    float a0 = -(float)M_PI / 2, span = 2 * (float)M_PI * clampf(f, 0, 1), ph = metal_phase();
    if (f < 0) {
        a0 += g_a11y.reduce_motion ? 0 : g_time * 4;
        span = (float)M_PI * 0.45f;
    }
    if (span <= 0.001f) return;
    int n = (int)(span / (2 * (float)M_PI) * 40) + 2;
    for (int i = 0; i < n; i++) {
        float t0 = a0 + span * i / n, t1 = a0 + span * (i + 1) / n + 0.02f;
        draw_arc(cx, cy, r, th, t0, t1, col_alpha(brand_grad(ph + 0.9f * i / n), a));
    }
    float e = a0 + span;
    draw_circle(cx + cosf(a0) * r, cy + sinf(a0) * r, th / 2, col_alpha(brand_grad(ph), a));
    draw_circle(cx + cosf(e) * r, cy + sinf(e) * r, th / 2, col_alpha(brand_grad(ph + 0.9f), a));
}

// un círculo con volumen (el aviso, el resultado): dos aros suaves de su color alrededor, el degradado y la luz de arriba
void draw_glow_disc(float cx, float cy, float r, u32 top, u32 bot, float a) {
    if (r < 1) return;
    draw_circle(cx, cy, r * 1.62f, col_alpha(col_lerp(T.bg, bot, 0.07f), a));
    draw_circle(cx, cy, r * 1.3f, col_alpha(col_lerp(T.bg, bot, 0.12f), a));
    draw_rrect_vgrad(cx - r, cy - r, 2 * r, 2 * r, r, col_alpha(top, a), col_alpha(bot, a));
    draw_arc(cx, cy, r - 1.2f, 1.2f, (float)M_PI * 1.15f, (float)M_PI * 1.85f, RGBA(255, 255, 255, (u8)(70 * a)));
}

// barra «cargando» con un brillo que se desplaza
void draw_shimmer_bar(float x, float y, float w, float h, float phase) {
    u32 a = col_alpha(T.text, 0.16f), b = col_alpha(T.text, 0.05f), c = col_alpha(T.surface2, 0.6f); // brillo plateado
    float p = phase - floorf(phase);
    float seg = w / 3;
    float off = p * w;
    // fondo
    draw_rrect(x, y, w, h, h / 2, c);
    // brillo
    float sx = x + off - seg;
    float ex = sx + seg * 2;
    if (sx < x) sx = x;
    if (ex > x + w) ex = x + w;
    if (ex > sx) {
        float mid = (sx + ex) / 2;
        draw_grad_h(sx, y, mid - sx, h, col_alpha(b, 0), a);
        draw_grad_h(mid, y, ex - mid, h, a, col_alpha(b, 0));
    }
}

// ---------------------------------------------------------------- utf8 / texto
int utf8_len(u8 c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

u32 utf8_next(const char **pp) {
    const u8 *p = (const u8 *)*pp;
    u32 c = *p;
    int n = utf8_len(c);
    if (n == 1) { *pp += 1; return c; }
    u32 cp = c & (0xFF >> (n + 1));
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) { *pp += i; return 0xFFFD; }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *pp += n;
    return cp;
}

static float text_lineh_r(float scale);
static float glyph_w_r(u32 cp, float scale);
static float text_width_n_r(const char *s, int n, float scale);
static float text_width_r(const char *s, float scale);
static void text_draw_r(const char *s, float x, float y, float scale, u32 c);
static void text_draw_n_r(const char *s, int n, float x, float y, float scale, u32 c);
static void text_draw_ticker_r(const char *s, float x, float y, float maxw, float scale, u32 c, float t);
static void text_draw_clip_r(const char *s, float x, float y, float maxw, float scale, u32 c);
static float cjk_scale(float s);
// en japonés los kanji van más grandes (ver cjk_scale), así que las líneas necesitan algo más de aire
static float text_lineh_r(float scale) { return s_lineFeed * (g_lang == LANG_JA ? 0.12f * scale + 0.88f * cjk_scale(scale) : scale); }

// glifos que la fuente no tiene (p. ej. «¡» en la fuente de algunos emuladores): no se dibujan
static int s_alter = -1;
static unsigned char s_miss[0x800];          // 0 = sin calcular, 1 = está, 2 = falta
static bool glyph_missing(u32 cp) {
    if (cp < 0x80) return false;
    if (cp < 0x800 && s_miss[cp]) return s_miss[cp] == 2;
    GlyphC *gc = cp >= 0x800 ? gcache(cp) : NULL;
    if (gc && gc->miss >= 0) return gc->miss;
    if (s_alter < 0) { FINF_s *fi = C2D_FontGetInfo(NULL); s_alter = fi ? fi->alterCharIndex : 0xFFFF; }
    int gi = C2D_FontGlyphIndexFromCodePoint(NULL, cp);
    bool miss = gi == s_alter;
    // glifo vacío que no es un espacio (la fuente libre de los emuladores trae «¡» en blanco)
    bool space = cp == 0xA0 || cp == 0x3000 || (cp >= 0x2000 && cp <= 0x200F) || cp == 0x202F || cp == 0xFEFF;
    if (!miss && !space) { charWidthInfo_s *wi = C2D_FontGetCharWidthInfo(NULL, gi); if (wi && wi->glyphWidth == 0) miss = true; }
    if (cp < 0x800) s_miss[cp] = miss ? 2 : 1;
    else { gc = gcache(cp); gc->miss = miss; }
    return miss;
}

// sustituto para glifos que faltan en algunas fuentes (p. ej. la fuente libre de los emuladores no trae «ん»):
// hiragana -> katakana equivalente; 0 = no hay sustituto (se omite)
static int utf8_encode(u32 cp, char *o) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | cp >> 6); o[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) { o[0] = (char)(0xE0 | cp >> 12); o[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[2] = (char)(0x80 | (cp & 0x3F)); return 3; }
    o[0] = (char)(0xF0 | cp >> 18); o[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); o[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[3] = (char)(0x80 | (cp & 0x3F)); return 4;
}
static u32 glyph_subst(u32 cp) {
    if (cp >= 0x3041 && cp <= 0x3096 && !glyph_missing(cp + 0x60)) return cp + 0x60;
    return 0;
}

// Japonés/chino: a los tamaños pequeños de la interfaz los kanji no se distinguen, así que
// se dibujan algo más grandes (hasta un 35 %) que el texto latino que los rodea
static inline bool is_cjk(u32 cp) { return cp >= 0x2E80 && cp <= 0xFFEF; }
static float cjk_scale(float s) {
    float b = 0.62f / s;
    if (b < 1) b = 1;
    if (b > 1.35f) b = 1.35f;
    return s * b;
}
static float s_base = -1;
static float cjk_dy(float s) {            // desplazamiento para que compartan la línea base
    if (s_base < 0) { FINF_s *fi = C2D_FontGetInfo(NULL); s_base = (fi && fi->tglp) ? fi->tglp->baselinePos : 22; }
    return (s - cjk_scale(s)) * s_base * 0.55f;   // se reparte el crecimiento arriba y abajo
}

static float glyph_w_r(u32 cp, float scale) {
    if (cp == '\t') return glyph_w_r(' ', scale) * 4;
    if (is_cjk(cp)) scale = cjk_scale(scale);
    if (cp < 0x800 && s_cw_ok[cp]) return s_cw[cp] * scale;
    if (cp >= 0x800) { GlyphC *g = gcache(cp); if (g->wok) return g->w * scale; }
    int gi = C2D_FontGlyphIndexFromCodePoint(NULL, cp);
    charWidthInfo_s *wi = C2D_FontGetCharWidthInfo(NULL, gi);
    float w = wi ? wi->charWidth : 10;
    if (glyph_missing(cp)) {
        u32 sb = glyph_subst(cp);
        wi = sb ? C2D_FontGetCharWidthInfo(NULL, C2D_FontGlyphIndexFromCodePoint(NULL, sb)) : NULL;
        w = wi ? wi->charWidth : 0;
    }
    if (cp < 0x800) { s_cw[cp] = w; s_cw_ok[cp] = true; }
    else { GlyphC *g = gcache(cp); g->w = w; g->wok = true; }
    return w * scale;
}

// ajuste entre un número y la letra siguiente («Cloud3DS» en vez de «Cloud3 DS»):
// algunas fuentes dan a los dígitos un ancho fijo con mucho aire a la derecha
static float glyph_left(u32 cp) {
    charWidthInfo_s *wi = C2D_FontGetCharWidthInfo(NULL, C2D_FontGlyphIndexFromCodePoint(NULL, cp));
    return wi ? wi->left : 0;
}
static float s_kern[10]; static bool s_kern_ok;
static float kern_pair(u32 a, u32 b, float scale) {
    if (a < '0' || a > '9') return 0;
    if (!((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z'))) return 0;
    if (!s_kern_ok) {
        for (int d = 0; d < 10; d++) {
            charWidthInfo_s *wi = C2D_FontGetCharWidthInfo(NULL, C2D_FontGlyphIndexFromCodePoint(NULL, '0' + d));
            s_kern[d] = wi ? (float)wi->charWidth - (float)(wi->left + wi->glyphWidth) : 0;
        }
        s_kern_ok = true;
    }
    // espacio visible entre ambos glifos; se deja en ~1.5 px (a escala 1)
    float k = s_kern[a - '0'] + glyph_left(b) - 1.5f;
    return k > 0 ? k * scale : 0;
}

// ¿necesita el texto el dibujado por tramos (glifos que faltan o pares a ajustar)?
static bool text_special(const char *s, int n, float scale) {
    const char *p = s, *e = s + n;
    u32 prev = 0;
    bool boost = cjk_scale(scale) != scale;
    while (p < e && *p) {
        u32 cp = utf8_next(&p);
        if (kern_pair(prev, cp, 1) > 0 || glyph_missing(cp) || (boost && is_cjk(cp)) || cp == 0xB7) return true;
        prev = cp;
    }
    return false;
}

static float text_width_n_r(const char *s, int n, float scale) {
    float w = 0;
    const char *p = s, *e = s + n;
    u32 prev = 0;
    while (p < e && *p) {
        u32 cp = utf8_next(&p);
        if (cp == '\n') break;
        w += glyph_w_r(cp, scale) - kern_pair(prev, cp, scale);
        prev = cp;
    }
    return w;
}
static float text_width_r(const char *s, float scale) { return text_width_n_r(s, (int)strlen(s), scale); }

// el búfer de órdenes de la GPU de este fotograma: una página web con mucho texto pide muchas (cada cambio
// de hoja de letras es una). Lleno del todo, libctru para la consola: casi lleno, lo que falta no se pinta
// (en el fotograma siguiente, con lo ya guardado, sí)
static bool cmd_room(void) { return C3D_GetCmdBufUsage() < 0.95f; }
bool gfx_cmd_busy(void) { return C3D_GetCmdBufUsage() > 0.85f; }

static void text_draw_raw(const char *s, float x, float y, float scale, u32 c) {
    if (!cmd_room()) return;
    C2D_Text t;
    const char *e = C2D_TextParse(&t, s_tbuf, s);
    if (e && *e) { // el búfer de glifos del fotograma se llenó (páginas web con mucho texto): lo ya
        C2D_TextBufClear(s_tbuf); // dibujado no lo necesita, se vacía y se vuelve a leer
        C2D_TextParse(&t, s_tbuf, s);
    }
    C2D_DrawText(&t, C2D_WithColor, x, y, Z, scale, scale, c);
    if (g_a11y.bold) // negrita: el mismo texto otra vez, medio píxel a la derecha
        C2D_DrawText(&t, C2D_WithColor, x + 0.6f, y, Z, scale, scale, c);
}

static void text_draw_r(const char *s, float x, float y, float scale, u32 c) {
    if (!s || !*s) return;
    int n = (int)strlen(s);
    if (!text_special(s, n, scale)) { text_draw_raw(s, x, y, scale, c); return; }
    // por tramos: se corta en cada ajuste, en cada cambio latino/japonés y se saltan los glifos que faltan
    char seg[512];
    int sl = 0;
    bool segcjk = false;
    float cx = x;
    const char *p = s;
    u32 prev = 0;
    float bs = cjk_scale(scale), dy = cjk_dy(scale);
#define FLUSH() do { if (sl) { seg[sl] = 0; \
        if (segcjk) text_draw_raw(seg, cx, y + dy, bs, c); else text_draw_raw(seg, cx, y, scale, c); \
        cx += text_width_n_r(seg, sl, scale); sl = 0; } } while (0)
    while (*p) {
        const char *q = p;
        u32 cp = utf8_next(&q);
        float k = kern_pair(prev, cp, scale);
        if (cp == 0xB7) { // el punto medio de la letra apenas se ve: en su sitio, un círculo que sí
            FLUSH();
            cx -= k;
            float gw = glyph_w_r(cp, scale), r = 4.2f * scale;
            draw_circle(cx + gw / 2, y + text_lineh_r(scale) / 2 + 0.5f, r < 1.3f ? 1.3f : r, c);
            if (g_a11y.bold) draw_circle(cx + gw / 2 + 0.6f, y + text_lineh_r(scale) / 2 + 0.5f, r < 1.3f ? 1.3f : r, c);
            cx += gw;
            prev = cp;
            p = q;
            continue;
        }
        bool miss = glyph_missing(cp);
        bool cj = is_cjk(cp);
        if (cp == '\n' || k > 0 || miss || sl > 500 || (sl && cj != segcjk)) {
            FLUSH();
            cx -= k;
            if (cp == '\n') { y += text_lineh_r(scale); cx = x; prev = 0; p = q; continue; }
        }
        if (!sl) segcjk = cj;
        if (!miss) { memcpy(seg + sl, p, q - p); sl += (int)(q - p); }
        else if (glyph_subst(cp)) sl += utf8_encode(glyph_subst(cp), seg + sl);
        prev = cp;
        p = q;
    }
    FLUSH();
#undef FLUSH
}

static void text_draw_n_r(const char *s, int n, float x, float y, float scale, u32 c) {
    char tmp[512];
    if (n <= 0) return;
    if (n > (int)sizeof(tmp) - 1) n = sizeof(tmp) - 1;
    memcpy(tmp, s, n);
    tmp[n] = 0;
    text_draw_r(tmp, x, y, scale, c);
}

static void text_draw_center_r(const char *s, float cx, float y, float scale, u32 c) {
    text_draw_r(s, cx - text_width_r(s, scale) / 2, y, scale, c);
}
static void text_draw_right_r(const char *s, float rx, float y, float scale, u32 c) {
    text_draw_r(s, rx - text_width_r(s, scale), y, scale, c);
}

bool g_clip_ell;

/* lo que cabe en maxw empezando en s (sin «…»), cortando en un carácter entero */
#define TICK_HOLD 1.4f   /* parado al principio y al final */

#define TICK_SPEED 32.0f /* píxeles por segundo */

static float text_ticker_time_r(const char *s, float maxw, float scale) {
    float over = text_width_r(s, scale) - maxw;
    return over > 0 ? 2 * TICK_HOLD + over / TICK_SPEED : 0;
}

/* un texto que no cabe se desplaza solo para poder leerlo entero: parado, se desliza suave (píxel a píxel, recortado
 * por los bordes de su hueco) hasta el final, parado otra vez y vuelve a empezar (t: segundos) */
static void text_draw_ticker_r(const char *s, float x, float y, float maxw, float scale, u32 c, float t) {
    float tw = text_width_r(s, scale);
    if (tw <= maxw) { text_draw_r(s, x, y, scale, c); return; }
    if (g_a11y.reduce_motion) t = 0; // Reducir movimiento: quieto, con el principio a la vista
    float over = tw - maxw, run = over / TICK_SPEED, cycle = 2 * TICK_HOLD + run, ph = fmodf(t, cycle);
    float u = ph < TICK_HOLD ? 0 : ph < TICK_HOLD + run ? (ph - TICK_HOLD) / run : 1;
    u = u * u * (3 - 2 * u); // (arranca y frena suave)
    float off = over * u;
    // lo que queda fuera por la izquierda no se dibuja; desde ahí, lo que cabe (más un carácter, que se recorta)
    const char *p = s;
    float skip = 0;
    while (*p) {
        const char *q = p;
        float gw = glyph_w_r(utf8_next(&q), scale);
        if (skip + gw > off)
            break;
        skip += gw, p = q;
    }
    const char *e = p;
    float w = 0;
    while (*e && w < maxw + (off - skip) + 8) {
        const char *q = e;
        u32 cp = utf8_next(&q);
        if (cp == '\n')
            break;
        w += glyph_w_r(cp, scale), e = q;
    }
    // el recorte: el hueco del texto, dentro del que ya hubiera
    float lh = text_lineh_r(scale), cx0 = x, cy0 = y - 2, cx1 = x + maxw, cy1 = y + lh + 2;
    if (s_clipr.on) {
        cx0 = fmaxf(cx0, s_clipr.x), cy0 = fmaxf(cy0, s_clipr.y);
        cx1 = fminf(cx1, s_clipr.x + s_clipr.w), cy1 = fminf(cy1, s_clipr.y + s_clipr.h);
    }
    if (cx1 <= cx0 || cy1 <= cy0)
        return;
    scissor(cx0, cy0, cx1 - cx0, cy1 - cy0);
    text_draw_n_r(p, (int)(e - p), x - (off - skip), y, scale, c);
    if (s_clipr.on)
        scissor(s_clipr.x, s_clipr.y, s_clipr.w, s_clipr.h);
    else {
        C2D_Flush();
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    }
}

static void text_draw_clip_r(const char *s, float x, float y, float maxw, float scale, u32 c) {
    if (text_width_r(s, scale) <= maxw) { text_draw_r(s, x, y, scale, c); return; }
    if (!g_clip_ell && !g_a11y.reduce_motion) { // se lee entero desplazándose (salvo en las filas no marcadas de una lista)
        text_draw_ticker_r(s, x, y, maxw, scale, c, (float)(osGetTime() % 3600000) / 1000.0f);
        return;
    }
    float ell = glyph_w_r('.', scale) * 3;
    float w = 0;
    const char *p = s, *last = s;
    while (*p) {
        const char *q = p;
        u32 cp = utf8_next(&q);
        if (cp == '\n') break;
        float gw = glyph_w_r(cp, scale);
        if (w + gw + ell > maxw) break;
        w += gw; p = q; last = p;
    }
    char tmp[512];
    int n = (int)(last - s);
    if (n > 500) n = 500;
    memcpy(tmp, s, n);
    strcpy(tmp + n, "...");
    text_draw_r(tmp, x, y, scale, c);
}

// texto con degradado animado (cada glifo un color)
static void text_draw_grad_r(const char *s, float x, float y, float scale, float phase, float alpha) {
    float total = text_width_r(s, scale);
    float cx = x;
    const char *p = s;
    char g[8];
    u32 prev = 0;
    while (*p) {
        const char *q = p;
        u32 cp = utf8_next(&q);
        int n = (int)(q - p);
        memcpy(g, p, n); g[n] = 0;
        if (glyph_missing(cp) && glyph_subst(cp)) g[utf8_encode(glyph_subst(cp), g)] = 0;
        cx -= kern_pair(prev, cp, scale);
        prev = cp;
        float gw = glyph_w_r(cp, scale);
        float t = total > 0 ? (cx - x) / total : 0;
        u32 c = col_alpha(brand_grad(t * 0.6f + phase), alpha);
        if (cp != ' ' && gw > 0) {
            if (is_cjk(cp)) text_draw_raw(g, cx, y + cjk_dy(scale), cjk_scale(scale), c);
            else text_draw_raw(g, cx, y, scale, c);
        }
        cx += gw;
        p = q;
    }
}

// envoltura simple de palabras (para etiquetas/descripciones); devuelve nº de líneas
static int text_wrap_lines_r(const char *s, float maxw, float scale, int maxlines, float x, float y, u32 c, bool draw) {
    int lines = 0;
    const char *p = s;
    float lh = text_lineh_r(scale);
    while (*p && lines < maxlines) {
        const char *ls = p, *lastbreak = NULL, *q = p;
        float w = 0;
        while (*q) {
            const char *n = q;
            u32 cp = utf8_next(&n);
            if (cp == '\n') { lastbreak = q; break; }
            float gw = glyph_w_r(cp, scale);
            if (w + gw > maxw) break;
            if (cp == ' ') lastbreak = q;
            w += gw; q = n;
            if (cp >= 0x2E80) {                        // chino/japonés: corte tras cada carácter (salvo antes de 。、…)
                const char *t = q; u32 nx = *t ? utf8_next(&t) : 0;
                if (!(nx == 0x3001 || nx == 0x3002 || nx == 0xFF01 || nx == 0xFF1F || nx == 0x300D || nx == 0xFF09 || nx == 0x30FC)) lastbreak = q;
            }
        }
        const char *le;
        if (!*q) le = q;
        else if (lastbreak && lastbreak > ls) le = lastbreak;
        else le = q > ls ? q : q + utf8_len(*q);
        if (lines == maxlines - 1 && *le && draw) {
            char tmp[512]; int n = (int)(strlen(ls) < 500 ? strlen(ls) : 500);
            memcpy(tmp, ls, n); tmp[n] = 0;
            for (int i = 0; i < n; i++) if (tmp[i] == '\n') tmp[i] = ' ';
            text_draw_clip_r(tmp, x, y + lines * lh, maxw, scale, c);
        } else if (draw) text_draw_n_r(ls, (int)(le - ls), x, y + lines * lh, scale, c);
        lines++;
        p = le;
        while (*p == ' ' || *p == '\n') p++;
    }
    return lines;
}


/* ---------------------------------------------------------------- tamaño del texto (Accesibilidad)
 * Cada función pública convierte la escala una sola vez y trabaja con la versión _r (escala ya convertida):
 * el texto pequeño de la interfaz no baja de TS_MIN y todo crece con «Texto más grande» */
#define TS_MIN 0.40f
static float fs(float s) {
    static const float mult[3] = {1.0f, 1.15f, 1.3f};
    if (s >= 0.3f && s < TS_MIN) s = TS_MIN;
    return s * mult[g_a11y.text];
}
float text_lineh(float scale) { return text_lineh_r(fs(scale)); }
float glyph_w(u32 cp, float scale) { return glyph_w_r(cp, fs(scale)); }
float text_width_n(const char *s, int n, float scale) { return text_width_n_r(s, n, fs(scale)); }
float text_width(const char *s, float scale) { return text_width_r(s, fs(scale)); }
void text_draw(const char *s, float x, float y, float scale, u32 c) { text_draw_r(s, x, y, fs(scale), c); }
void text_draw_n(const char *s, int n, float x, float y, float scale, u32 c) { text_draw_n_r(s, n, x, y, fs(scale), c); }
void text_draw_center(const char *s, float cx, float y, float scale, u32 c) { text_draw_center_r(s, cx, y, fs(scale), c); }
void text_draw_right(const char *s, float rx, float y, float scale, u32 c) { text_draw_right_r(s, rx, y, fs(scale), c); }
void text_draw_clip(const char *s, float x, float y, float maxw, float scale, u32 c) { text_draw_clip_r(s, x, y, maxw, fs(scale), c); }
void text_draw_ticker(const char *s, float x, float y, float maxw, float scale, u32 c, float t) { text_draw_ticker_r(s, x, y, maxw, fs(scale), c, t); }
float text_ticker_time(const char *s, float maxw, float scale) { return g_a11y.reduce_motion ? 0 : text_ticker_time_r(s, maxw, fs(scale)); }
void text_draw_grad(const char *s, float x, float y, float scale, float phase, float alpha) { text_draw_grad_r(s, x, y, fs(scale), phase, alpha); }
int text_wrap_lines(const char *s, float maxw, float scale, int maxlines, float x, float y, u32 c, bool draw) {
    return text_wrap_lines_r(s, maxw, fs(scale), maxlines, x, y, c, draw);
}

// ---------------------------------------------------------------- animación
float ease_out_cubic(float t) { t = clampf(t, 0, 1); float u = 1 - t; return 1 - u * u * u; }
float ease_in_out(float t) { t = clampf(t, 0, 1); return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
float ease_out_back(float t) {
    t = clampf(t, 0, 1);
    const float c1 = 1.70158f, c3 = c1 + 1;
    return 1 + c3 * powf(t - 1, 3) + c1 * powf(t - 1, 2);
}
void spring_set(Spring *s, float x) { s->x = x; s->v = 0; }

// Reducir movimiento: va derecho a su sitio, sin rebote ni recorrido
float spring_step(Spring *s, float target, float response, float damping) {
    if (g_a11y.reduce_motion) { s->x = target; s->v = 0; return s->x; }
    float w = 2 * (float)M_PI / (response > 0.05f ? response : 0.05f), k = w * w, c = 2 * damping * w;
    float dt = g_dt > 0.1f ? 0.1f : g_dt, h = dt / 4;
    for (int i = 0; i < 4; i++) {
        s->v += (-k * (s->x - target) - c * s->v) * h;
        s->x += s->v * h;
    }
    if (fabsf(s->x - target) < 0.002f && fabsf(s->v) < 0.01f) { s->x = target; s->v = 0; }
    return s->x;
}

float approach(float v, float target, float speed) {
    float k = 1 - expf(-g_dt * speed * 1.3f); // (todas las animaciones, un poco más vivas)
    float r = v + (target - v) * k;
    if (fabsf(r - target) < 0.01f) r = target;
    return r;
}

// ---------------------------------------------------------------- texturas
static int next_pow2(int v) { int p = 8; while (p < v) p <<= 1; return p; }

static inline u32 morton_offset(u32 x, u32 y) {
    // posición dentro de un tile 8x8 (orden Z)
    static const u8 tbl[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
    return tbl[x & 7] | (tbl[y & 7] << 1);
}

static void sub_setup(Texture *t, int w, int h, int W, int H) {
    t->sub.width = w; t->sub.height = h;
    t->sub.left = 0; t->sub.top = 1.0f;
    t->sub.right = (float)w / W; t->sub.bottom = 1.0f - (float)h / H;
    t->img.tex = &t->tex; t->img.subtex = &t->sub;
    t->w = w; t->h = h;
}

bool tex_from_rgba(Texture *t, const u8 *rgba, int w, int h) {
    if (w > 1024 || h > 1024 || w <= 0 || h <= 0) return false;
    int W = next_pow2(w), H = next_pow2(h);
    if (t->ok && (t->tex.width != W || t->tex.height != H || t->tex.fmt != GPU_RGBA8)) tex_free(t);
    if (!t->ok) {
        if (!C3D_TexInit(&t->tex, W, H, GPU_RGBA8)) return false;
        C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&t->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        t->ok = true;
    }
    u32 *dst = (u32 *)t->tex.data;
    memset(dst, 0, W * H * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const u8 *s = rgba + (y * w + x) * 4;
            u32 off = ((y >> 3) * (W >> 3) + (x >> 3)) * 64 + morton_offset(x, y);
            dst[off] = ((u32)s[0] << 24) | ((u32)s[1] << 16) | ((u32)s[2] << 8) | s[3];
        }
    }
    C3D_TexFlush(&t->tex);
    sub_setup(t, w, h, W, H);
    return true;
}

bool tex_from_rgb565(Texture *t, const u16 *px, int w, int h) {
    int W = next_pow2(w), H = next_pow2(h);
    if (t->ok && (t->tex.width != W || t->tex.height != H || t->tex.fmt != GPU_RGB565)) tex_free(t);
    if (!t->ok) {
        if (!C3D_TexInit(&t->tex, W, H, GPU_RGB565)) return false;
        C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
        t->ok = true;
    }
    u16 *dst = (u16 *)t->tex.data;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            u32 off = ((y >> 3) * (W >> 3) + (x >> 3)) * 64 + morton_offset(x, y);
            dst[off] = px[y * w + x];
        }
    C3D_TexFlush(&t->tex);
    sub_setup(t, w, h, W, H);
    return true;
}

// a píxel entero, sin suavizar (páginas del Lector: se dibujan a su tamaño)
void tex_nearest(Texture *t) {
    if (t->ok) C3D_TexSetFilter(&t->tex, GPU_NEAREST, GPU_NEAREST);
}

void tex_free(Texture *t) {
    if (t->ok) C3D_TexDelete(&t->tex);
    t->ok = false;
}

void draw_texture(Texture *t, float x, float y, float w, float h, float alpha) {
    if (!t->ok) return;
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint, alpha);
    C2D_DrawImageAt(t->img, x, y, Z, alpha < 0.999f ? &tint : NULL, w / t->w, h / t->h);
}
// una textura que es solo una forma (blanca con transparencia), del color col (un icono de una fuente)
void draw_texture_tint(Texture *t, float x, float y, float w, float h, u32 col) {
    if (!t->ok) return;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, col, 1.0f);
    C2D_DrawImageAt(t->img, x, y, Z, &tint, w / t->w, h / t->h);
}
// un trozo de la textura (u0…u1, v0…v1: en fracción de la imagen) en w × h
void draw_texture_part(Texture *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1) {
    if (!cmd_room()) return;
    if (!t->ok || u1 <= u0 || v1 <= v0) return;
    const Tex3DS_SubTexture *st = t->img.subtex;
    Tex3DS_SubTexture sub = *st;
    sub.left = st->left + (st->right - st->left) * u0;
    sub.right = st->left + (st->right - st->left) * u1;
    sub.top = st->top + (st->bottom - st->top) * v0;
    sub.bottom = st->top + (st->bottom - st->top) * v1;
    sub.width = (u16)(st->width * (u1 - u0) + 0.5f);
    sub.height = (u16)(st->height * (v1 - v0) + 0.5f);
    if (!sub.width || !sub.height) return;
    C2D_Image im = {t->img.tex, &sub};
    C2D_DrawImageAt(im, x, y, Z, NULL, w / sub.width, h / sub.height);
}
// un trozo, con transparencia
void draw_texture_part_a(Texture *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, float alpha) {
    if (!cmd_room()) return;
    if (!t->ok || u1 <= u0 || v1 <= v0) return;
    const Tex3DS_SubTexture *st = t->img.subtex;
    Tex3DS_SubTexture sub = *st;
    sub.left = st->left + (st->right - st->left) * u0;
    sub.right = st->left + (st->right - st->left) * u1;
    sub.top = st->top + (st->bottom - st->top) * v0;
    sub.bottom = st->top + (st->bottom - st->top) * v1;
    sub.width = (u16)(st->width * (u1 - u0) + 0.5f);
    sub.height = (u16)(st->height * (v1 - v0) + 0.5f);
    if (!sub.width || !sub.height) return;
    C2D_Image im = {t->img.tex, &sub};
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint, alpha);
    C2D_DrawImageAt(im, x, y, Z, alpha < 0.999f ? &tint : NULL, w / sub.width, h / sub.height);
}
// con las esquinas redondeadas (r ≥ la mitad: un círculo): la imagen en tiras horizontales, cada una del ancho que cabe
static void tex_strip(Texture *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, const C2D_ImageTint *tint) {
    if (!cmd_room() || w <= 0 || h <= 0) return;
    const Tex3DS_SubTexture *st = t->img.subtex;
    Tex3DS_SubTexture sub = *st;
    sub.left = st->left + (st->right - st->left) * u0;
    sub.right = st->left + (st->right - st->left) * u1;
    sub.top = st->top + (st->bottom - st->top) * v0;
    sub.bottom = st->top + (st->bottom - st->top) * v1;
    sub.width = (u16)fmaxf(1, w), sub.height = (u16)fmaxf(1, h);
    C2D_Image im = {t->img.tex, &sub};
    C2D_DrawParams p = {{x, y, w, h}, {0, 0}, Z, 0};
    C2D_DrawImage(im, &p, tint);
}
void draw_texture_round(Texture *t, float x, float y, float w, float h, float r, float alpha) {
    if (!t->ok) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint, alpha);
    const C2D_ImageTint *ti = alpha < 0.999f ? &tint : NULL;
    if (r < 0.5f) {
        tex_strip(t, x, y, w, h, 0, 0, 1, 1, ti);
        return;
    }
    float step = r > 30 ? 2 : 1;
    for (float yy = 0; yy < r; yy += step) { // (las esquinas: arriba y abajo a la vez)
        float sh = fminf(step, r - yy), dy = r - (yy + sh / 2), in = r - sqrtf(fmaxf(0, r * r - dy * dy));
        float u0 = in / w, u1 = 1 - in / w;
        tex_strip(t, x + in, y + yy, w - 2 * in, sh, u0, yy / h, u1, (yy + sh) / h, ti);
        tex_strip(t, x + in, y + h - yy - sh, w - 2 * in, sh, u0, (h - yy - sh) / h, u1, (h - yy) / h, ti);
    }
    tex_strip(t, x, y + r, w, h - 2 * r, 0, r / h, 1, (h - r) / h, ti);
}
#ifdef G3_FONTDBG
void font_debug(void) {
    FILE *f = fopen("sdmc:/fontdbg.txt", "w");
    if (!f) return;
    u32 cps[] = {0xA1, 0xBF, 0xDA, 'M', 0xE1};
    fprintf(f, "alter=%d\n", C2D_FontGetInfo(NULL)->alterCharIndex);
    for (int i = 0; i < 5; i++) { int gi = C2D_FontGlyphIndexFromCodePoint(NULL, cps[i]);
        charWidthInfo_s *wi = C2D_FontGetCharWidthInfo(NULL, gi);
        fprintf(f, "%04lx gi=%d l=%d cw=%d gw=%d miss=%d\n", cps[i], gi, wi->left, wi->charWidth, wi->glyphWidth, glyph_missing(cps[i])); }
    fclose(f);
}
#endif

// ------------------------------------------------------------ caché de glifos de la fuente del sistema
// libctru busca cada carácter recorriendo las tablas de la fuente; para kanji/kana eso es una búsqueda
// lineal de miles de entradas por carácter y por fotograma (el japonés iba a tirones). El enlazador
// redirige aquí todas las llamadas (-Wl,--wrap=fontGlyphIndexFromCodePoint) y se guarda el resultado.
int __real_fontGlyphIndexFromCodePoint(CFNT_s *font, u32 codePoint);
int __wrap_fontGlyphIndexFromCodePoint(CFNT_s *font, u32 codePoint) {
    if (codePoint < 0x80) return __real_fontGlyphIndexFromCodePoint(font, codePoint);
    static struct { CFNT_s *f; u32 cp; int gi; } cache[8192];
    unsigned h = ((codePoint * 2654435761u) ^ (unsigned)(uintptr_t)font) >> 19;   // 13 bits
    for (int i = 0; i < 8; i++) {
        unsigned k = (h + i) & 8191;
        if (cache[k].f == font && cache[k].cp == codePoint) return cache[k].gi;
        if (!cache[k].f) {
            int gi = __real_fontGlyphIndexFromCodePoint(font, codePoint);
            cache[k].f = font; cache[k].cp = codePoint; cache[k].gi = gi;
            return gi;
        }
    }
    int gi = __real_fontGlyphIndexFromCodePoint(font, codePoint);
    cache[h & 8191].f = font; cache[h & 8191].cp = codePoint; cache[h & 8191].gi = gi;
    return gi;
}
