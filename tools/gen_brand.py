#!/usr/bin/env python3
"""Genera la marca de i3DS: el icono (48x48) y el banner (256x128) del menú HOME, con la 3DS en dos mitades
y el corte en la esquina, y los sonidos de banner propuestos (estéreo, 32728 Hz, menos de 3 s).
Uso: python3 tools/gen_brand.py            -> cia/icon.png y cia/banner.png
     python3 tools/gen_brand.py --sprites  -> solo el logo de dentro de la app (gfx/mark*.png y gfx/mk_*.png)
     python3 tools/gen_brand.py --web      -> los iconos de la web para la pantalla de inicio (romfs/web/icon-*.png)
     python3 tools/gen_brand.py --sonidos  -> además, cia/banner.wav («Cielo», sin eco) y los tres sonidos propuestos en build/marca/
(el resto de imágenes de la app sale de tools/gen_art.py)"""
import os, sys, numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "build", "marca")
os.makedirs(OUT, exist_ok=True)
# Inter (licencia OFL); en Debian/Ubuntu: apt install fonts-inter
FB = "/usr/share/fonts/opentype/inter/InterDisplay-Bold.otf"
FS = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
def F(p, s): return ImageFont.truetype(p, int(s))

def lin(w, h, stops, ang=90):
    """degradado lineal; ang 90 = de arriba abajo, 0 = de izquierda a derecha"""
    y, x = np.mgrid[0:h, 0:w].astype(float)
    a = np.deg2rad(ang)
    t = (x / max(1, w - 1)) * np.cos(a) + (y / max(1, h - 1)) * np.sin(a)
    t = (t - t.min()) / max(1e-6, t.max() - t.min())
    out = np.zeros((h, w, 3))
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        m = (t >= p0) & (t <= p1)
        k = ((t - p0) / max(1e-6, p1 - p0))[..., None]
        out[m] = (np.array(c0) * (1 - k) + np.array(c1) * k)[m]
    return Image.fromarray(out.astype(np.uint8)).convert("RGBA")

def hexc(h): return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))

def cloud_mask(size, cx, cy, r):
    m = Image.new("L", size, 0); d = ImageDraw.Draw(m)
    def c(x, y, rr): d.ellipse([cx + x * r - rr * r, cy + y * r - rr * r, cx + x * r + rr * r, cy + y * r + rr * r], fill=255)
    c(-0.36, 0.04, 0.44); c(0.56, 0.16, 0.34); c(0.12, -0.18, 0.56)
    d.rounded_rectangle([cx - 0.80 * r, cy + 0.04 * r, cx + 0.90 * r, cy + 0.50 * r], radius=0.23 * r, fill=255)
    return m

def squircle(w, rad):
    m = Image.new("L", (w, w), 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, w - 1], radius=rad, fill=255); return m

def shadow(im, mask, off, blur, alpha):
    s = Image.new("RGBA", im.size, (0, 0, 0, 0))
    a = mask.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: int(v * alpha))
    s.putalpha(a); im.alpha_composite(s, (0, off))

def solid(size, col, mask):
    l = Image.new("RGBA", size, col + (255,)); l.putalpha(mask); return l

def save_icon(big, name):
    W = big.size[0]
    m = squircle(W, W * 0.23)
    out = Image.new("RGBA", (W, W), (0, 0, 0, 0)); out.paste(big, (0, 0), m)
    out.resize((48, 48), Image.LANCZOS).save(f"{OUT}/{name}-icon48.png")
    out.resize((192, 192), Image.LANCZOS).save(f"{OUT}/{name}-icon192.png")

def word(d, xy, txt, size, col, anchor="lm", font=FB): d.text(xy, txt, font=F(font, size), fill=col, anchor=anchor)

def wordmark_i3ds(im, x, cy, size, ink, accent):
    """«i3DS»: la i en color de acento y el resto en tinta; devuelve el ancho"""
    d = ImageDraw.Draw(im); f = F(FB, size)
    wi = d.textlength("i", font=f)
    d.text((x, cy), "i", font=f, fill=accent, anchor="lm")
    d.text((x + wi + size * 0.02, cy), "3DS", font=f, fill=ink, anchor="lm")
    return wi + size * 0.02 + d.textlength("3DS", font=f)

def ds_glyph(size, cx, cy, w, bite, part=None):
    """la 3DS en dos mitades, de frente: la de arriba con una pestaña en el centro que encaja en la de abajo.
    part: None las dos, "top" solo la de arriba (con el corte), "bot" solo la de abajo"""
    h = w * 0.96; rad = w * 0.13; gap = w * 0.055; tab = w * 0.07
    x0, x1, y0, y1 = cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2
    split = y0 + h * 0.49
    tx0, tx1 = x0 + w * 0.10, x1 - w * 0.10   # la pestaña
    m = Image.new("L", size, 0); d = ImageDraw.Draw(m)
    # mitad de arriba (redondeada arriba) + pestaña
    d.rounded_rectangle([x0, y0, x1, split - gap / 2], radius=rad, fill=255)
    d.rectangle([x0, y0 + rad, x1, split - gap / 2], fill=255)
    d.rounded_rectangle([tx0, split - gap, tx1, split + tab - gap / 2], radius=gap * 0.5, fill=255)
    d.rectangle([tx0, split - gap, tx1, split], fill=255)
    # mitad de abajo, con el hueco de la pestaña
    lo = Image.new("L", size, 0); dl = ImageDraw.Draw(lo)
    dl.rounded_rectangle([x0, split + gap / 2, x1, y1], radius=rad, fill=255)
    dl.rectangle([x0, split + gap / 2, x1, y1 - rad], fill=255)
    cut = Image.new("L", size, 0); ImageDraw.Draw(cut).rounded_rectangle([tx0 - gap, split - gap, tx1 + gap, split + tab + gap / 2], radius=gap, fill=255)
    lo = Image.fromarray(np.clip(np.array(lo).astype(int) - np.array(cut), 0, 255).astype(np.uint8))
    if part == "bot":
        return lo
    if part != "top":
        m = Image.fromarray(np.maximum(np.array(m), np.array(lo)))
    if bite:
        r = w * 0.15; bx, by = x1 - r * 0.25, y0 + r * 0.25
        c = Image.new("L", size, 0); ImageDraw.Draw(c).ellipse([bx - r, by - r, bx + r, by + r], fill=255)
        m = Image.fromarray(np.clip(np.array(m).astype(int) - np.array(c), 0, 255).astype(np.uint8))
    return m

VIV = [(0, hexc("#34C3FF")), (0.55, hexc("#3A7BFF")), (1, hexc("#8A5CFF"))]
BITE = "--sin-corte" not in sys.argv

INK = (17, 17, 17)                                   # el negro del banner
PAPER = [(0, (255, 255, 255)), (1, hexc("#ECECF0"))]  # el blanco del banner, con un degradado muy suave

def icon():
    """blanco y negro, como el banner: la 3DS en negro sobre blanco"""
    S = 8; W = 48 * S
    im = lin(W, W, PAPER, 90)
    g = ds_glyph((W, W), W / 2, W / 2, W * 0.60, BITE)
    im.alpha_composite(solid((W, W), INK, g))
    m = squircle(W, W * 0.23)
    out = Image.new("RGBA", (W, W), (0, 0, 0, 0)); out.paste(im, (0, 0), m)
    out.resize((48, 48), Image.LANCZOS).save(os.path.join(ROOT, "cia", "icon.png"))

def nunito():
    """Nunito Light (licencia OFL, Google Fonts): NUNITO=/ruta/Nunito-Light.ttf, o instalada en el sistema"""
    import glob
    for p in [os.environ.get("NUNITO", "")] + glob.glob("/usr/share/fonts/**/Nunito*Light*.ttf", recursive=True) + glob.glob(os.path.expanduser("~/.fonts/**/Nunito*.ttf"), recursive=True):
        if p and os.path.exists(p):
            return p
    sys.exit("Falta la fuente Nunito Light (Google Fonts). Indica su ruta con NUNITO=/ruta/Nunito-Light.ttf")

def banner():
    """minimalista: la 3DS en negro a la izquierda e «i3DS» en letra fina y redonda a la derecha, sobre blanco"""
    S = 4; BW, BH = 256 * S, 128 * S
    b = lin(BW, BH, [(0, (255, 255, 255)), (1, hexc("#F2F2F7"))], 90)
    gw = 46 * S; f = F(nunito(), 44 * S)
    d = ImageDraw.Draw(b); tw = d.textlength("i3DS", font=f)
    gap = 16 * S; x0 = (BW - (gw + gap + tw)) / 2; cy = BH / 2 + 1 * S
    b.alpha_composite(solid((BW, BH), (17, 17, 17), ds_glyph((BW, BH), x0 + gw / 2, cy, gw, BITE)))
    d = ImageDraw.Draw(b)
    d.text((x0 + gw + gap, cy), "i3DS", font=f, fill=(17, 17, 17), anchor="lm")
    # bordes redondeados: las esquinas quedan transparentes y se ve el fondo del menú HOME
    m = Image.new("L", (BW, BH), 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, BW - 1, BH - 1], radius=18 * S, fill=255)
    out = Image.new("RGBA", (BW, BH), (0, 0, 0, 0)); out.paste(b, (0, 0), m)
    out.resize((256, 128), Image.LANCZOS).save(os.path.join(ROOT, "cia", "banner.png"))

def sprites():
    """el logo dentro de la app (romfs por tools/sprites.t3s), en blanco y negro como el icono: el icono a 128/64/32
    con un filo gris (para que se vea sobre el tema claro) y, para la presentación, sus piezas por separado a 128:
    el fondo, la mitad de arriba sin y con el corte, la de abajo y un resplandor blanco"""
    G = os.path.join(ROOT, "gfx")
    S = 8; W = 128 * S
    m = squircle(W, W * 0.23)
    bg = Image.new("RGBA", (W, W), (0, 0, 0, 0)); bg.paste(lin(W, W, PAPER, 90), (0, 0), m)
    # filo: el mismo contorno, 1 px (a 128) de gris por dentro
    inner = squircle(W - 2 * S, (W - 2 * S) * 0.23)
    rim = Image.new("L", (W, W), 0); rim.paste(m, (0, 0))
    hole = Image.new("L", (W, W), 0); hole.paste(inner, (S, S))
    rim = Image.fromarray(np.clip(np.array(rim).astype(int) - np.array(hole), 0, 255).astype(np.uint8))
    bg.alpha_composite(solid((W, W), (200, 200, 206), rim))
    def piece(mask):
        return solid((W, W), INK, mask)
    gw = W * 0.60
    full = bg.copy()
    full.alpha_composite(piece(ds_glyph((W, W), W / 2, W / 2, gw, BITE)))
    for n in (128, 64, 32):
        full.resize((n, n), Image.LANCZOS).save(os.path.join(G, f"mark{n}.png"))
    small = lambda im, name: im.resize((128, 128), Image.LANCZOS).save(os.path.join(G, name))
    small(bg, "mk_sq.png")
    small(piece(ds_glyph((W, W), W / 2, W / 2, gw, False, "top")), "mk_top.png")
    small(piece(ds_glyph((W, W), W / 2, W / 2, gw, True, "top")), "mk_topb.png")
    small(piece(ds_glyph((W, W), W / 2, W / 2, gw, False, "bot")), "mk_bot.png")
    # resplandor blanco y suave con el contorno del icono
    gl = Image.new("L", (W, W), 0)
    ImageDraw.Draw(gl).rounded_rectangle([W * 0.2, W * 0.2, W * 0.8, W * 0.8], radius=W * 0.14, fill=170)
    gl = gl.filter(ImageFilter.GaussianBlur(W * 0.09))
    glow = Image.new("RGBA", (W, W), (255, 255, 255, 0)); glow.putalpha(gl)
    small(glow, "mk_glow.png")

def web_icons():
    """los iconos de la web, para añadirla a la pantalla de inicio (iPhone y PC): la misma 3DS en negro sobre blanco.
    El de iPhone va a sangre (iOS le pone él mismo las esquinas); los del manifiesto, con la forma redondeada"""
    S = 1024
    im = lin(S, S, PAPER, 90)
    g = ds_glyph((S, S), S / 2, S / 2, S * 0.60, BITE)
    im.alpha_composite(solid((S, S), INK, g))
    D = os.path.join(ROOT, "romfs", "web")
    os.makedirs(D, exist_ok=True)
    im.convert("RGB").resize((180, 180), Image.LANCZOS).save(os.path.join(D, "icon-180.png"), optimize=True)
    m = squircle(S, S * 0.23)
    rnd = Image.new("RGBA", (S, S), (0, 0, 0, 0)); rnd.paste(im, (0, 0), m)
    for n in (32, 192, 512):
        rnd.resize((n, n), Image.LANCZOS).save(os.path.join(D, f"icon-{n}.png"), optimize=True)

if "--web" in sys.argv:
    web_icons()
    print("ok")
    sys.exit(0)
if "--sprites" in sys.argv:
    sprites()
    print("ok")
    sys.exit(0)
icon()
banner()
if "--sonidos" not in sys.argv:
    print("ok")
    sys.exit(0)

# ---------------------------------------------------------------- sonidos del banner (originales, sintetizados)
SR = 32728
def env(n, a, d):
    t = np.arange(n) / SR
    return np.minimum(1, t / max(1e-4, a)) * np.exp(-t / d)
def bell(f, dur, d=0.5, a=0.004, bright=1.0):
    n = int(dur * SR); t = np.arange(n) / SR
    s = np.sin(2 * np.pi * f * t) + 0.35 * bright * np.sin(2 * np.pi * 2 * f * t) * np.exp(-t / (d * .4)) + 0.12 * bright * np.sin(2 * np.pi * 3.01 * f * t) * np.exp(-t / (d * .25))
    return s * env(n, a, d)
def pad(fs, dur, a=0.25, d=1.6):
    n = int(dur * SR); t = np.arange(n) / SR; s = np.zeros(n)
    for f in fs:
        for det in (-0.6, 0.6): s += np.sin(2 * np.pi * (f + det) * t)
    return s / (2 * len(fs)) * np.minimum(1, t / a) * np.exp(-np.maximum(0, t - a) / d)
def mix(total, parts, echo=True):
    n = int(total * SR); L = np.zeros(n); R = np.zeros(n)
    for start, sig, gain, pan in parts:
        i = int(start * SR); sig = sig[:max(0, n - i)]
        L[i:i + len(sig)] += sig * gain * (1 - pan) ** .5; R[i:i + len(sig)] += sig * gain * (1 + pan) ** .5 / 1.0
    # un poco de eco, como una sala
    for dl, g in (((0.11, .22), (0.23, .12)) if echo else ()):
        k = int(dl * SR); L[k:] += R[:-k] * g; R[k:] += L[:-k] * g
    st = np.stack([L, R], 1)
    fade = int(0.25 * SR); st[-fade:] *= np.linspace(1, 0, fade)[:, None]
    st /= np.abs(st).max() / 0.8
    return st
def save_wav(st, name):
    import wave
    w = wave.open(f"{OUT}/{name}.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((st * 32767).astype("<i2").tobytes()); w.close()
N = lambda m: 440 * 2 ** ((m - 69) / 12)
# 1 · «Gota»: dos campanas que suben (las mismas notas que el sonido de «descarga lista» de la app)
save_wav(mix(2.4, [(0.00, bell(N(76), 1.6, .45), .8, -.3), (0.13, bell(N(83), 2.2, .7), .9, .3), (0.13, pad([N(64), N(71), N(76)], 2.2), .35, 0)]), "sonido-1")
# 2 · «Cielo»: un arpegio mayor que sube y se queda flotando
seq = [N(72), N(76), N(79), N(84), N(88)]
save_wav(mix(2.8, [(i * 0.085, bell(f, 2.4, .55 + i * .15, bright=.8), .7, -.4 + i * .2) for i, f in enumerate(seq)] + [(0.3, pad([N(60), N(67), N(76)], 2.4, .4, 1.4), .5, 0)]), "sonido-2")
# el elegido para i3DS: «Cielo», sin eco -> cia/banner.wav
OUT = os.path.join(ROOT, "cia")
save_wav(mix(2.8, [(i * 0.085, bell(f, 2.4, .55 + i * .15, bright=.8), .7, -.4 + i * .2) for i, f in enumerate(seq)] + [(0.3, pad([N(60), N(67), N(76)], 2.4, .4, 1.4), .5, 0)], echo=False), "banner")
OUT = os.path.join(ROOT, "build", "marca")
# 3 · «Consola»: un clic suave, como abrir la tapa, y un acorde brillante
n = int(0.03 * SR); click = np.random.default_rng(1).standard_normal(n) * np.exp(-np.arange(n) / (0.004 * SR))
save_wav(mix(2.5, [(0.0, click, .5, 0), (0.06, bell(N(67), 1.8, .5), .6, -.4), (0.06, bell(N(74), 1.9, .55), .55, .4), (0.20, bell(N(79), 2.1, .7), .8, 0), (0.20, bell(N(86), 2.0, .6, bright=.6), .35, .2), (0.2, pad([N(55), N(62), N(71)], 2.2), .35, 0)]), "sonido-3")
print("ok")
