#!/usr/bin/env python3
"""Hoja de poses: docs/poses.png."""
import os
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

LADO = (0.0, 1.15, 3.75, 0.0, 0.62, 0.0)
ALTA = (0.0, 1.9, 3.55, 0.0, 0.30, 0.0)
VIDRIO = (0.0, 1.80, 2.05, 0.0, 1.62, 0.0)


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


SHEET = [('Parada', X.parada(.6), -34, LADO), ('Caminando', X.camina(.0), -78, LADO),
         ('Sentada', X.sentada(.2), -36, LADO), ('Comiendo', X.comiendo(.1), -48, LADO),
         ('Durmiendo', X.durmiendo(), -60, ALTA), ('Yoga', X.estirada(.5), -62, LADO),
         ('Pancita', X.panza(.12), -72, ALTA), ('En el vidrio', X.vidrio(.1), 0, VIDRIO)]


def main():
    with ProcessPoolExecutor() as ex:
        ims = list(ex.map(frame, [s[1:] for s in SHEET]))
    sheet = np.vstack([np.hstack(ims[:4]), np.hstack(ims[4:])])
    im = Image.fromarray(sheet).resize((W * 6, H * 3), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    for i, s in enumerate(SHEET):
        d.text((i % 4 * 360 + 10, i // 4 * 426 + 8), s[0], fill=(90, 50, 30), font_size=22)
    im.save(os.path.join(ROOT, 'docs', 'poses.png'), optimize=True)


if __name__ == '__main__':
    main()
