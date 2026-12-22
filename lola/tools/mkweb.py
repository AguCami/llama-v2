#!/usr/bin/env python3
"""Cuadros de la vista interactiva (lola/web): un atlas WebP por accion.

Cada accion guarda la entrada (desde parada) y el bucle; la salida es la
entrada al reves. La escena es el patio de Lola: baldosas y pared de ladrillo.
"""
import os
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import luz
import mkpreview as M
import poses as X
from rig import ROOT, rot

W, H, COLS = 480, 568, 6
CERCA = (0.0, 1.35, 3.95, 0.0, 0.74, 0.0)
ALTA = (0.0, 2.7, 3.2, 0.0, 0.32, 0.0)
VIDRIO = M.VIDRIO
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
    sh = Image.new('L', (W, H))
    d = ImageDraw.Draw(sh)
    pts = [Pw]
    if plate > 0:
        V, bN, bUV, bF = BOWL
        Vw = (V * plate + [-.03, 0, .84]) @ r.T
        pts.append(Vw)
    s = np.concatenate(pts)[::3].copy()
    s[:, 0] += .10 * s[:, 1]
    s[:, 1] = 0
    if cam[2] - P[:, 2].max() > .6 and cam is not VIDRIO:
        k = np.c_[s, np.ones(len(s))] @ vp.T
        ok = k[:, 3] > .2
        for x, y in zip((k[ok, 0] / k[ok, 3] * .5 + .5) * W, (.5 - k[ok, 1] / k[ok, 3] * .5) * H):
            d.ellipse((x - 5, y - 4, x + 5, y + 4), fill=255)
    m = np.asarray(sh.filter(ImageFilter.GaussianBlur(6)), float)[..., None] / 255
    img = img * (1 - .42 * m)
    img = c * a[..., None] + img * (1 - a[..., None])
    if plate > 0:
        c, a = luz.draw(Vw, bN @ r.T, bUV, bF, BTEX, vp, W, H)
        img = c * a[..., None] + img * (1 - a[..., None])
    img = img * (1 - night * np.array([.42, .36, .20]))
    return (np.clip(img, 0, 1) * 255).astype(np.uint8)


w = lambda i, n, k=2: 26 * np.sin(2 * np.pi * k * i / n)
c = lambda i, n, k=1: np.sin(2 * np.pi * k * i / n)
# nombre: (bucle, cuadros, angulo, camara, noche, plato)
CLIPS = {
    'parada':    (lambda i, n: X.parada(w(i, n)), 12, -40, CERCA, 0, 0),
    'pasear':    (lambda i, n: X.camina(i / n), 10, 90, CERCA, 0, 0),
    'sentarse':  (lambda i, n: X.sentada(w(i, n), 0, 11 * c(i, n)), 14, -32, CERCA, 0, 0),
    'comer':     (lambda i, n: X.comiendo(c(i, n, 2)), 10, 58, CERCA, 0, 1),
    'yoga':      (lambda i, n: X.estirada(.004 * (i % 2)), 8, 60, CERCA, 0, 0),
    'panza':     (lambda i, n: X.panza(c(i, n, 3)), 14, 60, ALTA, 0, 0),
    'vidrio':    (lambda i, n: X.vidrio(c(i, n)), 12, 0, VIDRIO, 0, 0),
    'dormir':    (lambda i, n: X.durmiendo(2 * c(i, n)), 14, -20, ALTA, 1, 0),
}
IN = 9


def main():
    out = os.path.join(ROOT, 'web')
    meta = {}
    with ProcessPoolExecutor() as ex:
        for name, (fn, n, deg, cam, night, plate) in CLIPS.items():
            jobs = []
            if name != 'parada':
                for i in range(1, IN + 1):
                    t = M.smooth(i / (IN + 1))
                    jobs.append((X.lerp(X.parada(), fn(0, n), t), -40 + (deg + 40) * t,
                                 tuple(np.array(CERCA) * (1 - t) + np.array(cam) * t),
                                 night * t, plate * t, 0.0))
            meta[name] = [len(jobs), n]
            # al pasear, el piso corre una baldosa justa por vuelta
            step = 0.62 / n if name == 'pasear' else 0.0
            jobs += [(fn(i, n), deg, cam, night, plate, step * i) for i in range(n)]
            fr = list(ex.map(frame, jobs))
            rows = -(-len(fr) // COLS)
            sheet = Image.new('RGB', (W * COLS, H * rows))
            for i, f in enumerate(fr):
                sheet.paste(Image.fromarray(f), (i % COLS * W, i // COLS * H))
            sheet.save(os.path.join(out, name + '.webp'), quality=82, method=4)
    print(meta)


if __name__ == '__main__':
    main()
