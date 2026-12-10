/*
 * Mensajes de la familia: desde el celular le mandas "decile a Tomi que lo
 * quiero" y la llama lo dice en voz alta.
 *
 * Usa ntfy.sh (gratis, sin cuenta): cada llama tiene su "tema", un nombre
 * al azar que hace de contrasenia (llama-xxxxxxxxxx). Lo que se publica en
 * https://ntfy.sh/<tema> (con la app ntfy o desde el navegador) la llama lo
 * levanta cada 20 segundos y lo anuncia. El titulo del mensaje, si tiene, es
 * quien lo manda ("Mama").
 *
 * El tema esta en Ajustes > Mas > Acerca de, con un codigo QR para abrirlo en
 * el celular. Ojo: quien sepa el tema le puede escribir; >msg.nuevo lo cambia.
 *
 * De noche (llama_noche.c) no busca: ntfy.sh guarda los mensajes 12 horas y
 * a la maniana los trae.
 *
 * Consola: >msg? >msg.nuevo >msg.test=texto
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs.h"

/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
#include "llama_priv.h"
#include "muse_lang.h"

static const char *TAG = "llama.msg";

#define POLL_MS (20 * 1000)
#define MSG_TEXT 160

static char s_topic[24];
static char s_last_id[24];
static volatile bool s_net;
static TaskHandle_t s_task;

static void save_str(const char *k, const char *v)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, k, v);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void new_topic(void)
{
    static const char ABC[] = "abcdefghijkmnpqrstuvwxyz23456789";   /* sin l, o, 0 ni 1 */
    char t[sizeof s_topic] = "llama-";
    for (int i = 0; i < 10; i++) {
        t[6 + i] = ABC[esp_random() % (sizeof ABC - 1)];
    }
    t[16] = 0;
    strlcpy(s_topic, t, sizeof s_topic);
    s_last_id[0] = 0;
    save_str("ntfy", s_topic);
    save_str("ntfy_id", "");
}

const char *llama_msg_topic(void)
{
    return s_topic;
}

void llama_msg_net(bool up)
{
    s_net = up;
    if (up && s_task) {
        xTaskNotifyGive(s_task);
    }
}

/* Lo que devuelve ntfy.sh: un JSON por renglon. */
static void handle(char *body)
{
    for (char *line = strtok(body, "\n"); line; line = strtok(NULL, "\n")) {
        cJSON *j = cJSON_Parse(line);
        if (!j) {
            continue;
        }
        const cJSON *ev = cJSON_GetObjectItemCaseSensitive(j, "event");
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id");
        const cJSON *msg = cJSON_GetObjectItemCaseSensitive(j, "message");
        const cJSON *title = cJSON_GetObjectItemCaseSensitive(j, "title");
        if (cJSON_IsString(id)) {
            strlcpy(s_last_id, id->valuestring, sizeof s_last_id);
            save_str("ntfy_id", s_last_id);
        }
        if (cJSON_IsString(ev) && !strcmp(ev->valuestring, "message") && cJSON_IsString(msg) &&
            msg->valuestring[0]) {
            char text[MSG_TEXT + 40];
            snprintf(text, sizeof text, "%.30s|%.*s", cJSON_IsString(title) ? title->valuestring : "",
                     MSG_TEXT, msg->valuestring);
            for (char *p = text; *p; p++) {
                if (*p == '\n' || *p == '\r') *p = ' ';
            }
            ESP_LOGI(TAG, "llego: %s", text);
            llama_voice_announce(LLAMA_ANN_MENSAJE, text);
        }
        cJSON_Delete(j);
    }
}

static void msg_task(void *arg)
{
    (void)arg;
    LLAMA_PSRAM static char body[4096];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(POLL_MS));
        if (!s_net || llama_noche_ahora() || llama_voice_busy() || time(NULL) < 1700000000) {
            continue;
        }
        char url[160];
        if (s_last_id[0]) {
            snprintf(url, sizeof url, "https://ntfy.sh/%s/json?poll=1&since=%s", s_topic, s_last_id);
        } else {
            /* La primera vez, solo lo que llegue de ahora en mas. */
            snprintf(url, sizeof url, "https://ntfy.sh/%s/json?poll=1&since=%lld", s_topic,
                     (long long)time(NULL));
        }
        if (llama_http_get(url, body, sizeof body) < 0) {
            continue;
        }
        if (!s_last_id[0] && !body[0]) {
            char t[24];   /* desde ahora: la proxima vez pide desde esta hora (ntfy acepta id u hora) */
            snprintf(t, sizeof t, "%lld", (long long)time(NULL));
            strlcpy(s_last_id, t, sizeof s_last_id);
            save_str("ntfy_id", s_last_id);
        }
        handle(body);
    }
}

void llama_msg_start(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof s_topic;
        if (nvs_get_str(h, "ntfy", s_topic, &n) != ESP_OK) {
            s_topic[0] = 0;
        }
        n = sizeof s_last_id;
        if (nvs_get_str(h, "ntfy_id", s_last_id, &n) != ESP_OK) {
            s_last_id[0] = 0;
        }
        nvs_close(h);
    }
    if (strncmp(s_topic, "llama-", 6) || strlen(s_topic) != 16) {
        new_topic();
    }
    ESP_LOGI(TAG, "mensajes en https://ntfy.sh/%s", s_topic);
    xTaskCreate(msg_task, "llama_msg", 6144, NULL, 2, &s_task);
}

bool llama_msg_console(const char *line)
{
    if (!strcmp(line, "msg?")) {
        printf("msg: https://ntfy.sh/%s (ultimo %s)\n", s_topic, s_last_id[0] ? s_last_id : "-");
        return true;
    }
    if (!strcmp(line, "msg.nuevo")) {
        new_topic();
        printf("msg: tema nuevo https://ntfy.sh/%s\n", s_topic);
        return true;
    }
    if (!strncmp(line, "msg.test=", 9)) {
        char text[MSG_TEXT + 8];
        snprintf(text, sizeof text, "Prueba|%s", line + 9);
        llama_voice_announce(LLAMA_ANN_MENSAJE, text);
        return true;
    }
    return false;
}

/* ---- en Ajustes > Acerca de --------------------------------------------------------- */

void llama_msg_about(void *parent)
{
    lv_obj_t *list = parent;
    lv_obj_t *t = lv_label_create(list);
    lv_obj_set_width(t, lv_pct(100));
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(t, muse_lang_montserrat(&lv_font_montserrat_16), 0);
    lv_obj_set_style_text_color(t, lv_color_hex(0xff9ec4), 0);
    lv_label_set_text(t, "Mensajes de la familia");

    char url[48];
    snprintf(url, sizeof url, "https://ntfy.sh/%s", s_topic);
#if LV_USE_QRCODE
    lv_obj_t *qr = lv_qrcode_create(list);
    lv_qrcode_set_size(qr, 132);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x2a1c15));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xfff4e6));
    lv_qrcode_update(qr, url, strlen(url));
    lv_obj_set_style_border_color(qr, lv_color_hex(0xfff4e6), 0);
    lv_obj_set_style_border_width(qr, 6, 0);
#endif
    lv_obj_t *d = lv_label_create(list);
    lv_obj_set_width(d, lv_pct(100));
    lv_label_set_long_mode(d, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(d, muse_lang_montserrat(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(d, lv_color_hex(0xc9a68a), 0);
    lv_label_set_text_fmt(d,
                          "Escanea el código o abre ntfy.sh/%s en el celular (o la app ntfy) y escribe: "
                          "la llama lo dice en voz alta. En el título, quién lo manda.",
                          s_topic);
}
