"""Une las celdas (cells/NN.json) en una paleta comun, agrega contorno y escribe rows + vista previa."""
import json, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from spec import SPEC

# Paleta de siempre (misma letra = mismo color) + colores nuevos que salen de los dibujos.
BASE = list(zip("kwyorbpPqgtcdsLRC", [0x2b1a1e,0xfffaf0,0xffd23f,0xd99a1e,0xe8394a,0x3d8bff,0xff8fb4,0xffc6da,
        0xd9567f,0x5cc96b,0x2fc4c9,0x9b6bff,0x23202f,0x9fc4ff,0xfff1d6,0xe0464f,0x9e2a35]))
NEW_CHARS = "aefhijlmnuvxzADFGIJKNQSUVXYZ0123456789"   # sin E W M T O B H (cara)
N_NEW = int(os.environ.get('N_NEW', 16))   # colores nuevos de la paleta

def rgb(h): return np.array([(h >> 16) & 255, (h >> 8) & 255, h & 255], float)

def lab(c):
    c = np.asarray(c, float) / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)

grids = {}
for i, s in enumerate(SPEC):
    p = 'cells/%02d.json' % i
    if os.path.exists(p): grids[i] = json.load(open(p))
if os.path.exists('cells/N4.json'): grids['N4'] = json.load(open('cells/N4.json'))
SIZE = lambda i: (27, 6) if i == 'N4' else (SPEC[i][3], SPEC[i][4])
allc = np.array([c for g in grids.values() for r in g for c in r if c is not None], float)
base_rgb = np.array([rgb(h) for _, h in BASE])

# Colores nuevos: k-means en Lab sobre las celdas que la paleta base no cubre bien.
L = lab(allc); BL = lab(base_rgb)
d = np.linalg.norm(L[:, None] - BL[None], axis=2).min(1)
far = allc[d > 20]
new = []
if len(far) and N_NEW:
    rng = np.random.default_rng(1)
    FL = lab(far)
    cent = FL[rng.choice(len(FL), min(N_NEW, len(FL)), replace=False)]
    for _ in range(30):
        a = np.linalg.norm(FL[:, None] - cent[None], axis=2).argmin(1)
        cent = np.array([FL[a == j].mean(0) if (a == j).any() else cent[j] for j in range(len(cent))])
    a = np.linalg.norm(FL[:, None] - cent[None], axis=2).argmin(1)
    new = [far[a == j].mean(0) for j in range(len(cent)) if (a == j).sum() >= 2]
PAL = [(c, base_rgb[j]) for j, (c, _) in enumerate(BASE)] + [(NEW_CHARS[j], np.round(c)) for j, c in enumerate(new)]
PL = lab(np.array([p[1] for p in PAL]))

BIAS = np.array([9.0] * len(BASE) + [0.0] * (len(PAL) - len(BASE)))
def quant(c):
    return PAL[int((np.linalg.norm(PL - lab(np.array(c, float)), axis=1) - BIAS).argmin())][0]

rows = {}
for i, g in grids.items():
    w, h = SIZE(i)
    q = [['.'] * w for _ in range(h)]
    for y, r in enumerate(g):
        for x, c in enumerate(r):
            if c is not None: q[y + 1][x + 1] = quant(c)
    if i != 'N4' and SPEC[i][1] == 'NOTA':   # negra no se ve sobre la pantalla negra: azul
        q = [[{'k': 'b', 'd': 'b', 'a': 'b'}.get(c, c) for c in r] for r in q]
    # contorno: celda vacia junto (4 vecinos) a una llena
    o = [row[:] for row in q]
    for y in range(h):
        for x in range(w):
            if q[y][x] == '.' and any(0 <= y + dy < h and 0 <= x + dx < w and q[y + dy][x + dx] not in '.'
                                      for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0))):
                o[y][x] = 'k'
    rows[i] = [''.join(r) for r in o]

json.dump({'pal': [(c, '%02x%02x%02x' % tuple(int(v) for v in col)) for c, col in PAL], 'rows': rows},
          open('out.json', 'w'), indent=1)

# vista previa
pal = {c: tuple(int(v) for v in col) for c, col in PAL}
S, CW, CH, cols = 10, 200, 200, 8
n = len(SPEC)
img = Image.new('RGB', (cols * CW, ((n + cols - 1) // cols) * CH), (46, 43, 58))
dr = ImageDraw.Draw(img)
F = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 13)
for i, s in enumerate(SPEC):
    x0, y0 = (i % cols) * CW, (i // cols) * CH
    dr.rounded_rectangle([x0 + 4, y0 + 4, x0 + CW - 4, y0 + CH - 4], 10, fill=(244, 239, 230))
    dr.text((x0 + 10, y0 + CH - 24), '%d %s' % (i, s[0]), fill=(43, 26, 30), font=F)
    if i in rows:
        r = rows[i]; w, h = len(r[0]), len(r)
        sc = min(S, 160 // max(w, h))
        ox, oy = x0 + (CW - w * sc) // 2, y0 + 10 + (150 - h * sc) // 2
        for y, row in enumerate(r):
            for x, c in enumerate(row):
                if c in pal: dr.rectangle([ox + x * sc, oy + y * sc, ox + x * sc + sc - 1, oy + y * sc + sc - 1], fill=pal[c])
img.save('preview.png')
print(len(PAL), 'colores;', len(rows), 'dibujos')
