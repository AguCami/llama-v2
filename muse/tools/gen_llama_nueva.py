#!/usr/bin/env python3
"""Pasa el dibujo de la llama nueva (arte/llama_nueva_fuente.png, generado con
Higgsfield) a la grilla de 64x64 de la placa y escribe
esp32/components/muse/avatar/llama_nueva.inc.

Cada celda toma el color que mas aparece en ella y despues el mas cercano de
una paleta fija (PAL), asi el dibujo queda con pocas letras."""
import os
from collections import Counter
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'arte', 'llama_nueva_fuente.png')
OUT = os.path.join(HERE, '..', 'esp32', 'components', 'muse', 'avatar', 'llama_nueva.inc')
G, TALL, FEET = 64, 55, 62     # grilla, alto de la llama en celdas, fila de las patas

# letra: (color, se tine con el pelaje)
PAL = {
    'a': (0x2e0c04, False),  # ojos
    'b': (0x4d1208, True),   # contorno
    'd': (0x7f3713, True),   # lana, lo mas oscuro
    'e': (0xa85120, True),   # lana, sombra
    'f': (0xc56c26, True),   # lana, medio
    'g': (0xe67b56, False),  # rosa: orejas, cachetes, lengua
    'i': (0xee9841, True),   # lana
    'j': (0xf09f4c, True),   # lana, luz
    'k': (0xfadaac, False),  # crema, sombra
    'l': (0xfde5be, False),  # crema
    'm': (0xfff4dc, False),  # brillo de los ojos
}


def rgb(v):
    return (v >> 16 & 255, v >> 8 & 255, v & 255)


def nearest(c):
    if sum(c) < 70:
        return '.'
    return min(PAL, key=lambda k: sum((a - b) ** 2 for a, b in zip(c, rgb(PAL[k][0]))))


def main():
    im = Image.open(SRC).convert('RGB')
    bb = im.point(lambda v: 255 if v > 40 else 0).convert('L').getbbox()
    im = im.crop(bb)
    w, h = im.size
    cell = h / TALL
    q = im.quantize(24, method=Image.Quantize.MEDIANCUT).convert('RGB')
    px = q.load()
    gw = round(w / cell)
    x0 = (G - gw) // 2
    rows = [['.'] * G for _ in range(G)]
    for cy in range(TALL):
        for cx in range(gw):
            c = Counter()
            for j in range(3):
                for i in range(3):
                    x = min(int((cx + (i + 1) / 4) * cell), w - 1)
                    y = min(int((cy + (j + 1) / 4) * cell), h - 1)
                    c[px[x, y]] += 1
            rows[FEET - TALL + 1 + cy][x0 + cx] = nearest(c.most_common(1)[0][0])
    with open(OUT, 'w') as o:
        o.write('/* La llama nueva: generado por muse/tools/gen_llama_nueva.py, no editar a mano. */\n\n')
        # Ademas de los del dibujo, colores que solo usa el codigo: la lagrima (n).
        extra = {'n': (0x7cc8ff, False)}
        allp = {**PAL, **extra}
        o.write('static const char NUEVA_CHARS[] = "%s";\n' % ''.join(allp))
        o.write('static const uint32_t NUEVA_RGB[] = { %s };\n' % ', '.join('0x%06x' % allp[k][0] for k in allp))
        o.write('static const bool NUEVA_TINT[] = { %s };\n' % ', '.join('true' if allp[k][1] else 'false' for k in allp))
        o.write('#define NUEVA_NCOLORS %d   /* la ultima (n): la lagrima */\n\n' % len(allp))
        o.write('#define NUEVA_STRIDE 65\n')
        o.write('static const char NUEVA_ROWS[64][NUEVA_STRIDE] = {\n')
        for r in rows:
            o.write('    "%s",\n' % ''.join(r))
        o.write('};\n')
    for y, r in enumerate(rows):
        print('%02d %s' % (y, ''.join(r)))


if __name__ == '__main__':
    main()
