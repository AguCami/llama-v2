/*
 * Pelajes, accesorios y combinaciones ("looks") de la llama. Lo usa
 * muse_pixel.c. Para sumar un diseno alcanza con editar este archivo.
 *
 * La llama se dibuja en una grilla de 64x64 celdas. Coordenadas de la cabeza,
 * que se mueven y giran con ella (en pantalla quedan HEAD_DROP celdas mas
 * abajo): centro (32,21), ojos en (26,21) y (38,21), hocico en (32,27),
 * orejas con base en (22,13) y (42,13), copete en (32,10). Las patas apoyan
 * en y 61.
 */

/* ---- pelajes -------------------------------------------------------------
 * El color de la lana: de el salen las cuatro luces y el contorno. La cara
 * crema, los ojos y el rosa de las orejas no cambian. */
typedef struct {
    const char *name;
    uint32_t wool;
    uint8_t nivel;      /* premio de la mascota: se gana en ese nivel (0: siempre esta) */
} llama_skin_t;

static const llama_skin_t LLAMA_SKINS[] = {
    { "caramelo", 0xd58a45, 0 },
    { "nieve", 0xf2ebe0, 0 },
    { "chocolate", 0x7d4b2c, 0 },
    { "plata", 0xb6b9c6, 0 },
    { "rosa", 0xf2a3bf, 0 },
    { "menta", 0x92d9c2, 0 },
    { "lavanda", 0xbda2ea, 0 },
    { "dorado", 0xf2c14e, 3 },
    { "galaxia", 0x6b6fd8, 5 },
};
#define LLAMA_NSKINS ((int)(sizeof LLAMA_SKINS / sizeof LLAMA_SKINS[0]))

/* ---- colores de los accesorios -------------------------------------------
 * Cada letra de los dibujos es un color de esta tabla; '.' es transparente.
 * Las mayusculas que no estan aca (E, W, M, T, O, B, H) son de la cara. */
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
 * Dibujos de w x h celdas con la esquina de arriba a la izquierda en (x, y),
 * en coordenadas de la cabeza (frame CABEZA) o de la cara, que ademas se corre
 * cuando la llama mira a un costado (frame CARA). La bufanda (rows == NULL) se
 * dibuja por codigo alrededor del cuello. */
enum {
    ACC_GORRO = 1u << 0,
    ACC_CORONA = 1u << 1,
    ACC_MONO = 1u << 2,
    ACC_FLOR = 1u << 3,
    ACC_ANTEOJOS = 1u << 4,
    ACC_BUFANDA = 1u << 5,
    ACC_ESTRELLA = 1u << 6,
    ACC_CORAZON = 1u << 7,
    ACC_AUREOLA = 1u << 8,
};
enum { FRAME_CABEZA, FRAME_CARA };

typedef struct {
    const char *name;
    uint32_t bit;
    uint8_t frame;
    int8_t x, y;
    uint8_t w, h;
    const char *rows;
    uint8_t nivel;      /* premio de la mascota: se gana en ese nivel (0: siempre esta) */
} llama_acc_t;

static const llama_acc_t LLAMA_ACCS[] = {
    /* Gorro de fiesta, sobre el copete. */
    { "gorro de fiesta", ACC_GORRO, FRAME_CABEZA, 29, -1, 7, 9,
      "...w..."
      "..www.."
      "...k..."
      "..ktk.."
      "..kyk.."
      ".kttck."
      ".kccyk."
      "kttyttk"
      "kkkkkkk", 0 },
    /* Corona. */
    { "corona", ACC_CORONA, FRAME_CABEZA, 28, 3, 9, 5,
      "y...y...y"
      "yy.yyy.yy"
      "yyyyyyyyy"
      "yrybybyry"
      "ooooooooo", 0 },
    /* Mono en la oreja derecha. */
    { "lazo", ACC_MONO, FRAME_CABEZA, 40, 8, 7, 4,
      "kk...kk"
      "kPpkpPk"
      "kppkppk"
      "kk...kk", 0 },
    /* Flor en la oreja izquierda. */
    { "flor", ACC_FLOR, FRAME_CABEZA, 17, 8, 5, 5,
      ".p.p."
      "ppypp"
      ".yoy."
      "ppypp"
      ".p.p.", 0 },
    /* Anteojos de sol, sobre los dos ojos. */
    { "anteojos", ACC_ANTEOJOS, FRAME_CARA, 21, 18, 23, 5,
      "..kkkkkkk.....kkkkkkk.."
      "kkkdsdddkkkkkkkdsdddkkk"
      "..ksddddk.....ksddddk.."
      "..kdddddk.....kdddddk.."
      "...kkkkk.......kkkkk...", 0 },
    /* Bufanda a rayas, dibujada por codigo. */
    { "bufanda", ACC_BUFANDA, FRAME_CABEZA, 0, 0, 0, 0, NULL, 0 },
    /* Premios de la mascota (llama_mascota.c). */
    /* Estrella, como hebilla arriba a la derecha. */
    { "estrella", ACC_ESTRELLA, FRAME_CABEZA, 35, 4, 7, 7,
      "...k..."
      "..kyk.."
      "kkkyykk"
      "kyyywyk"
      ".kyyyk."
      "kyykyyk"
      "kk...kk", 2 },
    /* Corazon en la oreja izquierda. */
    { "corazon", ACC_CORAZON, FRAME_CABEZA, 17, 8, 7, 6,
      ".kk.kk."
      "kpPkppk"
      "kpPppqk"
      ".kpppk."
      "..kqk.."
      "...k...", 4 },
    /* Aureola que flota arriba de la cabeza. */
    { "aureola", ACC_AUREOLA, FRAME_CABEZA, 26, 1, 13, 3,
      "..yyyyyyyyy.."
      "yyw.......wyy"
      "..yyyyyyyyy..", 6 },
};
#define LLAMA_NACCS ((int)(sizeof LLAMA_ACCS / sizeof LLAMA_ACCS[0]))

/* Lo que se gana en cada nivel, para que la llama lo cuente. */
static const struct {
    uint8_t nivel;
    const char *premio;
} LLAMA_PREMIOS[] = {
    { 2, "una estrella para la cabeza" },
    { 3, "el pelaje dorado" },
    { 4, "un corazon para la oreja" },
    { 5, "el pelaje galaxia" },
    { 6, "una aureola brillante" },
};

/* ---- looks ----------------------------------------------------------------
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
