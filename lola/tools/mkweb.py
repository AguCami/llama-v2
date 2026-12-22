#!/usr/bin/env python3
"""Cuadros de la vista interactiva (lola/nueva, un atlas WebP por accion) y docs/lola.gif.

Cada accion guarda la entrada (desde parada) y el bucle; la salida es la
entrada al reves. La escena es el patio de Lola: baldosas y pared de ladrillo.
"""
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import luz
import mkpreview as M
import poses as X
from rig import ROOT, rot

W, H, COLS = 360, 426, 8
CERCA = (0.0, 1.15, 3.35, 0.0, 0.66, 0.0)
LADO = (0.0, 1.15, 3.75, 0.0, 0.62, 0.0)
ALTA = (0.0, 1.9, 3.35, 0.0, 0.30, 0.0)
VIDRIO = (0.0, 1.80, 2.05, 0.0, 1.62, 0.0)
WALL = -1.9


def patio(vp, dx=0.0):
    """Fondo por trazado de rayos: piso de baldosas, zocalo y pared."""
    inv = np.linalg.inv(vp)
    gx, gy = np.meshgrid((np.arange(W) + .5) / W * 2 - 1, 1 - (np.arange(H) + .5) / H * 2)
    def un(z):
        q = np.stack([gx, gy, np.full_like(gx, z), np.ones_like(gx)], -1) @ inv.T
        return q[..., :3] / q[..., 3:]
    a, b = un(-1.0), un(1.0)
    d = b - a
    tf = np.where(d[..., 1] < 0, -a[..., 1] / np.where(d[..., 1] < 0, d[..., 1], -1), 9e9)
    tw = (WALL - a[..., 2]) / d[..., 2]
    floor = tf < tw
    p = a + d * np.where(floor, tf, tw)[..., None]
    s = 0.62
    u, v = (p[..., 0] + .2 + dx) / s, (p[..., 2] + .3) / s
    iu, iv = np.floor(u), np.floor(v)
    var = np.sin(iv * 78.2) * 43758.5
    var = (var - np.floor(var)) - .5
    px = np.clip(4.2 / (H * 1.3) * 2.2 / s, .004, .03)
    edge = np.minimum(np.minimum(u - iu, 1 - (u - iu)), np.minimum(v - iv, 1 - (v - iv)))
    g = np.clip((edge - .022) / px, 0, 1)[..., None]
    tile = np.array([.70, .35, .27]) * (1 + .16 * var[..., None])
    fl = tile * g + np.array([.80, .68, .58]) * (1 - g)
    y = p[..., 1]
    wall = np.array([.74, .44, .42]) * (1 + .05 * np.clip(y - .5, -1, 1.5))[..., None]
    wall = np.where((y < .16)[..., None], np.array([.50, .22, .18]), wall)
    return np.where(floor[..., None], fl, wall)


def bowl():
    prof = [(0, .02), (.17, .02), (.20, .0), (.17, .10), (.145, .10), (.12, .055), (0, .055)]
    n = 28
    V, F = [], []
    for k in range(n):
        a = 2 * np.pi * k / n
        V += [(r * np.cos(a), y, r * np.sin(a)) for r, y in prof]
    m = len(prof)
    for k in range(n):
        for i in range(m - 1):
            a, b = k * m + i, ((k + 1) % n) * m + i
            F += [(a, a + 1, b), (b, a + 1, b + 1)]
    V, F = np.array(V), np.array(F)
    N = np.zeros_like(V)
    fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    for k in range(3):
        np.add.at(N, F[:, k], fn)
    UV = np.array([(.25, .25) if i < 5 else (.75, .25) for _ in range(n) for i in range(m)])
    return V, N, UV, F


BOWL = bowl()
BTEX = np.zeros((64, 64, 3), np.uint8)
BTEX[:, :32], BTEX[:, 32:] = (124, 62, 170), (150, 92, 52)


def frame(job):
    pose, deg, cam, night, plate, dx = job
    P, N = M.R.pose(pose)
    r = rot('y', deg)
    vp = luz.perspective(0.72, W / H, 0.05, 60) @ luz.look_at(cam[:3], cam[3:])
    tex = M.CLOSED if pose.get('eyes') == 'closed' else M.R.tex
    Pw = P @ r.T
    c, a = luz.draw(Pw, N @ r.T, M.R.UV, M.R.F, tex, vp, W, H)
    img = patio(vp, dx)
    pts = [Pw]
    if plate > 0:
        V, bN, bUV, bF = BOWL
        Vw = (V * plate + [-.03, 0, .84]) @ r.T
        pts.append(Vw)
    # dos capas: la sombra amplia del cuerpo y una mas oscura donde apoya
    m = 0
    for top, dark, blur in ((.8, .30, 6), (.13, .34, 3)):
        sh = Image.new('L', (W, H))
        d = ImageDraw.Draw(sh)
        s = np.concatenate(pts)[::2]
        s = s[s[:, 1] < top].copy()
        s[:, 0] += .10 * s[:, 1]
        s[:, 1] = 0
        if cam[2] - P[:, 2].max() > .6 and cam is not VIDRIO and len(s):
            k = np.c_[s, np.ones(len(s))] @ vp.T
            ok = k[:, 3] > .2
            for x, y in zip((k[ok, 0] / k[ok, 3] * .5 + .5) * W, (.5 - k[ok, 1] / k[ok, 3] * .5) * H):
                d.ellipse((x - 4, y - 3, x + 4, y + 3), fill=255)
        m = m + dark * np.asarray(sh.filter(ImageFilter.GaussianBlur(blur)), float)[..., None] / 255
    img = img * (1 - m)
    img = c * a[..., None] + img * (1 - a[..., None])
    if plate > 0:
        c, a = luz.draw(Vw, bN @ r.T, bUV, bF, BTEX, vp, W, H)
        img = c * a[..., None] + img * (1 - a[..., None])
    img = img * (1 - night * np.array([.42, .36, .20]))
    return (np.clip(img, 0, 1) * 255).astype(np.uint8)


# nombre: (cuadros del bucle, angulo, camara, noche, plato)
CLIPS = {
    'parada':    (36, -34, CERCA, 0, 0),
    'pasear':    (12, -78, LADO, 0, 0),
    'sentarse':  (36, -36, CERCA, 0, 0),
    'comer':     (28, -48, LADO, 0, 1),
    'yoga':      (40, -62, LADO, 0, 0),
    'panza':     (36, -72, ALTA, 0, 0),
    'vidrio':    (32, 0, VIDRIO, 0, 0),
    'dormir':    (40, -60, ALTA, 1, 0),
}


def jobs_for(name):
    """(entrada, bucle) como trabajos de render."""
    n, deg, cam, night, plate = CLIPS[name]
    enter, loop = X.clip(name, n)
    k = len(enter)
    first = []
    for i, p in enumerate(enter, 1):
        t = M.smooth(i / (k + 1))
        first.append((p, -34 + (deg + 34) * t,
                      tuple(np.array(CERCA) * (1 - t) + np.array(cam) * t), night * t, plate * t, 0.0))
    # al pasear, el piso corre una baldosa justa por vuelta
    step = 0.62 / n if name == 'pasear' else 0.0
    return first, [(p, deg, cam, night, plate, step * i) for i, p in enumerate(loop)]


def main():
    out = os.path.join(ROOT, 'nueva')
    meta, film = {}, []
    with ProcessPoolExecutor() as ex:
        for name in sys.argv[1:] or CLIPS:
            first, loop = jobs_for(name)
            fr = list(ex.map(frame, first + loop, chunksize=4))
            k = len(first)
            meta[name] = (k, len(loop))
            sheet = Image.new('RGB', (W * COLS, H * -(-len(fr) // COLS)))
            for i, f in enumerate(fr):
                sheet.paste(Image.fromarray(f), (i % COLS * W, i // COLS * H))
            sheet.save(os.path.join(out, name + '.webp'), quality=80, method=3)
            film += fr[:k] + fr[k:] * (2 if name == 'pasear' else 1) + fr[:k][::-1]
    if len(sys.argv) > 1:                      # solo algunas acciones: sin gif
        return print(meta)
    small = [Image.fromarray(f).resize((225, 266), Image.LANCZOS) for f in film]
    small[0].save(os.path.join(ROOT, 'docs', 'lola.gif'), save_all=True,
                  append_images=small[1:], duration=70, loop=0)
    print(meta)


if __name__ == '__main__':
    main()
