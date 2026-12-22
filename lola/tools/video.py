"""Recorte y retoque de los videos de Lola sobre fondo verde (cuadros BGR)."""
import cv2
import numpy as np

# Zona a tapar con pelo: cuadro -> (x, y, radio x, radio y, angulo)
TAPAR = {
    'panza': {56: (850, 535, 30, 22, 10), 62: (828, 530, 32, 22, 10), 68: (802, 514, 34, 21, 8), 74: (786, 506, 36, 21, 8),
              80: (792, 498, 36, 21, 8), 90: (806, 503, 36, 21, 8), 105: (808, 503, 36, 21, 8),
              120: (798, 503, 36, 21, 8), 124: (786, 484, 40, 28, 12), 128: (774, 461, 38, 23, 15),
              136: (766, 442, 36, 22, 22), 144: (787, 448, 36, 22, 22), 160: (785, 451, 36, 22, 22),
              191: (787, 447, 36, 22, 22)},
    'dormir': {0: (895, 554, 34, 21, -22), 8: (896, 553, 34, 21, -22), 16: (900, 556, 34, 23, -25),
               24: (888, 553, 34, 24, -25), 32: (870, 549, 36, 23, -15), 40: (882, 542, 36, 22, -15),
               48: (883, 541, 36, 22, -18), 56: (886, 540, 36, 22, -20), 64: (888, 542, 36, 23, -22),
               72: (893, 541, 36, 23, -22), 95: (897, 542, 36, 23, -22)},
    'sentarse': {0: (775, 440, 30, 26, 0), 6: (758, 480, 26, 30, 0), 10: (740, 520, 26, 34, 15), 14: (727, 542, 28, 34, 15),
                 20: (726, 575, 28, 32, 0), 30: (728, 582, 32, 28, 0), 50: (724, 580, 32, 28, 0),
                 75: (725, 580, 32, 28, 0), 95: (724, 588, 32, 28, 0), 110: (725, 587, 32, 28, 0),
                 130: (726, 576, 34, 32, 20), 160: (727, 578, 32, 30, 0), 191: (726, 584, 32, 29, 0)},
}


def tapar(name, j, im):
    """Rellena la zona desde sus bordes y le devuelve textura de pelo."""
    K = TAPAR.get(name)
    if not K or j < min(K):
        return im
    ks = sorted(K)
    cx, cy, rx, ry, an = (np.interp(j, ks, [K[k][i] for k in ks]) for i in range(5))
    pad = 60
    x0, y0 = int(cx) - pad, int(cy) - pad
    a = im[y0:y0 + 2 * pad, x0:x0 + 2 * pad].astype(np.float32)
    m = np.zeros(a.shape[:2], np.uint8)
    cv2.ellipse(m, (pad, pad), (int(rx), int(ry)), an, 0, 360, 255, -1)
    if name == 'sentarse':                      # la pata de adelante no se toca
        leg = ((a[..., 2] - a[..., 0]) > 42).astype(np.uint8)
        leg = cv2.morphologyEx(leg, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
        leg[:, pad:] = 0
        m[cv2.dilate(leg, np.ones((3, 3), np.uint8)) > 0] = 0
    k = m > 0
    f = a.copy()
    f[k] = a[~k].mean(0)
    fill = cv2.inpaint(a.astype(np.uint8), m, 5, cv2.INPAINT_TELEA).astype(np.float32)
    f[k] = fill[k]
    for _ in range(250):                        # membrana: color continuo con el borde
        f[k] = cv2.blur(f, (5, 5))[k]
    fur = im[y0 - 25:y0 - 25 + 2 * pad, x0 - 62:x0 - 62 + 2 * pad].astype(np.float32)
    f += (fur - cv2.GaussianBlur(fur, (0, 0), 3)).mean(2, keepdims=True) * .8
    w = cv2.GaussianBlur(cv2.erode(m, np.ones((3, 3), np.uint8)).astype(np.float32) / 255, (0, 0), 1.6)[..., None]
    out = im.copy()
    out[y0:y0 + 2 * pad, x0:x0 + 2 * pad] = np.clip(a * (1 - w) + f * w, 0, 255)
    return out


def recortar(im):
    """(color sin verde, alfa 0..1)"""
    a = im.astype(np.float32)
    b, g, r = a[..., 0], a[..., 1], a[..., 2]
    hi, lo = np.maximum(b, r), np.minimum(b, r)
    k = cv2.GaussianBlur((g - hi) / (g + 45), (0, 0), 1.0)   # el +45 cuida el pelo negro
    al = np.clip((.165 - k) / .07, 0, 1)
    al = np.maximum(al, np.clip((56 - cv2.GaussianBlur(g, (0, 0), 1.0)) / 12, 0, 1))   # lo casi negro es pelo
    # solo es fondo lo que forma manchas grandes; el reflejo verde en el pelo no
    n, l, st, _ = cv2.connectedComponentsWithStats((al < .5).astype(np.uint8))
    for i in range(1, n):
        if st[i, 4] < 500:
            al[cv2.dilate((l == i).astype(np.uint8), np.ones((5, 5), np.uint8)) > 0] = 1
    n, l, st, _ = cv2.connectedComponentsWithStats((al > .3).astype(np.uint8))
    big = 1 + np.argmax(st[1:, 4])
    al *= cv2.dilate((l == big).astype(np.uint8), np.ones((3, 3), np.uint8))
    a[..., 1] = np.minimum(g, .55 * hi + .45 * lo)
    return a, al


def leer(path):
    c, out = cv2.VideoCapture(path), []
    while True:
        ok, i = c.read()
        if not ok:
            return out
        out.append(i)
