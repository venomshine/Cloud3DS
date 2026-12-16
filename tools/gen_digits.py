#!/usr/bin/env python3
"""Las cifras redondeadas y de trazo fino de la hora y la temperatura (el centro de control, arriba).

La fuente del sistema no tiene una versión redondeada, así que se dibujan aquí una vez: Inter Display ExtraLight
(licencia OFL), con las puntas suavizadas (un desenfoque y un umbral), en blanco sobre transparente. Cada cifra va en
su propia imagen, del ancho de su avance, y todas con la misma altura; gfx.c las coloca con RD_PX, RD_TOP y RD_CAP.

    python3 tools/gen_digits.py   -> gfx/rd_*.png (y escribe las medidas para gfx.c)
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

FONT = '/usr/share/fonts/opentype/inter/InterDisplay-ExtraLight.otf'
PX = 112      # tamaño al que se dibujan (la hora se ve a unos 70)
S = 4         # se dibujan S veces más grandes y se reducen: bordes suaves
R = 0.006     # cuánto se redondean las puntas
GLYPHS = [('0', '0'), ('1', '1'), ('2', '2'), ('3', '3'), ('4', '4'), ('5', '5'), ('6', '6'), ('7', '7'), ('8', '8'),
          ('9', '9'), ('colon', ':'), ('deg', '°'), ('minus', '−')]

def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'gfx')
    f = ImageFont.truetype(FONT, PX * S)
    asc, desc = f.getmetrics()
    top = f.getbbox('0', anchor='ls')[1]        # lo alto de las cifras (negativo: sobre la línea base)
    pad = int(PX * S * 0.06)
    H = -top + pad * 2 + int(PX * S * 0.02)
    for name, ch in GLYPHS:
        adv = f.getlength(ch)
        W = int(adv) + pad * 2
        m = Image.new('L', (W, H), 0)
        ImageDraw.Draw(m).text((pad, pad - top), ch, font=f, fill=255, anchor='ls')
        m = m.filter(ImageFilter.GaussianBlur(PX * S * R)).point(lambda v: 255 if v > 128 else (v * 2 if v > 96 else 0))
        m = m.filter(ImageFilter.GaussianBlur(S * 0.35))
        w, h = (W + S - 1) // S, (H + S - 1) // S
        m = m.resize((w, h), Image.LANCZOS)
        im = Image.new('RGBA', (w, h), (255, 255, 255, 0))
        im.putalpha(m)
        im.save(os.path.join(out, f'rd_{name}.png'))
    print(f'RD_PX {PX}  RD_PAD {pad / S:.2f}  RD_CAP {-top / S:.2f}  RD_H {(H + S - 1) // S}')

if __name__ == '__main__':
    main()
