/*
 * Buenos dias y buenas noches.
 *
 * Con un horario puesto (por voz: "a las 21 a dormir y a las 7:30 nos
 * levantamos"; Gemini llama a horario_de_dormir):
 * - A la hora de dormir la llama bosteza un buenas noches y se duerme
 *   (pantalla apagada).
 * - Hasta la hora de despertar no conversa: si la tocan, dice "Shh..." en
 *   pantalla y vuelve a dormirse. Los mensajes de la familia esperan a la
 *   maniana; las alarmas y temporizadores si suenan.
 * - A la hora de despertar prende la pantalla y saluda con el dia, los
 *   recordatorios y el clima.
 *
 * Necesita la hora de internet. Consola: >noche? >noche=HH:MM-HH:MM >noche=no
 * >noche.test=dormir|despertar
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include "llama_priv.h"
#include "muse_state.h"

static const char *TAG = "llama.noche";

static volatile int s_dormir = -1, s_despertar = -1;   /* minuto del dia; -1: sin horario */
static volatile bool s_test_night;

static int min_now(void)
{
    time_t t = time(NULL);
    if (t < 1700000000) {
        return -1;
    }
    struct tm tm;
    localtime_r(&t, &tm);
    return tm.tm_hour * 60 + tm.tm_min;
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_i16(h, "dormir", (int16_t)s_dormir);
        nvs_set_i16(h, "despertar", (int16_t)s_despertar);
        nvs_commit(h);
        nvs_close(h);
    }
}

bool llama_noche_ahora(void)
{
    if (s_test_night) {
        return true;
    }
    int d = s_dormir, w = s_despertar, m = min_now();
    if (d < 0 || w < 0 || m < 0 || d == w) {
        return false;
    }
    return d < w ? (m >= d && m < w) : (m >= d || m < w);
}

static void hhmm(int m, char *out, size_t cap)
{
    snprintf(out, cap, "%02d:%02d", (m / 60) % 24, m % 60);
}

size_t llama_noche_prompt(char *out, size_t cap)
{
    if (s_dormir < 0 || s_despertar < 0) {
        return (size_t)snprintf(out, cap, "No hay horario de dormir puesto.");
    }
    char a[12], b[12];
    hhmm(s_dormir, a, sizeof a);
    hhmm(s_despertar, b, sizeof b);
    return (size_t)snprintf(out, cap, "Horario de dormir: a las %s a dormir y a las %s a despertarse.", a, b);
}

static void noche_task(void *arg)
{
    (void)arg;
    int last = -1;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        int m = min_now();
        if (m < 0 || m == last) {
            continue;
        }
        last = m;
        if (s_dormir >= 0 && m == s_dormir) {
            ESP_LOGI(TAG, "hora de dormir");
            llama_voice_announce(LLAMA_ANN_NOCHE, "");
        } else if (s_despertar >= 0 && m == s_despertar) {
            ESP_LOGI(TAG, "hora de despertar");
            llama_voice_announce(LLAMA_ANN_DIA, "");
        }
    }
}

void llama_noche_start(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        int16_t v;
        if (nvs_get_i16(h, "dormir", &v) == ESP_OK) s_dormir = v;
        if (nvs_get_i16(h, "despertar", &v) == ESP_OK) s_despertar = v;
        nvs_close(h);
    }
    xTaskCreate(noche_task, "llama_noche", 3072, NULL, 2, NULL);
}

static int parse(const cJSON *v)
{
    int hh, mm;
    if (cJSON_IsString(v) && sscanf(v->valuestring, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh < 24 && mm >= 0 &&
        mm < 60) {
        return hh * 60 + mm;
    }
    return -1;
}

cJSON *llama_noche_tool(const char *name, const cJSON *args)
{
    if (!strcmp(name, "horario_de_dormir")) {
        int d = parse(cJSON_GetObjectItemCaseSensitive(args, "dormir"));
        int w = parse(cJSON_GetObjectItemCaseSensitive(args, "despertar"));
        cJSON *r = cJSON_CreateObject();
        if (d < 0 || w < 0 || d == w) {
            cJSON_AddStringToObject(r, "error", "faltan las dos horas, dormir y despertar, en HH:MM");
            return r;
        }
        s_dormir = d;
        s_despertar = w;
        save();
        char a[12], b[12];
        hhmm(d, a, sizeof a);
        hhmm(w, b, sizeof b);
        cJSON_AddBoolToObject(r, "ok", 1);
        cJSON_AddStringToObject(r, "dormir", a);
        cJSON_AddStringToObject(r, "despertar", b);
        ESP_LOGI(TAG, "horario %s - %s", a, b);
        return r;
    }
    if (!strcmp(name, "quitar_horario_de_dormir")) {
        s_dormir = s_despertar = -1;
        save();
        cJSON *r = cJSON_CreateObject();
        cJSON_AddBoolToObject(r, "ok", 1);
        return r;
    }
    return NULL;
}

bool llama_noche_console(const char *line)
{
    if (!strcmp(line, "noche?")) {
        char buf[96];
        llama_noche_prompt(buf, sizeof buf);
        printf("noche: %s%s\n", buf, llama_noche_ahora() ? " (ahora es de noche)" : "");
        return true;
    }
    if (!strcmp(line, "noche=no")) {
        s_dormir = s_despertar = -1;
        s_test_night = false;
        save();
        printf("noche: sin horario\n");
        return true;
    }
    int a, b, c, d;
    if (sscanf(line, "noche=%d:%d-%d:%d", &a, &b, &c, &d) == 4) {
        s_dormir = a * 60 + b;
        s_despertar = c * 60 + d;
        save();
        printf("noche: %02d:%02d - %02d:%02d\n", a, b, c, d);
        return true;
    }
    if (!strcmp(line, "noche.test=dormir")) {
        s_test_night = true;
        llama_voice_announce(LLAMA_ANN_NOCHE, "");
        return true;
    }
    if (!strcmp(line, "noche.test=despertar")) {
        s_test_night = false;
        llama_voice_announce(LLAMA_ANN_DIA, "");
        return true;
    }
    return false;
}
