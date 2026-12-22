"""Poses y movimientos de Lola. Ver rig.py para los ejes.

Cada movimiento es una funcion de la fase `u` (0..1, una vuelta del bucle) y
solo usa armonicos enteros de `u`, asi el bucle cierra sin salto. Las
transiciones pasan por posturas intermedias reales (se echa, rueda) y despues
se suavizan con retraso en cabeza, cola y orejas: lo blando llega tarde.
"""
import numpy as np
from rig import XF, XH, MX

TAU = 2 * np.pi
S = lambda u, k=1, ph=0.0: np.sin(TAU * (k * u + ph))          # onda
P = lambda u, k=1, ph=0.0: max(0.0, S(u, k, ph)) ** 2          # pulso: afloja y tira
LEGS = ('fl', 'fr', 'hl', 'hr')


def full(leg, spec):
    s = leg[1]
    if leg[0] == 'f':
        d = {'at': (XF[s], .13, .345), 'toe': (0, -.09, .105), 'pole': (0, 0, -1),
             'meta': (0, 1, 0), 'rel': 0.0}
    else:
        d = {'at': (XH[s], .09, -.80), 'toe': (0, -.05, .08), 'pole': (0, 0, 1),
             'meta': (0, 1, 0), 'rel': 0.0}
    d.update(spec)
    return d


# ------------------------------------------------ pose <-> vector de numeros

TRUNK = ('pelvis', 'spine', 'chest', 'neck', 'head', 'move', 'body')


def vec(p):
    v = []
    for k in TRUNK:
        t = tuple(p.get(k, ()))
        v += t + (0,) * (3 - len(t))
    v += list(np.ravel(p.get('tail', [(0, 0)] * 4)))
    v += list(np.ravel(p.get('ears', [(0, 0)] * 2)))
    for leg in LEGS:
        d = full(leg, p.get(leg, {}))
        v += list(d['at']) + list(d['toe']) + list(d['pole']) + list(d['meta']) + [d['rel']]
    v.append(1.0 if p.get('eyes') == 'closed' else 0.0)
    return np.array(v, float)


def unvec(v):
    p, i = {}, 0
    for k in TRUNK:
        p[k] = tuple(v[i:i + 3]); i += 3
    p['tail'] = [tuple(v[i + 2 * j:i + 2 * j + 2]) for j in range(4)]; i += 8
    p['ears'] = [tuple(v[i + 2 * j:i + 2 * j + 2]) for j in range(2)]; i += 4
    for leg in LEGS:
        a = v[i:i + 13]; i += 13
        p[leg] = {'at': tuple(a[:3]), 'toe': tuple(a[3:6]), 'pole': tuple(a[6:9]),
                  'meta': tuple(a[9:12]), 'rel': a[12]}
    p['eyes'] = 'closed' if v[i] > .5 else 'open'
    return p


NV = len(vec({}))
SOFT = np.zeros(NV)                       # cuadros de retraso por canal
SOFT[9:12] = 0.8                          # cuello
SOFT[12:15] = 1.6                         # cabeza
SOFT[21:29] = np.repeat([1.0, 1.8, 2.6, 3.4], 2)   # cola, cada vez mas floja
SOFT[29:33] = 2.4                         # orejas


def transition(keys, end):
    """keys: [(pose, cuadros)] desde la primera; `end` son los cuadros del
    bucle que sigue, para que el retraso no deje un salto al empalmar."""
    K = [vec(p) for p, _ in keys]
    path = [K[0]] * 6
    for a, b, (_, n) in zip(K, K[1:], keys[1:]):
        for i in range(1, n + 1):
            t = i / n
            path.append(a + (b - a) * (t * t * (3 - 2 * t)))
    n = len(path) - 6
    path += [vec(e) for e in end[1:9]]
    A = np.array(path)
    ker = np.exp(-.5 * (np.arange(-3, 4) / 1.15) ** 2); ker /= ker.sum()
    pad = np.pad(A, ((3, 3), (0, 0)), mode='edge')
    G = np.array([ker @ pad[i:i + 7] for i in range(len(A))])
    G[:, -1] = A[:, -1]
    t = np.arange(len(A), dtype=float)
    # el retraso se apaga llegando al final, para caer justo en el bucle
    fade = np.clip((n + 5 - t) / 5, 0, 1)
    out = G.copy()
    for c in np.flatnonzero(SOFT):
        out[:, c] = np.interp(t - SOFT[c] * fade, t, G[:, c])
    blend = np.clip((t - (n + 1)) / 4, 0, 1)[:, None]          # vuelve a lo exacto
    out = out * (1 - blend) + A * blend
    return [unvec(v) for v in out[6:6 + n]]


# --------------------------------------------------------------- movimientos

def wag(u, k, amp, lift=0.0):
    """La onda viaja de la base a la punta."""
    return [(lift, amp * .55 * S(u, k)), (lift * .5, amp * .7 * S(u, k, -.10)),
            (0, amp * .7 * S(u, k, -.20)), (0, amp * .6 * S(u, k, -.30))]


def ears(a, b, sa=0.0, sb=None):
    return [(a, sa), (b, sa if sb is None else sb)]


def parada(u=0.0):
    """Respira, cambia el peso y mira alrededor."""
    look = 13 * S(u) + 5 * S(u, 2, .1)
    return {'move': (.012 * S(u), -.006 + .006 * S(u, 2), 0),
            'pelvis': (0, 2.2 * S(u, 4), 1.5 * S(u)), 'spine': (0, -1.5 * S(u, 4), 0),
            'chest': (1.0 * S(u, 2), 0, -1.2 * S(u)),
            'neck': (2 * S(u, 2), look * .4, 0), 'head': (3 * S(u, 1, .3), look, 5 * S(u, 1, .2)),
            'tail': wag(u, 4, 26), 'ears': ears(5 * S(u, 2), 16 * P(u, 1, .4)),
            'eyes': 'closed' if .60 < u < .66 else 'open'}


def camina(u):
    """Trote: patas en diagonal, la cadera se hamaca y la cabeza acompana."""
    p = {'tail': wag(u, 1, 16, -6), 'move': (.012 * S(u), -.02 + .022 * S(u, 2, .2), 0),
         'pelvis': (1.5 * S(u, 2), 4 * S(u), 3 * S(u, 1, .25)),
         'spine': (-1 * S(u, 2), -4 * S(u), -2 * S(u, 1, .25)),
         'chest': (-1.5 * S(u, 2, .1), -3 * S(u), -2 * S(u, 1, .25)),
         'neck': (8 + 4 * S(u, 2, .3), 2 * S(u), 0), 'head': (-4 - 5 * S(u, 2, .42), 0, 2 * S(u)),
         'ears': ears(10 * S(u, 2, .55), 10 * S(u, 2, .6), 6 * S(u, 2, .5))}
    for leg, ph in (('fl', 0), ('hr', .04), ('fr', .5), ('hl', .54)):
        a = TAU * (u + ph)
        dz, lift = .16 * np.cos(a), max(0.0, -np.sin(a)) ** .8 * .13
        x, y, z = full(leg, {})['at']
        at = (x * .92, y + lift, z + dz)
        if leg[0] == 'f':
            p[leg] = {'at': at, 'toe': (0, -.09 - lift, .105 - lift * .9)}
        else:
            p[leg] = {'at': at, 'meta': (0, 1, .32 * np.cos(a) - lift * 2.4),
                      'toe': (0, -.05 - lift * .7, .08)}
    return p


def sentada(u=0.0):
    """Barre el piso con la cola, ladea la cabeza y amaga con la patita."""
    tilt = 17 * np.tanh(2.2 * S(u)) / np.tanh(2.2)
    ask = P(u, 1, .5)
    p = {'pelvis': (-46, 3 * S(u, 4), 2 * S(u)), 'spine': (4, 0, 0), 'chest': (2 + 1.2 * S(u, 4), 0, 0),
         'move': (.01 * S(u), -.70, .16), 'neck': (22 + 2 * S(u, 2), 5 * S(u), tilt * .3),
         'head': (16 - 3 * S(u, 2), 0, tilt),
         'tail': [(75, 30 * S(u, 4)), (12, 24 * S(u, 4, -.1)), (-10, 18 * S(u, 4, -.2)), (-10, 10 * S(u, 4, -.3))],
         'ears': ears(8 + tilt, 8 - tilt), 'eyes': 'closed' if .44 < u < .50 else 'open'}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        k = ask if s == 'l' else 0
        p['f' + s] = {'at': (XF[s] * .95, .13 + .22 * k, .16 + .16 * k), 'toe': (0, -.09 - .05 * k, .105 - .06 * k)}
        p['h' + s] = {'at': (XH[s] + o * .07, .065, -.12), 'meta': (0, .10, -1),
                      'toe': (o * .01, -.02, .1), 'pole': (o * .35, .8, 1)}
    return p


def comiendo(u=0.0):
    """Mastica rapido, hociquea el plato de lado a lado y mueve la cola."""
    return {'pelvis': (5, 3 * S(u, 4), 0), 'spine': (4, 0, 0), 'chest': (14 + 1.5 * S(u, 2), 0, 0),
            'neck': (84 + 5 * S(u, 2) + 3 * S(u, 6), 6 * S(u), 0),
            'head': (-24 - 7 * S(u, 6, .2) - 5 * S(u, 2), 7 * S(u, 1, .1), 6 * S(u, 2, .3)),
            'move': (.01 * S(u), -.03 + .008 * S(u, 2), .012 * S(u, 2)),
            'tail': wag(u, 4, 34, -8), 'ears': ears(-6 + 12 * S(u, 6), -6 + 12 * S(u, 6, .1), -10),
            'fl': {'at': (XF['l'] + .02, .13, .40)}, 'fr': {'at': (XF['r'] - .02, .13, .30)}}


def echada():
    """Panza abajo, como una esfinge: escala obligada para acostarse."""
    p = {'pelvis': (-6, 0, 0), 'chest': (0, 0, 0), 'move': (0, -.75, 0), 'neck': (14, 0, 0),
         'head': (0, 0, 0), 'tail': [(48, 0), (20, 0), (0, 0), (0, 0)], 'ears': ears(8, 8)}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        p['f' + s] = {'at': (XF[s] + o * .02, .06, .78), 'toe': (0, -.03, .13), 'pole': (o * .2, -.4, -1)}
        p['h' + s] = {'at': (XH[s] + o * .08, .06, -.28), 'meta': (0, .10, -1),
                      'toe': (0, -.02, .1), 'pole': (o * .5, .8, 1)}
    return p


def costado(roll=88):
    """Tirada de lado con las patas sueltas."""
    p = {'spine': (5, 0, 0), 'chest': (5, 0, 0), 'neck': (30, 11, 6), 'head': (6, 8, 4),
         'body': (-5, 0, roll), 'tail': [(20, 0), (6, 0), (0, 0), (0, 0)], 'ears': ears(10, -10)}
    for s, d in (('l', 0.0), ('r', .12)):
        p['f' + s] = {'at': (XF[s], .30, .62 - d), 'toe': (0, -.13, .05), 'rel': 1}
        p['h' + s] = {'at': (XH[s], .26, -.50 - d), 'meta': (0, 1, -.45), 'toe': (0, -.09, .03), 'rel': 1}
    return p


def durmiendo(u=0.0):
    """Respira hondo; en suenos corre un poquito y sacude una oreja."""
    p = costado()
    br = S(u)
    dream = P(u, 1, .45) * S(u, 9)
    p.update({'spine': (5 + 3 * br, 0, 1.5 * br), 'chest': (5 - 3 * br, 0, 2.5 * br),
              'neck': (30 + 3 * br, 11, 6), 'head': (6 - 2 * br, 8, 4 + br), 'eyes': 'closed',
              'tail': [(20, 0), (6, 5 * P(u, 1, .3)), (0, 12 * P(u, 1, .3)), (0, 16 * P(u, 1, .27))],
              'ears': ears(10 + 26 * P(u, 1, .1) * S(u, 6), -10)})
    for leg, a in (('fl', 1), ('fr', -.8), ('hl', -.8), ('hr', .9)):
        x, y, z = p[leg]['at']
        p[leg] = dict(p[leg], at=(x, y + .02 * a * dream, z + .055 * a * dream + .008 * br))
    return p


def estirada(u=0.0):
    """Yoga: se hunde despacio, tiembla en el punto maximo y menea la cola."""
    deep = .5 - .5 * np.cos(TAU * u)                 # 0 -> 1 -> 0
    tr = deep ** 4 * S(u, 12)
    p = {'pelvis': (26 + 8 * deep + .8 * tr, 5 * S(u, 2), 0), 'spine': (3 + 3 * deep, -3 * S(u, 2), 0),
         'chest': (-2 - 5 * deep, -2 * S(u, 2), 0),
         'move': (.012 * S(u, 2), .03 - .02 * deep + .004 * tr, -.01 - .09 * deep),
         'neck': (-4 - 14 * deep, 0, 0), 'head': (-4 - 16 * deep, 0, 5 * S(u)),
         'tail': wag(u, 3, 30, -14 - 14 * deep), 'ears': ears(-4 - 10 * deep, -4 - 10 * deep, -8 * deep)}
    for s in 'lr':
        o = .02 if s == 'l' else -.02
        p['f' + s] = {'at': (XF[s] * 1.05, .075, .82 + o), 'toe': (0, -.02 + .05 * deep, .13), 'pole': (0, -.6, -1)}
        p['h' + s] = {'at': (XH[s], .09, -.82 - o), 'meta': (0, 1, .02)}
    return p


def panza(u=0.0):
    """Patas arriba, floja, retorciendose: el cuerpo serpentea sobre el lomo.

    La cadera y el pecho giran en contra, las patas cuelgan del cuerpo cada una
    a su ritmo y una de atras patalea cuando le encuentran las cosquillas.
    """
    w, w2 = S(u, 2), S(u, 2, .25)
    kick = P(u, 1, .75) * S(u, 8)
    p = {'pelvis': (-10, 13 * w, 12 * w2), 'spine': (4, -11 * w, -9 * w2), 'chest': (8, -13 * w, -10 * w2),
         'neck': (52 + 5 * S(u, 2, .4), -16 * w, 6 * w2),
         'head': (4 + 6 * S(u, 2, .5), -20 + -13 * S(u, 2, -.1), 24 + 12 * S(u, 2, -.12)),
         'body': (-8, 0, 196 + 14 * S(u, 2, .05)),
         'tail': [(34, 24 * S(u, 4)), (6, 24 * S(u, 4, -.1)), (0, 20 * S(u, 4, -.2)), (0, 16 * S(u, 4, -.3))],
         'ears': ears(48 + 9 * S(u, 2, .3), 40 - 9 * S(u, 2, .35))}
    # adelante: una estirada para arriba, la otra doblada con la mano floja
    p['fl'] = {'at': (XF['l'] + .05 + .04 * w, .26 + .05 * S(u, 2, .15), .50 + .07 * S(u, 2, .3)),
               'toe': (0, -.10 + .05 * S(u, 2, .4), -.09), 'rel': 1}
    p['fr'] = {'at': (XF['r'] - .04 + .04 * w, .42 + .07 * S(u, 2, .6), .58 + .06 * S(u, 2, .7)),
               'toe': (0, .03 + .06 * S(u, 2, .8), -.13), 'rel': 1}
    # atras: abiertas como un libro
    p['hl'] = {'at': (XH['l'] + .27 + .03 * w2, .46 + .03 * w + .05 * kick, -.62 + .10 * kick),
               'meta': (-.2, .72, -.7 + .5 * kick), 'toe': (0, -.09, .04), 'pole': (.95, 0, .8), 'rel': 1}
    p['hr'] = {'at': (XH['r'] - .24 + .03 * w2, .37 + .05 * S(u, 2, .55), -.74 + .05 * S(u, 2, .5)),
               'meta': (.2, .85, -.5), 'toe': (0, -.09, .04), 'pole': (-.95, 0, .8), 'rel': 1}
    return p


def vidrio(u=0.0):
    """Contra la pantalla: rebota, golpea con una pata y otra, ladea la cabeza."""
    tilt = 15 * np.tanh(2 * S(u)) / np.tanh(2)
    b = S(u, 4)
    p = {'pelvis': (-68 + 1.5 * b, 0, 5 * S(u, 4, .1)), 'spine': (2, 3 * S(u), -2 * S(u, 4, .1)),
         'chest': (-1.5 * b, 4 * S(u), 0),
         'move': (.03 * S(u), -.14 + .018 * b, .01 * b), 'neck': (52 - 3 * b, 6 * S(u), tilt * .2),
         'head': (20 + 4 * S(u, 2), 0, tilt),
         'tail': [(50, 34 * S(u, 4)), (0, 26 * S(u, 4, -.1)), (0, 20 * S(u, 4, -.2)), (0, 10 * S(u, 4, -.3))],
         'ears': ears(8 + 12 * S(u, 4, -.2) + tilt * .6, 8 + 12 * S(u, 4, -.2) - tilt * .6)}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        tap = P(u, 2, 0 if s == 'l' else .5)
        p['f' + s] = {'at': (MX + o * (.25 - .04 * tap), 1.36 + .15 * tap, .66 - .07 * np.sin(np.pi * tap)),
                      'toe': (0, .135, .03 - .05 * np.sin(np.pi * tap)), 'pole': (o * .6, -1, 0)}
        p['h' + s] = {'at': (XH[s] + o * .04, .09, -.60)}
    return p


REST = parada(0.0)
# Como llega desde parada a cada accion: [(postura intermedia, cuadros)]
ENTRY = {
    'pasear':   (camina, [], 8),
    'sentarse': (sentada, [], 11),
    'comer':    (comiendo, [], 10),
    'yoga':     (estirada, [], 11),
    'vidrio':   (vidrio, [({'pelvis': (6, 0, 0), 'move': (0, -.14, -.06), 'neck': (10, 0, 0),
                            'head': (-14, 0, 0), 'ears': ears(-12, -12)}, 6)], 9),
    'panza':    (panza, [(echada(), 9), (echada(), 2), (costado(84), 7)], 9),
    'dormir':   (durmiendo, [(echada(), 10), (echada(), 2)], 10),
}


def clip(name, loop):
    """(entrada, bucle) como listas de poses."""
    if name == 'parada':
        return [], [parada(i / loop) for i in range(loop)]
    fn, mid, last = ENTRY[name]
    L = [fn(i / loop) for i in range(loop)]
    first = dict(L[0], eyes='open') if name == 'dormir' else L[0]
    return transition([(REST, 0)] + mid + [(first, last)], L), L
