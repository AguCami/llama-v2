#!/usr/bin/env python3
"""Arma lola/real/ (un atlas WebP por accion) con los videos de Lola.

Uso: python3 mkvideo.py CARPETA [--dibujo]   con quieta.mp4, panza.mp4, yogaB.mp4,
vidrio.mp4, pasear.mp4, sentarse.mp4, comer.mp4 y dormir.mp4 (1280x720, verde).
Con --dibujo la convierte en dibujo animado y escribe lola/dibujo/.
Los videos no se guardan en el repositorio.
"""
import json
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import cv2
import numpy as np

import dibujo
import ojos
import video as V

cv2.setNumThreads(1)             # ya se reparte en procesos
W, H, COLS = 300, 355, 8
DIBUJO = '--dibujo' in sys.argv
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'dibujo' if DIBUJO else 'real')
Z0 = .46                         # acercamiento con Lola parada
FEET = 292                       # renglon de pantalla donde apoya


def rng(a, b, s):
    return list(range(a, b, s))


# (video, cuadro) de entrada y de bucle; modo: 'ida' (vuelve al inicio),
# 'vaiven' (va y vuelve), 'todo' (el video ya vuelve a parada)
CLIPS = {
    'quieta':   dict(ent=[], loop=('quieta', 0, 189, 3), modo='ida', ms=125),
    'panza':    dict(ent=[('panza', j) for j in rng(8, 72, 3) + rng(108, 138, 2)], loop=('panza', 138, 191, 3), modo='vaiven', ms=95),
    'yoga':     dict(ent=[('yogaB', j) for j in rng(6, 60, 3)], loop=('yogaB', 60, 128, 3), modo='vaiven', ms=110,
                     sal=[('yogaB', j) for j in rng(130, 190, 3)]),
    'vidrio':   dict(ent=[('vidrio', j) for j in rng(8, 78, 4)], loop=('vidrio', 80, 191, 3), modo='vaiven', ms=115),
    'pasear':   dict(ent=[('pasear', j) for j in rng(0, 40, 3)], loop=('pasear', 40, 190, 2), modo='ciclo', ms=83),
    'sentarse': dict(ent=[('sentarse', j) for j in rng(0, 36, 3)], loop=('sentarse', 36, 191, 3), modo='vaiven', ms=120),
    'comer':    dict(ent=[('comer', j) for j in rng(0, 30, 3)], loop=('comer', 30, 96, 3), modo='vaiven', ms=95),
    'dormir':   dict(ent=[('panza', j) for j in rng(8, 46, 3)] + [('dormir', j) for j in rng(0, 58, 4)],
                     loop=('dormir', 58, 95, 3), modo='vaiven', ms=150),
}


def caja(al):
    y, x = np.where(al > .5)
    return np.percentile(x, .2), np.percentile(y, .1), np.percentile(x, 99.8), np.percentile(y, 99.9)


def cut(job):
    path, name, j = job
    c = cv2.VideoCapture(path)
    c.set(cv2.CAP_PROP_POS_FRAMES, j)
    ok, im = c.read()
    col, al = V.recortar(V.tapar(name, j, im))
    b = caja(al)
    ax = (al.sum(0) * np.arange(al.shape[1])).sum() / al.sum()
    return np.dstack([col, al * 255]).clip(0, 255).astype(np.uint8), b, ax, \
        ojos.buscar(os.path.dirname(path), name, j, im) if DIBUJO else []


def fondo(z, fx, night=0.0, scroll=0.0, up=0.0):
    """Patio en perspectiva, en la misma camara 2D que los videos."""
    x, y = np.meshgrid(np.arange(W) + .5, np.arange(H) + .5)
    X, Y = (x - W / 2) / z + fx, (y - FEET + up) / z
    hc, dist, tile = 380.0, 1500.0, 170.0
    k = hc / np.maximum(Y + hc, 40)
    u, v = (X * k + scroll) / tile, dist * k / tile
    iu, iv = np.floor(u), np.floor(v)
    px_u, px_v = k / z / tile, dist * k / np.maximum(Y + hc, 40) / z / tile
    eu, ev = np.minimum(u - iu, 1 - u + iu), np.minimum(v - iv, 1 - v + iv)
    g = np.minimum(np.clip((eu - .018) / px_u, 0, 1), np.clip((ev - .018) / px_v, 0, 1))[..., None]
    var = np.modf(np.abs(np.sin(iv * 78.2)) * 437.5)[0][..., None] - .5
    fl = np.array([62, 84, 170.]) * (1 + .10 * var) * g + np.array([140, 165, 196.]) * (1 - g)
    wall = np.array([112, 124, 196.]) * (1.04 - .10 * np.clip(Y / -900, 0, 1))[..., None]
    base = -95
    wall = np.where((Y > base - 34)[..., None], np.array([48, 58, 122.]), wall)
    return np.where((Y > base)[..., None], fl, wall)


def compose(job):
    rgba, s, ax, ay, z, fx, night, plate, scroll, bottom, shadow, up, eyes = job
    im = fondo(z, fx, night, scroll, up)
    k = z * s
    if bottom is not None:
        ty = H - 719 * k
    else:
        ty = FEET - up - ay * k
    M = np.array([[k, 0, W / 2 - fx * z - ax * k], [0, k, ty]], np.float32)
    pre = rgba.astype(np.float32); pre[..., :3] *= pre[..., 3:] / 255
    # promediar antes de achicar, para que el pelo no titile
    q = 2 if DIBUJO else 1
    pre = cv2.GaussianBlur(pre, (0, 0), max(.01, .42 / k / q))
    d = cv2.warpAffine(pre, M * q, (W * q, H * q), flags=cv2.INTER_LINEAR)
    if DIBUJO:
        c, a = dibujo.dibujar(d[..., :3] / np.maximum(d[..., 3:] / 255, .02), d[..., 3] / 255)
        c = c.astype(np.uint8).copy()
        for ex, ey, er in eyes:
            dibujo.ojo(c, (ex * k + M[0, 2]) * 2, (ey * k + M[1, 2]) * 2, max(er * k * 2.2, 7.0))
        d = np.dstack([c * a[..., None], a * 255]).astype(np.float32)
        d = cv2.resize(d, (W, H), interpolation=cv2.INTER_AREA)
    al = d[..., 3:] / 255
    if shadow:
        flat = cv2.warpAffine(al[..., 0], np.array([[1, 0, 0], [0, .13, (FEET - up - 3) * .87]], np.float32), (W, H))
        sh = cv2.GaussianBlur(flat, (0, 0), 5) * .62
        im = im * (1 - sh[..., None])
    im = im * (1 - al) + d[..., :3]
    if plate > 0:
        P = np.zeros((H * 4, W * 4, 4), np.uint8)
        cx, cy = int((W / 2 + (PLATE_X - fx) * z) * 4), int((FEET - 5) * 4)
        rx = int(92 * z * 4)
        cv2.ellipse(P, (cx, cy + int(rx * .42)), (int(rx * 1.02), int(rx * .30)), 0, 0, 360, (110, 40, 88, 255), -1)
        cv2.rectangle(P, (cx - rx, cy), (cx + rx, cy + int(rx * .42)), (150, 60, 122, 255), -1)
        cv2.ellipse(P, (cx, cy + int(rx * .42)), (rx, int(rx * .28)), 0, 0, 180, (150, 60, 122, 255), -1)
        cv2.ellipse(P, (cx, cy), (rx, int(rx * .28)), 0, 0, 180, (190, 90, 160, 255), int(6 * z * 4))
        P = cv2.resize(P, (W, H), interpolation=cv2.INTER_AREA).astype(np.float32)
        a = P[..., 3:] / 255 * plate
        im = im * (1 - a) + P[..., :3] * plate
    if night > 0:
        im = im * (1 - night * (1 - np.array([.80, .56, .50])))
    return im.clip(0, 255).astype(np.uint8)


PLATE_X = 0.0                    # donde va el plato, en coordenadas de mundo


def ease(t):
    return t * t * (3 - 2 * t)


def cycle(fr):
    """Tramo que mejor empalma: dos vueltas de marcha o mas."""
    t = np.array([cv2.resize(f, (160, 90), interpolation=cv2.INTER_AREA) for f in fr]).astype(np.float32)
    best = (9e9, 0, 0)
    for a in range(0, len(t) - 14):
        for b in range(a + 9, min(len(t) - 1, a + 45)):
            e = np.abs(t[a] - t[b]).mean() + np.abs(t[a + 1] - t[b + 1]).mean()
            best = min(best, (e, a, b))
    print('paso normal', round(float(np.mean([np.abs(t[i] - t[i + 1]).mean() for i in range(len(t) - 1)]) * 2), 2))
    return best


def main(src):
    os.makedirs(OUT, exist_ok=True)
    meta = {}
    with ProcessPoolExecutor(4) as ex:
        need = {}
        for c in CLIPS.values():
            v, a, b, s = c['loop']
            c['lp'] = [(v, j) for j in range(a, b, s)]
            for k in c['ent'] + c['lp'] + c.get('sal', []):
                need[k] = None
        keys = list(need)
        for k, r in zip(keys, ex.map(cut, [(os.path.join(src, v + '.mp4'), v, j) for v, j in keys], chunksize=6)):
            need[k] = r
        ref = {}                                    # escala y apoyo de cada video
        size = {'panza': .84, 'sentarse': .94, 'comer': 1.0, 'yogaB': 1.0, 'pasear': 1.0, 'quieta': 1.0}
        for v in {k[0] for k in keys}:
            j0 = min(j for vv, j in keys if vv == v)
            ref[v] = (size.get(v, 1.0), need[(v, j0)][2])
        # dormir arranca echada: se iguala con el cuadro echado de panza
        p, d = need[('panza', max(j for v, j in CLIPS['dormir']['ent'] if v == 'panza'))][1], need[('dormir', 0)][1]
        sd = ref['panza'][0] * (p[3] - p[1]) / (d[3] - d[1])
        ref['dormir'] = (sd, d[0] - (p[0] - ref['panza'][1]) * ref['panza'][0] / sd)
        jobs, spans = [], {}
        for name, c in CLIPS.items():
            loop = c['lp']
            if c['modo'] == 'ciclo':
                e, a, b = cycle([need[k][0] for k in loop])
                print(name, 'ciclo', a, b, round(float(e), 2))
                loop = loop[a:b]
            ent, sal = c['ent'], c.get('sal', [])
            def wx(k):                               # caja en coordenadas de mundo
                s, ax = ref[k[0]]; b = need[k][1]
                return (b[0] - ax) * s, (b[2] - ax) * s
            xs = np.array([wx(k) for k in loop])
            x0, x1 = xs[:, 0].min(), xs[:, 1].max()
            z1, f1 = min(Z0, 276 / (x1 - x0)), (x0 + x1) / 2
            if name == 'quieta':
                base = (z1, f1)
            if name == 'vidrio':
                z1, f1 = .53, f1
            if name == 'comer':
                b = need[('comer', 60)][1]
                PLATE = (605 - ref['comer'][1]) * ref['comer'][0]
            seq = ent + loop + sal
            spans[name] = (len(ent), len(loop), len(sal), len(jobs))
            for i, k in enumerate(seq):
                if i < len(ent):
                    t = ease((i + 1) / (len(ent) + 1))
                elif i < len(ent) + len(loop):
                    t = 1.0
                else:
                    t = 1 - ease((i - len(ent) - len(loop) + 1) / (len(sal) + 1))
                s, ax = ref[k[0]]
                feet = need[k][1][3]
                if name == 'vidrio':
                    t = 1.0
                z, fx = base[0] + (z1 - base[0]) * t, base[1] + (f1 - base[1]) * t
                scroll = 0.0
                if name == 'pasear' and i >= len(ent):
                    scroll = -170.0 * max(1, round(len(loop) / 7)) * (i - len(ent)) / len(loop)
                jobs.append((need[k][0], s, ax, feet, z, fx, t if name == 'dormir' else 0, t if name == 'comer' else 0,
                             scroll, True if name == 'vidrio' else None, name != 'vidrio',
                             48 * t if name in ('panza', 'dormir') else 0, need[k][3]))
        frames = list(ex.map(_go, [(PLATE, j) for j in jobs], chunksize=6))
    total = 0
    for name, (ne, nl, ns, at) in spans.items():
        fr = frames[at:at + ne + nl + ns]
        c = CLIPS[name]
        e, l = list(range(ne)), list(range(ne, ne + nl))
        if c['modo'] == 'vaiven':
            l = l + l[-2:0:-1]
        out = list(range(ne + nl, ne + nl + ns)) or e[::-1][::2]
        meta[name] = dict(e=e, l=l, o=out, ms=c['ms'])
        sheet = np.zeros((H * -(-len(fr) // COLS), W * COLS, 3), np.uint8)
        for i, f in enumerate(fr):
            y, x = divmod(i, COLS)
            sheet[y * H:y * H + H, x * W:x * W + W] = f
        cv2.imwrite(os.path.join(OUT, name + '.webp'), sheet, [cv2.IMWRITE_WEBP_QUALITY, 82])
        total += len(fr)
    # la pagina lleva esta tabla en la constante S
    print(json.dumps(meta, separators=(',', ':')))
    print(total, {k: v[:3] for k, v in spans.items()}, {k: tuple(round(float(x), 2) for x in v) for k, v in ref.items()})


def _go(a):
    global PLATE_X
    PLATE_X = a[0]
    return compose(a[1])


if __name__ == '__main__':
    main(sys.argv[1])
