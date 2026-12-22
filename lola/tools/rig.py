#!/usr/bin/env python3
"""Esqueleto de Lola: articula assets/ref/lola2.glb para poder ponerla en pose.

El GLB es una malla rigida. Aca se le definen huesos, se calcula cuanto sigue
cada vertice a cada hueso (se etiqueta por cercania y se difunde sobre la
superficie) y se resuelven las patas por cinematica inversa: una pose dice
donde apoya cada pata y las rodillas y codos salen solos.

Ejes: Y arriba, mira hacia +Z, patas en y=0, largo 2,24. El modelo salio de
cuadros de video caminando, asi que en reposo cada pata esta en otro lado. En los angulos de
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

LENGTH = 2.24
K = LENGTH / 1.95          # las medidas de abajo se tomaron con largo 1,95
MX = 0.0                   # plano medio del cuerpo
XF = {'l': 0.150, 'r': -0.150}      # patas delanteras
XH = {'l': 0.165, 'r': -0.165}      # patas traseras
NECK0 = 25.0               # vino con el cuello estirado: parada lo lleva erguido
TAIL0 = (14.0, 4.0, 0.0, 0.0)       # y con la cola colgando

# nombre: (padre, inicio, fin, radio)
BONES = {
    'pelvis': (None,     (0, .76, -.54), (0, .78, -.36), 0.11),
    'spine':  ('pelvis', (0, .76, -.27), (0, .73, -.02), 0.14),
    'chest':  ('spine',  (0, .71, .05),  (0, .71, .38),  0.17),
    'neck':   ('chest',  (0, .82, .44),  (0, .99, .58),  0.10),
    'head':   ('neck',   (0, 1.03, .63), (0, 1.00, .88), 0.12),
    'tail1':  ('pelvis', (0, .77, -.59), (0, .62, -.67), 0.03),
    'tail2':  ('tail1',  (0, .62, -.67), (.01, .46, -.71), 0.03),
    'tail3':  ('tail2',  (.01, .46, -.71), (.05, .38, -.83), 0.03),
    'tail4':  ('tail3',  (.05, .38, -.83), (.10, .32, -.97), 0.03),
}
# (hombro, codo, muneca, dedos) y (cadera, rodilla, garron, planta, dedos)
_F = {'l': ((.70, .36), (.49, .175), (.19, .185), (.069, .274)),
      'r': ((.70, .36), (.46, .300), (.14, .370), (.04, .48))}
_H = {'l': ((.72, -.45), (.47, -.300), (.21, -.385), (.05, -.29), (.03, -.20)),
      'r': ((.72, -.45), (.46, -.340), (.23, -.620), (.06, -.61), (.03, -.51))}
for _s, _o in (('l', 1), ('r', -1)):
    f = [(_o * .13, y, z) for y, z in _F[_s]]
    h = [(_o * .143, y, z) for y, z in _H[_s]]
    BONES['arm_' + _s] = ('chest', f[0], f[1], 0.06)
    BONES['fore_' + _s] = ('arm_' + _s, f[1], f[2], 0.045)
    BONES['paw_' + _s] = ('fore_' + _s, f[2], f[3], 0.045)
    BONES['thigh_' + _s] = ('pelvis', h[0], h[1], 0.09)
    BONES['shin_' + _s] = ('thigh_' + _s, h[1], h[2], 0.05)
    BONES['meta_' + _s] = ('shin_' + _s, h[2], h[3], 0.04)
    BONES['foot_' + _s] = ('meta_' + _s, h[3], h[4], 0.045)
    BONES['ear_' + _s] = ('head', (_o * .095, 1.165, .66), (_o * .2, 1.10, .66), 0.0)
BONES = {n: (b[0], tuple(K * np.array(b[1])), tuple(K * np.array(b[2])), K * b[3])
         for n, b in BONES.items()}
NAMES = list(BONES)
IDX = {n: i for i, n in enumerate(NAMES)}
A = {n: np.array(b[1], float) for n, b in BONES.items()}      # inicio
B = {n: np.array(b[2], float) for n, b in BONES.items()}      # fin
# El generador hizo las dos patas de cada par con largos algo distintos: se
# usa el promedio y cada hueso se estira lo que le falte.
LEN = {}
for _b in ('arm_', 'fore_', 'paw_', 'thigh_', 'shin_', 'meta_', 'foot_'):
    _m = np.mean([np.linalg.norm(B[_b + _s] - A[_b + _s]) for _s in 'lr'])
    LEN[_b + 'l'] = LEN[_b + 'r'] = _m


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
    def __init__(self, path=os.path.join(ROOT, 'assets', 'ref', 'lola2.glb')):
        g = Glb(path)
        P, _, self.UV, self.F = g.mesh()
        self.tex = g.texture()[..., :3].copy()
        P = P * (LENGTH / np.ptp(P[:, 2]))
        P[:, 1] -= P[:, 1].min()
        for k in (0, 2):
            P[:, k] -= (P[:, k].max() + P[:, k].min()) / 2
        P, self.UV, self.F = self._paw(P / K, self.UV, self.F)
        self.P = P = P * K
        _, self.first, inv = np.unique(np.round(P, 5), axis=0,
                                       return_index=True, return_inverse=True)
        self.inv = inv.ravel()
        self.G = self.inv[self.F]
        self.V = P[self.first]
        i = self.G[:, [0, 1, 2, 1, 2, 0]].T.ravel()
        j = self.G[:, [1, 2, 0, 0, 1, 2]].T.ravel()
        M = coo_matrix((np.ones(len(i)), (i, j)), (len(self.V),) * 2).tocsr()
        M.data[:] = 1
        self.M = diags(1 / np.maximum(np.asarray(M.sum(1)).ravel(), 1)) @ M
        self._belly()
        self.W = self._weights()
        main = self.W.argmax(1)
        self.trunk = np.isin(main, [IDX[b] for b in ('pelvis', 'spine', 'chest', 'thigh_l', 'thigh_r')])

    @staticmethod
    def _paw(P, UV, F):
        """La mano izquierda vino torcida: va el espejo de la derecha."""
        c = P[F].mean(1)
        src = F[(c[:, 0] < -.02) & (c[:, 2] > .2) & (c[:, 1] < .235)]
        F = F[~((c[:, 0] > .02) & (c[:, 2] > 0) & (c[:, 2] < .27) & (c[:, 1] < .27))]
        used, idx = np.unique(src, return_inverse=True)
        Q = P[used] * [-1, 1, 1] - [.13, .14, .37]
        Q = Q @ rot('x', 12).T + [.13, .19, .185]
        idx = idx.reshape(-1, 3)[:, ::-1] + len(P)           # el espejo da vuelta las caras
        return np.r_[P, Q], np.r_[UV, UV[used]], np.r_[F, idx]

    def _belly(self):
        """Alisa un bultito inventado en la panza y un escalon en el pecho."""
        for c, r, n in (((0, .55, -.145), (.075, .08, .10), 400), ((0, .62, .50), (.16, .07, .12), 40)):
            k = (((self.V / K - c) / r) ** 2).sum(1) < 1
            for _ in range(n):
                self.V[k] = (self.M @ self.V)[k]
        self.P = self.V[self.inv]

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
                D[V[:, 0] < MX + 0.01, i] = 9
            if name[-2:] == '_r':
                D[V[:, 0] > MX - 0.01, i] = 9
        x, y, z = V.T / K
        # La cabeza arranca en la linea nuca-garganta, no en una esfera.
        k = (y - 1.10) * 0.545 + (z - 0.55) * 0.839
        head = (z > 0.5) & (k > 0)
        D[head] = 9
        D[head, IDX['head']] = 0
        D[~head, IDX['head']] = 9
        for t in ('tail1', 'tail2', 'tail3', 'tail4'):
            D[(z > -0.585) | (np.abs(x) > .06) & (z > -.70), IDX[t]] = 9
        trunk = [IDX[t] for t in ('pelvis', 'spine', 'chest', 'neck')]
        low = (y < 0.46)
        for t in trunk:
            D[low, t] = 9
        W = np.zeros_like(D)
        W[np.arange(n), D.argmin(1)] = 1.0

        M = self.M
        soft = W.copy()
        for it in range(44):
            soft = 0.4 * soft + 0.6 * (M @ soft)
            if it == 15:
                thin = soft.copy()
        # Las patas finas y la cola, con menos difusion que el tronco.
        keep = np.clip((0.42 - y) / 0.08, 0, 1)
        keep = np.maximum(keep, z < -0.62)[:, None]
        W = soft * (1 - keep) + thin * keep
        # La oreja le saca peso a la cabeza de a poco, para que doble en la base.
        for name, o in (('ear_l', 1), ('ear_r', -1)):
            k = np.clip((o * x - .088) / .045, 0, 1)
            k = k * k * (3 - 2 * k) * np.clip((y - 1.045) / .03, 0, 1) * (z > .56) * (z < .78)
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
        child('neck', 'chest', euler(ny[0] - NECK0, ny[1], ny[2]))
        child('head', 'neck', euler(hy[0] + NECK0, hy[1], hy[2]))
        for k, (flap, swing) in enumerate(p.get('ears', ((0, 0), (0, 0)))):
            e = euler(swing, 0, flap if k == 0 else -flap)     # + levanta la oreja
            child('ear_' + 'lr'[k], 'head', e)
        tail = p.get('tail', [(0, 0)] * 4)
        prev = 'pelvis'
        for k, (tp, ty) in enumerate(tail):
            child('tail%d' % (k + 1), prev, euler(tp + TAIL0[k], ty))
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
            joint = at + metadir * LEN['meta_' + s]
        pole = np.array(spec.get('pole', (0, 0, -1) if kind == 'f' else (0, 0, 1)), float)
        pole = turn(pole)

        l1 = LEN[up]
        l2 = LEN[lo]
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
            fit = np.diag([LEN[name] / np.linalg.norm(rest), 1, 1])
            R[name] = frame(direction, hinge) @ fit @ frame(rest, side).T
            O[name] = origin

        put(up, hip, knee - hip, A[lo] - A[up])
        put(lo, knee, joint - knee, A[end] - A[lo])
        if kind == 'f':
            put(end, joint, toe, B[end] - A[end])
        else:
            foot = 'foot_' + s
            put(end, joint, -metadir, A[foot] - A[end])
            put(foot, joint - metadir * LEN['meta_' + s], toe,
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
        lie = np.clip((roll - 8) / 40, 0, 1)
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
