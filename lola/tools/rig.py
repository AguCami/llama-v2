#!/usr/bin/env python3
"""Esqueleto de Lola: articula assets/ref/lola.glb para poder ponerla en pose.

El GLB es una malla rigida. Aca se le definen huesos, se calcula cuanto sigue
cada vertice a cada hueso (se etiqueta por cercania y se difunde sobre la
superficie) y se resuelven las patas por cinematica inversa: una pose dice
donde apoya cada pata y las rodillas y codos salen solos.

Ejes: Y arriba, mira hacia +Z, patas en y=0, alto 1,55. En los angulos de
cabeceo, positivo es nariz hacia abajo.

Usa el lector de GLB de ../../tools sin modificarlo.
"""
import os
import sys

import numpy as np
from scipy.sparse import coo_matrix, diags

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, '..', 'tools'))
from glb import Glb                                   # noqa: E402

HEIGHT = 1.55
MX = -0.03                 # plano medio del cuerpo en el modelo
HEAD_YAW = -36.0           # el modelo vino con la cabeza girada
XF = {'l': 0.105, 'r': -0.160}      # patas delanteras
XH = {'l': 0.100, 'r': -0.150}      # patas traseras

# nombre: (padre, inicio, fin, radio)
BONES = {
    'pelvis': (None,     (MX, 0.95, -0.58), (MX, 0.96, -0.38), 0.13),
    'spine':  ('pelvis', (MX, 0.96, -0.34), (MX, 0.93, -0.06), 0.15),
    'chest':  ('spine',  (MX, 0.92, 0.00),  (MX, 0.90, 0.38),  0.19),
    'neck':   ('chest',  (MX, 1.04, 0.42),  (MX, 1.30, 0.50),  0.10),
    'head':   ('neck',   (MX - .01, 1.32, 0.52), (0.10, 1.34, 0.72), 0.13),
    'tail1':  ('pelvis', (MX, 1.03, -0.65), (MX, 1.10, -0.78), 0.03),
    'tail2':  ('tail1',  (MX, 1.10, -0.78), (MX, 1.25, -0.855), 0.03),
    'tail3':  ('tail2',  (MX, 1.25, -0.855), (MX, 1.38, -0.79), 0.03),
    'tail4':  ('tail3',  (MX, 1.38, -0.79), (MX, 1.40, -0.60), 0.03),
}
for _s in 'lr':
    f, h = XF[_s], XH[_s]
    BONES['arm_' + _s] = ('chest', (f, 0.80, 0.41), (f, 0.60, 0.30), 0.065)
    BONES['fore_' + _s] = ('arm_' + _s, (f, 0.60, 0.30), (f, 0.13, 0.345), 0.05)
    BONES['paw_' + _s] = ('fore_' + _s, (f, 0.13, 0.345), (f, 0.04, 0.45), 0.05)
    BONES['thigh_' + _s] = ('pelvis', (h, 0.88, -0.57), (h, 0.56, -0.53), 0.10)
    BONES['shin_' + _s] = ('thigh_' + _s, (h, 0.56, -0.53), (h, 0.37, -0.80), 0.055)
    BONES['meta_' + _s] = ('shin_' + _s, (h, 0.37, -0.80), (h, 0.09, -0.80), 0.045)
    BONES['foot_' + _s] = ('meta_' + _s, (h, 0.09, -0.80), (h, 0.04, -0.72), 0.05)
_HY = np.radians(-36.0)
_HR = np.array([[np.cos(_HY), 0, np.sin(_HY)], [0, 1, 0], [-np.sin(_HY), 0, np.cos(_HY)]])
for _s, _o in (('l', 1), ('r', -1)):               # orejas: cuelgan de la cabeza
    _p = np.array(BONES['head'][1]) + _HR.T @ np.array([-.017 + _o * .115, .19, .08])
    BONES['ear_' + _s] = ('head', tuple(_p), tuple(_p + [0, -.1, 0]), 0.0)
NAMES = list(BONES)
IDX = {n: i for i, n in enumerate(NAMES)}
A = {n: np.array(b[1], float) for n, b in BONES.items()}      # inicio
B = {n: np.array(b[2], float) for n, b in BONES.items()}      # fin


def rot(axis, deg):
    a = np.radians(deg)
    c, s = np.cos(a), np.sin(a)
    return {'x': np.array([[1, 0, 0], [0, c, -s], [0, s, c]]),
            'y': np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]),
            'z': np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])}[axis]


def euler(pitch=0, yaw=0, roll=0):
    return rot('y', yaw) @ rot('x', pitch) @ rot('z', roll)


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-9)


def frame(d, pole):
    d = unit(d)
    p = np.asarray(pole, float)
    p = unit(p - d * (p @ d))
    return np.column_stack([d, p, np.cross(d, p)])


class Rig:
    def __init__(self, path=os.path.join(ROOT, 'assets', 'ref', 'lola.glb')):
        g = Glb(path)
        P, _, self.UV, self.F = g.mesh()
        self.tex = g.texture().copy()
        P = P * (HEIGHT / np.ptp(P[:, 1]))
        P[:, 1] -= P[:, 1].min()
        for k in (0, 2):
            P[:, k] -= (P[:, k].max() + P[:, k].min()) / 2
        self.P = P
        _, self.first, inv = np.unique(np.round(P, 5), axis=0,
                                       return_index=True, return_inverse=True)
        self.inv = inv.ravel()
        self.G = self.inv[self.F]
        self.V = P[self.first]
        self.W = self._weights()
        main = self.W.argmax(1)
        self.trunk = np.isin(main, [IDX[b] for b in ('pelvis', 'spine', 'chest', 'thigh_l', 'thigh_r')])

    def _weights(self):
        V, n = self.V, len(self.V)
        D = np.full((n, len(NAMES)), 9.0)
        for i, name in enumerate(NAMES):
            if name[:3] == 'ear':
                continue
            _, a, b, r = BONES[name]
            a, b = np.array(a), np.array(b)
            ab = b - a
            t = np.clip((V - a) @ ab / (ab @ ab), 0, 1)
            D[:, i] = np.linalg.norm(V - (a + t[:, None] * ab), axis=1) - r
            if name[-2:] == '_l':
                D[V[:, 0] < MX + 0.02, i] = 9
            if name[-2:] == '_r':
                D[V[:, 0] > MX - 0.02, i] = 9
        y, z = V[:, 1], V[:, 2]
        # La cabeza arranca en la linea nuca-garganta, no en una esfera.
        front = z > 0.35
        # normal a la linea (z .40,y 1.37) -> (.61,1.21), hacia arriba y adelante
        k = (y - 1.37) * 0.795 + (z - 0.40) * 0.606
        head = front & (k > 0)
        D[head] = 9
        D[head, IDX['head']] = 0
        D[~head, IDX['head']] = 9
        # Debajo del vientre todo es pata; la cola solo atras.
        for t in ('tail1', 'tail2', 'tail3', 'tail4'):
            D[(z > -0.62) & (y < 1.3), IDX[t]] = 9
        trunk = [IDX[t] for t in ('pelvis', 'spine', 'chest', 'neck')]
        low = (y < 0.60)
        for t in trunk:
            D[low, t] = 9
        W = np.zeros_like(D)
        W[np.arange(n), D.argmin(1)] = 1.0

        G = self.G
        i = np.r_[G[:, 0], G[:, 1], G[:, 2], G[:, 1], G[:, 2], G[:, 0]]
        j = np.r_[G[:, 1], G[:, 2], G[:, 0], G[:, 0], G[:, 1], G[:, 2]]
        M = coo_matrix((np.ones(len(i)), (i, j)), (n, n)).tocsr()
        M.data[:] = 1
        M = diags(1 / np.asarray(M.sum(1)).ravel()) @ M
        soft = W.copy()
        for it in range(26):
            soft = 0.4 * soft + 0.6 * (M @ soft)
            if it == 9:
                thin = soft.copy()
        # Las patas finas y la cola, con menos difusion que el tronco.
        keep = np.clip((0.55 - y) / 0.1, 0, 1)
        keep = np.maximum(keep, (z < -0.68) & (y > 1.0))[:, None]
        W = soft * (1 - keep) + thin * keep
        # La oreja le saca peso a la cabeza de a poco, para que doble en la base.
        q = (V - A['head']) @ _HR.T
        for name, o in (('ear_l', 1), ('ear_r', -1)):
            k = np.clip((o * (q[:, 0] + .017) - .105) / .06, 0, 1)
            k = k * k * (3 - 2 * k) * np.clip((q[:, 1] + .05) / .05, 0, 1)
            W[:, IDX[name]] = W[:, IDX['head']] * k
            W[:, IDX['head']] *= 1 - k
        return W / W.sum(1, keepdims=True)

    # ---------------------------------------------------------------- pose
    def solve(self, p):
        """Devuelve {hueso: (R, t)} para la pose `p` (ver poses.py)."""
        R, O = {}, {}                         # rotacion global y origen nuevo

        def child(name, parent, r):
            O[name] = R[parent] @ (A[name] - A[parent]) + O[parent]
            R[name] = R[parent] @ r

        R['pelvis'] = euler(*p.get('pelvis', (0,)))
        O['pelvis'] = A['pelvis'] + np.array(p.get('move', (0, 0, 0)), float)
        child('spine', 'pelvis', euler(*p.get('spine', (0,))))
        child('chest', 'spine', euler(*p.get('chest', (0,))))
        ny = p.get('neck', (0, 0, 0)) + (0, 0, 0)
        hy = p.get('head', (0, 0, 0)) + (0, 0, 0)
        child('neck', 'chest', euler(ny[0], ny[1], ny[2]))
        child('head', 'neck', euler(hy[0], hy[1], hy[2]) @ rot('y', HEAD_YAW))
        hy36 = rot('y', HEAD_YAW)
        for k, (flap, swing) in enumerate(p.get('ears', ((0, 0), (0, 0)))):
            e = euler(swing, 0, flap if k == 0 else -flap)     # + levanta la oreja
            child('ear_' + 'lr'[k], 'head', hy36.T @ e @ hy36)
        tail = p.get('tail', [(0, 0)] * 4)
        prev = 'pelvis'
        for k, (tp, ty) in enumerate(tail):
            child('tail%d' % (k + 1), prev, euler(tp, ty))
            prev = 'tail%d' % (k + 1)

        for s in 'lr':
            self._leg(p, R, O, s, 'f', 'chest', ('arm_', 'fore_', 'paw_'))
            self._leg(p, R, O, s, 'h', 'pelvis', ('thigh_', 'shin_', 'meta_'))
        return {n: (R[n], O[n] - R[n] @ A[n]) for n in NAMES}

    def _leg(self, p, R, O, s, kind, trunk, chain):
        up, lo, end = (c + s for c in chain)
        spec = dict(p.get(kind + s, {}))
        hip = R[trunk] @ (A[up] - A[trunk]) + O[trunk]
        # `at` es donde apoya la pata; `dir` hacia donde sigue el ultimo hueso
        last = 'paw_' + s if kind == 'f' else 'foot_' + s
        at = np.array(spec.get('at', A[last]), float)
        toe = np.array(spec.get('toe', B[last] - A[last]), float)
        # rel=1: la pata cuelga del tronco y lo sigue (echada, panza arriba);
        # rel=0: queda plantada en el piso aunque el cuerpo se mueva.
        rel = float(spec.get('rel', 0))
        turn = lambda v: (1 - rel) * v + rel * (R[trunk] @ v)
        at = (1 - rel) * at + rel * (hip + R[trunk] @ (at - A[up]))
        toe = turn(toe)
        if kind == 'f':
            joint = at
        else:
            metadir = unit(turn(np.array(spec.get('meta', A['meta_' + s] - B['meta_' + s]), float)))
            joint = at + metadir * np.linalg.norm(A['meta_' + s] - B['meta_' + s])
        pole = np.array(spec.get('pole', (0, 0, -1) if kind == 'f' else (0, 0, 1)), float)
        pole = turn(pole)

        l1 = np.linalg.norm(A[lo] - A[up])
        l2 = np.linalg.norm(A[end] - A[lo])
        v = joint - hip
        d = np.clip(np.linalg.norm(v), abs(l1 - l2) + 0.02, (l1 + l2) * 0.997)
        u = unit(v)
        joint = hip + u * d
        q = unit(pole - u * (pole @ u))
        x = (d * d + l1 * l1 - l2 * l2) / (2 * d)
        knee = hip + u * x + q * np.sqrt(max(l1 * l1 - x * x, 0))

        side = np.array([1.0, 0, 0])

        def put(name, origin, direction, rest):
            # El eje de giro de rodillas y codos es perpendicular al plano.
            hinge = np.cross(u, q)
            if hinge @ side < 0:
                hinge = -hinge
            R[name] = frame(direction, hinge) @ frame(rest, side).T
            O[name] = origin

        put(up, hip, knee - hip, A[lo] - A[up])
        put(lo, knee, joint - knee, A[end] - A[lo])
        if kind == 'f':
            put(end, joint, toe, B[end] - A[end])
        else:
            foot = 'foot_' + s
            put(end, joint, -metadir, A[foot] - A[end])
            put(foot, joint - metadir * np.linalg.norm(A[foot] - A[end]), toe,
                B[foot] - A[foot])

    def pose(self, p):
        """Aplica la pose: devuelve posiciones y normales por vertice."""
        T = self.solve(p)
        out = np.zeros_like(self.V)
        for i, n in enumerate(NAMES):
            r, t = T[n]
            out += self.W[:, i:i + 1] * (self.V @ r.T + t)
        g = p.get('body')                     # giro del cuerpo entero, al final
        if g is not None:
            c = out.mean(0)
            out = (out - c) @ euler(*g).T + c
        # Parada se apoya en las patas; volcada, el peso va al tronco y lo
        # blando (orejas, cola, cachete) se aplasta contra el piso.
        roll = abs(g[2]) if g is not None and len(g) > 2 else 0
        lie = np.clip((roll - 25) / 45, 0, 1)
        low = np.percentile(out[:, 1], 0.15)
        trunk = np.percentile(out[self.trunk, 1], 0.6)
        out[:, 1] -= low * (1 - lie) + trunk * lie
        if lie > 0:
            y = out[:, 1]
            flat = np.where(y < .03, .03 * np.exp((np.minimum(y, .03) - .03) / .03), y)
            out[:, 1] = y * (1 - lie) + flat * lie
        if p.get('center', False):
            out[:, [0, 2]] -= (out.max(0) + out.min(0))[[0, 2]] / 2
        tri = out[self.G]
        fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        N = np.zeros_like(out)
        for k in range(3):
            np.add.at(N, self.G[:, k], fn)
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        return out[self.inv], N[self.inv]
