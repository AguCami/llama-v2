/*
 * Temporizador con la llama: "dos minutos para lavarme los dientes".
 *
 * Gemini lo pone con temporizador y lo saca con cancelar_temporizador.
 * Mientras corre, abajo se ve la cuenta ("Dientes  1:45") y cada tanto una
 * frase para dar animo; la llama salta de contenta de vez en cuando. Al
 * terminar suena la campanita y la llama lo festeja en voz alta (y suma
 * puntos a la mascota).
 *
 * No necesita la hora de internet: cuenta con el reloj de la placa. Si se
 * reinicia, se pierde (es para cosas cortas).
 *
 * Consola: >timer=segundos[,motivo], >timer?
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "llama_priv.h"
#include "muse_state.h"

static const char *TAG = "llama.timer";

#define TIMER_MAX_S (3 * 3600)

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_end_us;            /* 0: no hay */
static int s_total_s;
static char s_why[48];

static int64_t now_us(void)
{
    return esp_timer_get_time();
}

static void set(int secs, const char *why)
{
    portENTER_CRITICAL(&s_mux);
    s_total_s = secs;
    s_end_us = secs > 0 ? now_us() + (int64_t)secs * 1000000 : 0;
    strlcpy(s_why, why && *why ? why : "", sizeof s_why);
    portEXIT_CRITICAL(&s_mux);
}

static int left_s(void)
{
    int64_t e = s_end_us;
    if (!e) {
        return -1;
    }
    int64_t d = e - now_us();
    return d > 0 ? (int)((d + 999999) / 1000000) : 0;
}

/* Para que entre en un renglon: la primera palabra con mayuscula. */
static void short_why(char *out, size_t cap)
{
    char w[sizeof s_why];
    portENTER_CRITICAL(&s_mux);
    strlcpy(w, s_why, sizeof w);
    portEXIT_CRITICAL(&s_mux);
    strlcpy(out, w[0] ? w : "Tiempo", cap);
    if (out[0] >= 'a' && out[0] <= 'z') {
        out[0] -= 32;
    }
    if (strlen(out) > 22) {
        out[22] = 0;
    }
}

bool llama_timer_caption(char *out, size_t cap)
{
    int s = left_s();
    if (s < 0) {
        return false;
    }
    static const char *const ANIMO[] = { "¡Vamos!", "¡Tú puedes!", "¡Muy bien!", "¡Ya falta menos!", "¡Sigue así!" };
    char why[24];
    short_why(why, sizeof why);
    int el = s_total_s - s;
    if (s > 3 && el > 4 && (el / 5) % 3 == 2) {   /* cada tanto, una frase de animo */
        snprintf(out, cap, "%s", ANIMO[(el / 15) % 5]);
    } else if (s >= 3600) {
        snprintf(out, cap, "%s  %d:%02d:%02d", why, s / 3600, s / 60 % 60, s % 60);
    } else {
        snprintf(out, cap, "%s  %d:%02d", why, s / 60, s % 60);
    }
    return true;
}

static void timer_task(void *arg)
{
    (void)arg;
    uint32_t ver = 0;
    char last[64] = "";
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        int s = left_s();
        if (s < 0) {
            last[0] = 0;
            continue;
        }
        if (s == 0) {
            char why[sizeof s_why];
            portENTER_CRITICAL(&s_mux);
            strlcpy(why, s_why, sizeof why);
            s_end_us = 0;
            portEXIT_CRITICAL(&s_mux);
            ESP_LOGI(TAG, "termino: %s", why);
            llama_pet_xp(5, LLAMA_XP_TEMPORIZADOR);
            llama_voice_announce(LLAMA_ANN_TEMPORIZADOR, why);
            continue;
        }
        /* La cuenta abajo, solo con la llama quieta (no tapa lo que dice). */
        if (muse_state_mode(NULL) == MUSE_MODE_IDLE && !llama_voice_busy()) {
            char cap[64];
            llama_timer_caption(cap, sizeof cap);
            static char cur[64];
            muse_state_caption(cur, sizeof cur, &ver);   /* solo copia si cambio */
            if (strcmp(cap, last) || strcmp(cur, cap)) {
                muse_state_set_caption("%s", cap);
                strlcpy(last, cap, sizeof last);
            }
            int el = s_total_s - s;
            if (el > 0 && el % 20 == 0 && left_s() == s) {   /* de vez en cuando, un saltito */
                static int hopped = -1;
                if (hopped != el) {
                    hopped = el;
                    muse_state_make_happy();
                }
            }
        }
    }
}

void llama_timer_start(void)
{
    xTaskCreate(timer_task, "llama_timer", 3072, NULL, 3, NULL);
}

cJSON *llama_timer_tool(const char *name, const cJSON *args)
{
    if (!strcmp(name, "temporizador")) {
        const cJSON *m = cJSON_GetObjectItemCaseSensitive(args, "minutos");
        const cJSON *sg = cJSON_GetObjectItemCaseSensitive(args, "segundos");
        const cJSON *w = cJSON_GetObjectItemCaseSensitive(args, "motivo");
        double secs = (cJSON_IsNumber(m) ? m->valuedouble * 60 : 0) + (cJSON_IsNumber(sg) ? sg->valuedouble : 0);
        cJSON *r = cJSON_CreateObject();
        if (secs < 1 || secs > TIMER_MAX_S) {
            cJSON_AddStringToObject(r, "error", "el tiempo tiene que ser de 1 segundo a 3 horas");
            return r;
        }
        set((int)(secs + 0.5), cJSON_IsString(w) ? w->valuestring : "");
        cJSON_AddBoolToObject(r, "ok", 1);
        cJSON_AddNumberToObject(r, "segundos", (int)(secs + 0.5));
        ESP_LOGI(TAG, "%d s: %s", (int)(secs + 0.5), s_why);
        return r;
    }
    if (!strcmp(name, "cancelar_temporizador")) {
        cJSON *r = cJSON_CreateObject();
        int s = left_s();
        set(0, NULL);
        cJSON_AddBoolToObject(r, "habia", s >= 0);
        if (muse_state_mode(NULL) == MUSE_MODE_IDLE) {
            muse_state_set_caption("%s", "");
        }
        return r;
    }
    if (!strcmp(name, "ver_temporizador")) {
        cJSON *r = cJSON_CreateObject();
        int s = left_s();
        if (s < 0) {
            cJSON_AddStringToObject(r, "temporizador", "no hay ninguno");
        } else {
            cJSON_AddNumberToObject(r, "faltan_segundos", s);
            cJSON_AddStringToObject(r, "motivo", s_why);
        }
        return r;
    }
    return NULL;
}

bool llama_timer_console(const char *line)
{
    if (!strcmp(line, "timer?")) {
        int s = left_s();
        printf("timer: %s%d s %s\n", s < 0 ? "no hay; " : "", s < 0 ? 0 : s, s_why);
        return true;
    }
    if (!strncmp(line, "timer=", 6)) {
        const char *c = strchr(line, ',');
        set(atoi(line + 6), c ? c + 1 : "prueba");
        printf("timer: %d s\n", left_s());
        return true;
    }
    return false;
}
