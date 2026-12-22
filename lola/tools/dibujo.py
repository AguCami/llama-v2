"""Convierte a la Lola recortada de los videos en dibujo animado."""
import cv2
import numpy as np

# Paleta BGR: negro en 3 tonos, fuego en 3, blanco en 3, rosa, hocico
PAL = np.array([[38, 26, 26], [66, 46, 44], [112, 96, 94],
                [46, 92, 158], [84, 142, 214], [128, 182, 240],
                [176, 168, 176], [222, 218, 224], [250, 248, 250],
                [138, 128, 232]], np.float32)
# Color real tipico que cae en cada tono (medido en los videos)
SRC = np.array([[16, 17, 18], [38, 38, 40], [72, 73, 76],
                [48, 70, 98], [82, 116, 150], [112, 148, 182],
                [128, 132, 138], [168, 172, 176], [208, 208, 210],
                [128, 118, 200]], np.float32)
LAB = cv2.cvtColor(SRC[None] / 255, cv2.COLOR_BGR2LAB)[0] * [.55, 1.5, 1.5]
FAM = ([0, 1, 2], [3, 4, 5], [6, 7, 8], [9])       # negro, fuego, blanco, rosa
CORTES = ((30, 72), (72, 118), (140, 178), ())     # brillo donde cambia el tono
LINEA = np.array([30, 16, 22], np.float32)


def dibujar(col, al):
    """col BGR 0..255 (sin premultiplicar), al 0..1, al doble de resolucion."""
    im = col.clip(0, 255).astype(np.uint8)
    for _ in range(4):
        im = cv2.bilateralFilter(im, 9, 26, 5)
    def pesos(q, sigma):
        lab = cv2.cvtColor(q.astype(np.float32) / 255, cv2.COLOR_BGR2LAB) * np.array([.55, 1.5, 1.5], np.float32)
        d = ((lab[:, :, None] - LAB[None, None].astype(np.float32)) ** 2).sum(-1)
        w = np.exp(-(d - d.min(-1, keepdims=True)) / 8)
        return np.dstack([cv2.GaussianBlur(w[..., i], (0, 0), sigma) for i in range(w.shape[-1])])
    # 1) de que color es cada mancha, con detalle; 2) que tono, en zonas grandes
    w = pesos(im, 1.25)
    fam = np.dstack([w[..., k].sum(-1) for k in FAM]).argmax(-1)
    fam = cv2.medianBlur(fam.astype(np.uint8), 5)
    g = cv2.cvtColor(im, cv2.COLOR_BGR2GRAY).astype(np.float32)
    out = np.zeros_like(col, np.float32)
    for i, (k, cortes) in enumerate(zip(FAM, CORTES)):
        m = (fam == i).astype(np.float32)
        if not m.any():
            continue
        m *= al > .5
        gm = cv2.GaussianBlur(g * m, (0, 0), 5) / np.maximum(cv2.GaussianBlur(m, (0, 0), 5), 1e-3)
        c = PAL[k[0]][None, None]
        for j, corte in enumerate(cortes):
            t = np.clip((gm - corte) / 2.5 + .5, 0, 1)[..., None]
            c = c * (1 - t) + PAL[k[j + 1]] * t
        out = np.where((fam == i)[..., None], c, out)
    # un poco del relieve original: mirada, hocico y dedos
    rel = np.clip((g + 12) / (cv2.GaussianBlur(g, (0, 0), 5) + 12), .55, 1.7) ** .45
    out = (out * rel[..., None]).clip(0, 255)
    # lineas interiores: ojos, hocico, patas
    dog = cv2.GaussianBlur(g, (0, 0), 1.3) - cv2.GaussianBlur(g, (0, 0), 3.2)
    ln = np.clip((-dog - 5.5) / 5, 0, 1)[..., None]
    out = out * (1 - ln) + LINEA * ln
    # contorno
    solid = (cv2.GaussianBlur(al, (0, 0), 1.6) > .5).astype(np.uint8)
    fat = cv2.dilate(solid, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))
    out = np.where(cv2.erode(solid, np.ones((3, 3), np.uint8))[..., None] > 0, out, LINEA)
    return out, cv2.GaussianBlur(fat.astype(np.float32), (0, 0), .7)


def ojo(im, x, y, r):
    """Ojo ambar de dibujito; coordenadas y radio en pixeles de `im`."""
    def disco(cx, cy, rr, c):
        cv2.circle(im, (int(cx * 16), int(cy * 16)), int(rr * 16), c, -1, cv2.LINE_AA, 4)
    disco(x, y, r * 1.18, (22, 14, 16))
    disco(x, y, r * .95, (40, 104, 186))
    disco(x, y + r * .34, r * .58, (70, 150, 230))
    disco(x, y - r * .05, r * .66, (20, 12, 14))
    # parpado: tapa el borde de arriba y suaviza la mirada
    n = 24
    arco = [(x + r * 1.3 * np.cos(t), y - r * 1.45 + r * .98 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, n)]
    cv2.fillPoly(im, [np.int32(np.array(arco) * 16)], (46, 32, 32), cv2.LINE_AA, 4)
    disco(x + r * .26, y - r * .16, r * .27, (255, 255, 255))
