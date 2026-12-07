/*
 * Llama: el avatar propio de este gadget, en lugar del personaje por defecto
 * del SDK (que es de Meta y no esta cubierto por la licencia Apache).
 *
 * El dibujo base es una ilustracion generada con Higgsfield, reducida a un
 * sprite de 192x192 con 63 colores (llama_sprite.inc, que genera
 * muse/tools/gen_llama_sprite.py). Encima, por codigo:
 *   - respiracion, saltito al acariciarla y temblor en error;
 *   - parpadeo, ojos cerrados al dormir y ojos felices (^ ^);
 *   - boca que se abre con el nivel de la voz al hablar;
 *   - particulas del color de cada estado (motas que suben en reposo, que se
 *     juntan al escuchar, puntos que orbitan al pensar, chispas al hablar,
 *     "z" al apagarse) y, al arrancar, la llama se arma punto por punto.
 *
 * Tres estilos de dibujo, con LLAMA_STYLE (en el simulador tambien con la
 * variable de entorno LLAMA_STYLE):
 *   0 nitido: el sprite a resolucion completa;
 *   1 particulas: puntos de 2x2 pixeles separados, que titilan;
 *   2 pixeles: bloques de 4x4 con el borde marcado.
 *
 * Pelajes y accesorios intercambiables (llama_looks.inc): un triple toque
 * sobre la llama pasa al look siguiente y queda guardado. En el simulador
 * tambien con LLAMA_LOOK=n, o LLAMA_SKIN=n y LLAMA_ACC=mascara.
 *
 * Interfaz: muse_pixel.h, incluida muse_pixel_cell_rgb565 (opcional), que
 * aca devuelve una firma por celda para que la interfaz sepa que redibujar.
 */
#include "muse_pixel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "muse_state.h"
#include "llama_sprite.inc"
#include "llama_looks.inc"

#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

#ifndef LLAMA_STYLE
#define LLAMA_STYLE 0
#endif

enum { STYLE_SMOOTH = 0, STYLE_PARTICLES = 1, STYLE_PIXELS = 2 };

#define S LLAMA_S
#define TAU 6.2831853f

/* Colores agregados detras de los del sprite. */
enum {
    P_DARK = LLAMA_NPAL, /* contorno y ojos cerrados */
    P_LID,               /* lana, para el parpado */
    P_MOUTH,
    P_TONGUE,
    P_X0,                /* colores de los accesorios (LLAMA_ACC_RGB) */
    P_ACC0 = P_X0 + LLAMA_NACC_COLORS,              /* acento del estado, de claro ... */
    P_ACC1,
    P_ACC2,
    P_ACC3,              /* ... a oscuro */
    P_COUNT,
};

/* Ojos y boca en coordenadas del sprite (medidos sobre la ilustracion). */
static const struct { int cx, cy, rx, ry; } EYES[2] = { { 121, 50, 7, 6 }, { 146, 48, 4, 5 } };
#define MOUTH_X 140
#define MOUTH_Y 65
#define HEAD_X 130
#define HEAD_Y 45
#define BODY_X 100
#define BODY_Y 120
#define FEET_Y 186   /* donde apoyan las patas */
#define HIPS_Y 158   /* donde empiezan las patas */
#define NECK_Y 98    /* debajo de esto la cabeza ya no mueve el cuello */

#define NPART 24
typedef struct {
    float x, y;     /* centro, en coordenadas del sprite */
    float r;        /* radio */
    uint8_t c;      /* color */
} part_t;

static uint16_t s_pal[P_COUNT];
static uint16_t s_dim[P_COUNT];
static uint32_t s_pal_gen;   /* cambia con la paleta: la interfaz redibuja todo */
static uint32_t s_bg = 0x000000;
static int s_size = 192;
static int s_style = LLAMA_STYLE;

/* Look actual: pelaje y accesorios. */
static int s_look = 0;
static int s_skin = 0;
static uint32_t s_accs = 0;
static uint8_t s_acc_idx[128]; /* letra del dibujo -> color de la paleta */
static float s_look_t = -10;  /* cuando cambio el look, para el destello */

/*
 * Movimiento del cuadro, en pixeles del sprite. No se mueve el dibujo entero
 * sino cada parte por separado, con un campo de desplazamiento suave (ver
 * displace): cabeza y cuello, orejas, cola, patas, respiracion del cuerpo y
 * aplastarse/estirarse al saltar.
 */
typedef struct {
    float gx, gy;        /* todo el cuerpo */
    float k;             /* estirar (+) o aplastar (-) desde las patas */
    float kb;            /* respiracion: estira el cuerpo sobre las patas */
    float hx, hy, tilt;  /* cabeza: corrimiento e inclinacion (en la punta) */
    float e1, e2, ey;    /* orejas: cercana, lejana y vertical */
    float tail, tail_y;  /* cola */
    float leg[4];        /* patas levantadas */
} mot_t;

/* Estado del cuadro, que calcula muse_pixel_render y usa muse_pixel_scale. */
static struct {
    muse_mode_t mode;
    float t;
    mot_t m;
    float blink;         /* 0 abiertos .. 1 cerrados */
    int eyes;            /* 0 normales, 1 dormidos (u), 2 felices (^) */
    float mouth;         /* 0 cerrada .. 1 bien abierta */
    float build;         /* 1 entera; menos, armandose al arrancar */
    bool dim;
    part_t part[NPART];
    int nparts;
    uint32_t frame;
} f;

/* Filas del sprite ya compuestas (con parpados, boca, accesorios y
 * particulas). muse_pixel_scale puede correr en dos hilos de dibujo a la vez,
 * asi que compone en su propio buffer; este cache es solo de
 * muse_pixel_cell_rgb565, que corre en la tarea de la interfaz. */
#define NCACHE 8
static uint8_t s_cache[NCACHE][S];
static int s_cache_y[NCACHE] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static uint32_t s_cache_frame[NCACHE];

/* El sprite con ojos, boca y accesorios del cuadro, antes de moverlo. */
static uint8_t s_src[S * S];

static const uint32_t ACCENT[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT] = 0xfff4dc,
    [MUSE_MODE_IDLE] = 0xf0be41,      /* mostaza, como la manta */
    [MUSE_MODE_LISTENING] = 0x3fc6b0, /* turquesa */
    [MUSE_MODE_THINKING] = 0xe0609a,  /* rosa */
    [MUSE_MODE_SPEAKING] = 0xff8a4c,  /* naranja */
    [MUSE_MODE_ERROR] = 0xe04646,
    [MUSE_MODE_OFF] = 0x8d88d6,
};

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
    s_dim[i] = to565(scale_rgb(rgb, dim * 0.62f));
}

/* ---- pelajes ------------------------------------------------------------ */

static void rgb_to_hsv(uint32_t rgb, float *h, float *s, float *v)
{
    float r = (rgb >> 16 & 0xff) / 255.0f, g = (rgb >> 8 & 0xff) / 255.0f, b = (rgb & 0xff) / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
    *v = mx;
    *s = mx > 0 ? d / mx : 0;
    if (d <= 0) {
        *h = 0;
    } else if (mx == r) {
        *h = 60 * fmodf((g - b) / d + 6, 6);
    } else if (mx == g) {
        *h = 60 * ((b - r) / d + 2);
    } else {
        *h = 60 * ((r - g) / d + 4);
    }
}

static uint32_t hsv_to_rgb(float h, float s, float v)
{
    float c = v * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = v - c, r, g, b;
    int i = (int)(h / 60) % 6;
    r = i == 0 || i == 5 ? c : i == 1 || i == 4 ? x : 0;
    g = i == 1 || i == 2 ? c : i == 0 || i == 3 ? x : 0;
    b = i == 3 || i == 4 ? c : i == 2 || i == 5 ? x : 0;
    return (uint32_t)lrintf((r + m) * 255) << 16 | (uint32_t)lrintf((g + m) * 255) << 8 | (uint32_t)lrintf((b + m) * 255);
}

/* La lana son los colores calidos, saturados y no muy oscuros. */
static uint32_t skin_color(uint32_t rgb)
{
    const llama_skin_t *sk = &LLAMA_SKINS[s_skin];
    if (sk->hue < 0 && sk->sat_pct == 100 && sk->val_pct == 100 && !sk->lift) {
        return rgb;
    }
    float h, s, v;
    rgb_to_hsv(rgb, &h, &s, &v);
    if (h < 12 || h > 48 || s < 0.38f || v < 0.45f) {
        return rgb;
    }
    if (sk->hue >= 0) {
        h = sk->hue;
    }
    s = fminf(1, s * sk->sat_pct / 100.0f);
    v = fminf(1, v * sk->val_pct / 100.0f + sk->lift / 255.0f);
    return hsv_to_rgb(h, s, v);
}

static void build_palette(muse_mode_t mode, bool dim)
{
    float k = dim ? 0.55f : 1.0f;
    s_pal_gen++;
    s_pal[0] = s_dim[0] = to565(s_bg);
    for (int i = 1; i < LLAMA_NPAL; i++) {
        set_color(i, skin_color(LLAMA_PAL[i]), k);
    }
    for (int i = 0; i < LLAMA_NACC_COLORS; i++) {
        set_color(P_X0 + i, LLAMA_ACC_RGB[i], k);
        s_acc_idx[(uint8_t)LLAMA_ACC_CHARS[i]] = (uint8_t)(P_X0 + i);
    }
    set_color(P_DARK, 0x3a2418, k);
    set_color(P_LID, 0xf9dcad, k);
    set_color(P_MOUTH, 0x6e2230, k);
    set_color(P_TONGUE, 0xf28c98, k);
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

/* ---- particulas de cada estado ------------------------------------------ */

static void head_offset(float y, float *dx, float *dy);
static void build_source(void);

static void add_part(float x, float y, float r, uint8_t c)
{
    if (f.nparts < NPART && r > 0.2f) {
        f.part[f.nparts++] = (part_t){ x, y, r, c };
    }
}

static void place_particles(const muse_pose_t *p)
{
    f.nparts = 0;
    float hdx, hdy;
    head_offset(HEAD_Y, &hdx, &hdy);
    float t = p->t, mt = p->mode_t;
    switch (p->mode) {
    case MUSE_MODE_IDLE:
        /* Motas que suben despacio alrededor del cuerpo. */
        for (int i = 0; i < 10; i++) {
            float ph = frac(t * 0.12f + i * 0.137f);
            float side = (i & 1) ? 1.0f : -1.0f;
            float x = BODY_X + side * (64 + 14 * sinf(i * 2.1f)) + 6 * sinf(t * 1.3f + i);
            float y = 180 - ph * 170;
            add_part(x, y, 1.6f * sinf(ph * 3.14159f) + 0.4f, i % 3 ? P_ACC1 : P_ACC0);
        }
        break;
    case MUSE_MODE_LISTENING:
        /* Anillo que se cierra hacia la cabeza, al ritmo de la voz. */
        for (int i = 0; i < 16; i++) {
            float a = i * TAU / 16 + t * 0.6f;
            float ph = frac(t * 0.8f + (i & 3) * 0.25f);
            float rad = 92 - 50 * ph;
            add_part(HEAD_X + rad * cosf(a), HEAD_Y + 10 + rad * 0.9f * sinf(a), 1.2f + 2.0f * p->level, ph < 0.5f ? P_ACC0 : P_ACC1);
        }
        break;
    case MUSE_MODE_THINKING:
        /* Tres puntos que orbitan sobre la cabeza y motas en espiral. */
        for (int i = 0; i < 3; i++) {
            float a = t * 2.4f + i * TAU / 3;
            add_part(HEAD_X + 30 * cosf(a), 8 + 6 * sinf(a), 3.2f + sinf(a) * 0.8f, P_ACC1);
        }
        for (int i = 0; i < 10; i++) {
            float ph = frac(t * 0.35f + i * 0.1f);
            float a = ph * TAU * 1.5f + i;
            add_part(HEAD_X + (30 + 50 * ph) * cosf(a), HEAD_Y + 10 + (30 + 50 * ph) * 0.8f * sinf(a), 1.6f * (1 - ph) + 0.3f,
                     i & 1 ? P_ACC0 : P_ACC2);
        }
        break;
    case MUSE_MODE_SPEAKING:
        /* Chispas que salen de la boca, mas con mas volumen. */
        for (int i = 0; i < 14; i++) {
            float ph = frac(t * 0.9f + i * 0.071f);
            /* Mira a la derecha: las chispas salen hacia ese lado. */
            float a = -1.1f + (i % 7) * 0.32f + (i < 7 ? 0 : 0.16f);
            float rad = 8 + ph * (30 + 30 * p->level);
            add_part(MOUTH_X + hdx + rad * cosf(a), MOUTH_Y + hdy + rad * 0.7f * sinf(a), (1.8f + 1.5f * p->level) * (1 - ph),
                     ph < 0.4f ? P_ACC0 : P_ACC1);
        }
        break;
    case MUSE_MODE_ERROR:
        for (int i = 0; i < 10; i++) {
            float ph = frac(t * 0.5f + i * 0.1f);
            add_part(30 + i * 14 + 4 * sinf(i * 3.1f), 10 + ph * 175, 1.4f, P_ACC1);
        }
        break;
    case MUSE_MODE_OFF:
        /* Zzz: tres puntos que suben en diagonal desde la cabeza. */
        for (int i = 0; i < 3; i++) {
            float ph = frac(mt * 0.4f + i / 3.0f);
            add_part(152 + hdx + ph * 30, 34 + hdy - ph * 30, 1.5f + 2.5f * ph, P_ACC0);
        }
        break;
    case MUSE_MODE_BOOT:
    default:
        break;
    }
    if (p->happy > 0.05f) {
        /* Al acariciarla: chispitas que saltan de las mejillas. */
        for (int i = 0; i < 8 && f.nparts < NPART; i++) {
            float ph = frac(t * 1.2f + i * 0.125f);
            float side = i & 1 ? 1.0f : -1.0f;
            add_part(HEAD_X + hdx + side * (22 + 26 * ph), 62 + hdy - 40 * ph, 2.2f * (1 - ph) * p->happy, P_TONGUE);
        }
    }
    if (t - s_look_t < 0.9f) {
        /* Look nuevo: destello de estrellitas alrededor de la cabeza. */
        float ph = (t - s_look_t) / 0.9f;
        for (int i = 0; i < 10 && f.nparts < NPART; i++) {
            float a = i * TAU / 10 + ph;
            float rad = 20 + 45 * ph;
            add_part(HEAD_X + rad * cosf(a), HEAD_Y + rad * sinf(a), 2.8f * (1 - ph) + 0.4f, P_ACC0);
        }
    }
}

/* ---- looks ---------------------------------------------------------------- */

static void apply_look(int look)
{
    s_look = ((look % LLAMA_NLOOKS) + LLAMA_NLOOKS) % LLAMA_NLOOKS;
    s_skin = LLAMA_LOOKS[s_look].skin % LLAMA_NSKINS;
    s_accs = LLAMA_LOOKS[s_look].accs;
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
#ifndef ESP_PLATFORM
    const char *e;
    if ((e = getenv("LLAMA_LOOK")) && *e) {
        apply_look(atoi(e));
    }
    if ((e = getenv("LLAMA_SKIN")) && *e) {
        s_skin = atoi(e) % LLAMA_NSKINS;
    }
    if ((e = getenv("LLAMA_ACC")) && *e) {
        s_accs = (uint32_t)strtoul(e, NULL, 0);
    }
#endif
}

static void save_look(void)
{
#ifdef ESP_PLATFORM
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "look", (uint8_t)s_look);
        nvs_commit(h);
        nvs_close(h);
    }
#endif
}

/* Tres toques seguidos (cada uno sube muse_state_happy_seq) cambian el look. */
static bool check_triple_tap(float t)
{
    static uint32_t last_seq;
    static bool seq_init;
    static float taps[3] = { -10, -10, -10 };
    uint32_t seq = muse_state_happy_seq();
    if (!seq_init) {
        last_seq = seq;
        seq_init = true;
        return false;
    }
    if (seq == last_seq) {
        return false;
    }
    last_seq = seq;
    taps[0] = taps[1];
    taps[1] = taps[2];
    taps[2] = t;
    if (taps[2] - taps[0] < 1.5f) {
        taps[0] = taps[1] = taps[2] = -10;
        return true;
    }
    return false;
}

/* ---- movimiento ------------------------------------------------------------ */

static inline float sstep(float a, float b, float v)
{
    float u = (v - a) / (b - a);
    u = u < 0 ? 0 : (u > 1 ? 1 : u);
    return u * u * (3 - 2 * u);
}

/* 0 -> 1 -> 0 mientras u va de 0 a 1. */
static inline float bump(float u)
{
    return u <= 0 || u >= 1 ? 0 : sinf(3.14159f * u);
}

/* Un salto en la fase ph (0..1) de altura h: se aplasta al tomar envion y al
 * caer, se estira en el aire y encoge las patas. */
static void hop(mot_t *m, float ph, float h)
{
    float air = bump(ph);
    float ground = 1 - air;
    m->gy -= h * air;
    m->k += (h / 10) * (0.045f * air - 0.07f * ground * ground * ground * ground);
    for (int i = 0; i < 4; i++) {
        m->leg[i] += 0.25f * h * air;
    }
    m->e1 += 0.25f * h * air;
    m->e2 += 0.25f * h * air;
}

static void animate(const muse_pose_t *p, muse_mode_t mode, float mt)
{
    mot_t *m = &f.m;
    memset(m, 0, sizeof *m);
    float t = p->t;
    float l = p->level < 0 ? 0 : (p->level > 1 ? 1 : p->level);

    /* Siempre: respira (la cabeza acompana un poco despues), mueve la cola y
     * las orejas despacio. */
    m->kb = 0.012f * sinf(t * 1.9f);
    m->hy = 1.0f * sinf(t * 1.9f - 0.7f);
    m->tail = 2.5f * sinf(t * 1.3f);
    m->tail_y = -0.8f * sinf(t * 2.6f);
    m->e1 = 0.8f * sinf(t * 0.9f);
    m->e2 = 0.8f * sinf(t * 0.9f + 1.0f);

    switch (mode) {
    case MUSE_MODE_IDLE: {
        /* Cada 4.5 s, un gesto: mirar alrededor, mover la cola, sacudir una
         * oreja, un saltito o estirarse. */
        int slot = (int)(t / 4.5f);
        float u = (t - slot * 4.5f) / 1.8f;
        float e = bump(u);
        switch (hash2(slot, 7) % 5) {
        case 0:
            m->tilt += 6 * sinf(TAU * u) * (u < 1);
            m->hx += 1.5f * e;
            break;
        case 1:
            m->tail += 8 * sinf(t * 15) * e;
            m->tail_y -= 2 * e;
            break;
        case 2:
            m->e1 += 4 * sinf(t * 24) * e;
            m->ey -= 1.5f * e;
            break;
        case 3:
            if (u < 1) {
                hop(m, u * 1.8f > 1 ? 0 : u * 1.8f, 7);
            }
            break;
        default:
            m->k += 0.03f * e;
            m->hy -= 3 * e;
            m->tilt -= 2 * e;
            break;
        }
        break;
    }
    case MUSE_MODE_LISTENING:
        /* Atenta: se inclina hacia adelante, levanta las orejas y asiente
         * con la voz. */
        m->hx += 3;
        m->hy += -2 + 1.5f * l * sinf(t * 9);
        m->tilt += 2;
        m->ey -= 2.5f;
        m->e1 -= 2;
        m->e2 += 1;
        break;
    case MUSE_MODE_THINKING:
        /* Mira para arriba y balancea la cabeza. */
        m->tilt += 4.5f * sinf(t * 1.4f);
        m->hy -= 2.5f;
        m->hx -= 1;
        m->tail = 4 * sinf(t * 0.9f);
        m->e1 += 2 * sinf(t * 1.4f);
        break;
    case MUSE_MODE_SPEAKING:
        /* Habla con la cabeza: asiente con la voz y mueve la cola. */
        m->hy += -3 * l + 1.5f * sinf(t * 6);
        m->tilt += 2 * sinf(t * 2.3f) + 2 * l;
        m->tail = 5 * sinf(t * 5);
        m->kb *= 1.5f;
        break;
    case MUSE_MODE_ERROR:
        /* Niega con la cabeza y baja las orejas. */
        if (mt < 1.2f) {
            m->tilt += 7 * sinf(mt * 26) * (1 - mt / 1.2f);
        }
        m->e1 += 2.5f;
        m->e2 += 2.5f;
        m->ey += 1.5f;
        break;
    case MUSE_MODE_OFF:
        /* Dormida: cabeza gacha, orejas caidas, respiracion lenta y honda. */
        m->kb = 0.018f * sinf(t * 0.9f);
        m->hy = 7 + 1.2f * sinf(t * 0.9f - 0.8f);
        m->hx = 4;
        m->tilt = -3;
        m->e1 = 3.5f;
        m->e2 = 3.5f;
        m->ey = 2;
        m->tail = 0.8f * sinf(t * 0.6f);
        break;
    case MUSE_MODE_BOOT:
    default:
        /* Cae desde arriba mientras se arma y rebota al llegar. */
        if (mt < 0.9f) {
            float u = 1 - mt / 0.9f;
            m->gy -= 40 * u * u;
        } else if (mt < 1.5f) {
            hop(m, (mt - 0.9f) / 0.6f, 6);
        }
        break;
    }

    if (p->happy > 0.05f) {
        /* Contenta: salta, mueve la cola rapido y sacude las orejas. */
        float h = p->happy;
        hop(m, frac(t * 2.0f), 10 * h);
        m->tail += 7 * h * sinf(t * 16);
        m->e1 += 2 * h * sinf(t * 12);
        m->tilt += 2 * h * sinf(t * 4);
    }
}

/* Cuanto se corrio un punto de la cabeza (para que las particulas la sigan). */
static void head_offset(float y, float *dx, float *dy)
{
    const mot_t *m = &f.m;
    *dx = m->gx + m->hx + m->tilt * (NECK_Y - y) / 88;
    *dy = m->gy + m->hy - m->kb * (HIPS_Y - y) - m->k * (FEET_Y - y);
}

void muse_pixel_render(const muse_pose_t *p)
{
    float t = p->t, mt = p->mode_t;
    muse_mode_t mode = (unsigned)p->mode < MUSE_MODE_COUNT ? p->mode : MUSE_MODE_IDLE;
    bool dim = mode == MUSE_MODE_OFF;
    bool relook = false;
    if (f.frame == 0) {
        load_look();
    }
    if (check_triple_tap(t)) {
        apply_look(s_look + 1);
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

#ifndef ESP_PLATFORM
    static bool s_env;
    if (!s_env) {
        const char *st = getenv("LLAMA_STYLE");
        if (st && *st >= '0' && *st <= '2') {
            s_style = *st - '0';
        }
        s_env = true;
    }
#endif

    animate(p, mode, mt);

    /* Ojos. */
    float ph = fmodf(t, 3.7f);
    f.blink = ph < 0.18f ? sinf(3.14159f * ph / 0.18f) : 0;
    f.eyes = 0;
    if (mode == MUSE_MODE_OFF) {
        f.eyes = 1;
    } else if (p->happy > 0.3f) {
        f.eyes = 2;
    }

    /* Boca. */
    f.mouth = 0;
    if (mode == MUSE_MODE_SPEAKING) {
        float l = p->level < 0 ? 0 : (p->level > 1 ? 1 : p->level);
        f.mouth = 0.15f + 0.85f * l;
    }

    /* Al arrancar se arma de a puntos. */
    f.build = mode == MUSE_MODE_BOOT ? (mt < 1.6f ? mt / 1.6f : 1) : 1;

    place_particles(p);
    build_source();
}

/* ---- composicion de una fila del sprite --------------------------------- */

static inline void put(uint8_t *s_row, int x, uint8_t c)
{
    if ((unsigned)x < S) {
        s_row[x] = c;
    }
}

/* Bufanda a rayas: tapa el cuello donde hay llama y cuelga una punta. */
static void draw_scarf(uint8_t *s_row, int src)
{
    if (src >= 76 && src <= 85) {
        for (int x = 92; x <= 152; x++) {
            int sx = x;
            if ((unsigned)sx >= S || !s_row[sx]) {
                continue;
            }
            uint8_t c = src == 76 || src == 85 ? P_X0 + 16 : ((x + src) / 4) & 1 ? P_X0 + 15 : P_X0 + 14;
            s_row[sx] = c;
        }
    } else if (src > 85 && src <= 106) {
        int x0 = 122 - (src - 85) / 6, x1 = x0 + 9;
        for (int x = x0; x <= x1; x++) {
            uint8_t c;
            if (src > 102) {
                if ((x - x0) & 1) {
                    continue; /* flecos */
                }
                c = P_X0 + 14;
            } else {
                c = x == x0 || x == x1 ? P_X0 + 16 : (src / 4) & 1 ? P_X0 + 15 : P_X0 + 14;
            }
            put(s_row, x, c);
        }
    }
}

static void draw_accessories(uint8_t *s_row, int src)
{
    if (!s_accs) {
        return;
    }
    for (int i = 0; i < LLAMA_NACCS; i++) {
        const llama_acc_t *a = &LLAMA_ACCS[i];
        if (!(s_accs & a->bit)) {
            continue;
        }
        if (!a->rows) {
            if (a->bit == ACC_BUFANDA) {
                draw_scarf(s_row, src);
            }
            continue;
        }
        int r = src - a->y;
        if (r < 0 || r >= a->h * a->sc) {
            continue;
        }
        const char *row = a->rows + (r / a->sc) * a->w;
        for (int cx = 0; cx < a->w; cx++) {
            uint8_t c = s_acc_idx[(uint8_t)row[cx] & 0x7f];
            if (!c) {
                continue;
            }
            for (int k = 0; k < a->sc; k++) {
                put(s_row, a->x + cx * a->sc + k, c);
            }
        }
    }
}

/* Ojos, boca y accesorios sobre la fila src del sprite, todavia quieto. */
static void overlay_row(uint8_t *s_row, int src)
{
    /* Parpados, ojos cerrados o felices, en coordenadas locales (src). */
    for (int e = 0; e < 2; e++) {
        int cx = EYES[e].cx, cy = EYES[e].cy, rx = EYES[e].rx, ry = EYES[e].ry;
        int d = src - cy;
        if (d < -ry || d > ry + 2) {
            continue;
        }
        float closed = f.eyes ? 1.0f : f.blink;
        if (closed <= 0.02f) {
            continue;
        }
        if (d <= ry) {
            float w = rx * sqrtf(1.0f - (float)(d * d) / (float)(ry * ry)) + 0.5f;
            float lid = cy - ry + 2.0f * ry * closed;
            if (src <= lid) {
                for (int x = (int)(cx - w); x <= (int)(cx + w); x++) {
                    if ((unsigned)x < S && s_row[x]) {
                        s_row[x] = P_LID;
                    }
                }
            }
        }
        if (closed > 0.8f) {
            /* Curva del ojo cerrado: u dormida, ^ feliz. */
            for (int x = cx - rx + 1; x <= cx + rx - 1; x++) {
                float u = (float)(x - cx) / rx;
                float yc = f.eyes == 2 ? cy - 1 + 4.0f * u * u : cy + 3 - 4.0f * u * u;
                if (fabsf(src - yc) < 1.0f && (unsigned)x < S) {
                    s_row[x] = P_DARK;
                }
            }
        }
    }

    /* Boca abierta. */
    if (f.mouth > 0.02f) {
        float rx = 2.5f + 3.0f * f.mouth, ry = 1.0f + 4.5f * f.mouth;
        float d = src - MOUTH_Y;
        if (fabsf(d) <= ry) {
            float w = rx * sqrtf(1.0f - d * d / (ry * ry));
            int cx = MOUTH_X;
            for (int x = (int)(cx - w + 0.5f); x <= (int)(cx + w + 0.5f); x++) {
                if ((unsigned)x < S) {
                    s_row[x] = d > ry * 0.35f ? P_TONGUE : P_MOUTH;
                }
            }
        }
    }

    draw_accessories(s_row, src);
}

static void build_source(void)
{
    memcpy(s_src, LLAMA_PX, sizeof s_src);
    for (int y = 0; y < S; y++) {
        overlay_row(&s_src[y * S], y);
    }
}

/*
 * Fila sy del cuadro: cada punto toma el color del sprite (ya con ojos, boca
 * y accesorios) desde donde lo corre el movimiento. El corrimiento cambia de a
 * poco de una parte a otra, asi el cuello se dobla en vez de cortarse.
 */
static void compose_row(uint8_t *s_row, int sy)
{
    const mot_t *m = &f.m;
    float y = (float)sy;
    float row_dy = m->gy - m->k * (FEET_Y - y) - (y < HIPS_Y ? m->kb * (HIPS_Y - y) : 0);
    float wh_y = sstep(NECK_Y + 2, 68, y);              /* cabeza y cuello */
    float head_dx = m->hx + m->tilt * (NECK_Y - y) / 88;
    float we = y < 28 ? sstep(28, 6, y) : 0;            /* orejas */
    float wt_y = sstep(82, 92, y) * sstep(134, 124, y); /* cola */
    float wl = y > 150 ? sstep(152, 178, y) : 0;        /* patas */
    for (int x = 0; x < S; x++) {
        float dx = m->gx - 0.5f * m->k * (x - BODY_X), dy = row_dy;
        if (wh_y > 0 && x > 86) {
            float w = wh_y * sstep(86, 100, x);
            dx += w * head_dx;
            dy += w * m->hy;
            if (we > 0) {
                dx += we * (x < 125 ? m->e1 : m->e2);
                dy += we * m->ey;
            }
        }
        if (wt_y > 0 && x < 70) {
            float w = wt_y * sstep(68, 42, x);
            dx += w * m->tail;
            dy += w * m->tail_y;
        }
        if (wl > 0) {
            dy -= wl * m->leg[x < 67 ? 0 : x < 92 ? 1 : x < 114 ? 2 : 3];
        }
        int sx = (int)floorf(x - dx + 0.5f), syy = (int)floorf(y - dy + 0.5f);
        s_row[x] = (unsigned)sx < S && (unsigned)syy < S ? s_src[syy * S + sx] : 0;
    }

    /* Particulas (no se mueven con el cuerpo). */
    for (int i = 0; i < f.nparts; i++) {
        const part_t *q = &f.part[i];
        float d = sy - q->y;
        if (fabsf(d) > q->r) {
            continue;
        }
        float w = sqrtf(q->r * q->r - d * d);
        for (int x = (int)(q->x - w + 0.5f); x <= (int)(q->x + w + 0.5f); x++) {
            if ((unsigned)x < S && (!s_row[x] || q->c >= P_ACC0)) {
                s_row[x] = q->c;
            }
        }
    }

}


static inline int clamp_s(int v)
{
    return v < 0 ? 0 : (v >= S ? S - 1 : v);
}

/* Para muse_pixel_cell_rgb565 (tarea de la interfaz). */
static inline const uint8_t *cached_row(int sy)
{
    sy = clamp_s(sy);
    int k = sy % NCACHE;
    if (s_cache_y[k] != sy || s_cache_frame[k] != f.frame) {
        compose_row(s_cache[k], sy);
        s_cache_y[k] = sy;
        s_cache_frame[k] = f.frame;
    }
    return s_cache[k];
}

/* Para muse_pixel_scale: un buffer por llamada, que reusa la fila si se repite. */
typedef struct {
    uint8_t px[S];
    int y;
} rowbuf_t;

static inline const uint8_t *row_at(rowbuf_t *b, int sy)
{
    sy = clamp_s(sy);
    if (b->y != sy) {
        compose_row(b->px, sy);
        b->y = sy;
    }
    return b->px;
}

/* Al arrancar, cada punto aparece cuando le toca. */
static inline bool built(int cx, int cy)
{
    return f.build >= 1 || (hash2(cx, cy) & 0xffff) < (uint32_t)(f.build * 65536);
}

static inline bool twinkles(int cx, int cy)
{
    return ((hash2(cx, cy) >> 8) + (uint32_t)(f.t * 6)) % 23 == 0;
}

/*
 * La interfaz redibuja solo las celdas (de una grilla de 64x64) que cambiaron
 * desde el cuadro anterior. Sin esta funcion mira un solo pixel por celda y
 * se le escapan los detalles finos de este sprite, que dejan restos en
 * pantalla. Aca cada celda devuelve una firma de todo lo que se dibuja en
 * ella: sirve para comparar, no es un color.
 */
uint16_t muse_pixel_cell_rgb565(int cx, int cy)
{
    if ((unsigned)cx >= MUSE_PX_W || (unsigned)cy >= MUSE_PX_H) {
        return 0;
    }
    uint32_t h = (2166136261u ^ s_pal_gen) * 16777619u;
    /* Con margen: los estilos de puntos toman el color del centro de cada
     * punto, que puede caer en la fila o columna de al lado. */
    const int k = S / MUSE_PX_W, m = s_style == STYLE_SMOOTH ? 1 : 2;
    for (int y = cy * k - m; y < cy * k + k + m; y++) {
        const uint8_t *row = cached_row(y);
        for (int x = cx * k - m; x < cx * k + k + m; x++) {
            h = (h ^ row[clamp_s(x)]) * 16777619u;
        }
    }
    if (s_style != STYLE_SMOOTH || f.build < 1) {
        /* Lo que depende del pixel de pantalla: puntos que titilan o que
         * todavia no aparecieron. */
        int P = s_style == STYLE_PARTICLES ? (s_size >= 150 ? 3 : 2) : s_style == STYLE_PIXELS ? 4 : 3;
        int y0 = (cy * s_size + MUSE_PX_H - 1) / MUSE_PX_H, y1 = ((cy + 1) * s_size + MUSE_PX_H - 1) / MUSE_PX_H;
        int x0 = (cx * s_size + MUSE_PX_W - 1) / MUSE_PX_W, x1 = ((cx + 1) * s_size + MUSE_PX_W - 1) / MUSE_PX_W;
        for (int y = y0 / P; y <= (y1 - 1) / P; y++) {
            for (int x = x0 / P; x <= (x1 - 1) / P; x++) {
                uint32_t b = (s_style == STYLE_PARTICLES && twinkles(x, y)) | (uint32_t)built(x, y) << 1;
                h = (h ^ b) * 16777619u;
            }
        }
    }
    return (uint16_t)(h ^ (h >> 16));
}

void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    const int size = s_size;
    const uint16_t bg = s_pal[0];
    rowbuf_t rb = { .y = -1 };
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint16_t *o = dst;
        if (s_style == STYLE_SMOOTH) {
            const uint8_t *row = row_at(&rb, y * S / size);
            for (int x = x0; x <= x1; x++) {
                uint8_t c = row[clamp_s(x * S / size)];
                *o++ = c && built(x / 3, y / 3) ? s_pal[c] : bg;
            }
        } else if (s_style == STYLE_PARTICLES) {
            const int P = size >= 150 ? 3 : 2;
            int cy = y / P, ly = y % P;
            if (ly == P - 1) {
                for (int x = x0; x <= x1; x++) {
                    *o++ = bg;
                }
                continue;
            }
            const uint8_t *row = row_at(&rb, (cy * P + P / 2) * S / size);
            for (int x = x0; x <= x1; x++) {
                int cx = x / P;
                if (x % P == P - 1) {
                    *o++ = bg;
                    continue;
                }
                uint8_t c = row[clamp_s((cx * P + P / 2) * S / size)];
                if (!c || !built(cx, cy)) {
                    *o++ = bg;
                    continue;
                }
                /* Titilan: algunos puntos se apagan un poco, cambiando con el tiempo. */
                bool twinkle = c < P_ACC0 && twinkles(cx, cy);
                *o++ = twinkle ? s_dim[c] : s_pal[c];
            }
        } else {
            const int P = 4;
            int cy = y / P, ly = y % P;
            const uint8_t *row = row_at(&rb, (cy * P + P / 2) * S / size);
            for (int x = x0; x <= x1; x++) {
                int cx = x / P;
                uint8_t c = row[clamp_s((cx * P + P / 2) * S / size)];
                if (!c || !built(cx, cy)) {
                    *o++ = bg;
                } else {
                    *o++ = (x % P == P - 1 || ly == P - 1) ? s_dim[c] : s_pal[c];
                }
            }
        }
    }
}
