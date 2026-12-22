"""Poses y gestos de Lola. Ver rig.py para los ejes y el significado de cada campo."""
import numpy as np
from rig import XF, XH, MX

UP = [(0, 0)] * 4


def lerp(a, b, t):
    """Mezcla dos poses campo a campo (los que faltan valen reposo)."""
    out = {}
    zero = {'pelvis': (0, 0, 0), 'spine': (0, 0, 0), 'chest': (0, 0, 0), 'neck': (0, 0, 0),
            'head': (0, 0, 0), 'move': (0, 0, 0), 'tail': UP, 'body': (0, 0, 0)}
    pad = lambda v: np.array(tuple(v) + (0,) * (3 - len(v)), float)
    for k in zero:
        if k in a or k in b:
            va, vb = a.get(k, zero[k]), b.get(k, zero[k])
            if k == 'tail':
                out[k] = [tuple(np.array(x, float) * (1 - t) + np.array(y, float) * t)
                          for x, y in zip(va, vb)]
            else:
                out[k] = tuple(pad(va) * (1 - t) + pad(vb) * t)
    for leg in ('fl', 'fr', 'hl', 'hr'):
        la, lb = full(leg, a.get(leg, {})), full(leg, b.get(leg, {}))
        out[leg] = {f: tuple(np.array(la[f], float) * (1 - t) + np.array(lb[f], float) * t)
                    for f in la}
    out['ground'] = (a if t < .5 else b).get('ground', True)
    out['eyes'] = (a if t < .5 else b).get('eyes', 'open')
    return out


def full(leg, spec):
    s = leg[1]
    if leg[0] == 'f':
        d = {'at': (XF[s], .13, .345), 'toe': (0, -.09, .105), 'pole': (0, 0, -1)}
    else:
        d = {'at': (XH[s], .09, -.80), 'toe': (0, -.05, .08), 'pole': (0, 0, 1),
             'meta': (0, 1, 0)}
    d.update(spec)
    return d


def tail(wag=0.0, lift=0.0):
    return [(lift, wag * .5), (lift * .5, wag * .7), (0, wag * .6), (0, wag * .4)]


PARADA = {'neck': (0, 0, 0), 'tail': tail()}


def parada(wag=0.0):
    return {'tail': tail(wag)}


def camina(t):
    """Trote: patas en diagonal. t en 0..1."""
    p = {'tail': tail(8 * np.sin(2 * np.pi * t)), 'neck': (6, 0, 0),
         'move': (0, .015 * np.cos(4 * np.pi * t), 0), 'ground': False}
    for leg, ph in (('fl', 0), ('hr', 0), ('fr', .5), ('hl', .5)):
        a = 2 * np.pi * (t + ph)
        dz, lift = .15 * np.cos(a), max(0.0, -np.sin(a)) * .11
        d = full(leg, {})
        x, y, z = d['at']
        at = (x, y + lift, z + dz)
        if leg[0] == 'f':
            p[leg] = {'at': at, 'toe': (0, -.09 - lift, .105 - lift * .9)}
        else:
            p[leg] = {'at': at, 'meta': (0, 1, -.35 * np.cos(a) * -1 - lift * 2),
                      'toe': (0, -.05 - lift * .7, .08)}
    return p


def sentada(wag=0.0, nod=0.0, tilt=0.0):
    p = {'pelvis': (-46, 0, 0), 'spine': (4, 0, 0), 'chest': (2, 0, 0),
         'move': (0, -.70, .16), 'neck': (22, 0, 0), 'head': (16 + nod, 0, tilt),
         'tail': [(75, wag), (12, wag * .6), (-10, wag * .4), (-10, 0)]}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        p['f' + s] = {'at': (XF[s], .13, .16)}
        p['h' + s] = {'at': (XH[s] + o * .07, .065, -.12), 'meta': (0, .10, -1),
                      'toe': (o * .01, -.02, .1), 'pole': (o * .35, .8, 1)}
    return p


def comiendo(t=0.0):
    return {'pelvis': (5, 0, 0), 'spine': (4, 0, 0), 'chest': (14, 0, 0),
            'neck': (84 + 4 * t, 0, 0), 'head': (-22 - 8 * t, 0, 0), 'move': (0, -.03, 0),
            'tail': tail(10 * t, -6),
            'fl': {'at': (XF['l'] + .02, .13, .40)}, 'fr': {'at': (XF['r'] - .02, .13, .32)}}


def durmiendo(breath=0.0):
    """De costado al sol, como en la foto del patio."""
    p = {'spine': (4, 0, 0), 'chest': (3 + breath, 0, 0), 'neck': (34, 0, 0),
         'head': (12, 0, 0), 'body': (0, 0, 84), 'eyes': 'closed',
         'tail': [(10, 0), (0, 0), (0, 0), (0, 0)]}
    for s, o in (('l', 0.0), ('r', .10)):
        p['f' + s] = {'at': (XF[s], .28, .62 - o), 'toe': (0, -.12, .06)}
        p['h' + s] = {'at': (XH[s], .20, -.52 - o), 'meta': (0, 1, -.35),
                      'toe': (0, -.09, .03)}
    return p


def estirada(shake=0.0):
    """El "perro mirando hacia abajo": pecho al piso y cola arriba."""
    p = {'pelvis': (30, 0, 0), 'spine': (4, 0, 0), 'chest': (-4, 0, 0),
         'move': (0, .015 + shake, -.05), 'neck': (-14, 0, 0), 'head': (-14, 0, 0),
         'tail': [(-20, shake * 300), (-6, 0), (0, 0), (0, 0)]}
    for s in 'lr':
        p['f' + s] = {'at': (XF[s], .075, .86), 'toe': (0, -.02, .13), 'pole': (0, -.6, -1)}
        p['h' + s] = {'at': (XH[s], .09, -.82), 'meta': (0, 1, .02)}
    return p


def panza(kick=0.0):
    """Patas arriba mostrando la pancita."""
    p = {'spine': (3, 0, 0), 'chest': (0, 0, 0), 'neck': (-4, 0, 0),
         'head': (4, 0, 0), 'body': (0, 0, 180),
         'tail': [(12, 14), (0, 10), (0, 6), (0, 0)]}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        k = kick if s == 'l' else 0
        p['f' + s] = {'at': (XF[s] + o * .05, .30, .50), 'toe': (0, -.03, .13)}
        p['h' + s] = {'at': (XH[s] + o * .22, .42 + .06 * k, -.62 + .10 * k),
                      'meta': (o * -.15, .75, -.7), 'toe': (0, -.09, .05),
                      'pole': (o * .8, 0, 1)}
    return p


def vidrio(t=0.0):
    """Parada en dos patas con las de adelante apoyadas en la pantalla."""
    p = {'pelvis': (-68, 0, 0), 'spine': (2, 0, 0), 'chest': (0, 0, 0),
         'move': (0, -.13, .0), 'neck': (52, 0, 0), 'head': (20, 0, 8 * t),
         'tail': [(50, 14 * t), (0, 8 * t), (0, 0), (0, 0)]}
    for s in 'lr':
        o = 1 if s == 'l' else -1
        p['f' + s] = {'at': (MX + o * .25, 1.40 + .05 * t * o, .66), 'toe': (0, .135, .03),
                      'pole': (o * .6, -1, 0)}
        p['h' + s] = {'at': (XH[s] + o * .04, .09, -.60)}
    return p
