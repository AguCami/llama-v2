"""Retoques de textura pintados sobre la malla: almohadillas y ojos cerrados."""
import numpy as np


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

# Centro de cada ojo sobre la malla en reposo (la cabeza viene girada 36 grados).
EYES = ((0.025, 1.405, 0.757), (0.160, 1.403, 0.646))
SIDE = np.array([0.809, 0.0, -0.588])


def paint_pads(rig):
    P, F = rig.P, rig.F
    c = P[F].mean(1)
    n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    sole = np.flatnonzero((c[:, 1] < 0.05) & (n[:, 1] < -0.25))
    tex = rig.tex
    r, k, p = texel_map(P, rig.UV, F, sole, tex.shape[0])
    for front in (True, False):
        for left in (True, False):
            m = ((p[:, 2] > 0) == front) & ((p[:, 0] > -0.03) == left)
            q = p[m]
            x0, x1 = np.percentile(q[:, 0], [2, 98])
            z0, z1 = np.percentile(q[:, 2], [2, 98])
            u = (q[:, 0] - (x0 + x1) / 2) / ((x1 - x0) / 2)      # -1..1
            v = (q[:, 2] - z0) / (z1 - z0)                       # 0 talon..1 dedos
            # almohadilla central con forma de trebol y cuatro dedos
            on = (u / .52) ** 2 + ((v - .38 + .10 * np.abs(u)) / .20) ** 2 < 1
            for du, dv in ((-.66, .66), (-.24, .82), (.24, .82), (.66, .66)):
                on |= ((u - du) / .19) ** 2 + ((v - dv) / .11) ** 2 < 1
            tex[r[m][on], k[m][on]] = PAD


def paint_belly(rig):
    """Pancita rosada: el modelo salio de una foto de pie y ahi no se veia."""
    P, F, tex = rig.P, rig.F, rig.tex
    c = P[F].mean(1)
    n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    fs = np.flatnonzero((c[:, 1] > 0.55) & (c[:, 1] < 0.88) & (n[:, 1] < -0.1) &
                        (c[:, 2] > -0.48) & (c[:, 2] < 0.28))
    r, k, p = texel_map(P, rig.UV, F, fs, tex.shape[0])
    d = ((p[:, 0] + 0.03) / 0.115) ** 2 + ((p[:, 2] + 0.16) / 0.27) ** 2
    a = np.clip((1.0 - d) / 0.45, 0, 1)[:, None] * 0.9
    tex[r, k] = (tex[r, k] * (1 - a) + np.array([247, 222, 214]) * a).astype(np.uint8)


def closed_eyes(rig):
    """Copia de la textura con los parpados bajos."""
    P, F = rig.P, rig.F
    tex = rig.tex.copy()
    c = P[F].mean(1)
    for e in EYES:
        e = np.array(e)
        fs = np.flatnonzero(np.linalg.norm(c - e, axis=1) < 0.07)
        r, k, p = texel_map(P, rig.UV, F, fs, tex.shape[0])
        q = p - e
        u, v = q @ SIDE, q[:, 1]
        near = np.linalg.norm(q, axis=1) < 0.055
        lid = near & ((u / 0.041) ** 2 + (v / 0.031) ** 2 < 1)
        tex[r[lid], k[lid]] = (14, 13, 15)
        line = near & (np.abs(v + 0.012 - 9 * u * u) < 0.0055) & (np.abs(u) < 0.034)
        tex[r[line], k[line]] = (150, 108, 74)
    return tex
