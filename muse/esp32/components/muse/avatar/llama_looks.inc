/*
 * Pelajes, accesorios y combinaciones ("looks") de la llama. Lo usa
 * muse_pixel.c. Para sumar un diseno alcanza con editar este archivo.
 *
 * Coordenadas: las del sprite de 192x192 (llama_sprite.inc). La cabeza mira a
 * la derecha: ojo cercano en (121,50), ojo lejano en (146,48), boca en
 * (140,65), orejas en x 102..116 y 139..150 (puntas en y 5), cuello en y 76..86.
 */

/* ---- pelajes -------------------------------------------------------------
 * Recolorean la lana del sprite (los colores calidos y saturados): tono nuevo
 * (-1 deja el original), saturacion y brillo en porcentaje y un aclarado
 * fijo (0..255). La cara crema, los ojos, el rosa de las orejas y las pezunas
 * no cambian. */
typedef struct {
    const char *name;
    int16_t hue;
    uint8_t sat_pct, val_pct, lift;
} llama_skin_t;

static const llama_skin_t LLAMA_SKINS[] = {
    { "caramelo", -1, 100, 100, 0 },
    { "nieve", 38, 16, 108, 40 },
    { "chocolate", 22, 92, 60, 0 },
    { "plata", 220, 8, 98, 18 },
    { "rosa", 342, 42, 108, 14 },
    { "menta", 158, 38, 104, 10 },
    { "lavanda", 262, 34, 106, 14 },
};
#define LLAMA_NSKINS ((int)(sizeof LLAMA_SKINS / sizeof LLAMA_SKINS[0]))

/* ---- colores de los accesorios -------------------------------------------
 * Cada letra de los dibujos es un color de esta tabla; '.' es transparente. */
static const char LLAMA_ACC_CHARS[] = "kwyorbpPqgtcdsLRC";
static const uint32_t LLAMA_ACC_RGB[] = {
    0x2b1a1e, /* k contorno */
    0xfffaf0, /* w blanco */
    0xffd23f, /* y amarillo */
    0xd99a1e, /* o dorado oscuro */
    0xe8394a, /* r rojo rubi */
    0x3d8bff, /* b azul */
    0xff8fb4, /* p rosa */
    0xffc6da, /* P rosa claro */
    0xd9567f, /* q rosa oscuro */
    0x5cc96b, /* g verde */
    0x2fc4c9, /* t turquesa */
    0x9b6bff, /* c violeta */
    0x23202f, /* d cristal oscuro */
    0x9fc4ff, /* s brillo */
    0xfff1d6, /* L lana de la bufanda, clara */
    0xe0464f, /* R lana de la bufanda, roja */
    0x9e2a35, /* C bufanda, sombra */
};
#define LLAMA_NACC_COLORS ((int)(sizeof LLAMA_ACC_RGB / sizeof LLAMA_ACC_RGB[0]))

/* ---- accesorios ----------------------------------------------------------
 * Dibujos de pixel art: w x h celdas de sc x sc pixeles del sprite, con la
 * esquina de arriba a la izquierda en (x, y). Se mueven con la llama.
 * Los que tienen rows == NULL se dibujan por codigo (la bufanda, que sigue
 * la forma del cuello). */
enum {
    ACC_GORRO = 1u << 0,
    ACC_CORONA = 1u << 1,
    ACC_MONO = 1u << 2,
    ACC_FLOR = 1u << 3,
    ACC_ANTEOJOS = 1u << 4,
    ACC_BUFANDA = 1u << 5,
};

typedef struct {
    const char *name;
    uint32_t bit;
    int16_t x, y;
    uint8_t sc, w, h;
    const char *rows;
} llama_acc_t;

static const llama_acc_t LLAMA_ACCS[] = {
    /* Gorro de fiesta, entre las orejas. */
    { "gorro", ACC_GORRO, 117, 0, 2, 11, 11,
      "....www...."
      ".....k....."
      "....ktk...."
      "....kyk...."
      "...kttck..."
      "...kccck..."
      "..kccycck.."
      "..ktttttk.."
      ".ktttyttck."
      ".kcccccccck"
      "kkkkkkkkkkk" },
    /* Corona. */
    { "corona", ACC_CORONA, 120, 9, 2, 9, 6,
      "y...y...y"
      "yy.yyy.yy"
      "yyyyyyyyy"
      "yryybyyry"
      "yyyyyyyyy"
      "ooooooooo" },
    /* Mono en la oreja lejana. */
    { "mono", ACC_MONO, 137, 15, 2, 9, 5,
      "kk.....kk"
      "kPkk.kkpk"
      "kpPpqpppk"
      "kppkk.kpk"
      "kk.....kk" },
    /* Flor en la oreja cercana. */
    { "flor", ACC_FLOR, 99, 17, 2, 7, 7,
      "..p.p.."
      ".pPpPp."
      "pPyyyPp"
      ".pyoyp."
      "pPyyyPp"
      ".pPpPp."
      "..p.p.." },
    /* Anteojos de sol, sobre los dos ojos (tapan el parpadeo). */
    { "anteojos", ACC_ANTEOJOS, 106, 44, 2, 24, 6,
      "...kkkkkkkkkk....kkkkkk."
      "kkkkdsddddddkkkkkkdsddkk"
      "...ksdddddddk....kddddk."
      "...kddddddddk....kddddk."
      "....kddddddk......kddk.."
      ".....kkkkkk.......kk...." },
    /* Bufanda a rayas, dibujada por codigo. */
    { "bufanda", ACC_BUFANDA, 0, 0, 0, 0, 0, NULL },
};
#define LLAMA_NACCS ((int)(sizeof LLAMA_ACCS / sizeof LLAMA_ACCS[0]))

/* ---- looks: lo que recorre el triple toque --------------------------------
 * Pelaje (indice en LLAMA_SKINS) y accesorios (suma de ACC_*). */
typedef struct {
    uint8_t skin;
    uint32_t accs;
} llama_look_t;

static const llama_look_t LLAMA_LOOKS[] = {
    { 0, 0 },
    { 0, ACC_BUFANDA },
    { 0, ACC_GORRO },
    { 1, ACC_CORONA },
    { 4, ACC_MONO },
    { 2, ACC_ANTEOJOS | ACC_BUFANDA },
    { 5, ACC_FLOR },
    { 6, ACC_CORONA | ACC_ANTEOJOS },
    { 3, ACC_BUFANDA | ACC_MONO },
};
#define LLAMA_NLOOKS ((int)(sizeof LLAMA_LOOKS / sizeof LLAMA_LOOKS[0]))
