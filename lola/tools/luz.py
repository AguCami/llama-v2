"""Rasterizador de Lola: una sola pasada, con la luz calculada por pixel.

El lomo es casi negro y con la luz del juego se ve como una mancha plana. Aca
se levanta apenas el negro y se suman un reflejo desde arriba y un contraluz
para que en la pantalla chica se lea la forma del cuerpo.
"""
import numpy as np
import rig as _rig                                     # noqa: F401  (ruta a ../../tools)
from render import look_at, perspective                # noqa: F401


def _u(*v):
    v = np.array(v, float)
    return v / np.linalg.norm(v)


KEY, TOP, RIM = _u(-.42, .80, .42), _u(-.25, .92, .10), _u(.85, .25, -.35)


def shade(base, n):
    """base: color 0..1 por pixel; n: normal unitaria por pixel."""
    lam = lambda d: np.clip(n @ d, 0, None)
    sky = 0.5 + 0.5 * n[:, 1]
    light = 0.66 + 0.24 * sky + 0.36 * lam(KEY) + 0.16 * np.clip(n[:, 2], 0, None)
    c = (base * 0.955 + 0.022) * light[:, None]
    sheen = 0.07 * lam(TOP) ** 5 + 0.09 * lam(RIM) ** 3
    return np.clip(c + sheen[:, None] * np.array([.88, .94, 1.0]) * (1 - c), 0, 1)


def draw(P, N, UV, F, tex, vp, w, h, ss=2):
    """Devuelve (color, alfa). `P` y `N` ya vienen girados al angulo de vista."""
    W, H = w * ss, h * ss
    k = np.c_[P, np.ones(len(P))] @ vp.T
    iw = 1.0 / np.maximum(k[:, 3], 1e-6)
    sx, sy = (k[:, 0] * iw * .5 + .5) * W, (.5 - k[:, 1] * iw * .5) * H
    x, y = sx[F], sy[F]
    area = (x[:, 2] - x[:, 0]) * (y[:, 1] - y[:, 0]) - (x[:, 1] - x[:, 0]) * (y[:, 2] - y[:, 0])
    x0 = np.maximum(np.ceil(x.min(1) - .5), 0).astype(int)
    x1 = np.minimum(np.floor(x.max(1) - .5), W - 1).astype(int)
    y0 = np.maximum(np.ceil(y.min(1) - .5), 0).astype(int)
    y1 = np.minimum(np.floor(y.max(1) - .5), H - 1).astype(int)
    ok = np.flatnonzero((area > 1e-9) & (x1 >= x0) & (y1 >= y0) & (k[F, 3] > .05).all(1))

    # Se expanden todos los pixeles candidatos de todos los triangulos juntos.
    nx, ny = (x1 - x0 + 1)[ok], (y1 - y0 + 1)[ok]
    cnt = nx * ny
    t = np.repeat(ok, cnt)
    j = np.arange(cnt.sum()) - np.repeat(np.cumsum(cnt) - cnt, cnt)
    nxr = np.repeat(nx, cnt)
    px, py = x0[t] + j % nxr, y0[t] + j // nxr
    fx, fy = px + .5, py + .5
    e = lambda a, b: ((y[t, b] - y[t, a]) * (fx - x[t, a]) -
                      (x[t, b] - x[t, a]) * (fy - y[t, a])) / area[t]
    b0, b1, b2 = e(1, 2), e(2, 0), e(0, 1)
    m = (b0 >= 0) & (b1 >= 0) & (b2 >= 0)
    t, px, py = t[m], px[m], py[m]
    bw = np.stack([b0[m], b1[m], b2[m]], 1) * iw[F[t]]
    z = bw.sum(1)
    pix = py * W + px
    order = np.argsort(z, kind='stable')               # el mas cercano escribe ultimo
    win = np.full(W * H, -1)
    win[pix[order]] = order
    hit = np.flatnonzero(win >= 0)
    s = win[hit]
    bw = (bw[s] / z[s, None])[..., None]
    f = F[t[s]]
    uv = (UV[f] * bw).sum(1) % 1.0
    n = (N[f] * bw).sum(1)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    q = (uv * (tex.shape[0] - 1)).astype(int)
    col = np.zeros((W * H, 3))
    a = np.zeros(W * H)
    col[hit] = shade(tex[q[:, 1], q[:, 0]] / 255.0, n)
    a[hit] = 1
    a4 = a.reshape(h, ss, w, ss).sum((1, 3))
    c4 = col.reshape(h, ss, w, ss, 3).sum((1, 3))
    return c4 / np.maximum(a4, 1)[..., None], a4 / ss ** 2
