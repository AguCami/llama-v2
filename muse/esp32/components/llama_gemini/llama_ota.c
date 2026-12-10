/*
 * Actualizaciones por Wi-Fi.
 *
 * Con Wi-Fi, al rato de conectarse y despues cada CONFIG_LLAMA_OTA_HOURS
 * horas, la llama mira la cabecera del firmware publicado en
 * CONFIG_LLAMA_OTA_URL (muse/firmware/ del repo en GitHub). Si su version (version.txt)
 * es mas nueva que la que corre, espera a que nadie la este usando, lo baja al
 * otro espacio de la flash y reinicia. esp_https_ota comprueba la firma (el
 * SDK firma las apps y solo acepta las firmadas con la misma clave).
 *
 * La vuelta atras: el firmware nuevo arranca "a prueba". Si se cuelga o se
 * reinicia antes de estar sano (muse_bootguard: 30 s andando), el bootloader
 * vuelve solo al anterior. Sano, se lo da por bueno.
 *
 * Consola: >ota? (version y estado), >ota.check (buscar ya).
 * Ajustes > About suma un renglon para buscar a mano.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs.h"
#include "sdkconfig.h"

#include "llama_priv.h"
#include "muse_bootguard.h"
#include "muse_lang.h"
#include "muse_state.h"

static const char *TAG = "llama.ota";

#define FIRST_CHECK_MS  (90 * 1000)              /* despues de conectarse */
#define IDLE_NEEDED_S   90.0f                    /* quieta este tiempo antes de instalar */
#define IDLE_GIVE_UP_MS (6LL * 3600 * 1000)      /* si nunca queda quieta, prueba en la proxima vuelta */

static TaskHandle_t s_task;
static volatile bool s_net;                      /* hay Wi-Fi */
static volatile bool s_check_now;
static char s_status[112] = "Sin buscar todavía";
static char s_offered[32];
static volatile int s_pct = -1;                  /* bajando: 0..100 */

static void status(const char *fmt, const char *arg)
{
    snprintf(s_status, sizeof s_status, fmt, arg ? arg : "");
    ESP_LOGI(TAG, "%s", s_status);
}

const char *llama_ota_status(void)
{
    return s_status;
}

/* "1.2.3+g..." -> 1002003; lo que sigue al tercer numero no cuenta. */
static long ver_num(const char *s)
{
    long v[3] = { 0, 0, 0 };
    if (*s == 'v' || *s == 'V') s++;
    for (int i = 0; i < 3 && *s; i++) {
        char *end;
        v[i] = strtol(s, &end, 10);
        if (end == s) break;
        s = end;
        if (*s == '.') s++; else break;
    }
    return v[0] * 1000000L + v[1] * 1000L + v[2];
}

static esp_err_t begin(esp_https_ota_handle_t *h)
{
    static esp_http_client_config_t http = {
        .url = CONFIG_LLAMA_OTA_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 30000,
        .keep_alive_enable = true,
        .max_redirection_count = 5,
        .buffer_size = 4096,      /* GitHub manda cabeceras largas */
        .buffer_size_tx = 2048,
        .user_agent = "llama-ota",
    };
    esp_https_ota_config_t cfg = { .http_config = &http };
    return esp_https_ota_begin(&cfg, h);
}

/* La version publicada, o false si no se pudo leer. */
static bool offered(char *out, size_t cap)
{
    esp_https_ota_handle_t h = NULL;
    esp_err_t err = begin(&h);
    if (err != ESP_OK || !h) {
        status("No pude buscar (%s)", esp_err_to_name(err));
        return false;
    }
    esp_app_desc_t d;
    err = esp_https_ota_get_img_desc(h, &d);
    esp_https_ota_abort(h);
    if (err != ESP_OK) {
        status("Respuesta rara (%s)", esp_err_to_name(err));
        return false;
    }
    strlcpy(out, d.version, cap);
    return true;
}

static void install(void)
{
    esp_https_ota_handle_t h = NULL;
    esp_err_t err = begin(&h);
    if (err != ESP_OK || !h) {
        status("No pude bajarla (%s)", esp_err_to_name(err));
        return;
    }
    muse_state_set_mode(MUSE_MODE_THINKING);
    int total = esp_https_ota_get_image_size(h);
    int last = -1;
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int got = esp_https_ota_get_image_len_read(h);
        int pct = total > 0 ? (int)(100LL * got / total) : 0;
        if (pct != last) {
            last = s_pct = pct;
            snprintf(s_status, sizeof s_status, "Bajando %s: %d%%", s_offered, pct);
            muse_state_set_mode(MUSE_MODE_THINKING);
            muse_state_set_caption("Actualizándome... %d%%", pct);
        }
        vTaskDelay(1);
    }
    s_pct = -1;
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        esp_https_ota_abort(h);
        status("Se cortó la bajada (%s)", esp_err_to_name(err));
        muse_state_set_mode(MUSE_MODE_IDLE);
        muse_state_set_caption("%s", "");
        return;
    }
    err = esp_https_ota_finish(h);   /* comprueba el hash y la firma */
    if (err != ESP_OK) {
        status("La versión nueva no pasó el control (%s)", esp_err_to_name(err));
        muse_state_set_mode(MUSE_MODE_IDLE);
        muse_state_set_caption("%s", "");
        return;
    }
    status("Instalada %s, reiniciando", s_offered);
    muse_state_set_caption("%s", "Listo, me reinicio...");
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

/* Espera a que nadie la use: quieta (IDLE) un rato. */
static bool wait_idle(void)
{
    int64_t until = esp_timer_get_time() / 1000 + IDLE_GIVE_UP_MS;
    while (esp_timer_get_time() / 1000 < until) {
        float secs = 0;
        if (muse_state_mode(&secs) == MUSE_MODE_IDLE && secs >= IDLE_NEEDED_S) return true;
        if (s_check_now) return true;   /* la pidieron a mano: ya */
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    return false;
}

static void check(bool by_hand)
{
    const char *running = esp_app_get_description()->version;
    status("Buscando...", NULL);
    if (!offered(s_offered, sizeof s_offered)) return;
    if (ver_num(s_offered) <= ver_num(running)) {
        status("Al día (%s)", running);
        return;
    }
    status("Hay una nueva: %s", s_offered);
    s_check_now = by_hand;
    if (!wait_idle()) {
        status("Hay una nueva (%s), espero a que esté quieta", s_offered);
        return;
    }
    s_check_now = false;
    install();
}

/* Si arranco con otra version que la ultima vez, lo cuenta en pantalla. */
static void tell_if_updated(bool fresh)
{
    const char *now = esp_app_get_description()->version;
    char before[32] = "";
    size_t n = sizeof before;
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) != ESP_OK) return;
    bool known = nvs_get_str(h, "ver", before, &n) == ESP_OK;
    if (strcmp(before, now) != 0) {
        nvs_set_str(h, "ver", now);
        nvs_commit(h);
    }
    nvs_close(h);
    /* Recien instalada por Wi-Fi (fresh), o con otra version que la guardada. */
    if (!fresh && (!known || ver_num(before) == ver_num(now))) return;
    char v[16];
    strlcpy(v, now, sizeof v);
    char *plus = strchr(v, '+');
    if (plus) *plus = 0;
    ESP_LOGI(TAG, "actualizada: %s -> %s", before, now);
    vTaskDelay(pdMS_TO_TICKS(3000));
    muse_state_make_happy();
    muse_state_set_caption("Me actualicé: versión %s", v);
    vTaskDelay(pdMS_TO_TICKS(8000));
    muse_state_set_caption("%s", "");
}

static void ota_task(void *arg)
{
    (void)arg;
    /* El firmware nuevo queda a prueba hasta que el arranque esta sano. */
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    bool fresh = run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    if (fresh) {
        while (!muse_bootguard_is_healthy()) vTaskDelay(pdMS_TO_TICKS(1000));
        if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
            ESP_LOGI(TAG, "version nueva sana: queda");
        }
    }
    tell_if_updated(fresh);
    if (!CONFIG_LLAMA_OTA_URL[0]) {
        status("Apagadas", NULL);
        vTaskDelete(NULL);
        return;
    }
    int64_t next = -1;   /* ms de uptime de la proxima busqueda; -1: al conectarse */
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000));
        int64_t now = esp_timer_get_time() / 1000;
        if (!s_net) {
            if (s_check_now) {
                s_check_now = false;
                status("Sin Wi-Fi", NULL);
            }
            continue;
        }
        if (next < 0) next = now + FIRST_CHECK_MS;
        if (s_check_now || now >= next) {
            bool by_hand = s_check_now;
            s_check_now = false;
            check(by_hand);
            next = esp_timer_get_time() / 1000 + (int64_t)CONFIG_LLAMA_OTA_HOURS * 3600 * 1000;
        }
    }
}

void llama_ota_start(void)
{
    if (!s_task) xTaskCreate(ota_task, "llama_ota", 8192, NULL, 3, &s_task);
}

void llama_ota_net(bool up)
{
    s_net = up;
    if (s_task) xTaskNotifyGive(s_task);
}

void llama_ota_check_now(void)
{
    s_check_now = true;
    if (s_task) xTaskNotifyGive(s_task);
}

bool llama_ota_console(const char *line)
{
    if (!strcmp(line, "ota?")) {
        printf("llama: version %s; actualizaciones: %s\n", esp_app_get_description()->version, s_status);
        return true;
    }
    if (!strcmp(line, "ota.check")) {
        llama_ota_check_now();
        printf("llama: buscando actualizacion\n");
        return true;
    }
    return false;
}

/* ---- Ajustes > About: un renglon para buscar a mano --------------------------------- */

static lv_obj_t *s_ui_label;
static lv_timer_t *s_ui_timer;

static void ui_tick(lv_timer_t *t)
{
    (void)t;
    if (s_ui_label) lv_label_set_text(s_ui_label, s_status);
}

static void ui_click(lv_event_t *e)
{
    (void)e;
    llama_ota_check_now();
    strlcpy(s_status, s_net ? "Buscando..." : "Sin Wi-Fi", sizeof s_status);
    ui_tick(NULL);
}

static void ui_gone(lv_event_t *e)
{
    (void)e;
    s_ui_label = NULL;
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
}

/* Lo llama la pagina About del SDK (parche 0007), en el hilo de la interfaz. */
void muse_settings_about_extra(lv_obj_t *list)
{
    lv_obj_t *b = lv_button_create(list);
    lv_obj_set_width(b, lv_pct(100));
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x5e3f2f), 0);
    lv_obj_set_style_pad_ver(b, 12, 0);
    lv_obj_t *t = lv_label_create(b);
    lv_label_set_text(t, LV_SYMBOL_REFRESH "  Buscar actualización");
    lv_obj_set_style_text_font(t, muse_lang_montserrat(&lv_font_montserrat_16), 0);
    lv_obj_set_style_text_color(t, lv_color_hex(0xfff4e6), 0);
    lv_obj_center(t);
    lv_obj_add_event_cb(b, ui_click, LV_EVENT_CLICKED, NULL);

    s_ui_label = lv_label_create(list);
    lv_obj_set_width(s_ui_label, lv_pct(100));
    lv_label_set_long_mode(s_ui_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(s_ui_label, muse_lang_montserrat(&lv_font_montserrat_16), 0);
    lv_obj_set_style_text_color(s_ui_label, lv_color_hex(0xc9a68a), 0);
    lv_obj_add_event_cb(s_ui_label, ui_gone, LV_EVENT_DELETE, NULL);
    if (!s_ui_timer) s_ui_timer = lv_timer_create(ui_tick, 500, NULL);
    ui_tick(NULL);
    llama_msg_about(list);
}
