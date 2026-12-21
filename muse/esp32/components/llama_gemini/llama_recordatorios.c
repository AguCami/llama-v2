/*
 * Recordatorios y alarmas que se piden por voz ("avisame en 10 minutos que
 * saque la torta", "despertame todos los dias a las 7").
 *
 * Gemini los pone con poner_recordatorio, los lista con ver_recordatorios y
 * los borra con borrar_recordatorio. Se guardan en NVS (sobreviven a un
 * reinicio). Cuando llega la hora, la pantalla se prende, suena una
 * campanita, la llama lo dice con su voz (si hay Wi-Fi y clave) y el texto
 * queda escrito un minuto.
 *
 * Necesitan la hora de internet (SNTP): sin hora no se pueden poner.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#include "llama_priv.h"

static const char *TAG = "llama.rec";

#define REC_MAX 8
#define REC_TEXT 64
#define STALE_S (6 * 3600)      /* uno vencido hace mas que esto (estaba apagada) no suena */

typedef struct {
    int64_t when;               /* hora unix; 0: libre */
    uint8_t daily;
    char text[REC_TEXT];
} rec_t;

static rec_t s_rec[REC_MAX];
static SemaphoreHandle_t s_lock;

static bool time_known(void)
{
    return time(NULL) > 1700000000;
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "recs", s_rec, sizeof s_rec);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void load(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof s_rec;
        if (nvs_get_blob(h, "recs", s_rec, &n) != ESP_OK || n != sizeof s_rec) {
            memset(s_rec, 0, sizeof s_rec);
        }
        nvs_close(h);
    }
}

static void fmt_when(int64_t when, char *out, size_t cap)
{
    time_t t = (time_t)when;
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(out, cap, "%Y-%m-%d %H:%M", &tm);
}

/* La proxima vez que el reloj marca hh:mm (hoy o manana). */
static int64_t next_at(int hh, int mm)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    tm.tm_hour = hh;
    tm.tm_min = mm;
    tm.tm_sec = 0;
    time_t t = mktime(&tm);
    if (t <= now) {
        tm.tm_mday += 1;
        t = mktime(&tm);
    }
    return t;
}

static void list_into(cJSON *arr)
{
    for (int i = 0; i < REC_MAX; i++) {
        if (!s_rec[i].when) {
            continue;
        }
        cJSON *o = cJSON_CreateObject();
        char w[24];
        fmt_when(s_rec[i].when, w, sizeof w);
        cJSON_AddNumberToObject(o, "numero", i + 1);
        cJSON_AddStringToObject(o, "texto", s_rec[i].text);
        cJSON_AddStringToObject(o, "cuando", w);
        cJSON_AddBoolToObject(o, "todos_los_dias", s_rec[i].daily);
        cJSON_AddItemToArray(arr, o);
    }
}

/* ---- las funciones de Gemini ---------------------------------------------------- */

cJSON *llama_rec_tool(const char *name, const cJSON *args)
{
    if (strcmp(name, "poner_recordatorio") && strcmp(name, "ver_recordatorios") &&
        strcmp(name, "borrar_recordatorio")) {
        return NULL;
    }
    cJSON *r = cJSON_CreateObject();
    if (!time_known()) {
        cJSON_AddStringToObject(r, "error", "todavia no se la hora (falta internet)");
        return r;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!strcmp(name, "poner_recordatorio")) {
        const cJSON *tx = cJSON_GetObjectItemCaseSensitive(args, "texto");
        const cJSON *mins = cJSON_GetObjectItemCaseSensitive(args, "en_minutos");
        const cJSON *hora = cJSON_GetObjectItemCaseSensitive(args, "hora");
        const cJSON *daily = cJSON_GetObjectItemCaseSensitive(args, "todos_los_dias");
        int64_t when = 0;
        int hh, mm;
        if (cJSON_IsNumber(mins) && mins->valuedouble > 0) {
            when = time(NULL) + (int64_t)(mins->valuedouble * 60 + 0.5);
        } else if (cJSON_IsString(hora) && sscanf(hora->valuestring, "%d:%d", &hh, &mm) == 2 && hh >= 0 &&
                   hh < 24 && mm >= 0 && mm < 60) {
            when = next_at(hh, mm);
        }
        int slot = -1;
        for (int i = 0; i < REC_MAX && slot < 0; i++) {
            if (!s_rec[i].when) {
                slot = i;
            }
        }
        if (!when) {
            cJSON_AddStringToObject(r, "error", "falta cuando: en_minutos o hora (HH:MM)");
        } else if (slot < 0) {
            cJSON_AddStringToObject(r, "error", "ya hay 8 recordatorios; hay que borrar alguno");
        } else {
            rec_t *e = &s_rec[slot];
            e->when = when;
            e->daily = cJSON_IsTrue(daily);
            strlcpy(e->text, cJSON_IsString(tx) && tx->valuestring[0] ? tx->valuestring : "Recordatorio",
                    sizeof e->text);
            save();
            char w[24];
            fmt_when(when, w, sizeof w);
            cJSON_AddBoolToObject(r, "ok", 1);
            cJSON_AddNumberToObject(r, "numero", slot + 1);
            cJSON_AddStringToObject(r, "cuando", w);
            cJSON_AddBoolToObject(r, "todos_los_dias", e->daily);
            ESP_LOGI(TAG, "nuevo %d: %s a las %s%s", slot + 1, e->text, w, e->daily ? " (todos los dias)" : "");
        }
    } else if (!strcmp(name, "ver_recordatorios")) {
        list_into(cJSON_AddArrayToObject(r, "recordatorios"));
    } else {
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(args, "numero");
        int k = cJSON_IsNumber(n) ? n->valueint : -1;
        if (k == 0) {
            memset(s_rec, 0, sizeof s_rec);
            save();
            cJSON_AddStringToObject(r, "ok", "borrados todos");
        } else if (k >= 1 && k <= REC_MAX && s_rec[k - 1].when) {
            memset(&s_rec[k - 1], 0, sizeof s_rec[0]);
            save();
            cJSON_AddNumberToObject(r, "borrado", k);
        } else {
            cJSON_AddStringToObject(r, "error", "no hay recordatorio con ese numero");
        }
    }
    xSemaphoreGive(s_lock);
    return r;
}

/* ---- cuando llega la hora ------------------------------------------------------- */

static void rec_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        if (!time_known()) {
            continue;
        }
        int64_t now = time(NULL);
        char text[REC_TEXT] = "";
        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool changed = false;
        for (int i = 0; i < REC_MAX && !text[0]; i++) {
            rec_t *e = &s_rec[i];
            if (!e->when || e->when > now) {
                continue;
            }
            if (now - e->when < STALE_S) {
                strlcpy(text, e->text, sizeof text);
            }
            if (e->daily) {
                while (e->when <= now) {
                    e->when += 24 * 3600;
                }
            } else {
                memset(e, 0, sizeof *e);
            }
            changed = true;
        }
        if (changed) {
            save();
        }
        xSemaphoreGive(s_lock);
        if (text[0]) {
            ESP_LOGI(TAG, "suena: %s", text);
            llama_voice_announce(LLAMA_ANN_RECORDATORIO, text);
        }
    }
}

void llama_rec_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    load();
    xTaskCreate(rec_task, "llama_rec", 3072, NULL, 3, NULL);
}

bool llama_rec_console(const char *line)
{
    if (!strcmp(line, "rec?")) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int n = 0;
        for (int i = 0; i < REC_MAX; i++) {
            if (s_rec[i].when) {
                char w[24];
                fmt_when(s_rec[i].when, w, sizeof w);
                printf("rec %d: %s  %s%s\n", i + 1, w, s_rec[i].text, s_rec[i].daily ? "  (todos los dias)" : "");
                n++;
            }
        }
        xSemaphoreGive(s_lock);
        if (!n) {
            printf("rec: ninguno\n");
        }
        return true;
    }
    if (!strncmp(line, "rec.test=", 9)) {   /* suena ya, para probar */
        llama_voice_announce(LLAMA_ANN_RECORDATORIO, line + 9);
        return true;
    }
    return false;
}
