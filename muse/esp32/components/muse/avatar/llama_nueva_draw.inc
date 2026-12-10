/*
 * La llama nueva: el dibujo de Higgsfield (llama_nueva.inc) animado en dos
 * pedazos (cabeza y cuerpo), con los ojos y la boca dibujados aca encima para
 * que parpadee, mire, hable y cambie de cara. Lo incluye muse_pixel.c.
 *
 * Coordenadas en la grilla del dibujo: ojos centrados en (22.5, 29.5) y
 * (40, 29.5), boca bajo la nariz en (31.5, 33), el cuello en la fila 41.
 */

#define NUEVA_NECK 41           /* desde esta fila es cuerpo */
#define NUEVA_LEGS 55           /* desde esta fila, patas (no respiran) */

static uint8_t s_nidx[128];     /* letra del dibujo -> color de la paleta */

/* ---- colores --------------------------------------------------------------- */

static void rgb_to_hsl(uint32_t rgb, float *h, float *s, float *l)
{
    float r = (rgb >> 16 & 0xff) / 255.0f, g = (rgb >> 8 & 0xff) / 255.0f, b = (rgb & 0xff) / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
    *l = (mx + mn) / 2;
    if (mx - mn < 1e-4f) {
        *h = *s = 0;
        return;
    }
    float d = mx - mn;
    *s = *l > 0.5f ? d / (2 - mx - mn) : d / (mx + mn);
    if (mx == r) {
        *h = (g - b) / d + (g < b ? 6 : 0);
    } else if (mx == g) {
        *h = (b - r) / d + 2;
    } else {
        *h = (r - g) / d + 4;
    }
    *h /= 6;
}

static float hue_ch(float p, float q, float t)
{
    t = t < 0 ? t + 1 : t > 1 ? t - 1 : t;
    if (t < 1 / 6.0f) return p + (q - p) * 6 * t;
    if (t < 1 / 2.0f) return q;
    if (t < 2 / 3.0f) return p + (q - p) * (2 / 3.0f - t) * 6;
    return p;
}

static uint32_t hsl_to_rgb(float h, float s, float l)
{
    float r, g, b;
    if (s < 1e-4f) {
        r = g = b = l;
    } else {
        float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
        r = hue_ch(p, q, h + 1 / 3.0f);
        g = hue_ch(p, q, h);
        b = hue_ch(p, q, h - 1 / 3.0f);
    }
    return (uint32_t)(clampf(r, 0, 1) * 255) << 16 | (uint32_t)(clampf(g, 0, 1) * 255) << 8 |
           (uint32_t)(clampf(b, 0, 1) * 255);
}

/* La lana del dibujo es caramelo: con otro pelaje se le cambia el tono y la
 * saturacion, y la luz se corre en la misma proporcion. */
static void nueva_palette(float k)
{
    static const uint32_t REF = 0xee9841;   /* la lana del dibujo ('i') */
    float rh, rs, rl, wh, ws, wl;
    rgb_to_hsl(REF, &rh, &rs, &rl);
    rgb_to_hsl(LLAMA_SKINS[s_skin].wool, &wh, &ws, &wl);
    memset(s_nidx, 0, sizeof s_nidx);
    for (int i = 0; i < NUEVA_NCOLORS; i++) {
        uint32_t c = NUEVA_RGB[i];
        if (NUEVA_TINT[i] && s_skin != 0) {
            float h, s, l;
            rgb_to_hsl(c, &h, &s, &l);
            float nl = l * wl / rl;
            if (l > rl) {   /* las luces: hacia el blanco igual que en el dibujo */
                nl = wl + (l - rl) / (1 - rl) * (1 - wl);
            }
            c = hsl_to_rgb(wh, ws * fminf(1.0f, s / rs), clampf(nl, 0, 0.97f));
        }
        set_color(P_N0 + i, c, k);
        s_nidx[(uint8_t)NUEVA_CHARS[i]] = (uint8_t)(P_N0 + i);
    }
}

/* Como blit(), con las letras del dibujo nuevo. Las mayusculas son relleno
 * escondido: van en la pasada con under, y solo donde no hay nada todavia,
 * para tapar el hueco que deja una pieza al moverse sin tapar nada mas. */
static void blit_n_at(const aff_t *m, float x0, float y0, int w, int h, const char *rows, int stride, bool under)
{
    int bx0, by0, bx1, by1;
    bbox(m, x0, y0, x0 + w, y0 + h, &bx0, &by0, &bx1, &by1);
    aff_t inv = aff_inv(*m);
    for (int y = by0; y <= by1; y++) {
        for (int x = bx0; x <= bx1; x++) {
            float lx, ly;
            aff_apply(&inv, x + 0.5f, y + 0.5f, &lx, &ly);
            int sx = (int)floorf(lx - x0), sy = (int)floorf(ly - y0);
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) {
                continue;
            }
            char ch = rows[sy * stride + sx];
            bool fill = ch >= 'A' && ch <= 'Z';   /* relleno escondido: solo en huecos */
            if (fill != under) {
                continue;
            }
            uint8_t c = s_nidx[(uint8_t)(fill ? ch - 'A' + 'a' : ch) & 0x7f];
            if (c && (!under || !s_grid[y * G + x])) {
                s_grid[y * G + x] = c;
            }
        }
    }
}

static void blit_n(const aff_t *m, float x0, float y0, int w, int h, const char *rows, int stride)
{
    blit_n_at(m, x0, y0, w, h, rows, stride, false);
}

/* Un rectangulo de crema: donde van los ojos y la boca dibujados aca. */
static void cream(const aff_t *m, float x0, float y0, int w, int h)
{
    static char fill[12 * 8];
    if (!fill[0]) {
        memset(fill, 'l', sizeof fill);
    }
    blit_n(m, x0, y0, w, h, fill, 12);
}

/* ---- ojos (7x7) y bocas (7x4) ---------------------------------------------- */

static const char N_EYE_OPEN[] = ".aaaaa."
                                 "ammaaaa"
                                 "ammaaaa"
                                 "aaaaaaa"
                                 "aaaaaea"
                                 "aaeeeaa"
                                 ".aaaaa.";
static const char N_EYE_HALF[] = "......."
                                 "......."
                                 "bbbbbbb"
                                 "aaaaaaa"
                                 "aaaaaea"
                                 "aaeeeaa"
                                 ".aaaaa.";
static const char N_EYE_CLOSED[] = "......."
                                   "......."
                                   "......."
                                   "a.....a"
                                   ".aaaaa."
                                   "......."
                                   ".......";
static const char N_EYE_HAPPY[] = "......."
                                  "..aaa.."
                                  ".a...a."
                                  "a.....a"
                                  "......."
                                  "......."
                                  ".......";
static const char N_EYE_SLEEP[] = "......."
                                  "......."
                                  "......."
                                  "......."
                                  "aaaaaaa"
                                  ".a...a."
                                  ".......";
static const char N_EYE_X[] = "......."
                              ".a...a."
                              "..a.a.."
                              "...a..."
                              "..a.a.."
                              ".a...a."
                              ".......";
static const char N_EYE_HEART[] = "......."
                                  ".gg.gg."
                                  "ggggggg"
                                  "ggggggg"
                                  ".ggggg."
                                  "..ggg.."
                                  "...g...";

static const char *nueva_eye(int kind)
{
    switch (kind) {
    case EYE_HALF: return N_EYE_HALF;
    case EYE_CLOSED: case EYE_WINK: return N_EYE_CLOSED;
    case EYE_HAPPY: return N_EYE_HAPPY;
    case EYE_SLEEP: return N_EYE_SLEEP;
    case EYE_X: return N_EYE_X;
    case EYE_HEART: return N_EYE_HEART;
    default: return N_EYE_OPEN;
    }
}

static const char N_MOUTH_SMILE[] = "......."
                                    ".b...b."
                                    "..bgb.."
                                    ".......";
static const char N_MOUTH_OPEN1[] = "......."
                                    ".bbbbb."
                                    ".bgggb."
                                    "..bbb..";
static const char N_MOUTH_OPEN2[] = ".bbbbb."
                                    "bbbbbbb"
                                    "bbgggbb"
                                    ".bbbbb.";
static const char N_MOUTH_O[] = "..bbb.."
                                ".b...b."
                                ".b...b."
                                "..bbb..";
static const char N_MOUTH_FLAT[] = "......."
                                   "..bbb.."
                                   "......."
                                   ".......";
static const char N_MOUTH_SAD[] = "......."
                                  "..bbb.."
                                  ".b...b."
                                  ".......";
static const char N_MOUTH_CHEW[] = "......."
                                   ".b.b.b."
                                   "..b.b.."
                                   ".......";

/* Accesorios en el dibujo nuevo: mismo pixel art, puesto en su lugar. */
static const char N_ANTEOJOS[] = "bbbbbbbbb.........bbbbbbbbb"
                                 "baamaaaabbbbbbbbbbbaamaaaab"
                                 "baaamaaab.........baaamaaab"
                                 "baaaaaaab.........baaaaaaab"
                                 ".baaaaab...........baaaaab."
                                 "..bbbbb.............bbbbb..";

static const struct {
    uint32_t bit;
    int8_t x, y;
} NUEVA_ACC_AT[] = {
    { ACC_GORRO, 29, 4 },
    { ACC_CORONA, 28, 8 },
    { ACC_MONO, 42, 16 },
    { ACC_FLOR, 16, 16 },
    { ACC_ESTRELLA, 37, 7 },
    { ACC_CORAZON, 15, 16 },
    { ACC_AUREOLA, 26, 8 },
};

#include "llama_nueva_partes.inc"

static void piece(const aff_t *m, int k, bool under)
{
    blit_n_at(m, NP_PARTS[k].x, NP_PARTS[k].y, NP_PARTS[k].w, NP_PARTS[k].h, NP_PARTS[k].rows, NP_PARTS[k].stride, under);
}

static void draw_nueva(void)
{
    const pose_t *p = &f.p;
    memset(s_grid, 0, sizeof s_grid);

    /* Los mismos marcos que la clasica: el cuerpo entero, el pecho que
     * respira, la cabeza sobre el cuello, la cara y la nuca (orejas). */
    aff_t body = aff_mul(aff_move(p->gx, p->gy), aff_scale(32, FEET_Y, 1 - 0.5f * p->squash, 1 + p->squash));
    aff_t chest = aff_mul(body, aff_move(0, p->breath));
    aff_t head = aff_mul(chest, aff_mul(aff_move(p->hx, p->hy), aff_rot(32, NUEVA_NECK, p->tilt * 0.8f)));
    aff_t face = aff_mul(head, aff_move(roundf(p->lookx * 1.4f), roundf(p->looky)));
    aff_t back = aff_mul(head, aff_move(-p->lookx * 0.8f, 0));

    aff_t m[NPK_COUNT];
    m[NPK_COLA] = aff_mul(chest, aff_rot(43, 46, p->tail * 0.35f));
    m[NPK_PATA_I] = aff_mul(body, aff_move(0, -p->legs[0]));
    m[NPK_PATA_M] = aff_mul(body, aff_move(0, -p->legs[2]));
    m[NPK_PATA_D] = aff_mul(body, aff_move(0, -p->legs[1]));
    m[NPK_CUERPO] = chest;
    m[NPK_OREJA_I] = aff_mul(back, aff_rot(19.5f, 20, -p->e1 * 0.8f));
    m[NPK_OREJA_D] = aff_mul(back, aff_rot(45.5f, 20, p->e2 * 0.8f));
    m[NPK_CABEZA] = head;

    /* De atras para adelante: cola, patas, cuerpo, bufanda, orejas, cabeza. */
    for (int k = 0; k < NPK_COUNT; k++) {
        if (k == NPK_OREJA_I && (s_accs & ACC_BUFANDA)) {
            aff_t neck_m = aff_mul(chest, aff_move(p->hx * 0.35f, 0));
            shape_t band = { SH_ELLIPSE, 31.5f, 41.5f, 12.5f, 2.6f, 0, 0, 0,
                             { P_SCARF_L, P_SCARF_L, P_SCARF_L, P_SCARF_C }, true, 0 };
            draw_shape(&neck_m, &band);
            for (int y = 36; y < 48; y++) {
                for (int x = 14; x < 50; x++) {
                    if (s_grid[y * G + x] == P_SCARF_L && ((x + y) / 2) & 1) {
                        s_grid[y * G + x] = P_SCARF_R;
                    }
                }
            }
            blit(&neck_m, 36, 42, 3, 6, SCARF_TAIL, false);
        }
        piece(&m[k], k, false);
    }
    /* Despues, los rellenos escondidos: solo donde una pieza se separo. */
    for (int k = 0; k < NPK_COUNT; k++) {
        piece(&m[k], k, true);
    }

    /* Ojos: se borran los del dibujo y van los propios. */
    cream(&head, 19, 26, 9, 8);
    cream(&head, 36, 26, 9, 8);
    for (int i = 0; i < 2; i++) {
        int kind = i == 0 ? p->eye_l : p->eye;
        float ex = i ? 36.5f : 19.0f, ey = 26.5f;
        if (kind == EYE_OPEN || kind == EYE_WIDE || kind == EYE_HALF) {
            ex += clampf(roundf(p->pupx * 0.5f), -1, 1);
            ey += clampf(roundf(p->pupy * 0.5f), -1, 1);
        }
        blit_n(&face, ex, ey, 7, 7, nueva_eye(kind), 7);
    }
    if (s_mood == 2 && p->eye == EYE_HALF) {
        /* triste: una lagrima que cae despacito del ojo izquierdo */
        static const char TEAR[] = "n" "n";
        int drop = (int)(f.t * 2.5f) % 5;
        blit_n(&face, 20.0f, 32.0f + drop, 1, 2, TEAR, 1);
    }

    /* Boca, bajo la nariz del dibujo. */
    cream(&head, 28, 33, 8, 5);
    const char *mouth = N_MOUTH_SMILE;
    switch (p->mouth) {
    case MOUTH_OPEN: mouth = p->mouth_open > 0.55f ? N_MOUTH_OPEN2 : p->mouth_open > 0.15f ? N_MOUTH_OPEN1 : N_MOUTH_SMILE; break;
    case MOUTH_O: mouth = N_MOUTH_O; break;
    case MOUTH_FLAT: mouth = N_MOUTH_FLAT; break;
    case MOUTH_SAD: mouth = N_MOUTH_SAD; break;
    case MOUTH_CHEW: mouth = N_MOUTH_CHEW; break;
    default: break;
    }
    blit_n(&face, 28.5f, 33, 7, 4, mouth, 7);

    /* Accesorios. */
    for (size_t i = 0; i < sizeof NUEVA_ACC_AT / sizeof NUEVA_ACC_AT[0]; i++) {
        if (!(s_accs & NUEVA_ACC_AT[i].bit)) {
            continue;
        }
        for (int a = 0; a < LLAMA_NACCS; a++) {
            const llama_acc_t *acc = &LLAMA_ACCS[a];
            if (acc->bit == NUEVA_ACC_AT[i].bit && acc->rows) {
                blit(&head, NUEVA_ACC_AT[i].x, NUEVA_ACC_AT[i].y, acc->w, acc->h, acc->rows, false);
            }
        }
    }
    if (s_accs & ACC_ANTEOJOS) {
        blit_n(&face, 18, 26, 27, 6, N_ANTEOJOS, 27);
    }
}
