"""Escribe la tabla de accesorios de llama_looks.inc con los dibujos de out.json."""
import json, math, re, sys
from spec import SPEC

INC = sys.argv[1]
d = json.load(open('out.json'))
pal, rows = d['pal'], {(k if k == 'N4' else int(k)): v for k, v in d['rows'].items()}
over = json.load(open('manual.json')) if __import__('os').path.exists('manual.json') else {}
for k, v in over.items():
    rows[k if k == 'N4' else int(k)] = v
PLACEHOLDER = '--placeholder' in sys.argv
for i, s in enumerate(SPEC):
    if i not in rows and s[2] != 'CODIGO' and PLACEHOLDER:
        rows[i] = ['kkk', 'kyk', 'kkk']

NIVEL = {'ESTRELLA': 2, 'CORAZON': 4, 'AUREOLA': 6}
# Centro de cada lugar: (clasica), (nueva). Los de CIMA apoyan abajo en y.
SLOT = {
    'OREJA_I': ((20.0, 10.5), (18.5, 18.5)),
    'OREJA_D': ((43.5, 10.0), (45.5, 18.0)),
    'ESTRELLA': ((38.5, 7.5), (40.5, 10.5)),
    'AUREOLA': ((32.5, 2.5), (32.5, 9.5)),
    'CUELLO': ((32.0, 42.5), (31.5, 46.0)),
}
COLOR_NAMES = dict(k='contorno', w='blanco', y='amarillo', o='dorado oscuro', r='rojo rubi', b='azul', p='rosa',
                   P='rosa claro', q='rosa oscuro', g='verde', t='turquesa', c='violeta', d='cristal oscuro',
                   s='brillo', L='lana de la bufanda, clara', R='lana de la bufanda, roja', C='bufanda, sombra')

CIMA_Y = int(__import__("os").environ.get("CIMA_Y", 10))

def place(slot, w, h):
    if slot == 'CIMA':
        x = math.floor(32.5 - w / 2)
        return (x, CIMA_Y - h), (x, CIMA_Y + 5 - h)
    if slot == 'CARA':
        return (21, 18), (21, 18)
    (cx, cy), (nx, ny) = SLOT[slot]
    return (math.floor(cx - w / 2), math.floor(cy - h / 2)), (math.floor(nx - w / 2), math.floor(ny - h / 2))

out = []
out.append('/* ---- colores de los accesorios -------------------------------------------\n'
           ' * Cada letra de los dibujos es un color de esta tabla; \'.\' es transparente.\n'
           ' * Las mayusculas que no estan aca (E, W, M, T, O, B, H) son de la cara.\n'
           ' * Las primeras 17 son las de siempre; las demas salieron de los dibujos de\n'
           ' * Higgsfield (muse/tools/accesorios/). */\n')
out.append('static const char LLAMA_ACC_CHARS[] = "%s";\n' % ''.join(c for c, _ in pal))
out.append('static const uint32_t LLAMA_ACC_RGB[] = {\n')
for c, h in pal:
    out.append('    0x%s, /* %s%s */\n' % (h, c, ' ' + COLOR_NAMES[c] if c in COLOR_NAMES else ''))
out.append('};\n#define LLAMA_NACC_COLORS ((int)(sizeof LLAMA_ACC_RGB / sizeof LLAMA_ACC_RGB[0]))\n\n')
out.append('''/* ---- accesorios ----------------------------------------------------------
 * Dibujos de w x h celdas con la esquina de arriba a la izquierda en (x, y)
 * para la llama clasica y en (nx, ny) para la nueva, en coordenadas de la
 * cabeza (frame CABEZA), de la cara, que ademas se corre cuando la llama mira
 * a un costado (frame CARA), o del cuello, debajo de la cabeza (frame CUELLO).
 * La bufanda (rows == NULL) se dibuja por codigo alrededor del cuello.
 * Son hasta 64: cada uno es un bit de una mascara de 64 bits (se guarda en NVS). */
''')
for i, s in enumerate(SPEC):
    out.append('#define ACC_%s (1ull << %d)\n' % (s[1], i))
out.append('''enum { FRAME_CABEZA, FRAME_CARA, FRAME_CUELLO };

typedef struct {
    const char *name;
    uint64_t bit;
    uint8_t frame;
    int8_t x, y;        /* llama clasica */
    int8_t nx, ny;      /* llama nueva */
    uint8_t w, h;
    const char *rows;
    uint8_t nivel;      /* premio de la mascota: se gana en ese nivel (0: siempre esta) */
} llama_acc_t;

static const llama_acc_t LLAMA_ACCS[] = {
''')
slotname = dict(CIMA='arriba de la cabeza', OREJA_I='en la oreja izquierda', OREJA_D='en la oreja derecha',
                CUELLO='en el cuello', CARA='sobre los ojos', ESTRELLA='hebilla arriba a la derecha',
                AUREOLA='flota arriba de la cabeza', CODIGO='dibujada por codigo')
for i, (name, cid, slot, w, h, desc) in enumerate(SPEC):
    if slot == 'CODIGO':
        out.append('    /* %s: %s. */\n    { "%s", ACC_%s, FRAME_CABEZA, 0, 0, 0, 0, 0, 0, NULL, 0 },\n' % (name.capitalize(), slotname[slot], name, cid))
        continue
    r = rows[i]
    w, h = len(r[0]), len(r)
    (x, y), (nx, ny) = place(slot, w, h)
    fr = 'FRAME_CARA' if slot == 'CARA' else 'FRAME_CUELLO' if slot == 'CUELLO' else 'FRAME_CABEZA'
    out.append('    /* %s, %s. */\n' % (name.capitalize(), slotname[slot]))
    out.append('    { "%s", ACC_%s, %s, %d, %d, %d, %d, %d, %d,\n' % (name, cid, fr, x, y, nx, ny, w, h))
    out.append(''.join('      "%s"\n' % row for row in r).rstrip('\n') + ', %d },\n' % NIVEL.get(cid, 0))
out.append('};\n#define LLAMA_NACCS ((int)(sizeof LLAMA_ACCS / sizeof LLAMA_ACCS[0]))\n\n')
# anteojos de la llama nueva: mas anchos
an = rows['N4']
out.append('/* Los anteojos en la llama nueva: los ojos estan mas separados. */\n')
out.append('#define LLAMA_ANTEOJOS_N_X 18\n#define LLAMA_ANTEOJOS_N_Y 26\n')
out.append('#define LLAMA_ANTEOJOS_N_W %d\n#define LLAMA_ANTEOJOS_N_H %d\n' % (len(an[0]), len(an)))
out.append('static const char LLAMA_ANTEOJOS_N[] =\n' + ''.join('    "%s"\n' % row for row in an).rstrip('\n') + ';\n\n')

src = open(INC, encoding='utf-8').read()
a = src.index('/* ---- colores de los accesorios')
b = src.index('/* Lo que se gana en cada nivel')
src = src[:a] + ''.join(out) + src[b:]
src = src.replace('    uint32_t accs;\n} llama_look_t;', '    uint64_t accs;\n} llama_look_t;')
open(INC, 'w', encoding='utf-8').write(src)
print('ok', len(SPEC))
