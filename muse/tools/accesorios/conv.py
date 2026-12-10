"""Convierte las imagenes de Higgsfield (ref/NN.png) en grillas de color por celda (cells/NN.json)."""
import json, os
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, label
from spec import SPEC

STRETCH = float(os.environ.get('STRETCH', 1.8))

def is_bg(a):
    r, g, b = (a[..., i].astype(int) for i in range(3))
    return (r > 200) & (b > 200) & (g < 90) & (abs(r - b) < 60)

def cells(path, w, h, strip=True, half=False):
    im = np.array(Image.open(path).convert('RGB'))
    bg = is_bg(im)
    # solo la pieza principal: fuera destellos y adornos sueltos
    lab_, n = label(~bg)
    if n > 1:
        areas = np.bincount(lab_.ravel())[1:]
        keep = np.where(areas >= 0.08 * areas.max())[0] + 1
        bg = ~np.isin(lab_, keep)
    if strip:   # saca el contorno oscuro de la imagen; el propio se agrega despues
        dist = distance_transform_edt(~bg)
        dark = im.astype(int).sum(2) < 230
        nb = bg | (dark & (dist < 72 * im.shape[0] / 1024))
        if (~nb).sum() > 0.6 * (~bg).sum():
            bg = nb
    ys, xs = np.where(~bg)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    if half:   # aros (collares, corona de flores): solo la mitad de adelante
        y0 = y0 + int((y1 - y0) * 0.5)
    im, bg = im[y0:y1, x0:x1], bg[y0:y1, x0:x1]
    iw, ih = w - 2, h - 2
    H, W = bg.shape
    # sin deformar: la misma escala en x e y, centrado
    s = max(W / iw, H / ih)
    sx, sy = max(W / iw, s / STRETCH), max(H / ih, s / STRETCH)
    fw, fh = max(1, min(iw, round(W / sx))), max(1, min(ih, round(H / sy)))
    ox, oy = (iw - fw) // 2, ih - fh   # pegado abajo (sombreros apoyan en la cabeza)
    out = [[None] * iw for _ in range(ih)]
    for cy in range(fh):
        for cx in range(fw):
            ya, yb = int(cy * H / fh), max(int((cy + 1) * H / fh), int(cy * H / fh) + 1)
            xa, xb = int(cx * W / fw), max(int((cx + 1) * W / fw), int(cx * W / fw) + 1)
            my, mx = (yb - ya) // 6, (xb - xa) // 6
            blk = im[ya + my:yb - my, xa + mx:xb - mx].reshape(-1, 3).astype(int)
            bb = bg[ya + my:yb - my, xa + mx:xb - mx].reshape(-1)
            if bb.mean() > 0.5:
                continue
            px = blk[~bb]
            wts = np.where(px.sum(1) < 170, 0.35, 1.0)
            kk = (px // 40) @ np.array([100, 10, 1])
            best = max(np.unique(kk), key=lambda k: wts[kk == k].sum())
            out[oy + cy][ox + cx] = [int(c) for c in px[kk == best].mean(0)]
    return out

OPTS = {
    'ANTEOJOS': dict(strip=False), 'TIARA': dict(strip=False), 'FEZ': dict(strip=False), 'NOTA': dict(strip=False),
    'FLORES': dict(half=True), 'PERLAS': dict(half=True), 'HAWAIANO': dict(half=True),
}

if __name__ == '__main__':
    os.makedirs('cells', exist_ok=True)
    for i, (name, cid, slot, w, h, desc) in enumerate(SPEC):
        p = 'ref/%02d.png' % i
        if desc and os.path.exists(p):
            o = OPTS.get(cid, {})
            json.dump(cells(p, w, h, strip=o.get('strip', True), half=o.get('half', False)), open('cells/%02d.json' % i, 'w'))
    if os.path.exists('ref/04.png'):   # anteojos de la llama nueva, mas anchos
        json.dump(cells('ref/04.png', 27, 6, strip=False), open('cells/N4.json', 'w'))
