/*
 * Llama: el avatar propio de este gadget, en lugar del personaje por defecto
 * del SDK (que es de Meta y no esta cubierto por la licencia Apache).
 *
 * Pixel art dibujado por codigo en una grilla de 64x64, como el avatar del
 * SDK: la llama esta hecha de partes (cuerpo, patas, cola, cuello, cabeza,
 * orejas, hocico, copete, ojos y boca) y cada una se mueve, gira o cambia de
 * forma por su cuenta. Asi puede mirar a los costados, inclinar la cabeza,
 * parar y bajar las orejas, saltar aplastandose y estirandose, masticar,
 * guinar, poner ojos felices, en X o de corazon, y dormirse.
 *
 * Gestos por estado:
 *   reposo: respira, parpadea y cada tanto mira alrededor, sacude una oreja,
 *           inclina la cabeza, mastica, mueve la cola o da un saltito;
 *   escuchando: orejas paradas, ojos grandes, asiente con tu voz;
 *   pensando: mira para arriba y balancea la cabeza;
 *   hablando: mueve la boca con la voz y la cabeza con las silabas;
 *   error: ojos en X y niega con la cabeza;
 *   apagada: duerme, cabeza gacha y orejas caidas;
 *   al tocarla: salta con ojos felices y corazones.
 *
 * Pelajes y accesorios intercambiables (llama_looks.inc): se eligen en la
 * rueda de personalizacion o por voz y quedan guardados. En el simulador
 * tambien con LLAMA_LOOK=n, o LLAMA_SKIN=n y LLAMA_ACC=mascara.
 *
 * Tres estilos de pantalla, con LLAMA_STYLE (en el simulador tambien con la
 * variable de entorno LLAMA_STYLE):
 *   0 bloques: cada celda es un cuadrado lleno;
 *   1 particulas: cada celda es un punto separado, que titila;
 *   2 pixeles (por defecto): cuadrados con el borde marcado, como una grilla.
 *
 * Interfaz: muse_pixel.h, incluida muse_pixel_cell_rgb565 (opcional), con la
 * que la interfaz redibuja solo las celdas que cambiaron.
 */
#include "muse_pixel.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
#include "muse_state.h"
#include "llama_looks.inc"
#include "llama_nueva.inc"

#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

#ifndef LLAMA_STYLE
#define LLAMA_STYLE 2
#endif

enum { STYLE_BLOCKS = 0, STYLE_PARTICLES = 1, STYLE_PIXELS = 2 };

#define G 64            /* la grilla: MUSE_PX_W x MUSE_PX_H */
#define TAU 6.2831853f
#define PI 3.14159265f
#define FEET_Y 61.5f    /* donde apoyan las patas */
#define HEAD_DROP 3     /* la cabeza, mas abajo que en llama_looks.inc: lugar para las orejas */

/* ---- paleta --------------------------------------------------------------- */

enum {
    P_BG = 0,
    P_OUT,                       /* contorno */
    P_W0, P_W1, P_W2, P_W3,      /* lana: brillo, luz, medio, sombra */
    P_C0, P_C1, P_C2,            /* cara crema */
    P_PINK,                      /* dentro de las orejas */
    P_BLUSH,
    P_EYE,
    P_WHITE,
    P_MOUTH,
    P_TONGUE,
    P_HOOF,
    P_X0,                        /* colores de los accesorios (LLAMA_ACC_RGB) */
    P_ACC0 = P_X0 + LLAMA_NACC_COLORS, /* acento del estado, de claro ... */
    P_ACC1,
    P_ACC2,
    P_ACC3,                      /* ... a oscuro */
    P_N0,                        /* la llama nueva (llama_nueva.inc) */
    P_COUNT = P_N0 + NUEVA_NCOLORS,
};

/* Los colores de la bufanda en la tabla de accesorios. */
#define P_SCARF_L (P_X0 + 14)
#define P_SCARF_R (P_X0 + 15)
#define P_SCARF_C (P_X0 + 16)

static uint16_t s_pal[P_COUNT];
static uint16_t s_dim[P_COUNT];
static uint32_t s_bg = 0x000000;
static uint32_t s_pal_gen;
static uint8_t s_char_idx[128]; /* letra de un dibujo -> color de la paleta */

static const uint32_t ACCENT[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT] = 0xfff4dc,
    [MUSE_MODE_IDLE] = 0xf0be41,      /* mostaza */
    [MUSE_MODE_LISTENING] = 0x3fc6b0, /* turquesa */
    [MUSE_MODE_THINKING] = 0xe0609a,  /* rosa */
    [MUSE_MODE_SPEAKING] = 0xff8a4c,  /* naranja */
    [MUSE_MODE_ERROR] = 0xe04646,
    [MUSE_MODE_OFF] = 0x8d88d6,
};

/* ---- estado --------------------------------------------------------------- */

static int s_size = 192;
static int s_style = LLAMA_STYLE;

static int s_look = 0;
static int s_model = 1;         /* 0: la llama clasica, 1: la nueva (dibujo de Higgsfield), la de fabrica */
/* El animo (llama_animo.c): 0 contenta, 1 con hambre, 2 triste. */
static volatile int s_mood;
static int s_skin = 0;
static uint64_t s_accs = 0;   /* ACC_*: hasta 64 accesorios */
static uint64_t s_show;       /* los de s_accs que ya se ganaron: los que se dibujan */
static int pet_level(void);

/* Todos los accesorios de un lugar (cabeza, cuello...). */
static uint64_t lugar_mask(int lugar)
{
    uint64_t m = 0;
    for (int i = 0; i < LLAMA_NACCS; i++) {
        if (LLAMA_ACCS[i].lugar == lugar) {
            m |= LLAMA_ACCS[i].bit;
        }
    }
    return m;
}

/* Uno solo por lugar: si hay dos sombreros queda el primero. */
static uint64_t accs_fix(uint64_t m)
{
    uint64_t out = 0, used = 0;
    for (int i = 0; i < LLAMA_NACCS; i++) {
        const llama_acc_t *a = &LLAMA_ACCS[i];
        if ((m & a->bit) && !(used & (1ull << a->lugar))) {
            out |= a->bit;
            used |= 1ull << a->lugar;
        }
    }
    return out;
}

/* Lo que todavia no se gano no se dibuja (un look o la voz pueden pedirlo). */
static void update_show(void)
{
    int lv = pet_level();
    s_show = 0;
    for (int i = 0; i < LLAMA_NACCS; i++) {
        if ((s_accs & LLAMA_ACCS[i].bit) && LLAMA_ACCS[i].nivel <= lv) {
            s_show |= LLAMA_ACCS[i].bit;
        }
    }
}
static float s_look_t = -10;    /* cuando cambio el look, para el destello */

enum { EYE_OPEN, EYE_WIDE, EYE_HALF, EYE_CLOSED, EYE_HAPPY, EYE_SLEEP, EYE_X, EYE_HEART, EYE_WINK };
enum { MOUTH_SMILE, MOUTH_OPEN, MOUTH_O, MOUTH_FLAT, MOUTH_CHEW, MOUTH_SAD };

/* La pose del cuadro: donde esta y como esta cada parte. */
typedef struct {
    float gx, gy;       /* todo el cuerpo */
    float squash;       /* + estirada, - aplastada (desde las patas) */
    float breath;       /* el cuerpo sube y baja */
    float hx, hy, tilt; /* cabeza: corrimiento e inclinacion (radianes) */
    float lookx, looky; /* hacia donde gira la cara, -1..1 */
    float e1, e2;       /* orejas: + caidas hacia afuera, - paradas */
    float tail;         /* cola: -1..1 */
    float legs[4];      /* patas levantadas */
    int eye, eye_l;     /* forma de los ojos (eye_l: el izquierdo, para guinar) */
    float pupx, pupy;   /* hacia donde miran */
    int mouth;
    float mouth_open;
    float blush;        /* 0..1, mas colorada */
} pose_t;

#define NPART 28
enum { PK_DOT, PK_HEART, PK_STAR, PK_Z, PK_NOTE };
typedef struct {
    float x, y, r;
    uint8_t c, kind;
} part_t;

static struct {
    muse_mode_t mode;
    bool dim;
    float t;
    float build;        /* 1 entera; menos, armandose al arrancar */
    pose_t p;
    part_t part[NPART];
    int nparts;
    uint32_t frame;
} f;

/* La grilla dibujada, que lee muse_pixel_scale (puede correr en dos hilos de
 * dibujo a la vez: solo lee). */
LLAMA_PSRAM static uint8_t s_grid[G * G];
LLAMA_PSRAM static uint8_t s_mask[G * G];

/* ---- colores -------------------------------------------------------------- */

static inline uint16_t to565(uint32_t rgb)
{
    unsigned r = rgb >> 16 & 0xff, g = rgb >> 8 & 0xff, b = rgb & 0xff;
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}

static uint32_t scale_rgb(uint32_t rgb, float k)
{
    unsigned r = rgb >> 16 & 0xff, g = rgb >> 8 & 0xff, b = rgb & 0xff;
    r = (unsigned)(r * k);
    g = (unsigned)(g * k);
    b = (unsigned)(b * k);
    return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

static uint32_t mix_rgb(uint32_t a, uint32_t b, float k)
{
    int ar = a >> 16 & 0xff, ag = a >> 8 & 0xff, ab = a & 0xff;
    int br = b >> 16 & 0xff, bg = b >> 8 & 0xff, bb = b & 0xff;
    return (uint32_t)(ar + (br - ar) * k) << 16 | (uint32_t)(ag + (bg - ag) * k) << 8 |
           (uint32_t)(ab + (bb - ab) * k);
}

static void set_color(int i, uint32_t rgb, float dim)
{
    s_pal[i] = to565(scale_rgb(rgb, dim));
    s_dim[i] = to565(scale_rgb(rgb, dim * 0.78f));
}

static void nueva_palette(float k);

static void build_palette(muse_mode_t mode, bool dim)
{
    float k = dim ? 0.55f : 1.0f;
    uint32_t wool = LLAMA_SKINS[s_skin].wool;
    s_pal_gen++;
    s_pal[0] = s_dim[0] = to565(s_bg);
    set_color(P_OUT, mix_rgb(scale_rgb(wool, 0.32f), 0x24140c, 0.55f), k);
    set_color(P_W0, mix_rgb(wool, 0xffffff, 0.42f), k);
    set_color(P_W1, mix_rgb(wool, 0xffffff, 0.18f), k);
    set_color(P_W2, wool, k);
    set_color(P_W3, scale_rgb(wool, 0.74f), k);
    set_color(P_C0, 0xfff6e4, k);
    set_color(P_C1, 0xf8e2bf, k);
    set_color(P_C2, 0xe4c49a, k);
    set_color(P_PINK, 0xf59aa6, k);
    set_color(P_BLUSH, 0xff8c9a, k);
    set_color(P_EYE, 0x24161c, k);
    set_color(P_WHITE, 0xffffff, k);
    set_color(P_MOUTH, 0x7a2434, k);
    set_color(P_TONGUE, 0xf2788a, k);
    set_color(P_HOOF, 0x4a3226, k);
    memset(s_char_idx, 0, sizeof s_char_idx);
    for (int i = 0; i < LLAMA_NACC_COLORS; i++) {
        set_color(P_X0 + i, LLAMA_ACC_RGB[i], k);
        s_char_idx[(uint8_t)LLAMA_ACC_CHARS[i]] = (uint8_t)(P_X0 + i);
    }
    s_char_idx['E'] = P_EYE;
    s_char_idx['W'] = P_WHITE;
    s_char_idx['M'] = P_MOUTH;
    s_char_idx['T'] = P_TONGUE;
    s_char_idx['O'] = P_OUT;
    s_char_idx['B'] = P_BLUSH;
    s_char_idx['H'] = P_TONGUE;
    nueva_palette(k);
    uint32_t acc = ACCENT[mode];
    set_color(P_ACC0, mix_rgb(acc, 0xffffff, 0.55f), 1.0f);
    set_color(P_ACC1, acc, 1.0f);
    set_color(P_ACC2, scale_rgb(acc, 0.7f), 1.0f);
    set_color(P_ACC3, scale_rgb(acc, 0.45f), 1.0f);
}

uint32_t muse_pixel_accent(muse_mode_t mode)
{
    return (unsigned)mode < MUSE_MODE_COUNT ? ACCENT[mode] : ACCENT[MUSE_MODE_IDLE];
}

void muse_pixel_set_background(uint32_t rgb)
{
    s_bg = rgb & 0xffffff;
    s_pal[0] = s_dim[0] = to565(s_bg);
    s_pal_gen++;
}

void muse_pixel_set_size(int px)
{
    s_size = px > 0 ? px : 1;
}

/* ---- utilidades ----------------------------------------------------------- */

static inline uint32_t hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float frac(float v)
{
    return v - floorf(v);
}

static inline float clampf(float v, float a, float b)
{
    return v < a ? a : (v > b ? b : v);
}

/* 0 -> 1 -> 0 mientras u va de 0 a 1. */
static inline float bump(float u)
{
    return u <= 0 || u >= 1 ? 0 : sinf(PI * u);
}

/* Entra y sale suave, y se queda arriba en el medio: para gestos que se
 * sostienen (mirar a un lado, inclinar la cabeza). */
static inline float hold(float u, float in)
{
    if (u <= 0 || u >= 1) {
        return 0;
    }
    float a = u < in ? u / in : (u > 1 - in ? (1 - u) / in : 1);
    return a * a * (3 - 2 * a);
}

static const uint8_t BAYER[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

/* ---- transformaciones ----------------------------------------------------- */

/* Afin 2D: mundo = M * local + t. */
typedef struct {
    float a, b, c, d, tx, ty;
} aff_t;

static aff_t aff_mul(aff_t m, aff_t n) /* primero n, despues m */
{
    aff_t r = {
        m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d,
        m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d,
        m.a * n.tx + m.b * n.ty + m.tx, m.c * n.tx + m.d * n.ty + m.ty,
    };
    return r;
}

static aff_t aff_move(float dx, float dy)
{
    aff_t r = { 1, 0, 0, 1, dx, dy };
    return r;
}

/* Gira ang alrededor de (px, py). */
static aff_t aff_rot(float px, float py, float ang)
{
    float c = cosf(ang), s = sinf(ang);
    aff_t r = { c, -s, s, c, px - c * px + s * py, py - s * px - c * py };
    return r;
}

/* Escala alrededor de (px, py). */
static aff_t aff_scale(float px, float py, float sx, float sy)
{
    aff_t r = { sx, 0, 0, sy, px - sx * px, py - sy * py };
    return r;
}

static aff_t aff_inv(aff_t m)
{
    float det = m.a * m.d - m.b * m.c;
    float k = fabsf(det) > 1e-6f ? 1 / det : 0;
    aff_t r = { m.d * k, -m.b * k, -m.c * k, m.a * k, 0, 0 };
    r.tx = -(r.a * m.tx + r.b * m.ty);
    r.ty = -(r.c * m.tx + r.d * m.ty);
    return r;
}

static inline void aff_apply(const aff_t *m, float x, float y, float *ox, float *oy)
{
    *ox = m->a * x + m->b * y + m->tx;
    *oy = m->c * x + m->d * y + m->ty;
}

/* Rectangulo de la grilla que cubre un rectangulo local transformado. */
static void bbox(const aff_t *m, float x0, float y0, float x1, float y1, int *bx0, int *by0, int *bx1, int *by1)
{
    float xs[4], ys[4];
    aff_apply(m, x0, y0, &xs[0], &ys[0]);
    aff_apply(m, x1, y0, &xs[1], &ys[1]);
    aff_apply(m, x0, y1, &xs[2], &ys[2]);
    aff_apply(m, x1, y1, &xs[3], &ys[3]);
    float mnx = xs[0], mxx = xs[0], mny = ys[0], mxy = ys[0];
    for (int i = 1; i < 4; i++) {
        mnx = fminf(mnx, xs[i]);
        mxx = fmaxf(mxx, xs[i]);
        mny = fminf(mny, ys[i]);
        mxy = fmaxf(mxy, ys[i]);
    }
    *bx0 = (int)floorf(mnx) - 1;
    *by0 = (int)floorf(mny) - 1;
    *bx1 = (int)ceilf(mxx) + 1;
    *by1 = (int)ceilf(mxy) + 1;
    *bx0 = *bx0 < 0 ? 0 : *bx0;
    *by0 = *by0 < 0 ? 0 : *by0;
    *bx1 = *bx1 > G - 1 ? G - 1 : *bx1;
    *by1 = *by1 > G - 1 ? G - 1 : *by1;
}

/* ---- partes con forma ----------------------------------------------------- */

typedef enum { SH_ELLIPSE, SH_LEG } shape_kind_t;

typedef struct {
    shape_kind_t kind;
    float cx, cy, rx, ry;   /* elipse; pata: centro x, arriba (cy), media ancho (rx), largo (ry) */
    float fluff;            /* lana: borde en rulos (0 liso) */
    int lobes;
    float phase;
    uint8_t tone[4];        /* brillo, luz, medio, sombra */
    bool outline;
    float hoof;             /* pata: alto de la pezuna */
} shape_t;

/* Si el punto local esta dentro, y su normal aproximada para la luz. */
static bool inside(const shape_t *s, float lx, float ly, float *nx, float *ny, bool *hoof)
{
    *hoof = false;
    *nx = *ny = 0;
    if (s->kind == SH_ELLIPSE) {
        float u = (lx - s->cx) / s->rx, v = (ly - s->cy) / s->ry;
        float d = u * u + v * v;
        float r = 1;
        if (s->fluff > 0) {
            float a = atan2f(v, u);
            r += s->fluff * (0.5f + 0.5f * sinf(a * s->lobes + s->phase));
        }
        *nx = u;
        *ny = v;
        return d <= r * r;
    }
    /* Pata: rectangulo con la punta redondeada. */
    float u = (lx - s->cx) / s->rx;
    float y0 = s->cy, y1 = s->cy + s->ry;
    if (ly < y0 || ly > y1 || fabsf(u) > 1) {
        return false;
    }
    float tip = y1 - s->rx * 0.6f;
    if (ly > tip) {
        float v = (ly - tip) / (s->rx * 0.6f);
        if (u * u + v * v > 1.0f) {
            return false;
        }
    }
    *nx = u;
    *ny = 0.2f;
    *hoof = ly > y1 - s->hoof;
    return true;
}

/* Dibuja una parte: lana sombreada con luz de arriba a la izquierda y borde
 * oscuro donde termina. */
static void draw_shape(const aff_t *m, const shape_t *s)
{
    float ext = (s->kind == SH_ELLIPSE ? 1 + s->fluff : 1) + 0.5f;
    float lx0, ly0, lx1, ly1;
    if (s->kind == SH_ELLIPSE) {
        lx0 = s->cx - s->rx * ext;
        lx1 = s->cx + s->rx * ext;
        ly0 = s->cy - s->ry * ext;
        ly1 = s->cy + s->ry * ext;
    } else {
        lx0 = s->cx - s->rx - 1;
        lx1 = s->cx + s->rx + 1;
        ly0 = s->cy - 1;
        ly1 = s->cy + s->ry + 1;
    }
    int bx0, by0, bx1, by1;
    bbox(m, lx0, ly0, lx1, ly1, &bx0, &by0, &bx1, &by1);
    if (bx0 > bx1 || by0 > by1) {
        return;
    }
    aff_t inv = aff_inv(*m);
    /* 0 afuera, 1 lana, 2 pezuna */
    for (int y = by0; y <= by1; y++) {
        for (int x = bx0; x <= bx1; x++) {
            float lx, ly, nx, ny;
            bool hoof;
            aff_apply(&inv, x + 0.5f, y + 0.5f, &lx, &ly);
            s_mask[y * G + x] = inside(s, lx, ly, &nx, &ny, &hoof) ? (hoof ? 2 : 1) : 0;
        }
    }
    for (int y = by0; y <= by1; y++) {
        for (int x = bx0; x <= bx1; x++) {
            uint8_t mk = s_mask[y * G + x];
            if (!mk) {
                continue;
            }
            bool edge = x == bx0 || x == bx1 || y == by0 || y == by1 || !s_mask[y * G + x - 1] ||
                        !s_mask[y * G + x + 1] || !s_mask[(y - 1) * G + x] || !s_mask[(y + 1) * G + x];
            uint8_t c;
            if (edge && s->outline) {
                c = P_OUT;
            } else if (mk == 2) {
                c = P_HOOF;
            } else {
                float lx, ly, nx, ny;
                bool hoof;
                aff_apply(&inv, x + 0.5f, y + 0.5f, &lx, &ly);
                inside(s, lx, ly, &nx, &ny, &hoof);
                float l = -0.5f * nx - 0.8f * ny + (BAYER[y & 3][x & 3] - 7.5f) * 0.035f;
                /* rulos: algunos puntos un tono mas claro */
                if ((hash2(x, y) & 15) == 0) {
                    l += 0.35f;
                }
                c = l > 0.62f ? s->tone[0] : l > 0.02f ? s->tone[1] : l > -0.6f ? s->tone[2] : s->tone[3];
            }
            s_grid[y * G + x] = c;
        }
    }
}

/* ---- dibujos por letras --------------------------------------------------- */

static void blit(const aff_t *m, float x0, float y0, int w, int h, const char *rows, bool flip)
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
            char ch = rows[sy * w + (flip ? w - 1 - sx : sx)];
            uint8_t c = s_char_idx[(uint8_t)ch & 0x7f];
            if (c) {
                s_grid[y * G + x] = c;
            }
        }
    }
}

/* Ojos de 5x6, centrados en el punto del ojo. */
static const char *const EYES[] = {
    [EYE_OPEN] = ".EEE."
                 "EWWEE"
                 "EWEEE"
                 "EEEEE"
                 "EEEWE"
                 ".EEE.",
    [EYE_WIDE] = ".EEE."
                 "EWWEE"
                 "EWWEE"
                 "EEEEE"
                 "EEEWE"
                 ".EEE.",
    [EYE_HALF] = "....."
                 "....."
                 "EEEEE"
                 "EWEEE"
                 "EEEWE"
                 ".EEE.",
    [EYE_CLOSED] = "....."
                   "....."
                   "....."
                   "EEEEE"
                   ".EEE."
                   ".....",
    [EYE_HAPPY] = "....."
                  ".EEE."
                  "E...E"
                  "E...E"
                  "....."
                  ".....",
    [EYE_SLEEP] = "....."
                  "....."
                  "E...E"
                  ".EEE."
                  "....."
                  ".....",
    [EYE_X] = "E...."
              ".EE.."
              "...EE"
              ".EE.."
              "E...."
              ".....",
    [EYE_HEART] = "....."
                  "HH.HH"
                  "HHHHH"
                  "HHHHH"
                  ".HHH."
                  "..H..",
    [EYE_WINK] = "....."
                 "....."
                 "....."
                 "EEEEE"
                 "....."
                 ".....",
};

static const char MOUTH_SMILE_ROWS[] = "O.O.O"
                                       ".O.O.";
static const char MOUTH_CHEW_ROWS[] = ".O.O."
                                      "O.O.O";
static const char MOUTH_FLAT_ROWS[] = "....."
                                      ".OOO.";
static const char MOUTH_SAD_ROWS[] = "..O.."
                                     ".O.O.";
static const char MOUTH_O_ROWS[] = ".O."
                                   "OMO"
                                   ".O.";

static const char SCARF_TAIL[] = "CRC"
                                 "CLC"
                                 "CRC"
                                 "CLC"
                                 "CRC"
                                 "L.L";

/* ---- la llama -------------------------------------------------------------- */

static shape_t wool(float cx, float cy, float rx, float ry, float fluff, int lobes, float phase)
{
    shape_t s = { SH_ELLIPSE, cx, cy, rx, ry, fluff, lobes, phase, { P_W0, P_W1, P_W2, P_W3 }, true, 0 };
    return s;
}

static void draw_llama(void)
{
    update_show();
    const pose_t *p = &f.p;
    memset(s_grid, 0, sizeof s_grid);

    /* Marcos: el cuerpo (salto, aplastado, respiracion), la cabeza sobre el
     * cuello, la cara (que se corre al mirar a un costado) y las orejas. */
    aff_t body = aff_mul(aff_move(p->gx, p->gy),
                         aff_scale(32, FEET_Y, 1 - 0.5f * p->squash, 1 + p->squash));
    aff_t chest = aff_mul(body, aff_move(0, p->breath));
    aff_t head = aff_mul(chest, aff_mul(aff_move(p->hx, p->hy + HEAD_DROP), aff_rot(32, 33, p->tilt)));
    aff_t face = aff_mul(head, aff_move(p->lookx * 2.6f, p->looky * 1.6f));
    aff_t back = aff_mul(head, aff_move(-p->lookx * 1.2f, 0));

    /* Cola, asomando por la derecha. */
    shape_t tail = wool(47 + 2.5f * p->tail, 45 - fabsf(p->tail), 3.6f, 3.2f, 0.25f, 6, f.t * 2);
    draw_shape(&chest, &tail);

    /* Patas de atras (mas oscuras), cuerpo y patas de adelante. */
    static const float LEG_X[4] = { 20.5f, 43.5f, 26.5f, 37.5f };
    for (int i = 0; i < 2; i++) {
        shape_t leg = { SH_LEG, LEG_X[i], 49 - p->legs[i], 2.6f, 11.5f, 0, 0, 0, { P_W2, P_W2, P_W3, P_W3 }, true, 2.4f };
        draw_shape(&body, &leg);
    }
    shape_t trunk = wool(32, 48, 16, 8.5f, 0.12f, 9, 0.4f);
    draw_shape(&chest, &trunk);
    for (int i = 2; i < 4; i++) {
        shape_t leg = { SH_LEG, LEG_X[i], 50 - p->legs[i], 2.8f, 11.5f, 0, 0, 0, { P_W1, P_W1, P_W2, P_W3 }, true, 2.4f };
        draw_shape(&body, &leg);
    }

    /* Cuello: sigue a la cabeza a medias. */
    aff_t neck_m = aff_mul(chest, aff_move(p->hx * 0.5f, p->hy * 0.5f));
    shape_t neck = wool(32, 39.5f, 7, 7.5f, 0.12f, 7, 1.3f);
    draw_shape(&neck_m, &neck);

    /* Bufanda: una banda a rayas alrededor del cuello y una punta que cuelga. */
    if (s_show & ACC_BUFANDA) {
        shape_t band = { SH_ELLIPSE, 32, 41.5f, 8.6f, 2.3f, 0, 0, 0,
                         { P_SCARF_L, P_SCARF_L, P_SCARF_L, P_SCARF_C }, true, 0 };
        draw_shape(&neck_m, &band);
        for (int y = 34; y < 48; y++) {
            for (int x = 18; x < 48; x++) {
                if (s_grid[y * G + x] == P_SCARF_L && ((x + y) / 2) & 1) {
                    s_grid[y * G + x] = P_SCARF_R;
                }
            }
        }
        blit(&neck_m, 35, 42, 3, 6, SCARF_TAIL, false);
    }
    /* Lo que va en el cuello (pajarita, medalla...), debajo de la cabeza. */
    for (int i = 0; i < LLAMA_NACCS; i++) {
        const llama_acc_t *a = &LLAMA_ACCS[i];
        if ((s_show & a->bit) && a->rows && a->frame == FRAME_CUELLO) {
            blit(&neck_m, a->x, a->y, a->w, a->h, a->rows, false);
        }
    }

    /* Orejas: giran sobre su base. */
    for (int i = 0; i < 2; i++) {
        float bx = i ? 41.5f : 22.5f, side = i ? 1.0f : -1.0f;
        float ang = side * (0.32f + (i ? p->e2 : p->e1));
        aff_t ear = aff_mul(back, aff_rot(bx, 13, ang));
        shape_t outer = wool(bx, 7.5f, 2.9f, 6.2f, 0, 0, 0);
        draw_shape(&ear, &outer);
        shape_t inner = { SH_ELLIPSE, bx, 8.2f, 1.2f, 4.0f, 0, 0, 0, { P_PINK, P_PINK, P_PINK, P_PINK }, false, 0 };
        draw_shape(&ear, &inner);
    }

    /* Cabeza, hocico crema y copete. */
    shape_t skull = wool(32, 21, 13.5f, 11.5f, 0.06f, 11, 0.9f);
    draw_shape(&head, &skull);
    shape_t snout = { SH_ELLIPSE, 32, 27, 7, 4.6f, 0, 0, 0, { P_C0, P_C0, P_C1, P_C2 }, true, 0 };
    draw_shape(&face, &snout);
    aff_t tuft_m = aff_mul(head, aff_move(p->lookx * 1.2f, 0));
    shape_t tuft = wool(32, 10.5f, 8.2f, 4.2f, 0.35f, 7, 0.5f);
    draw_shape(&tuft_m, &tuft);

    /* Cachetes: siempre un poco, mas grandes cuando esta contenta. */
    static const char BLUSH_S[] = ".BBB.";
    static const char BLUSH_L[] = ".BBB."
                                  "BBBBB";
    const char *blush = p->blush > 0.5f ? BLUSH_L : BLUSH_S;
    int bh = p->blush > 0.5f ? 2 : 1;
    blit(&face, 20, 24, 5, bh, blush, false);
    blit(&face, 39, 24, 5, bh, blush, false);

    /* Ojos. */
    for (int i = 0; i < 2; i++) {
        int kind = i == 0 ? p->eye_l : p->eye;
        float ex = (i ? 38 : 26) - 2.5f, ey = 21 - 3.0f;
        float px = 0, py = 0;
        if (kind == EYE_OPEN || kind == EYE_WIDE || kind == EYE_HALF) {
            px = p->pupx;
            py = p->pupy;
        }
        blit(&face, ex + px, ey + py, 5, 6, EYES[kind], i == 1 && kind == EYE_X);
    }

    /* Nariz y boca. */
    static const char NOSE[] = "O...O";
    blit(&face, 29.5f, 25, 5, 1, NOSE, false);
    switch (p->mouth) {
    case MOUTH_OPEN: {
        float o = clampf(p->mouth_open, 0, 1);
        shape_t mo = { SH_ELLIPSE, 32, 29.2f + o, 1.6f + 1.4f * o, 0.9f + 1.8f * o, 0, 0, 0,
                       { P_MOUTH, P_MOUTH, P_MOUTH, P_TONGUE }, true, 0 };
        draw_shape(&face, &mo);
        break;
    }
    case MOUTH_O:
        blit(&face, 30.5f, 27.5f, 3, 3, MOUTH_O_ROWS, false);
        break;
    case MOUTH_FLAT:
        blit(&face, 29.5f, 27.5f, 5, 2, MOUTH_FLAT_ROWS, false);
        break;
    case MOUTH_CHEW:
        blit(&face, 29.5f, 27.5f, 5, 2, MOUTH_CHEW_ROWS, false);
        break;
    case MOUTH_SAD:
        blit(&face, 29.5f, 27.5f, 5, 2, MOUTH_SAD_ROWS, false);
        break;
    default:
        blit(&face, 29.5f, 27.5f, 5, 2, MOUTH_SMILE_ROWS, false);
        break;
    }

    /* Accesorios. */
    for (int i = 0; i < LLAMA_NACCS; i++) {
        const llama_acc_t *a = &LLAMA_ACCS[i];
        if ((s_show & a->bit) && a->rows && a->frame != FRAME_CUELLO) {
            blit(a->frame == FRAME_CARA ? &face : &head, a->x, a->y, a->w, a->h, a->rows, false);
        }
    }
}

#include "llama_nueva_draw.inc"

/* ---- particulas ------------------------------------------------------------ */

static void add_part(float x, float y, float r, uint8_t c, uint8_t kind)
{
    if (f.nparts < NPART && r > 0.15f) {
        f.part[f.nparts++] = (part_t){ x, y, r, c, kind };
    }
}

static void place_particles(const muse_pose_t *mp)
{
    f.nparts = 0;
    float t = mp->t, mt = mp->mode_t;
    float hx = 32 + f.p.gx + f.p.hx, hy = 20 + HEAD_DROP + f.p.gy + f.p.hy;
    switch (mp->mode) {
    case MUSE_MODE_IDLE:
        /* Motas que suben despacio. */
        for (int i = 0; i < 6; i++) {
            float ph = frac(t * 0.1f + i * 0.17f);
            float side = (i & 1) ? 1.0f : -1.0f;
            add_part(32 + side * (21 + 5 * sinf(i * 2.1f)) + 2 * sinf(t + i), 58 - ph * 55,
                     0.9f * bump(ph) + 0.2f, i % 3 ? P_ACC1 : P_ACC0, PK_DOT);
        }
        break;
    case MUSE_MODE_LISTENING:
        /* Ondas que llegan a las orejas, mas con mas voz. */
        for (int i = 0; i < 12; i++) {
            float side = i & 1 ? 1.0f : -1.0f;
            float ph = frac(t * 1.2f + (i >> 1) * 0.166f);
            float rad = 28 - 16 * ph;
            float a = -0.6f + 0.1f * (i >> 1);
            add_part(hx + side * rad * cosf(a), hy - 4 + rad * sinf(a) * 0.6f,
                     (0.5f + 1.2f * mp->level) * bump(ph), ph < 0.5f ? P_ACC0 : P_ACC1, PK_DOT);
        }
        break;
    case MUSE_MODE_THINKING:
        /* Tres puntos sobre la cabeza que se prenden de a uno. */
        for (int i = 0; i < 3; i++) {
            float on = frac(t * 1.2f - i * 0.22f) < 0.5f ? 1.0f : 0.45f;
            add_part(hx + 10 + i * 4, hy - 16 - i * 2, 1.2f * on, on > 0.5f ? P_ACC0 : P_ACC2, PK_DOT);
        }
        break;
    case MUSE_MODE_SPEAKING:
        /* Notitas y chispas que salen con la voz. */
        for (int i = 0; i < 6; i++) {
            float ph = frac(t * 0.7f + i / 6.0f);
            float side = i & 1 ? 1.0f : -1.0f;
            add_part(hx + side * (12 + 16 * ph), hy + 6 - 20 * ph, (0.6f + mp->level) * bump(ph),
                     i % 3 ? P_ACC1 : P_ACC0, i % 3 == 0 ? PK_NOTE : PK_STAR);
        }
        break;
    case MUSE_MODE_ERROR:
        for (int i = 0; i < 6; i++) {
            float ph = frac(t * 0.5f + i / 6.0f);
            add_part(8 + i * 10, 4 + ph * 50, 0.8f, P_ACC1, PK_DOT);
        }
        break;
    case MUSE_MODE_OFF:
        /* Zzz que suben en diagonal. */
        for (int i = 0; i < 3; i++) {
            float ph = frac(mt * 0.35f + i / 3.0f);
            add_part(hx + 12 + ph * 12, hy - 8 - ph * 14, 0.4f + 0.8f * ph, P_ACC0, PK_Z);
        }
        break;
    default:
        break;
    }
    if (mp->happy > 0.05f) {
        /* Corazones que saltan a los costados. */
        for (int i = 0; i < 4; i++) {
            float ph = frac(t * 0.9f + i * 0.25f);
            float side = i & 1 ? 1.0f : -1.0f;
            add_part(hx + side * (16 + 6 * ph), hy - 2 - 16 * ph, mp->happy * bump(ph), P_TONGUE, PK_HEART);
        }
    }
    if (t - s_look_t < 1.0f) {
        /* Look nuevo: estrellitas alrededor. */
        float ph = (t - s_look_t) / 1.0f;
        for (int i = 0; i < 8; i++) {
            float a = i * TAU / 8 + ph;
            float rad = 10 + 18 * ph;
            add_part(hx + rad * cosf(a), hy + rad * sinf(a), 1 - ph, P_ACC0, PK_STAR);
        }
    }
}

static const char HEART[] = ".H.H."
                            "HHHHH"
                            ".HHH."
                            "..H..";
static const char STAR[] = ".X."
                           "XXX"
                           ".X.";
static const char ZED[] = "XXX"
                          "..X"
                          ".X."
                          "XXX";
static const char NOTE[] = ".XX"
                           ".X."
                           "XX.";

static void draw_particles(void)
{
    for (int i = 0; i < f.nparts; i++) {
        const part_t *q = &f.part[i];
        if (q->kind == PK_DOT) {
            int r = (int)(q->r + 0.5f);
            for (int dy = -r; dy <= r; dy++) {
                for (int dx = -r; dx <= r; dx++) {
                    if (dx * dx + dy * dy > q->r * q->r + 0.3f) {
                        continue;
                    }
                    int x = (int)floorf(q->x) + dx, y = (int)floorf(q->y) + dy;
                    if ((unsigned)x < G && (unsigned)y < G && !s_grid[y * G + x]) {
                        s_grid[y * G + x] = q->c;
                    }
                }
            }
            continue;
        }
        if (q->r < 0.35f) {
            continue;
        }
        const char *rows = q->kind == PK_HEART ? HEART : q->kind == PK_Z ? ZED : q->kind == PK_NOTE ? NOTE : STAR;
        int w = q->kind == PK_HEART ? 5 : 3, h = q->kind == PK_HEART || q->kind == PK_Z ? 4 : 3;
        int x0 = (int)floorf(q->x) - w / 2, y0 = (int)floorf(q->y) - h / 2;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                if (rows[y * w + x] != '.' && (unsigned)(x0 + x) < G && (unsigned)(y0 + y) < G) {
                    s_grid[(y0 + y) * G + x0 + x] = q->c;
                }
            }
        }
    }
}

/* ---- movimiento ----------------------------------------------------------- */

/* Un salto en la fase ph (0..1) de altura h celdas: se estira en el aire,
 * encoge las patas y las orejas vuelan. */
static void hop(pose_t *p, float ph, float h)
{
    float air = bump(ph);
    p->gy -= h * air;
    p->squash += 0.07f * air;
    for (int i = 0; i < 4; i++) {
        p->legs[i] += 1.2f * air;
    }
    p->e1 += 0.35f * air;
    p->e2 += 0.35f * air;
}

void llama_avatar_set_mood(int mood)
{
    s_mood = mood;
}

/* ---- la mascota que crece (llama_mascota.c) ------------------------------- */

/* El nivel de la mascota. Sin llama_gemini (el simulador) es LLAMA_NIVEL o 1. */
__attribute__((weak)) int llama_pet_level(void);

static int pet_level(void)
{
    if (llama_pet_level) {
        return llama_pet_level();
    }
#ifndef ESP_PLATFORM
    const char *e = getenv("LLAMA_NIVEL");
    if (e) {
        return atoi(e);
    }
#endif
    return 1;
}

/* Lo que se gana en ese nivel, en palabras ("galera, frutilla y el pelaje
 * dorado"), o NULL si nada. Sale de los niveles de pelajes y accesorios. */
const char *llama_avatar_premio(int nivel)
{
    static char txt[21][112];
    if (nivel < 2 || nivel > 20) {
        return NULL;
    }
    char *t = txt[nivel];
    if (!t[0]) {
        const char *it[12];
        char skin[12][32];
        int n = 0;
        for (int i = 0; i < LLAMA_NACCS && n < 12; i++) {
            if (LLAMA_ACCS[i].nivel == nivel) {
                it[n++] = LLAMA_ACCS[i].name;
            }
        }
        for (int i = 0; i < LLAMA_NSKINS && n < 12; i++) {
            if (LLAMA_SKINS[i].nivel == nivel) {
                snprintf(skin[n], sizeof skin[n], "el pelaje %s", LLAMA_SKINS[i].name);
                it[n] = skin[n];
                n++;
            }
        }
        size_t o = 0, cap = sizeof txt[0];
        for (int k = 0; k < n && o + 1 < cap; k++) {
            int w = snprintf(t + o, cap - o, "%s%s", k == 0 ? "" : k == n - 1 ? " y " : ", ", it[k]);
            o += w > 0 ? (size_t)w : 0;
        }
    }
    return t[0] ? t : NULL;
}

/* Estrellitas alrededor de la llama: al ganar una estrella o subir de nivel. */
static atomic_bool s_sparkle_req;
static float s_sparkle_t = -100;
static uint64_t s_sparkle_cells[G];   /* donde hay estrellitas este cuadro (G == 64) */
#define SPARKLE_S 2.6f

void llama_avatar_sparkle(void)
{
    atomic_store(&s_sparkle_req, true);
}

static void draw_sparkles(float t)
{
    if (atomic_exchange(&s_sparkle_req, false)) {
        s_sparkle_t = t;
    }
#ifndef ESP_PLATFORM
    if (getenv("LLAMA_DESTELLO") && t - s_sparkle_t > 5) {   /* simulador: para verlo */
        s_sparkle_t = t;
    }
#endif
    memset(s_sparkle_cells, 0, sizeof s_sparkle_cells);
    float e = t - s_sparkle_t;
    if (e < 0 || e > SPARKLE_S) {
        return;
    }
    static const int8_t AT[][2] = { { 9, 16 }, { 55, 12 }, { 5, 36 }, { 58, 33 }, { 12, 52 }, { 52, 50 },
                                    { 31, 4 } };
    const uint8_t Y = s_char_idx['y'], W = s_char_idx['w'];
    for (size_t i = 0; i < sizeof AT / sizeof AT[0]; i++) {
        float ph = e * 3.0f - (float)i * 0.35f;   /* cada una aparece un poco despues */
        if (ph < 0) {
            continue;
        }
        float k = sinf(fminf(ph, 3.14159f));       /* crece y se achica */
        if (e > SPARKLE_S - 0.6f) {
            k *= (SPARKLE_S - e) / 0.6f;
        }
        int arm = k > 0.7f ? 2 : k > 0.25f ? 1 : 0;
        int cx = AT[i][0], cy = AT[i][1] - (int)(e * 2.0f);
        for (int d = -arm; d <= arm; d++) {
            int pts[2][2] = { { cx + d, cy }, { cx, cy + d } };
            for (int j = 0; j < 2; j++) {
                int x = pts[j][0], y = pts[j][1];
                if ((unsigned)x < G && (unsigned)y < G && !s_grid[y * G + x]) {
                    s_grid[y * G + x] = d == 0 ? W : Y;
                    s_sparkle_cells[y] |= 1ull << x;
                }
            }
        }
    }
}

static void animate(const muse_pose_t *mp, muse_mode_t mode, float mt)
{
    pose_t *p = &f.p;
    memset(p, 0, sizeof *p);
    float t = mp->t;
    float l = clampf(mp->level, 0, 1);
    p->eye = p->eye_l = EYE_OPEN;
    p->mouth = MOUTH_SMILE;

    /* Siempre: respira (el pecho sube una celda y la cabeza lo sigue un poco
     * despues) y parpadea. */
    p->breath = sinf(t * 1.7f) > 0.35f ? -1 : 0;
    p->hy = sinf(t * 1.7f - 0.9f) > 0.35f ? -1 : 0;
    p->tail = 0.3f * sinf(t * 1.1f);
    bool blink = fmodf(t, 4.1f) < 0.14f || fmodf(t + 1.3f, 9.7f) < 0.12f;

    switch (mode) {
    case MUSE_MODE_IDLE: {
        /* Cada 4 s, un gesto distinto. */
        int slot = (int)(t / 4.0f);
        float u = (t - slot * 4.0f) / 2.4f;
        int gesture = hash2(slot, 11) % 7;
        if (s_mood == 1) {
            gesture = gesture & 1 ? 4 : 0;   /* con hambre: mastica y mira alrededor */
        } else if (s_mood == 2) {
            gesture = gesture % 3 ? -1 : 0;  /* triste: casi quieta, a veces mira */
        }
        switch (gesture) {
        case -1:
            break;
        case 0: /* mira a un lado y al otro */
            if (u < 1) {
                float s = u < 0.5f ? hold(u * 2, 0.25f) : -hold(u * 2 - 1, 0.25f);
                p->lookx = s;
                p->pupx = s;
                p->e1 -= 0.15f * s;
                p->e2 += 0.15f * s;
            }
            break;
        case 1: /* sacude una oreja */
            p->e1 += 0.5f * sinf(t * 26) * bump(u * 2);
            break;
        case 2: /* inclina la cabeza, curiosa */
            p->tilt = 0.22f * hold(u, 0.2f);
            p->pupy = -hold(u, 0.2f);
            break;
        case 3: /* saltito */
            if (u < 0.5f) {
                hop(p, u * 2, 4);
                p->eye = p->eye_l = EYE_HAPPY;
            }
            break;
        case 4: /* mastica */
            if (u < 1) {
                p->mouth = ((int)(t * 6)) & 1 ? MOUTH_CHEW : MOUTH_SMILE;
                p->hy += ((int)(t * 6)) & 1 ? 1 : 0;
                p->eye = p->eye_l = EYE_HALF;
            }
            break;
        case 5: /* guina un ojo y mueve la cola */
            if (u < 1) {
                p->tail = sinf(t * 14) * bump(u);
                if (u > 0.3f && u < 0.6f) {
                    p->eye_l = EYE_WINK;
                }
            }
            break;
        default: /* se estira y bosteza */
            p->squash += 0.06f * hold(u, 0.3f);
            p->hy -= 1.5f * hold(u, 0.3f);
            if (hold(u, 0.3f) > 0.5f) {
                p->eye = p->eye_l = EYE_CLOSED;
                p->mouth = MOUTH_O;
            }
            break;
        }
        if (s_mood == 1) {
            if (p->mouth == MOUTH_SMILE) {
                p->mouth = MOUTH_FLAT;
            }
            p->e1 += 0.2f;
            p->e2 += 0.2f;
        } else if (s_mood == 2) {
            /* triste: ojos a media asta, orejas caidas, boca triste, cabeza gacha */
            p->eye = p->eye_l = EYE_HALF;
            p->pupy = 1;
            p->mouth = MOUTH_SAD;
            p->e1 += 1.1f;
            p->e2 += 1.1f;
            p->hy += 1;
            p->tilt -= 0.05f;
            p->tail = 0.1f * sinf(t * 0.6f);
            p->breath = sinf(t * 1.0f) > 0.5f ? -1 : 0;
        }
        break;
    }
    case MUSE_MODE_LISTENING:
        /* Atenta: orejas paradas, ojos grandes, cabeza hacia vos y asiente
         * con la voz. */
        p->e1 = p->e2 = -0.3f;
        p->eye = p->eye_l = EYE_WIDE;
        p->tilt = 0.1f;
        p->hy += -1 - (l > 0.3f && sinf(t * 10) > 0 ? 1 : 0);
        p->mouth = MOUTH_O;
        p->pupy = -0.5f;
        break;
    case MUSE_MODE_THINKING:
        /* Mira para arriba a un costado y balancea la cabeza. */
        p->lookx = 0.4f * sinf(t * 1.2f);
        p->pupx = 1;
        p->pupy = -1.5f;
        p->tilt = -0.14f + 0.08f * sinf(t * 1.2f);
        p->e1 = 0.35f;
        p->e2 = -0.1f;
        p->mouth = MOUTH_FLAT;
        p->tail = 0.5f * sinf(t * 2);
        break;
    case MUSE_MODE_SPEAKING:
        /* Habla: boca con la voz, la cabeza con las silabas. */
        p->mouth = MOUTH_OPEN;
        p->mouth_open = l;
        p->hy += l > 0.45f ? -1 : 0;
        p->tilt = 0.08f * sinf(t * 2.3f);
        p->lookx = 0.25f * sinf(t * 0.9f);
        p->tail = 0.6f * sinf(t * 5);
        p->e1 = p->e2 = -0.1f + 0.1f * sinf(t * 3);
        break;
    case MUSE_MODE_ERROR:
        /* Ojos en X, niega con la cabeza y baja las orejas. */
        p->eye = p->eye_l = EYE_X;
        p->mouth = MOUTH_SAD;
        if (mt < 1.2f) {
            p->lookx = 0.8f * sinf(mt * 18) * (1 - mt / 1.2f);
            p->tilt = 0.1f * sinf(mt * 18) * (1 - mt / 1.2f);
        }
        p->e1 = p->e2 = 0.55f;
        blink = false;
        break;
    case MUSE_MODE_OFF:
        /* Dormida: cabeza gacha, orejas caidas, respiracion lenta. */
        p->eye = p->eye_l = EYE_SLEEP;
        p->mouth = MOUTH_FLAT;
        p->hy = 2 + (sinf(t * 0.9f) > 0 ? 1 : 0);
        p->breath = sinf(t * 0.9f) > 0 ? -1 : 0;
        p->tilt = -0.08f;
        p->e1 = p->e2 = 0.6f;
        p->tail = 0;
        blink = false;
        break;
    case MUSE_MODE_BOOT:
    default:
        /* Se arma con los ojos cerrados, cae y abre los ojos al aterrizar. */
        if (mt < 0.7f) {
            float u = 1 - mt / 0.7f;
            p->gy -= 20 * u * u;
            p->eye = p->eye_l = EYE_CLOSED;
        } else if (mt < 1.2f) {
            hop(p, (mt - 0.7f) / 0.5f, 2);
            p->eye = p->eye_l = EYE_HAPPY;
        }
        break;
    }

    if (mp->happy > 0.05f) {
        /* Contenta: salta, ojos felices, colorada, orejas y cola que vuelan. */
        float h = mp->happy;
        hop(p, frac(t * 2.2f), 5 * h);
        p->eye = p->eye_l = h > 0.6f && ((int)(t * 2)) % 3 == 0 ? EYE_HEART : EYE_HAPPY;
        p->mouth = MOUTH_OPEN;
        p->mouth_open = 0.6f;
        p->blush = 1;
        p->tail = sinf(t * 16);
        p->tilt += 0.12f * sinf(t * 4.4f) * h;
        blink = false;
    }

    if (blink) {
        if (p->eye == EYE_OPEN || p->eye == EYE_WIDE || p->eye == EYE_HALF) {
            p->eye = EYE_CLOSED;
        }
        if (p->eye_l == EYE_OPEN || p->eye_l == EYE_WIDE || p->eye_l == EYE_HALF) {
            p->eye_l = EYE_CLOSED;
        }
    }
    /* Las pupilas se mueven de a celdas enteras. */
    p->pupx = roundf(p->pupx);
    p->pupy = roundf(p->pupy);
}

/* ---- looks ---------------------------------------------------------------- */

static void apply_look(int look)
{
    s_look = ((look % LLAMA_NLOOKS) + LLAMA_NLOOKS) % LLAMA_NLOOKS;
    s_skin = LLAMA_LOOKS[s_look].skin % LLAMA_NSKINS;
    s_accs = accs_fix(LLAMA_LOOKS[s_look].accs);
}

static void load_look(void)
{
    int look = 0;
#ifdef ESP_PLATFORM
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        uint8_t v;
        if (nvs_get_u8(h, "look", &v) == ESP_OK) {
            look = v;
        }
        nvs_close(h);
    }
#endif
    apply_look(look);
#ifdef ESP_PLATFORM
    /* Lo que se armo en la rueda manda sobre el look guardado. */
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        uint8_t skin;
        uint64_t accs;
        uint32_t accs32;   /* versiones viejas: 32 accesorios */
        if (nvs_get_u8(h, "skin", &skin) == ESP_OK) {
            if (nvs_get_u64(h, "accs64", &accs) == ESP_OK) {
                s_skin = skin % LLAMA_NSKINS;
                s_accs = accs;
            } else if (nvs_get_u32(h, "accs", &accs32) == ESP_OK) {
                s_skin = skin % LLAMA_NSKINS;
                s_accs = accs32;
            }
        }
        uint8_t model;
        if (nvs_get_u8(h, "model", &model) == ESP_OK) {
            s_model = model ? 1 : 0;
        }
        nvs_close(h);
    }
#endif
#ifndef ESP_PLATFORM
    const char *e;
    if ((e = getenv("LLAMA_LOOK")) && *e) {
        apply_look(atoi(e));
    }
    if ((e = getenv("LLAMA_SKIN")) && *e) {
        s_skin = atoi(e) % LLAMA_NSKINS;
    }
    if ((e = getenv("LLAMA_ACC")) && *e) {
        s_accs = (uint64_t)strtoull(e, NULL, 0);
    }
    if ((e = getenv("LLAMA_MODEL")) && *e) {
        s_model = atoi(e) ? 1 : 0;
    }
    if ((e = getenv("LLAMA_STYLE")) && *e >= '0' && *e <= '2') {
        s_style = *e - '0';
    }
#endif
    s_accs = accs_fix(s_accs);   /* de versiones viejas pueden venir dos del mismo lugar */
}

static void save_look(void)
{
#ifdef ESP_PLATFORM
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "look", (uint8_t)s_look);
        nvs_set_u8(h, "skin", (uint8_t)s_skin);
        nvs_set_u64(h, "accs64", s_accs);
        nvs_set_u8(h, "model", (uint8_t)s_model);
        nvs_commit(h);
        nvs_close(h);
    }
#endif
}

/* ---- looks desde otros modulos (la voz de Gemini: "cambiate el gorro") ---- */

#define LOOK_NONE (-2)
static atomic_int s_look_req = LOOK_NONE;

/* Pide un look (-1: el siguiente); se aplica en el proximo cuadro. Cualquier tarea. */
void llama_avatar_set_look(int look)
{
    atomic_store(&s_look_req, look < 0 ? -1 : look % LLAMA_NLOOKS);
}

int llama_avatar_look(void)
{
    return s_look;
}

/* Los looks en palabras: "0: caramelo; 1: caramelo con bufanda; ...". */
size_t llama_avatar_describe_looks(char *out, size_t cap)
{
    size_t o = 0;
    out[0] = 0;
    for (int i = 0; i < LLAMA_NLOOKS && o + 1 < cap; i++) {
        const llama_look_t *l = &LLAMA_LOOKS[i];
        int n = snprintf(out + o, cap - o, "%s%d: %s", i ? "; " : "", i, LLAMA_SKINS[l->skin % LLAMA_NSKINS].name);
        o += n > 0 ? (size_t)n : 0;
        int k = 0;
        for (int a = 0; a < LLAMA_NACCS && o + 1 < cap; a++) {
            if ((l->accs & LLAMA_ACCS[a].bit) && LLAMA_ACCS[a].nivel <= pet_level()) {
                n = snprintf(out + o, cap - o, "%s%s", k++ ? " y " : " con ", LLAMA_ACCS[a].name);
                o += n > 0 ? (size_t)n : 0;
            }
        }
    }
    return o < cap ? o : cap - 1;
}

/* ---- la rueda de personalizacion ------------------------------------------ */

#include "llama_wheel.inc"

/* ---- cuadro --------------------------------------------------------------- */

void muse_pixel_render(const muse_pose_t *mp)
{
    float t = mp->t, mt = mp->mode_t;
    muse_mode_t mode = (unsigned)mp->mode < MUSE_MODE_COUNT ? mp->mode : MUSE_MODE_IDLE;
    bool dim = mode == MUSE_MODE_OFF;
    bool relook = false;
    if (f.frame == 0) {
        load_look();
    }
    int req = atomic_exchange(&s_look_req, LOOK_NONE);
    if (req != LOOK_NONE) {
        apply_look(req >= 0 ? req : s_look + 1);
        save_look();
        s_look_t = t;
        relook = true;
    }
    if (s_wheel_dirty) {   /* algo cambiado en la rueda */
        s_wheel_dirty = false;
        save_look();
        s_look_t = t;
        relook = true;
    }
    if (f.frame == 0 || relook || mode != f.mode || dim != f.dim) {
        f.mode = mode;
        f.dim = dim;
        build_palette(mode, dim);
    }
    f.t = t;
    f.frame++;
    f.build = mode == MUSE_MODE_BOOT ? (mt < 1.0f ? mt / 1.0f : 1) : 1;

    animate(mp, mode, mt);
    if (s_model == 1) {
        draw_nueva();
    } else {
        draw_llama();
    }
    place_particles(mp);
    draw_particles();
    draw_sparkles(t);
}

/* ---- a la pantalla -------------------------------------------------------- */

/* Al arrancar, cada celda aparece cuando le toca. */
static inline bool built(int cx, int cy)
{
    return f.build >= 1 || (hash2(cx, cy) & 0xffff) < (uint32_t)(f.build * 65536);
}

static inline bool twinkles(int cx, int cy)
{
    return ((hash2(cx, cy) >> 8) + (uint32_t)(f.t * 5)) % 29 == 0;
}

uint16_t muse_pixel_cell_rgb565(int cx, int cy)
{
    if ((unsigned)cx >= G || (unsigned)cy >= G) {
        return 0;
    }
    uint8_t c = s_grid[cy * G + cx];
    if (!c || !built(cx, cy)) {
        return 0;
    }
    uint16_t v = s_pal[c];
    if (s_style == STYLE_PARTICLES && c < P_ACC0 && twinkles(cx, cy)) {
        v = s_dim[c];
    }
    /* Un cambio de paleta (apagarse, otro pelaje) redibuja todo. */
    return v ^ (uint16_t)(s_pal_gen * 0x9e37u);
}

void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    const int size = s_size;
    const uint16_t bg = s_pal[0];
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint16_t *o = dst;
        int cy = y * G / size;
        bool row_edge = (y + 1) * G / size != cy;   /* ultima fila de la celda */
        bool row_first = y == 0 || (y - 1) * G / size != cy;
        const uint8_t *row = &s_grid[(cy < G ? cy : G - 1) * G];
        for (int x = x0; x <= x1; x++) {
            int cx = x * G / size;
            uint8_t c = cx < G ? row[cx] : 0;
            if (!c || !built(cx, cy)) {
                *o++ = bg;
                continue;
            }
            bool col_edge = (x + 1) * G / size != cx;
            if (s_style == STYLE_PARTICLES) {
                bool col_first = x == 0 || (x - 1) * G / size != cx;
                /* Un punto redondeado: sin la ultima fila y columna, y sin
                 * la esquina de arriba a la izquierda. */
                if (row_edge || col_edge || (row_first && col_first)) {
                    *o++ = bg;
                } else {
                    *o++ = c < P_ACC0 && twinkles(cx, cy) ? s_dim[c] : s_pal[c];
                }
            } else if (s_style == STYLE_PIXELS && (row_edge || col_edge)) {
                *o++ = s_dim[c];
            } else {
                *o++ = s_pal[c];
            }
        }
    }
}

/* ---- la cabeza, para el menu de nubes (llama_nubes.inc) -------------------- */

/* Copia la cabeza de la llama tal como esta ahora (con su pelaje y sus
 * accesorios, sin las chispitas) en `argb`, agrandada x2 si entra en
 * max_w x max_h. Devuelve false si todavia no se dibujo nada. */
bool llama_avatar_head(uint32_t *argb, int max_w, int max_h, int *w, int *h)
{
    const int rows = 41;
    int x0 = G, x1 = -1, y0 = G, y1 = -1;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < G; x++) {
            uint8_t c = s_grid[y * G + x];
            if (c && (c < P_ACC0 || c > P_ACC3) && !(s_sparkle_cells[y] >> x & 1)) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < 0) {
        return false;
    }
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    int k = bw * 2 <= max_w && bh * 2 <= max_h ? 2 : 1;
    if (bw * k > max_w) bw = max_w / k;
    if (bh * k > max_h) bh = max_h / k;
    *w = bw * k;
    *h = bh * k;
    for (int y = 0; y < *h; y++) {
        for (int x = 0; x < *w; x++) {
            uint8_t c = s_grid[(y0 + y / k) * G + x0 + x / k];
            if (s_sparkle_cells[y0 + y / k] >> (x0 + x / k) & 1) {
                c = 0;   /* las estrellitas no son parte de la cabeza */
            }
            uint32_t v = 0;
            if (c && (c < P_ACC0 || c > P_ACC3)) {
                uint16_t p = s_pal[c];
                uint32_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
                v = 0xff000000u | (r * 255 / 31) << 16 | (g * 255 / 63) << 8 | (b * 255 / 31);
            }
            argb[y * *w + x] = v;
        }
    }
    return true;
}

/* Abre la rueda de la varita sobre la cara (el "Disfraz" del menu de nubes). */
void llama_avatar_open_wheel(void)
{
    if (s_wbtn && !s_wov) {
        wheel_open(lv_obj_get_parent(s_wbtn));
    }
}
