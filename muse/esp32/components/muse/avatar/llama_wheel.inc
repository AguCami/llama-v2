/*
 * La rueda de la llama: un iconito al costado de la llama que, al tocarlo,
 * abre alrededor de ella una rueda para elegir el pelaje y ponerle o sacarle
 * accesorios. Lo incluye muse_pixel.c; muse_ui.c llama a muse_pixel_ui_build()
 * cuando arma la cara (parche 0005).
 *
 * Todo corre en la tarea de la interfaz (eventos de LVGL y cuadros de la
 * llama), asi que cambia s_skin y s_accs directo y avisa con s_wheel_dirty.
 */

#include "lvgl.h"

#define WHEEL_R 88          /* radio de la rueda, en px */
#define WHEEL_CY 18         /* centro de la rueda bajo el centro de la cara */
#define WHEEL_ITEM 38       /* diametro de cada opcion */

static bool s_wheel_dirty;  /* la rueda cambio algo: el proximo cuadro lo aplica y guarda */

/* Los iconos de la rueda, en el mismo pixel art que la llama ('.' transparente,
 * letras de LLAMA_ACC_CHARS). Los que no estan aca usan el dibujo del accesorio. */
static const char WAND_ROWS[] =   /* la varita del boton */
    "......y.."
    ".....yyy."
    "......y.."
    "..y..o..."
    "....o...."
    "...o....."
    "..o......"
    ".o......."
    "o........";
static const char ICON_ANTEOJOS[] =
    "kkkkk.kkkkk"
    "kdsdkkkdsdk"
    "kdddk.kdddk"
    ".kkk...kkk.";
static const char ICON_BUFANDA[] =
    ".LRLRLRL."
    "LRLRLRLRL"
    ".CCCCCCC."
    ".....RL.."
    ".....LR.."
    ".....RL.."
    ".....CC..";

static uint32_t wheel_rgb(char c)
{
    const char *p = strchr(LLAMA_ACC_CHARS, c);
    return p ? LLAMA_ACC_RGB[p - LLAMA_ACC_CHARS] : 0x8b84a8;
}

/* Un dibujo de w x h celdas, cada una de px x px pixeles. */
static lv_obj_t *wheel_sprite(lv_obj_t *parent, const char *rows, int w, int h, int px)
{
    lv_draw_buf_t *buf = lv_draw_buf_create(w * px, h * px, LV_COLOR_FORMAT_ARGB8888, 0);
    if (!buf) {
        return NULL;
    }
    lv_obj_t *cv = lv_canvas_create(parent);
    lv_canvas_set_draw_buf(cv, buf);
    lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_TRANSP);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            char c = rows[y * w + x];
            if (c == '.') {
                continue;
            }
            lv_color_t col = lv_color_hex(wheel_rgb(c));
            for (int j = 0; j < px; j++) {
                for (int i = 0; i < px; i++) {
                    lv_canvas_set_px(cv, x * px + i, y * px + j, col, LV_OPA_COVER);
                }
            }
        }
    }
    lv_obj_remove_flag(cv, LV_OBJ_FLAG_CLICKABLE);
    return cv;
}

static lv_obj_t *s_wbtn, *s_wov, *s_wtab[3];
/* Los accesorios van por lugar (cabeza, orejas, cuello y cara), de a lo sumo
 * WHEEL_PER por pagina; la ultima opcion de la rueda pasa a la siguiente. */
#define WHEEL_PER 11
#define WHEEL_MAXPAGES 12
#define WHEEL_SLOTS (LLAMA_NSKINS > WHEEL_PER + 1 ? LLAMA_NSKINS : WHEEL_PER + 1)
#define WHEEL_MORE (-1)     /* la opcion "mas" */
static lv_obj_t *s_witem[WHEEL_SLOTS];
static lv_obj_t *s_wlock[WHEEL_SLOTS];   /* "Nv3" */
static int s_wcat;          /* 0: pelaje, 1: accesorios, 2: cual llama */
static int s_wpage;         /* la pagina de accesorios */
#define WHEEL_NMODELS 2

/* Las paginas: los accesorios ordenados por lugar y nivel. */
static uint8_t s_word[LLAMA_NACCS];
static uint8_t s_pg_at[WHEEL_MAXPAGES], s_pg_n[WHEEL_MAXPAGES], s_pg_grp[WHEEL_MAXPAGES];
static uint8_t s_pg_of[WHEEL_MAXPAGES], s_pg_tot[WHEEL_MAXPAGES];   /* "Cabeza 2/3" */
static int s_npages;
static const char *const WHEEL_GRP[] = { "Cabeza", "Oreja izq", "Oreja der", "Cuello y cara" };

static int wheel_grp(const llama_acc_t *a)
{
    return a->lugar == LUGAR_CARA ? LUGAR_CUELLO : a->lugar;   /* la cara sola es uno: va con el cuello */
}

static void wheel_pages(void)
{
    if (s_npages) {
        return;
    }
    int k = 0;
    for (int g = 0; g < 4; g++) {
        int at = k;
        for (int lv = 0; lv <= 255; lv++) {
            for (int i = 0; i < LLAMA_NACCS; i++) {
                if (wheel_grp(&LLAMA_ACCS[i]) == g && LLAMA_ACCS[i].nivel == lv) {
                    s_word[k++] = (uint8_t)i;
                }
            }
        }
        int cnt = k - at, np = (cnt + WHEEL_PER - 1) / WHEEL_PER;
        for (int p = 0; p < np && s_npages < WHEEL_MAXPAGES; p++) {
            int a = at + cnt * p / np, b = at + cnt * (p + 1) / np;   /* parejas: 11, 11, 11 */
            s_pg_at[s_npages] = (uint8_t)a;
            s_pg_n[s_npages] = (uint8_t)(b - a);
            s_pg_grp[s_npages] = (uint8_t)g;
            s_pg_of[s_npages] = (uint8_t)p;
            s_pg_tot[s_npages] = (uint8_t)np;
            s_npages++;
        }
    }
}

static const char ICON_MAS[] =   /* flecha: la pagina siguiente */
    "..w..."
    "..ww.."
    "wwwww."
    "wwwwww"
    "wwwww."
    "..ww.."
    "..w...";

/* Cuantas opciones hay en la rueda ahora y cual es cada una. */
static int wheel_nslots(void)
{
    if (s_wcat == 2) {
        return WHEEL_NMODELS;
    }
    if (!s_wcat) {
        return LLAMA_NSKINS;
    }
    wheel_pages();
    return s_pg_n[s_wpage] + 1;
}

static int wheel_slot_item(int slot)
{
    if (s_wcat != 1) {
        return slot;
    }
    return slot == wheel_nslots() - 1 ? WHEEL_MORE : s_word[s_pg_at[s_wpage] + slot];
}

/* La cabeza de cada llama, como se ve ahora (pelaje y accesorios): se la
 * dibuja en la grilla y se toma una celda de cada dos. El proximo cuadro
 * vuelve a dibujar la de verdad. */
static lv_obj_t *wheel_model_thumb(lv_obj_t *parent, int model)
{
    const int W = 18, H = 18, x0 = 14, y0 = model ? 7 : 0;
    lv_draw_buf_t *buf = lv_draw_buf_create(W * 2, H * 2, LV_COLOR_FORMAT_ARGB8888, 0);
    if (!buf) {
        return NULL;
    }
    if (model) {
        draw_nueva();
    } else {
        draw_llama();
    }
    lv_obj_t *cv = lv_canvas_create(parent);
    lv_canvas_set_draw_buf(cv, buf);
    lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_TRANSP);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t c = s_grid[(y0 + y * 2) * G + x0 + x * 2];
            if (!c) {
                continue;
            }
            uint16_t v = s_pal[c];
            lv_color_t col = lv_color_make((v >> 11 & 31) << 3, (v >> 5 & 63) << 2, (v & 31) << 3);
            for (int j = 0; j < 2; j++) {
                for (int i = 0; i < 2; i++) {
                    lv_canvas_set_px(cv, x * 2 + i, y * 2 + j, col, LV_OPA_COVER);
                }
            }
        }
    }
    lv_obj_remove_flag(cv, LV_OBJ_FLAG_CLICKABLE);
    return cv;
}

/* El nivel de mascota que pide esa opcion (0: siempre esta). */
static int wheel_item_level(int i)
{
    return s_wcat == 2 ? 0 : s_wcat ? LLAMA_ACCS[i].nivel : LLAMA_SKINS[i].nivel;
}

static bool wheel_locked(int i)
{
    return i != WHEEL_MORE && wheel_item_level(i) > pet_level();
}

static void wheel_style(void)
{
    for (int c = 0; c < 3; c++) {
        bool on = c == s_wcat;
        lv_obj_set_style_bg_color(s_wtab[c], lv_color_hex(on ? 0xe8b98a : 0x3b281f), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_wtab[c], 0), lv_color_hex(on ? 0x2a1f14 : 0xe9cdb4), 0);
    }
    int n = wheel_nslots();
    for (int slot = 0; slot < n; slot++) {
        int i = wheel_slot_item(slot);
        lv_obj_t *o = s_witem[slot];
        if (i == WHEEL_MORE) {
            lv_obj_set_style_border_width(o, 2, 0);
            lv_obj_set_style_border_color(o, lv_color_hex(0xe8b98a), 0);
            lv_obj_set_style_bg_color(o, lv_color_hex(0x5c4232), 0);
            continue;
        }
        bool on = s_wcat == 2 ? i == s_model : s_wcat ? (s_accs & LLAMA_ACCS[i].bit) != 0 : i == s_skin;
        lv_obj_set_style_border_width(o, on ? 3 : 2, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(on ? 0xffffff : 0x5c4232), 0);
        if (s_wcat) {   /* accesorios y llamas: fondo oscuro, mas claro si esta puesto */
            lv_obj_set_style_bg_color(o, lv_color_hex(on ? 0x6e4a36 : 0x2a1c15), 0);
        }
        int d = (on ? WHEEL_ITEM + 4 : WHEEL_ITEM) + (s_wcat == 2 ? 14 : 0);
        lv_obj_set_size(o, d, d);
        if (wheel_locked(i)) {   /* premio que falta ganar: apagado, con su nivel */
            lv_obj_set_style_opa(o, LV_OPA_40, 0);
            lv_obj_set_style_border_color(o, lv_color_hex(0x5c4232), 0);
        }
    }
}

static void wheel_fill(void);

static void wheel_item_cb(lv_event_t *e)
{
    int i = wheel_slot_item((int)(intptr_t)lv_event_get_user_data(e));
    if (i == WHEEL_MORE) {
        s_wpage = (s_wpage + 1) % s_npages;
        wheel_fill();
        return;
    }
    if (wheel_locked(i)) {
        char t[48];
        snprintf(t, sizeof t, "Se gana en el nivel %d", wheel_item_level(i));
        muse_state_set_hint(t);
        return;
    }
    if (s_wcat == 2) {
        s_model = i;
    } else if (s_wcat) {
        uint64_t b = LLAMA_ACCS[i].bit;   /* uno por lugar: el nuevo saca al que estaba */
        s_accs = (s_accs & b) ? s_accs & ~b : (s_accs & ~lugar_mask(LLAMA_ACCS[i].lugar)) | b;
    } else {
        s_skin = i;
    }
    s_wheel_dirty = true;
    muse_state_make_happy();   /* la llama festeja el cambio */
    wheel_style();
}

static void wheel_tab_cb(lv_event_t *e)
{
    s_wcat = (int)(intptr_t)lv_event_get_user_data(e);
    wheel_fill();
}

/* Las opciones de la categoria elegida, en circulo alrededor de la llama. */
static void wheel_fill(void)
{
    for (size_t i = 0; i < sizeof s_witem / sizeof s_witem[0]; i++) {
        if (s_witem[i]) {
            lv_obj_delete(s_witem[i]);
            s_witem[i] = NULL;
        }
        if (s_wlock[i]) {
            lv_obj_delete(s_wlock[i]);
            s_wlock[i] = NULL;
        }
    }
    int n = wheel_nslots();
    for (int slot = 0; slot < n; slot++) {
        int i = wheel_slot_item(slot);
        float a = s_wcat == 2 ? PI * (i ? 0.0f : 1.0f) : -PI / 2 + TAU * slot / n;   /* las llamas, a los costados */
        lv_obj_t *o = lv_obj_create(s_wov);
        lv_obj_remove_style_all(o);
        lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_size(o, WHEEL_ITEM, WHEEL_ITEM);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(o, 4);
        lv_obj_align(o, LV_ALIGN_CENTER, (int)lroundf(WHEEL_R * cosf(a)),
                     WHEEL_CY + (int)lroundf(WHEEL_R * sinf(a)));
        lv_obj_add_event_cb(o, wheel_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)slot);
        if (s_wcat == 2) {
            lv_obj_set_size(o, WHEEL_ITEM + 14, WHEEL_ITEM + 14);
            lv_obj_t *th = wheel_model_thumb(o, i);
            if (th) {
                lv_obj_center(th);
            }
        } else if (i == WHEEL_MORE) {
            lv_obj_t *sp = wheel_sprite(o, ICON_MAS, 6, 7, 3);
            if (sp) {
                lv_obj_center(sp);
            }
            lv_obj_t *pg = lv_label_create(s_wov);   /* "Cabeza 2/3": la pagina */
            lv_obj_set_style_text_font(pg, &lv_font_unscii_8, 0);
            lv_obj_set_style_text_color(pg, lv_color_hex(0xe9cdb4), 0);
            lv_obj_set_style_bg_color(pg, lv_color_hex(0x2a1c15), 0);
            lv_obj_set_style_bg_opa(pg, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(pg, 4, 0);
            lv_obj_set_style_pad_hor(pg, 3, 0);
            if (s_pg_tot[s_wpage] > 1) {
                lv_label_set_text_fmt(pg, "%s %d/%d", WHEEL_GRP[s_pg_grp[s_wpage]], s_pg_of[s_wpage] + 1,
                                      s_pg_tot[s_wpage]);
            } else {
                lv_label_set_text(pg, WHEEL_GRP[s_pg_grp[s_wpage]]);
            }
            lv_obj_align_to(pg, o, LV_ALIGN_OUT_BOTTOM_MID, 0, 1);
            lv_obj_remove_flag(pg, LV_OBJ_FLAG_CLICKABLE);
            s_wlock[slot] = pg;
        } else if (s_wcat) {
            const llama_acc_t *acc = &LLAMA_ACCS[i];
            const char *rows = acc->rows;
            int w = acc->w, h = acc->h;
            if (acc->bit == ACC_ANTEOJOS) {
                rows = ICON_ANTEOJOS, w = 11, h = 4;
            } else if (acc->bit == ACC_BUFANDA) {
                rows = ICON_BUFANDA, w = 9, h = 7;
            }
            int px = 26 / (w > h ? w : h);
            lv_obj_t *sp = wheel_sprite(o, rows, w, h, px < 1 ? 1 : px > 4 ? 4 : px);
            if (sp) {
                lv_obj_center(sp);
            }
        } else {
            lv_obj_set_style_bg_color(o, lv_color_hex(LLAMA_SKINS[i].wool), 0);
        }
        if (wheel_locked(i)) {
            lv_obj_t *lk = lv_label_create(s_wov);
            lv_obj_set_style_text_font(lk, &lv_font_unscii_8, 0);
            lv_obj_set_style_text_color(lk, lv_color_hex(0xffd23f), 0);
            lv_obj_set_style_bg_color(lk, lv_color_hex(0x2a1c15), 0);
            lv_obj_set_style_bg_opa(lk, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(lk, 4, 0);
            lv_obj_set_style_pad_hor(lk, 2, 0);
            lv_label_set_text_fmt(lk, "Nv%d", wheel_item_level(i));
            lv_obj_align_to(lk, o, LV_ALIGN_BOTTOM_MID, 0, 6);
            lv_obj_remove_flag(lk, LV_OBJ_FLAG_CLICKABLE);
            s_wlock[slot] = lk;
        }
        s_witem[slot] = o;
    }
    wheel_style();
}

static void wheel_close(void)
{
    if (s_wov) {
        lv_obj_delete(s_wov);
        s_wov = NULL;
        memset(s_witem, 0, sizeof s_witem);
        memset(s_wlock, 0, sizeof s_wlock);
    }
}

/* Un toque afuera de las opciones cierra la rueda. */
static void wheel_bg_cb(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_wov) {
        wheel_close();
    }
}

static lv_obj_t *wheel_tab(lv_obj_t *parent, const char *text, int c)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_style_radius(b, 9, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(b, 6, 0);
    lv_obj_set_style_pad_ver(b, 4, 0);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 6);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &lv_font_unscii_8, 0);
    lv_label_set_text(l, text);
    lv_obj_add_event_cb(b, wheel_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)c);
    return b;
}

static void wheel_open(lv_obj_t *face)
{
    s_wov = lv_obj_create(face);
    lv_obj_remove_style_all(s_wov);
    lv_obj_set_size(s_wov, lv_pct(100), lv_pct(100));
    lv_obj_center(s_wov);
    lv_obj_set_style_bg_color(s_wov, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_wov, LV_OPA_20, 0);
    lv_obj_remove_flag(s_wov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_wov, LV_OBJ_FLAG_CLICKABLE);   /* sin GESTURE_BUBBLE: no pasa de pagina */
    lv_obj_add_event_cb(s_wov, wheel_bg_cb, LV_EVENT_CLICKED, NULL);

    /* Una franja negra arriba: tapa la linea de estado detras de las solapas. */
    lv_obj_t *band = lv_obj_create(s_wov);
    lv_obj_remove_style_all(band);
    lv_obj_set_size(band, lv_pct(100), 34);
    lv_obj_set_style_bg_color(band, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
    lv_obj_remove_flag(band, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(band, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t *tabs = lv_obj_create(s_wov);
    lv_obj_remove_style_all(tabs);
    lv_obj_set_size(tabs, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(tabs, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(tabs, 4, 0);
    lv_obj_align(tabs, LV_ALIGN_TOP_MID, 0, 8);
    s_wtab[2] = wheel_tab(tabs, "Llama", 2);
    s_wtab[0] = wheel_tab(tabs, "Pelaje", 0);
    s_wtab[1] = wheel_tab(tabs, "Accesorios", 1);
    wheel_fill();
    lv_obj_move_foreground(s_wbtn);   /* el boton queda arriba: otro toque cierra */
}

static void wheel_btn_cb(lv_event_t *e)
{
    if (s_wov) {
        wheel_close();
    } else {
        wheel_open(lv_obj_get_parent(lv_event_get_target(e)));
    }
}

/* El boton de la rueda, a la izquierda de la llama (el microfono esta a la derecha). */
void muse_pixel_ui_build(lv_obj_t *face)
{
    s_wbtn = lv_obj_create(face);
    lv_obj_remove_style_all(s_wbtn);
    lv_obj_set_size(s_wbtn, 34, 34);
    lv_obj_set_style_radius(s_wbtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_wbtn, lv_color_hex(0x3b281f), 0);
    lv_obj_set_style_bg_opa(s_wbtn, LV_OPA_60, 0);
    lv_obj_set_style_bg_opa(s_wbtn, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_remove_flag(s_wbtn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_wbtn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_wbtn, 8);
    lv_obj_align(s_wbtn, LV_ALIGN_LEFT_MID, 8, -60);
    lv_obj_t *sp = wheel_sprite(s_wbtn, WAND_ROWS, 9, 9, 3);
    if (sp) {
        lv_obj_center(sp);
    }
    lv_obj_add_event_cb(s_wbtn, wheel_btn_cb, LV_EVENT_CLICKED, NULL);
}
