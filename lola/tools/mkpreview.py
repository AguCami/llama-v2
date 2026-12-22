#!/usr/bin/env python3
"""Hoja de poses y animacion de muestra: docs/poses.png y docs/lola.gif.

Uso: python3 lola/tools/mkpreview.py [--sheet]
"""
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import luz
import poses as X
import skin
from rig import ROOT, Rig, rot

W, H = 240, 284
R = Rig()
skin.paint_pads(R)
skin.paint_belly(R)
CLOSED = skin.closed_eyes(R)

LADO = (0.0, 1.45, 4.55, 0.0, 0.72, 0.0)
ALTA = (0.0, 2.9, 3.7, 0.0, 0.35, 0.0)
VIDRIO = (0.0, 1.66, 2.05, 0.0, 1.58, 0.0)


def frame(job):
    pose, deg, cam = job
    P, N = R.pose(pose)
    r = rot('y', deg)
    P, N = P @ r.T, N @ r.T
    vp = luz.perspective(0.72, W / H, 0.05, 60) @ luz.look_at(cam[:3], cam[3:])
    tex = CLOSED if pose.get('eyes') == 'closed' else R.tex
    c, a = luz.draw(P, N, R.UV, R.F, tex, vp, W, H)
    # fondo: pared y piso calidos, con la sombra de Lola
    def proj(q):
        k = np.c_[q, np.ones(len(q))] @ vp.T
        return (k[:, 0] / k[:, 3] * .5 + .5) * W, (.5 - k[:, 1] / k[:, 3] * .5) * H
    hy = proj(np.array([[0., 0., -2.2]]))[1][0]
    yy = np.arange(H)[:, None, None]
    bg = np.where(yy < hy, np.array([.93, .84, .74]), np.array([.78, .60, .47]))
    bg = np.broadcast_to(bg, (H, W, 3)).copy()
    sh = Image.new('L', (W, H))
    d = ImageDraw.Draw(sh)
    s = P.copy(); s[:, 1] = 0
    if cam[2] - P[:, 2].max() > 0.6:
        for x, y in zip(*[v[::4] for v in proj(s)]):
            d.ellipse((x - 2, y - 2, x + 2, y + 2), fill=255)
    s = np.asarray(sh.filter(ImageFilter.GaussianBlur(4)), float)[..., None] / 255
    bg *= 1 - .38 * s
    out = c * a[..., None] + bg * (1 - a[..., None])
    return (np.clip(out, 0, 1) * 255).astype(np.uint8)


def smooth(t):
    return t * t * (3 - 2 * t)


def timeline():
    jobs = []
    state = [X.parada(), -40.0, LADO]

    def go(pose, deg, cam, n):
        a, d0, c0 = state
        for i in range(1, n + 1):
            t = smooth(i / n)
            jobs.append((X.lerp(a, pose, t), d0 + (deg - d0) * t,
                         tuple(np.array(c0) * (1 - t) + np.array(cam) * t)))
        state[:] = [pose, deg, cam]

    def hold(fn, n):
        for i in range(n):
            jobs.append((fn(i), state[1], state[2]))

    wag = lambda i: 26 * np.sin(i * 1.3)
    hold(lambda i: X.parada(wag(i)), 12)
    go(X.camina(0), 68, LADO, 4)
    hold(lambda i: X.camina(i / 10 % 1), 20)
    go(X.sentada(), -32, LADO, 7)
    hold(lambda i: X.sentada(wag(i), 0, 12 * np.sin(min(i, 12) / 12 * np.pi)), 15)
    go(X.estirada(), 62, LADO, 8)
    hold(lambda i: X.estirada(.004 * (i % 2)), 14)
    go(X.parada(), 20, LADO, 6)
    go(X.panza(), 60, ALTA, 10)
    hold(lambda i: X.panza(np.sin(i * 1.9)), 18)
    go(X.parada(), 0, LADO, 8)
    go(X.vidrio(), 0, VIDRIO, 9)
    hold(lambda i: X.vidrio(np.sin(i * .8)), 18)
    go(X.parada(), -30, LADO, 8)
    go(X.durmiendo(), -20, ALTA, 9)
    hold(lambda i: X.durmiendo(1.6 * np.sin(i * .5)), 16)
    go(X.parada(), -40, LADO, 8)
    return jobs


SHEET = [('Parada', X.parada(), -40, LADO), ('Caminando', X.camina(.0), 68, LADO),
         ('Sentada', X.sentada(), -32, LADO), ('Comiendo', X.comiendo(), 60, LADO),
         ('Durmiendo', X.durmiendo(), -20, ALTA), ('Yoga', X.estirada(), 62, LADO),
         ('Pancita', X.panza(), 60, ALTA), ('En el vidrio', X.vidrio(), 0, VIDRIO)]


def main():
    out = os.path.join(ROOT, 'docs')
    with ProcessPoolExecutor() as ex:
        ims = list(ex.map(frame, [s[1:] for s in SHEET]))
        sheet = np.vstack([np.hstack(ims[:4]), np.hstack(ims[4:])])
        im = Image.fromarray(sheet).resize((W * 6, H * 3), Image.LANCZOS)
        d = ImageDraw.Draw(im)
        for i, s in enumerate(SHEET):
            d.text((i % 4 * 360 + 10, i // 4 * 426 + 8), s[0], fill=(90, 50, 30), font_size=22)
        im.save(os.path.join(out, 'poses.png'), optimize=True)
        if '--sheet' in sys.argv:
            return
        fr = [Image.fromarray(f).resize((W * 3 // 2, H * 3 // 2), Image.LANCZOS)
              for f in ex.map(frame, timeline(), chunksize=2)]
    fr[0].save(os.path.join(out, 'lola.gif'), save_all=True, append_images=fr[1:],
               duration=90, loop=0)
    print(len(fr), 'cuadros')


if __name__ == '__main__':
    main()
