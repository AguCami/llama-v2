"""Donde estan los ojos de Lola en cada video (marcas a mano + seguimiento)."""
import os

import cv2
import numpy as np

# video -> por cada ojo: cuadro -> (x, y)
MARCAS = {
    'quieta': ({0: (570, 143), 30: (574, 150), 66: (553, 150), 120: (472, 162), 140: (553, 150), 180: (567, 146)},
               {0: (640, 144), 30: (644, 152), 66: (624, 150), 84: (560, 160), 100: (487, 157), 120: (534, 165),
                140: (624, 152), 180: (637, 148)}),
    'sentarse': ({0: (416, 205), 12: (451, 181), 30: (536, 125), 60: (538, 124), 78: (535, 160), 95: (534, 168),
                  120: (533, 131), 185: (557, 112)},
                 {0: (484, 206), 12: (522, 185), 30: (606, 128), 60: (609, 123), 78: (599, 128), 95: (598, 135),
                  120: (603, 132), 185: (625, 118)}),
    'yogaB': ({6: (452, 145), 110: (366, 435), 125: (366, 437), 170: (443, 161), 185: (454, 141)},
              {6: (521, 147), 60: (395, 490), 75: (401, 462), 90: (404, 450), 110: (422, 446), 125: (421, 446),
               170: (507, 165), 185: (520, 145)}),
    'pasear': ({0: (555, 174)}, {0: (625, 173), 15: (407, 186), 40: (332, 196), 100: (325, 183), 150: (350, 185)}),
    'panza': ({8: (419, 163), 26: (501, 135), 50: (485, 306)},
              {8: (494, 165), 26: (577, 138), 50: (563, 308), 150: (230, 512), 188: (237, 502)}),
    'dormir': ({0: (542, 207)}, {0: (636, 208)}),
    'vidrio': ({8: (470, 201), 24: (556, 185), 50: (574, 172), 80: (570, 159), 100: (565, 149), 125: (590, 152),
                140: (665, 167), 150: (686, 166), 165: (687, 172), 188: (585, 189)},
               {8: (583, 199), 24: (677, 185), 50: (696, 173), 80: (691, 159), 100: (685, 149), 125: (699, 201),
                188: (702, 190)}),
}
RADIO = {'vidrio': 15.5}
_mem = {}


def _molde(path, name, j, xy, r):
    k = (name, j, xy)
    if k not in _mem:
        c = cv2.VideoCapture(path)
        c.set(cv2.CAP_PROP_POS_FRAMES, j)
        im = c.read()[1]
        _mem[k] = im[xy[1] - r:xy[1] + r + 1, xy[0] - r:xy[0] + r + 1]
    return _mem[k]


def buscar(src, name, j, im):
    """[(x, y, radio)] de los ojos abiertos y a la vista en el cuadro j."""
    out = []
    path = os.path.join(src, name + '.mp4')
    R = RADIO.get(name, 11.0)
    r = int(R * 1.25)
    for marks in MARCAS.get(name, ()):
        ks = sorted(marks)
        near = sorted(ks, key=lambda k: abs(k - j))[:2]
        if abs(near[0] - j) > 26:
            continue
        a = [k for k in ks if k <= j][-1:] or ks[:1]
        b = [k for k in ks if k >= j][:1] or ks[-1:]
        gap = b[0] - a[0]
        if gap > 40 and abs(near[0] - j) > 9 and name != 'pasear':
            continue
        p = [np.interp(j, ks, [marks[k][i] for k in ks]) for i in (0, 1)] if gap <= 40 else marks[near[0]]
        s = 6 + int(min(26, abs(near[0] - j) * 1.6))
        x0, y0 = int(p[0]) - r - s, int(p[1]) - r - s
        if x0 < 0 or y0 < 0:
            continue
        win = im[y0:y0 + 2 * (r + s) + 1, x0:x0 + 2 * (r + s) + 1]
        best = (-1, 0, 0)
        for k in near:
            m = cv2.matchTemplate(win, _molde(path, name, k, marks[k], r), cv2.TM_CCOEFF_NORMED)
            _, v, _, at = cv2.minMaxLoc(m)
            best = max(best, (v, x0 + at[0] + r, y0 + at[1] + r))
        if best[0] > (.48 if 0 < gap <= 26 else .62):
            out.append((best[1], best[2], R))
    return out
