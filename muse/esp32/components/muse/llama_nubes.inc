/*
 * El menu de nubes de la llama (CONFIG_MUSE_UI_LLAMA_LOOK): la pagina de
 * Ajustes empieza con la cabeza de la llama en el medio y seis nubes de lana
 * alrededor (Volumen, Luz, Wi-Fi, Bateria, Disfraz, Dormir). Al apretar una
 * nube la llama la mira; tocarla a ella la hace saltar. "Mas" (arriba a la
 * derecha) muestra la lista completa de siempre; tocar el titulo de la
 * lista vuelve a las nubes.
 *
 * Se incluye desde muse_settings_ui.c (parche 0009), al final de
 * build_home(): usa sus paginas (SOUND, SLEEP, WIFI, BATTERY) y open_page().
 */

/* La cabeza de la llama y la rueda de la varita (avatar/muse_pixel.c). */
#if defined(__APPLE__)
extern bool llama_avatar_head(uint32_t *argb, int max_w, int max_h, int *w, int *h) __attribute__((weak_import));
extern void llama_avatar_open_wheel(void) __attribute__((weak_import));
extern int llama_pet_level(void) __attribute__((weak_import));
extern void llama_pet_progress(int *have, int *need) __attribute__((weak_import));
#else
extern bool llama_avatar_head(uint32_t *argb, int max_w, int max_h, int *w, int *h) __attribute__((weak));
extern void llama_avatar_open_wheel(void) __attribute__((weak));
extern int llama_pet_level(void) __attribute__((weak));
extern void llama_pet_progress(int *have, int *need) __attribute__((weak));
#endif

#define NUBE_CX 120
#define NUBE_CY 148   /* el medio del anillo de nubes */
#define HEAD_W 96
#define HEAD_H 84

#define NUBE_CREAM 0xfff3e3
#define NUBE_PINK 0xffd3e4
#define NUBE_TEXT 0x5a3a2a

static lv_obj_t *s_nubes, *s_head, *s_head_canvas;
static lv_obj_t *s_badge_label, *s_badge_bar;   /* el nivel de la mascota, arriba a la izquierda */
/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
LLAMA_PSRAM static uint32_t s_head_px[HEAD_W * HEAD_H];

/* ---- los iconitos, en pixeles de 12x12 dibujados al doble ---- */

typedef struct {
    char key;
    uint32_t rgb;
} nube_color_t;

static const nube_color_t NUBE_COLORS[] = {
    { 'o', 0x9b7bff }, { 'w', 0xffa94d }, { 'y', 0xffc83d }, { 'e', 0x5a3a2a },
    { 'm', 0xff6b8b }, { 'b', 0x58b7ff }, { 'p', 0xff7fae }, { 'h', 0x8a5cd6 },
    { 'k', 0x4a2f6b }, { 'g', 0x3d6b3d }, { 'l', 0x7ed957 }, { 'z', 0xb9a6ff },
};

static const char ICON_VOLUMEN[] =
    "............"
    "....o......."
    "...oo...w..."
    "..ooo....w.."
    "oooooo.w..w."
    "oooooo..w.w."
    "oooooo..w.w."
    "oooooo.w..w."
    "..ooo....w.."
    "...oo...w..."
    "....o......."
    "............";

static const char ICON_LUZ[] =
    "....y..y...."
    ".y........y."
    "....yyyy...."
    "...yyyyyy..."
    "y.yyyyyyyy.y"
    "..yyeyyeyy.."
    "..yyyyyyyy.."
    "y.yyymmyyy.y"
    "...yyyyyy..."
    "....yyyy...."
    ".y........y."
    "....y..y....";

static const char ICON_WIFI[] =
    "............"
    "...bbbbbb..."
    ".bb......bb."
    "b...bbbb...b"
    "..bb....bb.."
    ".b...bb...b."
    "....b..b...."
    "............"
    "...pp..pp..."
    "...pppppp..."
    "....pppp...."
    ".....pp.....";

static const char ICON_BATERIA[] =
    "............"
    "............"
    "gggggggggg.."
    "g........g.."
    "g.ll.ll.lggg"
    "g.ll.ll.lggg"
    "g.ll.ll.lggg"
    "g.ll.ll.lggg"
    "g........g.."
    "gggggggggg.."
    "............"
    "............";

static const char ICON_DISFRAZ[] =
    ".......kk..."
    "......khk..."
    ".....khhk..."
    ".....khhk..."
    "....khhhk..."
    "....khyhk..."
    "...khyyyhk.."
    "...khhyhhk.."
    "..khhhhhhhk."
    "kkkkkkkkkkkk"
    "khhhhhhhhhhk"
    "kkkkkkkkkkkk";

static const char ICON_DORMIR[] =
    "......zzz..."
    "........z..."
    ".......z...."
    "...yy.zzz..."
    "..yy........"
    ".yyy........"
    ".yyy........"
    ".yyyy......."
    ".yyyyy...y.."
    "..yyyyyyyy.."
    "...yyyyyy..."
    "............";

static lv_obj_t *nube_icon(lv_obj_t *parent, const char *rows, uint32_t *buf)
{
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 24; x++) {
            char ch = rows[(y / 2) * 12 + x / 2];
            uint32_t v = 0;
            for (size_t i = 0; i < sizeof(NUBE_COLORS) / sizeof(NUBE_COLORS[0]); i++) {
                if (NUBE_COLORS[i].key == ch) {
                    v = 0xff000000u | NUBE_COLORS[i].rgb;
                }
            }
            buf[y * 24 + x] = v;
        }
    }
    lv_obj_t *c = lv_canvas_create(parent);
    lv_canvas_set_buffer(c, buf, 24, 24, LV_COLOR_FORMAT_ARGB8888);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

/* ---- una nube: un cuerpo ovalado y dos bultitos arriba ---- */

typedef struct {
    const char *name, *icon;
    int x, y;              /* el centro */
    void (*go)(void);
} nube_t;

static void nube_paint(lv_obj_t *n, uint32_t rgb)
{
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_bg_color(lv_obj_get_child(n, i), lv_color_hex(rgb), 0);
    }
}

static void nube_event(lv_event_t *e)
{
    lv_obj_t *n = lv_event_get_current_target(e);
    const nube_t *nb = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        nube_paint(n, NUBE_PINK);
        /* la llama mira la nube */
        int dx = nb->x - NUBE_CX, dy = nb->y - NUBE_CY;
        lv_obj_set_style_translate_x(s_head, dx / 12, 0);
        lv_obj_set_style_translate_y(s_head, dy / 14, 0);
    } else if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_RELEASED) {
        nube_paint(n, NUBE_CREAM);
        lv_obj_set_style_translate_x(s_head, 0, 0);
        lv_obj_set_style_translate_y(s_head, 0, 0);
    } else if (code == LV_EVENT_CLICKED) {
        nb->go();
    }
}

static lv_obj_t *nube_circle(lv_obj_t *n, int x, int y, int w, int h)
{
    lv_obj_t *c = lv_obj_create(n);
    lv_obj_remove_style_all(c);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(NUBE_CREAM), 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static void nube_make(lv_obj_t *parent, const nube_t *nb, uint32_t *icon_buf)
{
    const int w = 74, h = 62;
    lv_obj_t *n = lv_obj_create(parent);
    lv_obj_remove_style_all(n);
    lv_obj_set_size(n, w, h);
    lv_obj_set_pos(n, nb->x - w / 2, nb->y - h / 2);
    lv_obj_add_flag(n, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(n, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_ext_click_area(n, 4);
    nube_circle(n, 12, 0, 28, 26);      /* bultito izquierdo */
    nube_circle(n, 36, 3, 24, 22);      /* bultito derecho */
    nube_circle(n, 0, 12, w, h - 12);   /* el cuerpo */
    lv_obj_t *icon = nube_icon(n, nb->icon, icon_buf);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 9);
    lv_obj_t *l = lv_label_create(n);
    lv_label_set_text(l, nb->name);
    lv_obj_set_style_text_font(l, muse_lang_montserrat(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(NUBE_TEXT), 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_add_event_cb(n, nube_event, LV_EVENT_ALL, (void *)nb);
}

/* ---- lo que hace cada nube ---- */

static void go_volumen(void)
{
    open_page(&SOUND);
}

static void go_luz(void)
{
    open_page(&SLEEP);
}

static void go_wifi(void)
{
#if !CONFIG_MUSE_GADGET_BLE_STANDALONE
    open_page(&WIFI);
#endif
}

static void go_bateria(void)
{
    open_page(&BATTERY);
}

static void go_disfraz(void)
{
    muse_ui_show_face();
    if (llama_avatar_open_wheel) {
        llama_avatar_open_wheel();
    }
}

static void go_dormir(void)
{
    muse_state_set_asleep(true);
}

static const nube_t NUBES[] = {
    { "Volumen", ICON_VOLUMEN, 78, 70, go_volumen },
    { "Luz", ICON_LUZ, 162, 70, go_luz },
    { "Wi-Fi", ICON_WIFI, 39, 148, go_wifi },
    { "Batería", ICON_BATERIA, 201, 148, go_bateria },
    { "Disfraz", ICON_DISFRAZ, 78, 226, go_disfraz },
    { "Dormir", ICON_DORMIR, 162, 226, go_dormir },
};
LLAMA_PSRAM static uint32_t s_nube_icon_px[sizeof(NUBES) / sizeof(NUBES[0])][24 * 24];

/* ---- la llama del medio ---- */

static void nubes_badge_refresh(void);

static void nubes_head_refresh(void)
{
    nubes_badge_refresh();
    int w = 0, h = 0;
    if (!s_head_canvas || !llama_avatar_head || !llama_avatar_head(s_head_px, HEAD_W, HEAD_H, &w, &h)) {
        return;
    }
    lv_canvas_set_buffer(s_head_canvas, s_head_px, w, h, LV_COLOR_FORMAT_ARGB8888);
    lv_obj_set_size(s_head_canvas, w, h);
    lv_obj_invalidate(s_head_canvas);
}

static void nubes_show(bool on)
{
    if (!s_nubes) {
        return;
    }
    lv_obj_set_flag(s_nubes, LV_OBJ_FLAG_HIDDEN, !on);
    if (on) {
        nubes_head_refresh();
    }
}

static void on_more(lv_event_t *e)
{
    (void)e;
    nubes_show(false);   /* la lista de siempre */
}

static void hop_anim(void *obj, int32_t v)
{
    lv_obj_set_style_translate_y(obj, -(v * (100 - v)) / 300, 0);   /* sube y baja */
}

static void on_llama_tap(lv_event_t *e)
{
    (void)e;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_head);
    lv_anim_set_exec_cb(&a, hop_anim);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 420);
    lv_anim_start(&a);
}

static void on_list_title(lv_event_t *e)
{
    (void)e;
    nubes_show(true);
}

static void star_anim(void *obj, int32_t v)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)v, 0);
}

static void nubes_star(lv_obj_t *p, int x, int y, int s, uint32_t rgb, int ms)
{
    lv_obj_t *st = lv_obj_create(p);
    lv_obj_remove_style_all(st);
    lv_obj_set_pos(st, x, y);
    lv_obj_set_size(st, s, s);
    lv_obj_set_style_bg_opa(st, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(st, lv_color_hex(rgb), 0);
    lv_obj_remove_flag(st, LV_OBJ_FLAG_CLICKABLE);
    if (ms) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, st);
        lv_anim_set_exec_cb(&a, star_anim);
        lv_anim_set_values(&a, 60, 255);
        lv_anim_set_duration(&a, ms);
        lv_anim_set_reverse_duration(&a, ms);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    }
}

/* El nivel de la mascota (llama_mascota.c): "Nv 3" con una estrellita y una
 * barrita de lo que falta para el siguiente. */
static const char BADGE_STAR[] = "...y..."
                                 "..yyy.."
                                 "yyyyyyy"
                                 ".yyyyy."
                                 "..yyy.."
                                 ".yy.yy."
                                 "yy...yy";
static uint32_t s_badge_star_px[7 * 7 * 4];

static void nubes_badge_refresh(void)
{
    if (!s_badge_label) {
        return;
    }
    int level = llama_pet_level ? llama_pet_level() : 1, have = 0, need = 0;
#ifndef ESP_PLATFORM
    const char *e = getenv("LLAMA_NIVEL");
    if (!llama_pet_level && e) {
        level = atoi(e);
        have = 2, need = 5;
    }
#endif
    if (llama_pet_progress) {
        llama_pet_progress(&have, &need);
    }
    lv_label_set_text_fmt(s_badge_label, "Nv %d", level);
    lv_bar_set_value(s_badge_bar, need ? have * 100 / need : 100, LV_ANIM_OFF);
}

static void nubes_badge(lv_obj_t *p)
{
    lv_obj_t *b = lv_obj_create(p);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_left(b, 6, 0);
    lv_obj_set_style_pad_right(b, 9, 0);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x5e3f2f), 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(b, 4, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(b, LV_ALIGN_TOP_LEFT, 6, 6);

    lv_obj_t *cv = lv_canvas_create(b);
    lv_canvas_set_buffer(cv, s_badge_star_px, 14, 14, LV_COLOR_FORMAT_ARGB8888);
    lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_TRANSP);
    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 7; x++) {
            if (BADGE_STAR[y * 7 + x] != '.') {
                for (int j = 0; j < 4; j++) {
                    lv_canvas_set_px(cv, x * 2 + (j & 1), y * 2 + (j >> 1), lv_color_hex(0xffd23f), LV_OPA_COVER);
                }
            }
        }
    }
    lv_obj_remove_flag(cv, LV_OBJ_FLAG_CLICKABLE);

    s_badge_label = lv_label_create(b);
    lv_obj_set_style_text_font(s_badge_label, muse_lang_montserrat(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(s_badge_label, lv_color_hex(0xfff4e6), 0);

    s_badge_bar = lv_bar_create(p);
    lv_obj_remove_style_all(s_badge_bar);
    lv_obj_set_size(s_badge_bar, 44, 4);
    lv_obj_set_style_radius(s_badge_bar, 2, 0);
    lv_obj_set_style_radius(s_badge_bar, 2, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_badge_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_badge_bar, lv_color_hex(0x4a3329), 0);
    lv_obj_set_style_bg_opa(s_badge_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_badge_bar, lv_color_hex(0xffd23f), LV_PART_INDICATOR);
    lv_bar_set_range(s_badge_bar, 0, 100);
    lv_obj_align_to(s_badge_bar, b, LV_ALIGN_OUT_BOTTOM_MID, 0, 3);
    lv_obj_remove_flag(s_badge_bar, LV_OBJ_FLAG_CLICKABLE);
    nubes_badge_refresh();
}

static void nubes_build(lv_obj_t *home)
{
    /* La lista de siempre: su titulo vuelve a las nubes. */
    lv_obj_t *hit = lv_obj_get_child(home, 0);
    if (hit) {
        lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(hit, on_list_title, LV_EVENT_CLICKED, NULL);
        lv_obj_t *t = lv_obj_get_child(hit, 0);
        if (t) {
            lv_label_set_text(t, LV_SYMBOL_LEFT " Todos los ajustes");
        }
    }

    lv_obj_t *p = lv_obj_create(home);
    s_nubes = p;
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    catch_swipes(p);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(p, lv_color_hex(0x3a2246), 0);
    lv_obj_set_style_bg_grad_color(p, lv_color_hex(0x1e120d), 0);
    lv_obj_set_style_bg_grad_dir(p, LV_GRAD_DIR_VER, 0);

    /* estrellitas */
    nubes_star(p, 14, 30, 3, 0xffe08a, 1400);
    nubes_star(p, 222, 22, 3, 0xffffff, 1900);
    nubes_star(p, 118, 30, 2, 0xffe08a, 0);
    nubes_star(p, 12, 214, 2, 0xffffff, 1700);
    nubes_star(p, 226, 210, 3, 0xffe08a, 1200);
    nubes_star(p, 200, 96, 2, 0xffffff, 0);
    nubes_star(p, 34, 96, 2, 0xffe08a, 2100);

    /* el caminito de puntos que une las nubes */
    for (int i = 0; i < 30; i++) {
        float a = (float)i * 6.2831853f / 30;
        int x = NUBE_CX + (int)(84 * cosf(a)), y = NUBE_CY + (int)(80 * sinf(a));
        lv_obj_t *d = lv_obj_create(p);
        lv_obj_remove_style_all(d);
        lv_obj_set_pos(d, x - 1, y - 1);
        lv_obj_set_size(d, 3, 3);
        lv_obj_set_style_radius(d, 1, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_40, 0);
        lv_obj_set_style_bg_color(d, lv_color_hex(0xffd9a8), 0);
        lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_t *title = lv_label_create(p);
    lv_label_set_text(title, "Ajustes");
    lv_obj_set_style_text_font(title, muse_lang_montserrat(&lv_font_montserrat_16), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xff9ec4), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 6);

    /* la llama: tocarla muestra todos los ajustes */
    s_head = lv_obj_create(p);
    lv_obj_remove_style_all(s_head);
    lv_obj_set_size(s_head, HEAD_W, HEAD_H);
    lv_obj_set_pos(s_head, NUBE_CX - HEAD_W / 2, NUBE_CY - HEAD_H / 2);
    lv_obj_add_flag(s_head, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_head, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_head, on_llama_tap, LV_EVENT_CLICKED, NULL);
    s_head_canvas = lv_canvas_create(s_head);
    lv_obj_remove_flag(s_head_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(s_head_canvas);

    /* "Mas": la lista con todos los ajustes (Hablar, Bluetooth, Acerca de...) */
    lv_obj_t *more = lv_obj_create(p);
    lv_obj_remove_style_all(more);
    lv_obj_set_size(more, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_hor(more, 9, 0);
    lv_obj_set_style_radius(more, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(more, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(more, lv_color_hex(0x5e3f2f), 0);
    lv_obj_set_style_bg_color(more, lv_color_hex(0xff9ec4), LV_STATE_PRESSED);
    lv_obj_add_flag(more, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(more, 8);
    lv_obj_align(more, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_add_event_cb(more, on_more, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ml = lv_label_create(more);
    lv_label_set_text(ml, "Más " LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(ml, muse_lang_montserrat(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(ml, lv_color_hex(0xfff4e6), 0);
    lv_obj_center(ml);
    nubes_head_refresh();
    nubes_badge(p);

    for (size_t i = 0; i < sizeof(NUBES) / sizeof(NUBES[0]); i++) {
        nube_make(p, &NUBES[i], s_nube_icon_px[i]);
    }
}
