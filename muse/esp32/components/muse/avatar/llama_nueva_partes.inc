/* Las piezas de la llama nueva: generado por muse/tools/gen_llama_nueva_partes.py, no editar a mano.
 * Mayusculas: relleno escondido, solo se pinta donde quedo un hueco. */

static const char NP_COLA[9][11] = {
    "..JJbbb...",
    ".JJblllb..",
    "JJbllllib.",
    ".JJblljljb",
    "..JJbjljjb",
    "..JJebjjjb",
    "..JJijjdb.",
    "...JJbjjb.",
    "...JJibd..",
};
static const char NP_PATA_I[10][11] = {
    "FFFFFFFFFF",
    "FFFFFFFFFF",
    "FFFFFFFFFF",
    "FFFFFFFFFF",
    "bjjbjffbbd",
    "bjjblllb..",
    "bbjblllk..",
    "beebbbbb..",
    "bbbbeeeb..",
    "....bbbb..",
};
static const char NP_PATA_M[10][7] = {
    "FFFFFF",
    "FFFFFF",
    "FFFFFF",
    "FFFFFF",
    "bfffbb",
    "bllllb",
    "bllllb",
    "bbbbbb",
    "beeed.",
    ".bbbb.",
};
static const char NP_PATA_D[10][6] = {
    "FFFFF",
    "FFFFF",
    "FFFFF",
    "FFFFF",
    "bjjkb",
    "bjlll",
    "bjllb",
    "bbeeb",
    ".bebb",
    "...b.",
};
static const char NP_CUERPO[21][29] = {
    "....IIIIIIIIIIIIIIIIII......",
    "....IIIIIIIIIIIIIIIIII......",
    "....IIIIIIIIIIIIIIIIII......",
    "....IIIIIIIIIIIIIIIIII......",
    "....IIIIIIIIIIIIIIIIII......",
    "..bbbbffffffffffffifbbbb....",
    "...befiiiifffffiiiiiib......",
    "..bfeiiiiiiifiiiiiiiibb.....",
    "..bieiiiiiiiiiiiiieiieib....",
    ".biiieiiefiiiiiiiieeeiiii...",
    "biiiiieeeiiiiiiiiiefiiiii...",
    "biiiiiifeiiiiieiieiiiiiii...",
    "bbfiiiiiieiiieieeiiiiiiiii..",
    ".biiiiiiiieeeiiiiiiiiiiiii..",
    "biiieiiiiiiiiiiiiiiieieiiiib",
    "biifeiiiiiiiiiifiiiieeefiiib",
    "beefeeiieeiiiiieeiiefffffeeb",
    "bbfffeeeeeiiiiiefeefffffffb.",
    ".bffffffffeeffefffffffffffb.",
    "..bffbfffffbbbeffffffbfffb..",
    "...bbbfffffbebfffffbbjffbb..",
};
static const char NP_OREJA_I[17][10] = {
    "...bb....",
    "..bkkb...",
    ".bklllb..",
    ".blgflb..",
    ".blffllb.",
    "bllggflb.",
    "blgggfllb",
    "blgggfllb",
    "blgggellb",
    "blgggellb",
    "bjlggebbb",
    "bjlggb...",
    ".bjlgb...",
    ".bbjbi...",
    "..LLLL...",
    ".LLLLL...",
    ".LLLLL...",
};
static const char NP_OREJA_D[17][10] = {
    "...bb....",
    "..bkkb...",
    ".bllllb..",
    ".bllgllb.",
    "blllgllb.",
    "bllfglllb",
    "bllfggllb",
    "kllfgglkb",
    "klfgggllb",
    "elfgggllb",
    "bbfgglljb",
    "..bggljb.",
    "..ebljjb.",
    "..ibjbb..",
    "..LLLL...",
    "..LLLL...",
    "..LLLLL..",
};
static const char NP_CABEZA[32][37] = {
    "................bbbb................",
    "..............bbllllbb..............",
    "...........bbbbllllllbbbb...........",
    "..........bllljlllllkbbblbb.........",
    "..........llllljjlllllllllb.........",
    "..........llllillllllllllll.........",
    "..........lljfllllllllllllj.........",
    ".......iibjjdllllllljllfjjbii.......",
    ".......iiibbblllllllfffjddfii.......",
    ".......iiiifbjllljllllllldiii.......",
    "...bbbiiiiiifbjjjellllllldiiiibbb...",
    "..biiiiieiiiiidjbjlllllbdiieeiiib...",
    "..iiiiiiefiiieffbjjllljbiiieiiiiib..",
    ".biiiiieeeeeeeiiibjjjjbieeeeeiiiib..",
    "biiiieeelllllliiifbbbbiklllleeeiib..",
    "bbiieebllbbblllliiffjllkbbblbkeiiibb",
    "beefeblbbbbbbllllllllllbbbbblbeiiibb",
    ".bbiiebbbbllbbllllllllbblbbbbbeiiib.",
    "..biielbbbllbbllllllllbbblbblleieeb.",
    ".biiellbbbbbbbllllllllbbbbbblleiib..",
    "biiiielbeebbeblllbblllbebbeb.eeiib..",
    "biiiiel.ejeeellllbllllbeeej.leeiiib.",
    "beeielllleeelllllbllbllleelllleiidb.",
    ".beielllgggllllbbebblllllggglleieeb.",
    "..biielgggglllllbggbllllgggglleibb..",
    "..biiielggglllllbgbllllllgglleiib...",
    "..biiiieklllllllllllllllllleeiiib...",
    "...biiiieellellllllllkellleeibdb....",
    "....bbbbiiiefeeeeeeeeefiiiiibbb.....",
    ".......BBBBFFFFFFFFFFFFIFBBBB.......",
    "........BEFIIIIFFFFFIIIIIIB..B......",
    ".......BFEIIIIIIIFIIIIIIIIBBBL......",
};

enum { NPK_COLA, NPK_PATA_I, NPK_PATA_M, NPK_PATA_D, NPK_CUERPO, NPK_OREJA_I, NPK_OREJA_D, NPK_CABEZA, NPK_COUNT };
static const struct { int8_t x, y, w, h, stride; const char *rows; } NP_PARTS[NPK_COUNT] = {
    { 40, 41, 10, 9, 11, &NP_COLA[0][0] },   /* cola */
    { 22, 53, 10, 10, 11, &NP_PATA_I[0][0] },   /* pata_i */
    { 33, 53, 6, 10, 7, &NP_PATA_M[0][0] },   /* pata_m */
    { 39, 53, 5, 10, 6, &NP_PATA_D[0][0] },   /* pata_d */
    { 19, 36, 28, 21, 29, &NP_CUERPO[0][0] },   /* cuerpo */
    { 15, 8, 9, 17, 10, &NP_OREJA_I[0][0] },   /* oreja_i */
    { 41, 8, 9, 17, 10, &NP_OREJA_D[0][0] },   /* oreja_d */
    { 14, 12, 36, 32, 37, &NP_CABEZA[0][0] },   /* cabeza */
};
