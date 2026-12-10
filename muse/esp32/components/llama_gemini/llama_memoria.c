/*
 * La memoria de la llama: lo que le cuentan de la familia ("me llamo Tomi",
 * "mi perro se llama Rocky", "cumplo anios el 3 de mayo").
 *
 * Gemini lo guarda con recordar_dato y lo borra con olvidar_dato. Se guarda
 * en NVS, y al abrir cada charla va en las instrucciones (llama_voice.c), asi
 * que al otro dia la llama todavia lo sabe.
 *
 * Consola: >mem? (lista), >mem.borrar (todo).
 */
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
#include "llama_priv.h"

static const char *TAG = "llama.mem";

#define MEM_MAX 16
#define MEM_TEXT 80

static char s_mem[MEM_MAX][MEM_TEXT];
static SemaphoreHandle_t s_lock;

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "mem", s_mem, sizeof s_mem);
        nvs_commit(h);
        nvs_close(h);
    }
}

void llama_mem_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof s_mem;
        if (nvs_get_blob(h, "mem", s_mem, &n) != ESP_OK || n != sizeof s_mem) {
            memset(s_mem, 0, sizeof s_mem);
        }
        nvs_close(h);
    }
    for (int i = 0; i < MEM_MAX; i++) {
        s_mem[i][MEM_TEXT - 1] = 0;
    }
}

size_t llama_mem_prompt(char *out, size_t cap)
{
    size_t o = 0;
    if (cap) {
        out[0] = 0;
    }
    if (!s_lock) {
        return 0;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < MEM_MAX && o + 1 < cap; i++) {
        if (s_mem[i][0]) {
            int n = snprintf(out + o, cap - o, "%d) %s\n", i + 1, s_mem[i]);
            o += n > 0 ? (size_t)n : 0;
        }
    }
    xSemaphoreGive(s_lock);
    return o < cap ? o : cap - 1;
}

/* Las palabras se comparan sin mayusculas, para no guardar dos veces lo mismo. */
static bool same(const char *a, const char *b)
{
    return !strcasecmp(a, b);
}

cJSON *llama_mem_tool(const char *name, const cJSON *args)
{
    if (strcmp(name, "recordar_dato") && strcmp(name, "olvidar_dato")) {
        return NULL;
    }
    cJSON *r = cJSON_CreateObject();
    if (!s_lock) {
        cJSON_AddStringToObject(r, "error", "la memoria todavia no arranco");
        return r;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!strcmp(name, "recordar_dato")) {
        const cJSON *d = cJSON_GetObjectItemCaseSensitive(args, "dato");
        const cJSON *rep = cJSON_GetObjectItemCaseSensitive(args, "reemplaza");
        if (!cJSON_IsString(d) || !d->valuestring[0]) {
            cJSON_AddStringToObject(r, "error", "falta el dato");
        } else {
            int slot = -1;
            if (cJSON_IsNumber(rep) && rep->valueint >= 1 && rep->valueint <= MEM_MAX) {
                slot = rep->valueint - 1;   /* corrige uno viejo ("ahora tengo 7") */
            }
            for (int i = 0; i < MEM_MAX && slot < 0; i++) {
                if (s_mem[i][0] && same(s_mem[i], d->valuestring)) {
                    slot = i;
                }
            }
            for (int i = 0; i < MEM_MAX && slot < 0; i++) {
                if (!s_mem[i][0]) {
                    slot = i;
                }
            }
            if (slot < 0) {
                cJSON_AddStringToObject(r, "error", "la memoria esta llena (16 datos); hay que olvidar alguno");
            } else {
                strlcpy(s_mem[slot], d->valuestring, MEM_TEXT);
                save();
                cJSON_AddBoolToObject(r, "ok", 1);
                cJSON_AddNumberToObject(r, "numero", slot + 1);
                ESP_LOGI(TAG, "recuerdo %d: %s", slot + 1, s_mem[slot]);
            }
        }
    } else {
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(args, "numero");
        int k = cJSON_IsNumber(n) ? n->valueint : -1;
        if (k == 0) {
            memset(s_mem, 0, sizeof s_mem);
            save();
            cJSON_AddStringToObject(r, "ok", "olvide todo");
        } else if (k >= 1 && k <= MEM_MAX && s_mem[k - 1][0]) {
            cJSON_AddStringToObject(r, "olvidado", s_mem[k - 1]);
            s_mem[k - 1][0] = 0;
            save();
        } else {
            cJSON_AddStringToObject(r, "error", "no hay un dato con ese numero");
        }
    }
    xSemaphoreGive(s_lock);
    return r;
}

bool llama_mem_console(const char *line)
{
    if (!strcmp(line, "mem?")) {
        LLAMA_PSRAM static char buf[MEM_MAX * (MEM_TEXT + 6)];
        llama_mem_prompt(buf, sizeof buf);
        printf("%s", buf[0] ? buf : "mem: nada\n");
        return true;
    }
    if (!strcmp(line, "mem.borrar")) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memset(s_mem, 0, sizeof s_mem);
        save();
        xSemaphoreGive(s_lock);
        printf("mem: borrada\n");
        return true;
    }
    return false;
}
