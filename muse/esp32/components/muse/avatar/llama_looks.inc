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
 * Las mayusculas que no estan aca (E, W, M, T, O, B, H) son de la cara.
 * Las primeras 17 son las de siempre; las demas salieron de los dibujos de
 * Higgsfield (muse/tools/accesorios/). */
static const char LLAMA_ACC_CHARS[] = "kwyorbpPqgtcdsLRCaefhijlmnuvxzADF";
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
    0xe84fb0, /* a */
    0xb45319, /* e */
    0x005afc, /* f */
    0xf70603, /* h */
    0x0ffa01, /* i */
    0x83bcd8, /* j */
    0x73e90c, /* l */
    0xfa8602, /* m */
    0xf3151e, /* n */
    0xfcf315, /* u */
    0xef120c, /* v */
    0x521b01, /* x */
    0xc20802, /* z */
    0x27b10b, /* A */
    0xa508ec, /* D */
    0x6d7c87, /* F */
};
#define LLAMA_NACC_COLORS ((int)(sizeof LLAMA_ACC_RGB / sizeof LLAMA_ACC_RGB[0]))

/* ---- accesorios ----------------------------------------------------------
 * Dibujos de w x h celdas con la esquina de arriba a la izquierda en (x, y)
 * para la llama clasica y en (nx, ny) para la nueva, en coordenadas de la
 * cabeza (frame CABEZA), de la cara, que ademas se corre cuando la llama mira
 * a un costado (frame CARA), o del cuello, debajo de la cabeza (frame CUELLO).
 * La bufanda (rows == NULL) se dibuja por codigo alrededor del cuello.
 * Son hasta 64: cada uno es un bit de una mascara de 64 bits (se guarda en NVS). */
#define ACC_GORRO (1ull << 0)
#define ACC_CORONA (1ull << 1)
#define ACC_MONO (1ull << 2)
#define ACC_FLOR (1ull << 3)
#define ACC_ANTEOJOS (1ull << 4)
#define ACC_BUFANDA (1ull << 5)
#define ACC_ESTRELLA (1ull << 6)
#define ACC_CORAZON (1ull << 7)
#define ACC_AUREOLA (1ull << 8)
#define ACC_GALERA (1ull << 9)
#define ACC_VAQUERO (1ull << 10)
#define ACC_GORRO_LANA (1ull << 11)
#define ACC_CHEF (1ull << 12)
#define ACC_BRUJA (1ull << 13)
#define ACC_NAVIDAD (1ull << 14)
#define ACC_BOINA (1ull << 15)
#define ACC_GORRA (1ull << 16)
#define ACC_VIKINGO (1ull << 17)
#define ACC_PAJA (1ull << 18)
#define ACC_BIRRETE (1ull << 19)
#define ACC_PIRATA (1ull << 20)
#define ACC_TIARA (1ull << 21)
#define ACC_UNICORNIO (1ull << 22)
#define ACC_CUERNITOS (1ull << 23)
#define ACC_GATO (1ull << 24)
#define ACC_FLORES (1ull << 25)
#define ACC_HONGO (1ull << 26)
#define ACC_CALABAZA (1ull << 27)
#define ACC_PAJARITO (1ull << 28)
#define ACC_ABEJA (1ull << 29)
#define ACC_FEZ (1ull << 30)
#define ACC_MARINERO (1ull << 31)
#define ACC_DETECTIVE (1ull << 32)
#define ACC_CUPCAKE (1ull << 33)
#define ACC_ARCOIRIS (1ull << 34)
#define ACC_NUBE (1ull << 35)
#define ACC_RANA (1ull << 36)
#define ACC_SOMBRERO (1ull << 37)
#define ACC_MARGARITA (1ull << 38)
#define ACC_GIRASOL (1ull << 39)
#define ACC_ROSA (1ull << 40)
#define ACC_HOJA (1ull << 41)
#define ACC_MARIPOSA (1ull << 42)
#define ACC_VAQUITA (1ull << 43)
#define ACC_FRUTILLA (1ull << 44)
#define ACC_CEREZAS (1ull << 45)
#define ACC_LUNA (1ull << 46)
#define ACC_RAYO (1ull << 47)
#define ACC_TREBOL (1ull << 48)
#define ACC_COPO (1ull << 49)
#define ACC_NOTA (1ull << 50)
#define ACC_CARAMELO (1ull << 51)
#define ACC_PLUMA (1ull << 52)
#define ACC_ARO (1ull << 53)
#define ACC_PAJARITA (1ull << 54)
#define ACC_CASCABEL (1ull << 55)
#define ACC_MEDALLA (1ull << 56)
#define ACC_PERLAS (1ull << 57)
#define ACC_HAWAIANO (1ull << 58)
enum { FRAME_CABEZA, FRAME_CARA, FRAME_CUELLO };
/* De cada lugar se usa uno solo a la vez: elegir otro saca el que estaba. */
enum { LUGAR_CABEZA, LUGAR_OREJA_I, LUGAR_OREJA_D, LUGAR_CUELLO, LUGAR_CARA, LUGAR_COUNT };

typedef struct {
    const char *name;
    uint64_t bit;
    uint8_t lugar;
    uint8_t frame;
    int8_t x, y;        /* llama clasica */
    int8_t nx, ny;      /* llama nueva */
    uint8_t w, h;
    const char *rows;
    uint8_t nivel;      /* premio de la mascota: se gana en ese nivel (0: siempre esta) */
} llama_acc_t;

static const llama_acc_t LLAMA_ACCS[] = {
    /* Gorro de fiesta, arriba de la cabeza. */
    { "gorro de fiesta", ACC_GORRO, LUGAR_CABEZA, FRAME_CABEZA, 26, -5, 26, 0, 13, 15,
      "......k......"
      ".....kwk....."
      "....kwwwk...."
      ".....kwwk...."
      ".....kvk....."
      "....kvvvk...."
      "....kuuuk...."
      "...kuuuiik..."
      "...kiiiisk..."
      "..kiiissssk.."
      "..kssssDDDk.."
      ".ksssDDDDaak."
      ".kDDDDaaaaak."
      ".kDaaaaaaaak."
      "..kkkkkkkkk..", 0 },
    /* Corona, arriba de la cabeza. */
    { "corona", ACC_CORONA, LUGAR_CABEZA, FRAME_CABEZA, 25, 0, 25, 5, 15, 10,
      ".......k......."
      "......kyk......"
      "...kkkkykkkk..."
      ".kkyyyynyyyykk."
      "kykkRnyyynRkkyk"
      "kynnnnnynnnnnyk"
      ".kyzzzyyyzzzyk."
      ".knydyynyydynk."
      ".kyyLoyyyoyyyk."
      "..kkkkkkkkkkk..", 0 },
    /* Lazo, en la oreja derecha. */
    { "lazo", ACC_MONO, LUGAR_OREJA_D, FRAME_CABEZA, 38, 6, 40, 14, 11, 8,
      "..k.....k.."
      ".kwkkkkkpk."
      "kppppppppak"
      "kaaaapaaaak"
      ".kapakapqk."
      ".kppakappk."
      ".kpkk.kkpk."
      "..k.....k..", 0 },
    /* Flor, en la oreja izquierda. */
    { "flor", ACC_FLOR, LUGAR_OREJA_I, FRAME_CABEZA, 15, 6, 14, 14, 9, 9,
      "....k...."
      "...kqk..."
      ".kkqqqkk."
      "kqqqqqqqk"
      "kqquuqqqk"
      ".kqquqqk."
      ".kqqqqqk."
      ".kqkkqqk."
      "..k..kk..", 0 },
    /* Anteojos, sobre los ojos. */
    { "anteojos", ACC_ANTEOJOS, LUGAR_CARA, FRAME_CARA, 21, 18, 21, 18, 23, 5,
      "..kkkkkkk.....kkkkkkk.."
      "kkkdsdddkkkkkkkdsdddkkk"
      "..ksddddk.....ksddddk.."
      "..kdddddk.....kdddddk.."
      "...kkkkk.......kkkkk...", 0 },
    /* Bufanda: dibujada por codigo. */
    { "bufanda", ACC_BUFANDA, LUGAR_CUELLO, FRAME_CABEZA, 0, 0, 0, 0, 0, 0, NULL, 0 },
    /* Estrella, hebilla arriba a la derecha. */
    { "estrella", ACC_ESTRELLA, LUGAR_OREJA_D, FRAME_CABEZA, 35, 4, 37, 7, 7, 7,
      "...k..."
      "..kyk.."
      "kkkyykk"
      "kyyywyk"
      ".kyyyk."
      "kyykyyk"
      "kk...kk", 2 },
    /* Corazon, en la oreja izquierda. */
    { "corazon", ACC_CORAZON, LUGAR_OREJA_I, FRAME_CABEZA, 15, 6, 13, 14, 10, 9,
      "...k..kk.."
      "..kakkaak."
      ".kwwaapaak"
      "kaaaaaaaqk"
      ".kaaaaaaqk"
      ".kqaaaaqk."
      "..kqaaqk.."
      "...kqqk..."
      "....kk....", 4 },
    /* Aureola, flota arriba de la cabeza. */
    { "aureola", ACC_AUREOLA, LUGAR_CABEZA, FRAME_CABEZA, 26, 1, 26, 8, 13, 3,
      "..yyyyyyyyy.."
      "yyw.......wyy"
      "..yyyyyyyyy..", 6 },
    /* Galera, arriba de la cabeza. */
    { "galera", ACC_GALERA, LUGAR_CABEZA, FRAME_CABEZA, 25, -4, 25, 1, 15, 14,
      "....kkkkk......"
      "...kFFkkkkk...."
      "..kFkkkkkkkk..."
      "..kkkkkkkkkk..."
      "..kkkkkkkkkk..."
      "..kFkkkkkkkk..."
      "..kFkkkkkkkk..."
      "..kkkkkkkkkk..."
      "..khkkkkkkkk..."
      ".kkhhhhhhhhkk.."
      "kkkhhhhhhhhkkk."
      "kkkkkkkkkkkkkk."
      ".kkkkkkkkkkkk.."
      "....kkkkkk.....", 2 },
    /* Sombrero vaquero, arriba de la cabeza. */
    { "sombrero vaquero", ACC_VAQUERO, LUGAR_CABEZA, FRAME_CABEZA, 22, 0, 22, 5, 21, 10,
      "......kkk...kkk......"
      ".....keookkkeeek....."
      "....keoeeeeeeeeek...."
      "....keeeeeeeeeeek...."
      ".kkkkeeeeeeeeeeek.kk."
      "koeekvveexuxeeevkkeek"
      "keoeevvvvuuuvvvveeeek"
      ".keeeeeeeeeeeeeeeoek."
      "..kkeeeeeeeooooookk.."
      "....kkkkkkkkkkkkk....", 6 },
    /* Gorro de lana, arriba de la cabeza. */
    { "gorro de lana", ACC_GORRO_LANA, LUGAR_CABEZA, FRAME_CABEZA, 25, -3, 25, 2, 15, 13,
      "......kkk......"
      ".....kPwwk....."
      "....kPwwwPk...."
      "....kwPwwPk...."
      "...kkvPxPvk...."
      "..kvwvwvwvwk..."
      "..kvvvvwvvvvk.."
      ".kvvvvwwwvvvvk."
      ".kvvvvvwvvvvvk."
      ".kvwvvwvwvwvvk."
      "kwvwwvwvwvvwvwk"
      "kwvwwvwvwvvwvwk"
      ".kkkkkkkkkkkkk.", 3 },
    /* Gorro de chef, arriba de la cabeza. */
    { "gorro de chef", ACC_CHEF, LUGAR_CABEZA, FRAME_CABEZA, 25, -4, 25, 1, 15, 14,
      "......kkk......"
      "....kkwwwk....."
      "...kwswwwwk...."
      "..kkwwwwwwkkk.."
      ".kwwwwwwwwwwwk."
      "kwwwwwwwwwwwswk"
      "kwwwwwwwwwwwwwk"
      "kswwwswwswwwsk."
      ".ksswswwswssk.."
      "..kssssssssk..."
      "...kwswswwk...."
      "...kwswswwwk..."
      "...kwswswwk...."
      "....kkkkkk.....", 7 },
    /* Sombrero de bruja, arriba de la cabeza. */
    { "sombrero de bruja", ACC_BRUJA, LUGAR_CABEZA, FRAME_CABEZA, 23, -5, 23, 0, 19, 15,
      "..................."
      "..........kkkkk...."
      "........kkDDDDDk..."
      ".......kPPDDDDDDk.."
      ".......kPPDDkkkDDk."
      "......kPDDDck..kk.."
      ".....kDDDDDDck....."
      ".....kDDDDDDck....."
      "....kDDDDDDDDk....."
      "....kDDuuuyyDk....."
      "..kkkccucccycckkk.."
      ".kDDDDDuyyyyDDDDDk."
      "kDDDDDDDDDDDDDDDDDk"
      ".kDDDDDDDDDDDDDDDk."
      "..kkkkkkkkkkkkkkk..", 10 },
    /* Gorro navideno, arriba de la cabeza. */
    { "gorro navideno", ACC_NAVIDAD, LUGAR_CABEZA, FRAME_CABEZA, 25, -4, 25, 1, 15, 14,
      ".......kkkk...."
      ".....kkhhhhk..."
      "....khRhhhhk..."
      "...khRRhhzzhk.."
      "...khRhhzkkhk.."
      "..khhhhhzk.kkk."
      "..khhhhhzk.kwwk"
      "..khhhhzzk.kwsk"
      "..kzhzzzzzkksk."
      ".kwzzzzwzwk.k.."
      "kwwwwwwwwwwk..."
      "kswswwwwwwsk..."
      ".kssssssssk...."
      "..kkkkkkkk.....", 11 },
    /* Boina, arriba de la cabeza. */
    { "boina", ACC_BOINA, LUGAR_CABEZA, FRAME_CABEZA, 25, 3, 25, 8, 15, 7,
      "..............."
      ".....kkkkkk...."
      "...kkhhhhhhkk.."
      "..khhhhhhhzhhk."
      ".khhhhzzzzhkk.."
      "..kkzzzzzzk...."
      "....kkkkkk.....", 0 },
    /* Gorra, arriba de la cabeza. */
    { "gorra", ACC_GORRA, LUGAR_CABEZA, FRAME_CABEZA, 25, 0, 25, 5, 15, 10,
      ".......k......."
      "...kkkkskkkk..."
      "..kfffffffffk.."
      ".kfsfffffffffk."
      ".kfffffffffffk."
      "kfffffffffffffk"
      "kffffsssssffffk"
      ".ksssssssssssk."
      ".ksskkkkkkkssk."
      "..kk.......kk..", 0 },
    /* Casco vikingo, arriba de la cabeza. */
    { "casco vikingo", ACC_VIKINGO, LUGAR_CABEZA, FRAME_CABEZA, 22, -3, 22, 2, 21, 13,
      "..................k.."
      "..k..............kwk."
      ".kwk.....kkk.....kwk."
      "kwwkk..kkwwwkk..kkwwk"
      "kwwwwkkFFwwwFFkkwwwwk"
      ".kwwwFwFFwwwFssFwwwwk"
      ".kwwxwFFFwwwFsFFFwwk."
      "..kkFFssswwwFFFFFkk.."
      "..kkFFFFFPwwFFFFFFk.."
      ".kPPFFFFxwwPxFFFFPPk."
      ".kPPPwPPPPwPPPPwPPPk."
      "..kkwwPPPPkPPPPwPkk.."
      "....kkkkkk.kkkkkk....", 14 },
    /* Sombrero de paja, arriba de la cabeza. */
    { "sombrero de paja", ACC_PAJA, LUGAR_CABEZA, FRAME_CABEZA, 22, 2, 22, 7, 21, 8,
      ".......kkkkkk........"
      "......kyyyyyyk......."
      ".....kyyyyyyyyk......"
      "...kkkyyyyyoyyokkk..."
      "..kyynnnnnnrnnnnyyk.."
      "..kyyyyyyyyxnxnnyyk.."
      "...kkyyyyyyyyyykkk..."
      ".....kkkkkkkkkk......", 4 },
    /* Birrete, arriba de la cabeza. */
    { "birrete", ACC_BIRRETE, LUGAR_CABEZA, FRAME_CABEZA, 23, -1, 23, 4, 19, 11,
      "........kkk........"
      ".....kkkxddkkk....."
      "..kkkddddddddkkkk.."
      ".kxdddddduddddddxk."
      "kxddddddduuuuuuudxk"
      ".kkkxdddddddddxukk."
      "...kdddddddddxxuk.."
      "...kdddddddddkuuk.."
      "....kdddddddxkuuxk."
      ".....kkkkkkkkkuuxk."
      "..............kkk..", 12 },
    /* Sombrero pirata, arriba de la cabeza. */
    { "sombrero pirata", ACC_PIRATA, LUGAR_CABEZA, FRAME_CABEZA, 22, -1, 22, 4, 21, 11,
      "........kkkkk........"
      "......kkyyyyykk......"
      ".....kyykwwwkyyk....."
      ".....kykwkwkwkyyk...."
      ".kkkkykwwwwwwwkykkkk."
      "kykyykkkkwwwwkkkyykyk"
      ".kykkkkkwkkkkkkkkkyk."
      "..kkkhhhhhhhhhhhkkk.."
      ".....kkkkkkkkhhhk...."
      ".............kkkhk..."
      "................k....", 15 },
    /* Tiara, arriba de la cabeza. */
    { "tiara", ACC_TIARA, LUGAR_CABEZA, FRAME_CABEZA, 26, 1, 26, 6, 13, 9,
      "......k......"
      ".....kwk....."
      "...kkwpwkkk.."
      ".kkwwaaawwxk."
      "kwwPwaaawxwwk"
      "kPwswPPPwswPk"
      "kPkkkkkkkkkPk"
      ".kwk.....kPk."
      "..k.......k..", 13 },
    /* Cuerno de unicornio, arriba de la cabeza. */
    { "cuerno de unicornio", ACC_UNICORNIO, LUGAR_CABEZA, FRAME_CABEZA, 29, -3, 29, 2, 7, 13,
      "...k..."
      "..kpk.."
      "..kpk.."
      "..kok.."
      ".koouk."
      ".kuugk."
      ".kuggk."
      ".kggtk."
      ".kwttk."
      "kttbbk."
      "kbbbppk"
      ".kpppk."
      "..kkk..", 20 },
    /* Cuernitos, arriba de la cabeza. */
    { "cuernitos", ACC_CUERNITOS, LUGAR_CABEZA, FRAME_CABEZA, 23, 3, 23, 8, 19, 7,
      "...kk........kk...."
      "..kxRk......kRxk..."
      ".knRnk......kxwrk.."
      "kxnhhCkk...kChhnzk."
      "kxzhhhhxk.khhhhzzk."
      ".kCzzzzk..kzzzzzk.."
      "..kkkkk....kkkkk...", 16 },
    /* Orejas de gato, arriba de la cabeza. */
    { "orejas de gato", ACC_GATO, LUGAR_CABEZA, FRAME_CABEZA, 22, 2, 22, 7, 21, 8,
      ".....kk......kk......"
      "....kkkk....kkkk....."
      "...kkppkkkkkkppkk...."
      "...kkpkkkkkkkkpkk...."
      "....kkkkkkkkkkkk....."
      "...kxxk......kxxk...."
      "....kkk......kkk....."
      ".....k........k......", 8 },
    /* Corona de flores, arriba de la cabeza. */
    { "corona de flores", ACC_FLORES, LUGAR_CABEZA, FRAME_CABEZA, 22, 3, 22, 8, 21, 7,
      "...kk...........kk..."
      "..kppk.........kppk.."
      "..klgukkk.k.kkkwglk.."
      "...kuuuulkpklwwuwk..."
      "....kklgppuppgkkk...."
      "......kkkpkpkk......."
      ".........k.k.........", 13 },
    /* Sombrero hongo, arriba de la cabeza. */
    { "sombrero hongo", ACC_HONGO, LUGAR_CABEZA, FRAME_CABEZA, 23, -1, 23, 4, 19, 11,
      ".......kkkk........"
      ".....kkhhhhkkk....."
      "...kkwwwhhhwwwk...."
      "..khhwhhhhhhwhhk..."
      "..khhhhwwwwhhhhk..."
      ".kwwwhhwwwwhhwwwk.."
      ".khwhhhhhhhhhhwhk.."
      "..kkkLLLLLLLLkkk..."
      "....kLLxLLxLLk....."
      ".....kLLLLLLk......"
      "......kkkkkk.......", 9 },
    /* Calabaza, arriba de la cabeza. */
    { "calabaza", ACC_CALABAZA, LUGAR_CABEZA, FRAME_CABEZA, 25, -3, 25, 2, 15, 13,
      "........k......"
      ".......klk....."
      "......klAk....."
      "...kkklAkkkk..."
      "..kmmmmzmmmmk.."
      ".kmyzmmmmmmmk.."
      ".kmmmmmmmmmmmk."
      "kmmmxymmmxxzmmk"
      "kmmmxmmmmxmzmmk"
      "kmmRmmmmmmRzmk."
      ".kmmmmmmmmzmmk."
      "..kkkmkkmkkkk.."
      ".....k..k......", 17 },
    /* Pajarito, arriba de la cabeza. */
    { "pajarito", ACC_PAJARITO, LUGAR_CABEZA, FRAME_CABEZA, 26, -1, 26, 4, 13, 11,
      ".....kk......"
      "....kyuk....."
      "..kkuuuuk...."
      ".kuuuuuuuk..."
      ".kuLuuuLuuk.."
      "kumuymuumuk.."
      ".kuuuuuuukk.."
      "kuuuyyyyuuuk."
      ".kymyyymyuk.."
      "..kmmkkmmk..."
      "...kk..kk....", 14 },
    /* Antenas de abeja, arriba de la cabeza. */
    { "antenas de abeja", ACC_ABEJA, LUGAR_CABEZA, FRAME_CABEZA, 23, -1, 23, 4, 19, 11,
      "..kkk........kkkk.."
      ".kuuuk......kxuuxk."
      "kxuuuk......kuuuuk."
      ".kkkxxkkkkkkxxkkk.."
      "....kxxuuuuxxk....."
      "...kuuuuuuuuuuk...."
      "..kuuukkkkkkuuuk..."
      ".kxxxk......kxxxk.."
      ".kxuxk......kxuxk.."
      ".kxuxk......kxuxk.."
      "..kkk........kkk...", 17 },
    /* Fez, arriba de la cabeza. */
    { "fez", ACC_FEZ, LUGAR_CABEZA, FRAME_CABEZA, 26, -1, 26, 4, 13, 11,
      "....kkkkk...."
      "..kkxvvvvkk.."
      ".kxvvvkvvvxk."
      ".khhvvvvvkzk."
      ".khRhhhhzkzk."
      "kxhhhhhhzkzxk"
      "kxRhhhhhzkkxk"
      "khhhhhhzzkkzk"
      "khhhhhhzzzzzk"
      ".kkhhhhzzzkk."
      "...kkkkkkk...", 16 },
    /* Gorro marinero, arriba de la cabeza. */
    { "gorro marinero", ACC_MARINERO, LUGAR_CABEZA, FRAME_CABEZA, 23, 2, 23, 7, 19, 8,
      ".......kkkkkk......"
      ".....kkwwwwwwkk...."
      "...kkwwwwwwwwwwkk.."
      "..kwwwwwwwwwwwwwwk."
      "..kwwwwwwwwwwwwwk.."
      "...kffffffffffffk.."
      "....kwwwwwwwwwkk..."
      ".....kkkkkkkkk.....", 5 },
    /* Sombrero de detective, arriba de la cabeza. */
    { "sombrero de detective", ACC_DETECTIVE, LUGAR_CABEZA, FRAME_CABEZA, 23, -1, 23, 4, 19, 11,
      "......kk....kk....."
      ".....keekkkkeek...."
      ".....keeeeeeek....."
      "....kkkCoeCoekkk..."
      "...kCoeoooeooxook.."
      "..kCxeCeeeCoeeCCCk."
      ".keeeeCeoeCoeexooek"
      "..keeeCeoeCoeexCCek"
      "..keeCeeeeeoekkeoek"
      ".keoCeeoeCekk..kkk."
      "..kkkkkkkkk........", 18 },
    /* Cupcake, arriba de la cabeza. */
    { "cupcake", ACC_CUPCAKE, LUGAR_CABEZA, FRAME_CABEZA, 26, -4, 26, 1, 13, 14,
      "......k......"
      ".....kyk....."
      ".....kPk....."
      "......k......"
      "....kkCkk...."
      "...kpqCqqk..."
      ".kkwqqwqqqkk."
      "kpqyqqqqqgqqk"
      "kqqqxqqqxqgqk"
      ".kqqqqqqqqqk."
      ".kmyyyyyyyyk."
      "..kyymymyyk.."
      "..kyymymyyk.."
      "...kkkkkkk...", 13 },
    /* Arcoiris, arriba de la cabeza. */
    { "arcoiris", ACC_ARCOIRIS, LUGAR_CABEZA, FRAME_CABEZA, 22, -1, 22, 4, 21, 11,
      "........kkkkk........"
      ".....kkkhhhhhkkk....."
      "....khhoouuuoohhk...."
      "...khouuuAAAAuuohk..."
      "..khouAttfffttAuohk.."
      "..khuAtfDDDDDftAuhk.."
      ".khmAtfDkkkkkDftAmhk."
      "..kwwxDk.....kDxwwk.."
      ".kwwwwwk.....kwwwwwk."
      "..kwkwk.......kwkwk.."
      "...k.k.........k.k...", 19 },
    /* Nube, arriba de la cabeza. */
    { "nube", ACC_NUBE, LUGAR_CABEZA, FRAME_CABEZA, 23, 0, 23, 5, 19, 10,
      ".......kkkkk......."
      "......kwwwwwk......"
      "...kkkwwwwwwwkkk..."
      "..kwwwwwwwwwwwwwk.."
      ".kwwwwxwwwwxwwwwwk."
      ".kswwwwwwwwwwwwwsk."
      "..ksssksssssksssk.."
      "...kkk.kkskk.kkk..."
      ".......ksssk......."
      "........kkk........", 18 },
    /* Gorro de rana, arriba de la cabeza. */
    { "gorro de rana", ACC_RANA, LUGAR_CABEZA, FRAME_CABEZA, 23, -1, 23, 4, 19, 11,
      "....kk.......kk...."
      "..kkllk....kkllkk.."
      ".klwkwlkkkklwkwwlk."
      ".klwxwllllllwwxwk.."
      "..kllplllllllplk..."
      ".kllllllllllllllk.."
      ".kllggkkkkkkAglllk."
      "kllAkk......kkkglk."
      "klgk..........kAlk."
      ".klk..........klk.."
      "..k............k...", 19 },
    /* Sombrero mexicano, arriba de la cabeza. */
    { "sombrero mexicano", ACC_SOMBRERO, LUGAR_CABEZA, FRAME_CABEZA, 22, -1, 22, 4, 21, 11,
      ".........kkk........."
      "........kuuuk........"
      ".......kuuuuuk......."
      ".......kuuuuuk......."
      "....kkkhhhhhhhkkk...."
      "..kkuuuuuuuuuuuuukk.."
      ".kummmuuuuuuuuummmuk."
      ".kuuuuuuuuuuuuuuuuuk."
      "..kuuuuuuAuAuuuuuuk.."
      "...kkhuuhuuuhuuhkk..."
      ".....kkkkkkkkkkk.....", 20 },
    /* Margarita, en la oreja izquierda. */
    { "margarita", ACC_MARGARITA, LUGAR_OREJA_I, FRAME_CABEZA, 15, 6, 14, 14, 9, 9,
      "....k...."
      "..kkwkk.."
      ".kwwwwwk."
      "kwwuuwwk."
      ".kwwuwwk."
      ".kwwwwwk."
      "..kkkkk.."
      "..klllk.."
      "...kkk...", 0 },
    /* Girasol, en la oreja izquierda. */
    { "girasol", ACC_GIRASOL, LUGAR_OREJA_I, FRAME_CABEZA, 15, 5, 13, 13, 10, 10,
      "....kk...."
      "..kkyykk.."
      ".kyyyyyyk."
      ".kyeeeeyk."
      "kyyeeeeyyk"
      ".kyyeeyyk."
      "..kkyykk.."
      "..kAkkAAk."
      "..kAkAAk.."
      "...k.kk...", 9 },
    /* Rosa, en la oreja derecha. */
    { "rosa", ACC_ROSA, LUGAR_OREJA_D, FRAME_CABEZA, 39, 5, 41, 13, 9, 9,
      "...kkk..."
      "..kRRnkk."
      ".kRnrxnnk"
      "knnnnnRnk"
      ".kRRnRnnk"
      ".knzznnnk"
      ".klnzzzlk"
      ".kllkllk."
      "..kk.kk..", 5 },
    /* Hoja de otono, en la oreja izquierda. */
    { "hoja de otono", ACC_HOJA, LUGAR_OREJA_I, FRAME_CABEZA, 15, 6, 14, 14, 9, 9,
      "........."
      "....k...."
      ".k.kmk.k."
      "kukmmmkuk"
      "kmmmmmmmk"
      ".kvvvvvk."
      ".khhkhhk."
      "..kk.kk.."
      ".........", 5 },
    /* Mariposa, en la oreja derecha. */
    { "mariposa", ACC_MARIPOSA, LUGAR_OREJA_D, FRAME_CABEZA, 38, 5, 40, 13, 11, 9,
      "..........."
      ".kkk...kkk."
      "kbbbkkkbbbk"
      "kbbDbDbDbbk"
      ".kbDDDDDtk."
      "..kbbcbbk.."
      ".kbctctcbk."
      ".kbbkkkbbk."
      "..kk...kk..", 8 },
    /* Vaquita de san antonio, en la oreja derecha. */
    { "vaquita de san antonio", ACC_VAQUITA, LUGAR_OREJA_D, FRAME_CABEZA, 39, 6, 41, 14, 9, 8,
      "..kkkkk.."
      ".khhhhhk."
      ".khhhhhhk"
      "khkhhhkhk"
      "khhhkhhhk"
      ".khkkkhk."
      "..kkkkk.."
      ".........", 3 },
    /* Frutilla, en la oreja izquierda. */
    { "frutilla", ACC_FRUTILLA, LUGAR_OREJA_I, FRAME_CABEZA, 15, 5, 14, 13, 9, 10,
      "....k...."
      "..kklkk.."
      ".klklklk."
      ".klAAAlk."
      "khhhhhhhk"
      "khhhhhhhk"
      ".khhhhhk."
      ".khhhhhk."
      "..khhhk.."
      "...kkk...", 2 },
    /* Cerezas, en la oreja derecha. */
    { "cerezas", ACC_CEREZAS, LUGAR_OREJA_D, FRAME_CABEZA, 39, 5, 41, 13, 9, 10,
      ".....kkk."
      "....kxAAk"
      "...kxAAAk"
      "...klAAk."
      "..klxlk.."
      ".klxkxxk."
      "khhhxLhhk"
      "khhrhhhhk"
      ".khhkhhk."
      "..kk.kk..", 7 },
    /* Luna, en la oreja derecha. */
    { "luna", ACC_LUNA, LUGAR_OREJA_D, FRAME_CABEZA, 39, 5, 41, 13, 9, 9,
      "....kk..."
      "..kkuuk.."
      ".kuwuk..."
      ".kuuk...."
      "kouuk...."
      "kouuuk.k."
      ".kuuuukok"
      "..kouuok."
      "...kkkk..", 10 },
    /* Rayo, en la oreja izquierda. */
    { "rayo", ACC_RAYO, LUGAR_OREJA_I, FRAME_CABEZA, 16, 5, 14, 13, 8, 10,
      "...kkkk."
      "..kuuuok"
      "..kwuok."
      ".kuuuk.."
      ".kuuuuk."
      "..kuuok."
      "..kuok.."
      ".kukk..."
      "..k....."
      "........", 12 },
    /* Trebol, en la oreja izquierda. */
    { "trebol", ACC_TREBOL, LUGAR_OREJA_I, FRAME_CABEZA, 15, 6, 14, 14, 9, 9,
      "..kk.kk.."
      ".kglkllk."
      "klllllllk"
      ".kAllAkk."
      "kllllllk."
      ".klAAllk."
      "..kklkk.."
      "....k...."
      ".........", 6 },
    /* Copo de nieve, en la oreja derecha. */
    { "copo de nieve", ACC_COPO, LUGAR_OREJA_D, FRAME_CABEZA, 39, 5, 41, 13, 9, 9,
      "....k...."
      "...ktk..."
      ".kkktkkk."
      "kttststtk"
      ".kktwtkk."
      "kttswsttk"
      ".kkktkkk."
      "...ktk..."
      "....k....", 11 },
    /* Nota musical, en la oreja derecha. */
    { "nota musical", ACC_NOTA, LUGAR_OREJA_D, FRAME_CABEZA, 39, 5, 41, 13, 8, 10,
      "......k."
      "....kkbk"
      "...kbbbk"
      "..kbbkbk"
      "..kxkkbk"
      "..kk.kbk"
      ".kbkkbbk"
      "kwbkbbbk"
      "kbbkkbk."
      ".kk..k..", 9 },
    /* Caramelo, en la oreja izquierda. */
    { "caramelo", ACC_CARAMELO, LUGAR_OREJA_I, FRAME_CABEZA, 14, 7, 13, 15, 11, 6,
      "....kkk...."
      ".k.kwwqk.k."
      "kPkqqwqwkPk"
      "kPPwqqqqPPk"
      ".kkkqwwkkk."
      "....kkk....", 8 },
    /* Pluma, en la oreja derecha. */
    { "pluma", ACC_PLUMA, LUGAR_OREJA_D, FRAME_CABEZA, 40, 4, 42, 12, 6, 11,
      "......"
      "......"
      "..kkk."
      ".kgulk"
      ".kuslk"
      ".ktDgk"
      ".kttk."
      ".ktgk."
      ".kik.."
      "..k..."
      "......", 11 },
    /* Aro dorado, en la oreja izquierda. */
    { "aro dorado", ACC_ARO, LUGAR_OREJA_I, FRAME_CABEZA, 17, 6, 15, 14, 6, 8,
      "..kk.."
      ".kyyk."
      "kykkyk"
      "kykkyk"
      ".kyyk."
      ".kLvk."
      ".kzzk."
      "..kk..", 12 },
    /* Pajarita, en el cuello. */
    { "pajarita", ACC_PAJARITA, LUGAR_CUELLO, FRAME_CUELLO, 26, 39, 26, 43, 11, 6,
      "..kk...kk.."
      ".khhkkkhhk."
      "khhhhhhhhhk"
      "khhhhhhhhhk"
      ".khhkkkhhk."
      "..kk...kk..", 0 },
    /* Cascabel, en el cuello. */
    { "cascabel", ACC_CASCABEL, LUGAR_CUELLO, FRAME_CUELLO, 28, 38, 27, 42, 8, 8,
      ".kk..kk."
      "kvvkkRvk"
      "kvzvvzvk"
      "kvkkkkvk"
      ".kyyyyk."
      ".kmyymk."
      "..kmmk.."
      "...kk...", 4 },
    /* Medalla, en el cuello. */
    { "medalla", ACC_MEDALLA, LUGAR_CUELLO, FRAME_CUELLO, 28, 37, 27, 40, 8, 11,
      ".kk..kk."
      "kfskksfk"
      ".ksffsk."
      "..kssk.."
      "..kkkk.."
      ".kyyyyk."
      "kmyyyymk"
      "koyyyyyk"
      "kyyyyyuk"
      ".kkmmkk."
      "...kk...", 10 },
    /* Collar de perlas, en el cuello. */
    { "collar de perlas", ACC_PERLAS, LUGAR_CUELLO, FRAME_CUELLO, 23, 39, 22, 43, 18, 6,
      "...kk.........kk.."
      "..kPPkk....kkkPPk."
      "...kwwPkkkkwwwPk.."
      "....kPkwwwwkPPk..."
      ".....k.kPPk.kk...."
      "........kk........", 7 },
    /* Collar hawaiano, en el cuello. */
    { "collar hawaiano", ACC_HAWAIANO, LUGAR_CUELLO, FRAME_CUELLO, 22, 39, 21, 42, 20, 7,
      "...................."
      "..k.kk.......kk.k..."
      ".klkyuk..k..kyykAk.."
      "..kuyyukkqkkuyyuk..."
      "...kkAqqqqqqkAkk...."
      ".....kkqqqqk.k......"
      ".......kkkk.........", 15 },
};
#define LLAMA_NACCS ((int)(sizeof LLAMA_ACCS / sizeof LLAMA_ACCS[0]))

/* Los anteojos en la llama nueva: los ojos estan mas separados. */
#define LLAMA_ANTEOJOS_N_X 18
#define LLAMA_ANTEOJOS_N_Y 26
#define LLAMA_ANTEOJOS_N_W 27
#define LLAMA_ANTEOJOS_N_H 6
static const char LLAMA_ANTEOJOS_N[] =
    "kkkkkkkkk.........kkkkkkkkk"
    "kddsddddkkkkkkkkkkkddsddddk"
    "kdddsdddk.........kdddsdddk"
    "kdddddddk.........kdddddddk"
    ".kdddddk...........kdddddk."
    "..kkkkk.............kkkkk..";

/* ---- looks ----------------------------------------------------------------
 * Pelaje (indice en LLAMA_SKINS) y accesorios (suma de ACC_*). */
typedef struct {
    uint8_t skin;
    uint64_t accs;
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
    { 0, ACC_GALERA | ACC_PAJARITA },
    { 6, ACC_BRUJA | ACC_LUNA },
    { 1, ACC_NAVIDAD | ACC_CASCABEL },
    { 2, ACC_VAQUERO | ACC_BUFANDA },
    { 4, ACC_FLORES | ACC_PERLAS },
    { 5, ACC_RANA | ACC_TREBOL },
    { 3, ACC_VIKINGO | ACC_MEDALLA },
    { 0, ACC_GORRA | ACC_ANTEOJOS },
    { 1, ACC_CHEF | ACC_FRUTILLA },
    { 4, ACC_UNICORNIO | ACC_MARIPOSA },
};
#define LLAMA_NLOOKS ((int)(sizeof LLAMA_LOOKS / sizeof LLAMA_LOOKS[0]))
