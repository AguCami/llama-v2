"""Retoques de textura pintados sobre la malla: almohadillas y ojos cerrados."""
import numpy as np

from rig import IDX, K, rot


def texel_map(P, UV, F, faces, size):
    """Para las caras dadas: filas, columnas y posicion 3D de cada texel."""
    rows, cols, pos = [], [], []
    T = (UV % 1.0) * (size - 1)
    for f in faces:
        t, p = T[F[f]], P[F[f]]
        x0, y0 = np.floor(t.min(0)).astype(int) - 1
        x1, y1 = np.ceil(t.max(0)).astype(int) + 1
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, size - 1), min(y1, size - 1)
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        d = ((t[1] - t[0])[0] * (t[2] - t[0])[1] - (t[2] - t[0])[0] * (t[1] - t[0])[1])
        if abs(d) < 1e-9 or gx.size > 40000:
            continue
        b = ((gx - t[0, 0]) * (t[2] - t[0])[1] - (t[2] - t[0])[0] * (gy - t[0, 1])) / d
        c = ((t[1] - t[0])[0] * (gy - t[0, 1]) - (gx - t[0, 0]) * (t[1] - t[0])[1]) / d
        ok = (b >= -.15) & (c >= -.15) & (b + c <= 1.15)
        rows.append(gy[ok]); cols.append(gx[ok])
        b, c = b[ok][:, None], c[ok][:, None]
        pos.append(p[0] * (1 - b - c) + p[1] * b + p[2] * c)
    return np.concatenate(rows), np.concatenate(cols), np.concatenate(pos)


PAD = np.array([92, 66, 68])

# Centro de cada ojo sobre la malla en reposo.
EYES = ((-0.063, 1.063), (0.074, 1.063))
def _normals(P, F):
    n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def paint_pads(rig):
    """Almohadillas, en los ejes de cada pata: en reposo una viene doblada."""
    P, F, tex = rig.P, rig.F, rig.tex
    n = _normals(P, F)
    main = rig.W.argmax(1)[rig.inv][F[:, 0]]
    for name in ('paw_l', 'paw_r', 'foot_l', 'foot_r'):
        t = rot('x', 12) @ [0, 0, 1.0] if name == 'paw_l' else np.array([0, 0, 1.0])
        down = np.array([0, -t[2], t[1]])
        own = np.flatnonzero((main == IDX[name]) & (n @ down > .35))
        c = P[F[own]].mean(1) @ down
        own = own[c > c.max() - .06]
        r, k, p = texel_map(P, rig.UV, F, own, tex.shape[0])
        a, b = p[:, 0], p @ t
        x0, x1 = np.percentile(a, [2, 98])
        z0, z1 = np.percentile(b, [2, 98])
        u = (a - (x0 + x1) / 2) / ((x1 - x0) / 2)            # -1..1
        v = (b - z0) / (z1 - z0)                             # 0 talon..1 dedos
        # almohadilla central con forma de trebol y cuatro dedos
        on = (u / .52) ** 2 + ((v - .38 + .10 * np.abs(u)) / .20) ** 2 < 1
        for du, dv in ((-.66, .66), (-.24, .82), (.24, .82), (.66, .66)):
            on |= ((u - du) / .19) ** 2 + ((v - dv) / .11) ** 2 < 1
        tex[r[on], k[on]] = PAD


def paint_belly(rig):
    """Pancita rosada: el modelo salio de una foto de pie y ahi no se veia."""
    P, F, tex = rig.P / K, rig.F, rig.tex
    c = P[F].mean(1)
    n = _normals(P, F)
    fs = np.flatnonzero((c[:, 1] > .40) & (c[:, 1] < .70) & (n[:, 1] < -.1) &
                        (np.abs(c[:, 0]) < .16) & (c[:, 2] > -.40) & (c[:, 2] < .56))
    r, k, p = texel_map(P, rig.UV, F, fs, tex.shape[0])
    z = p[:, 2]
    d = (p[:, 0] / .115) ** 2 + np.clip((-.09 - z) / .27, 0, 9) ** 2 + np.clip((z - .42) / .14, 0, 9) ** 2
    a = np.clip((1.0 - d) / 0.55, 0, 1)[:, None] * 0.85
    t = np.clip((z + .05) / .30, 0, 1)[:, None]              # rosada atras, blanca en el pecho
    col = np.array([236, 208, 194]) * (1 - t) + np.array([238, 234, 228]) * t
    tex[r, k] = (tex[r, k] * (1 - a) + col * a).astype(np.uint8)


def closed_eyes(rig):
    """Copia de la textura con los parpados bajos."""
    P, F = rig.P / K, rig.F
    tex = rig.tex.copy()
    c = P[F].mean(1)
    n = _normals(P, F)
    for x, y in EYES:
        fs = np.flatnonzero((np.hypot(c[:, 0] - x, c[:, 1] - y) < .06) & (c[:, 2] > .72) & (n[:, 2] > 0))
        r, k, p = texel_map(P, rig.UV, F, fs, tex.shape[0])
        u, v = (p[:, 0] - x) * (1 if x > 0 else -1), p[:, 1] - y
        lid = (u / .031) ** 2 + (v / .025) ** 2 < 1
        tex[r[lid], k[lid]] = (24, 22, 23)
        line = (np.abs(v + .010 - 9 * u * u) < .0045) & (np.abs(u) < .026)
        tex[r[line], k[line]] = (150, 108, 74)
    return tex
