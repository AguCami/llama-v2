/*
 * La mascota que crece: cuidarla y jugar con ella le da puntos, y con los
 * puntos sube de nivel. Algunos niveles traen un premio nuevo en la varita
 * (un accesorio o un pelaje: avatar/llama_looks.inc, campo nivel).
 *
 * Puntos: charlar (2 por charla), darle de comer (5), ganar una estrella en
 * un juego o al aprender algo (10; Gemini llama a dar_estrella) y terminar un
 * temporizador (5). Cada cosa tiene un tope por dia, para que no se pueda
 * subir de nivel en una tarde repitiendo lo mismo.
 *
 * Consola: >mascota? >mascota.xp=N (suma, para probar)
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include "llama_priv.h"
#include "muse_state.h"

static const char *TAG = "llama.mascota";

#define NIVEL_MAX 20

static volatile int32_t s_xp, s_stars;
static volatile int s_level_up;          /* nivel nuevo para contar en pantalla; 0: nada */
static int s_today = -1, s_got[4];
static const int TOPE_DIA[4] = { 20, 15, 60, 15 };
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* Puntos que hacen falta para llegar a cada nivel. */
static int32_t xp_for(int level)
{
    static const int32_t T[] = { 0, 0, 30, 80, 150, 250, 400 };
    if (level <= 6) {
        return T[level < 1 ? 1 : level];
    }
    return 400 + (level - 6) * 200;
}

static int level_of(int32_t xp)
{
    int l = 1;
    while (l < NIVEL_MAX && xp >= xp_for(l + 1)) {
        l++;
    }
    return l;
}

int llama_pet_level(void)
{
    return level_of(s_xp);
}

/* Para la insignia del menu: puntos dentro del nivel y los que hacen falta. */
void llama_pet_progress(int *have, int *need)
{
    int l = level_of(s_xp);
    *have = (int)(s_xp - xp_for(l));
    *need = l >= NIVEL_MAX ? 0 : (int)(xp_for(l + 1) - xp_for(l));
}

int llama_pet_stars(void)
{
    return (int)s_stars;
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_i32(h, "xp", s_xp);
        nvs_set_i32(h, "stars", s_stars);
        nvs_commit(h);
        nvs_close(h);
    }
}

static int today(void)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    return t > 1700000000 ? tm.tm_yday : -1;
}

void llama_pet_xp(int pts, int why)
{
    if (why < 0 || why > 3 || pts <= 0) {
        return;
    }
    portENTER_CRITICAL(&s_mux);
    int d = today();
    if (d != s_today) {
        s_today = d;
        memset(s_got, 0, sizeof s_got);
    }
    int room = TOPE_DIA[why] - s_got[why];
    pts = pts < room ? pts : room;
    int before = level_of(s_xp);
    if (pts > 0) {
        s_got[why] += pts;
        s_xp += pts;
    }
    int after = level_of(s_xp);
    if (after > before) {
        s_level_up = after;
    }
    portEXIT_CRITICAL(&s_mux);
    if (pts > 0) {
        save();
    }
    if (after > before) {
        ESP_LOGI(TAG, "subio al nivel %d", after);
        llama_avatar_sparkle();
        muse_state_make_happy();
    }
}

static void pet_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        int l = s_level_up;
        if (l && muse_state_mode(NULL) == MUSE_MODE_IDLE && !llama_voice_busy()) {
            s_level_up = 0;
            const char *p = llama_avatar_premio(l);
            if (p) {
                muse_state_set_caption("¡Nivel %d! Algo nuevo en la varita", l);
            } else {
                muse_state_set_caption("¡Subí al nivel %d!", l);
            }
        }
    }
}

void llama_pet_start(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        int32_t v;
        if (nvs_get_i32(h, "xp", &v) == ESP_OK) s_xp = v;
        if (nvs_get_i32(h, "stars", &v) == ESP_OK) s_stars = v;
        nvs_close(h);
    }
    xTaskCreate(pet_task, "llama_mascota", 3072, NULL, 2, NULL);
}

size_t llama_pet_prompt(char *out, size_t cap)
{
    int l = llama_pet_level(), have, need;
    llama_pet_progress(&have, &need);
    const char *next = NULL;
    int next_l = 0;
    for (int k = l + 1; k <= NIVEL_MAX && !next; k++) {
        next = llama_avatar_premio(k);
        next_l = k;
    }
    int n = snprintf(out, cap, "Tu nivel de mascota es %d y tienes %d estrellas.", l, (int)s_stars);
    if (need && n > 0 && (size_t)n < cap) {
        n += snprintf(out + n, cap - (size_t)n, " Te faltan %d puntos para el nivel %d.", need - have, l + 1);
    }
    if (next && n > 0 && (size_t)n < cap) {
        n += snprintf(out + n, cap - (size_t)n, " En el nivel %d ganas: %s.", next_l, next);
    }
    return n > 0 ? (size_t)n : 0;
}

static void add_status(cJSON *r)
{
    int l = llama_pet_level(), have, need;
    llama_pet_progress(&have, &need);
    cJSON_AddNumberToObject(r, "nivel", l);
    cJSON_AddNumberToObject(r, "estrellas", (int)s_stars);
    if (need) {
        cJSON_AddNumberToObject(r, "faltan_puntos_para_el_siguiente", need - have);
    }
    cJSON *got = cJSON_AddArrayToObject(r, "premios_ganados");
    for (int k = 2; k <= l; k++) {
        const char *p = llama_avatar_premio(k);
        if (p) {
            cJSON_AddItemToArray(got, cJSON_CreateString(p));
        }
    }
    for (int k = l + 1; k <= NIVEL_MAX; k++) {
        const char *p = llama_avatar_premio(k);
        if (p) {
            cJSON_AddStringToObject(r, "proximo_premio", p);
            cJSON_AddNumberToObject(r, "proximo_premio_nivel", k);
            break;
        }
    }
}

cJSON *llama_pet_tool(const char *name, const cJSON *args)
{
    if (!strcmp(name, "dar_estrella")) {
        int before = llama_pet_level();
        portENTER_CRITICAL(&s_mux);
        s_stars++;
        portEXIT_CRITICAL(&s_mux);
        llama_pet_xp(10, LLAMA_XP_ESTRELLA);
        save();
        llama_avatar_sparkle();
        muse_state_make_happy();
        cJSON *r = cJSON_CreateObject();
        add_status(r);
        int l = llama_pet_level();
        if (l > before) {
            cJSON_AddNumberToObject(r, "subio_al_nivel", l);
            const char *p = llama_avatar_premio(l);
            if (p) {
                cJSON_AddStringToObject(r, "premio_nuevo_en_la_varita", p);
            }
            s_level_up = 0;   /* lo cuenta Gemini */
        }
        const cJSON *m = cJSON_GetObjectItemCaseSensitive(args, "motivo");
        ESP_LOGI(TAG, "estrella %d: %s", (int)s_stars, cJSON_IsString(m) ? m->valuestring : "");
        return r;
    }
    if (!strcmp(name, "nivel_mascota")) {
        cJSON *r = cJSON_CreateObject();
        add_status(r);
        return r;
    }
    return NULL;
}

bool llama_pet_console(const char *line)
{
    if (!strcmp(line, "mascota?")) {
        char buf[200];
        llama_pet_prompt(buf, sizeof buf);
        printf("mascota: %ld puntos. %s\n", (long)s_xp, buf);
        return true;
    }
    int n;
    if (sscanf(line, "mascota.xp=%d", &n) == 1) {
        int before = llama_pet_level();
        s_xp = s_xp + n < 0 ? 0 : s_xp + n;
        save();
        if (llama_pet_level() > before) {
            s_level_up = llama_pet_level();
            llama_avatar_sparkle();
            muse_state_make_happy();
        }
        printf("mascota: %ld puntos, nivel %d\n", (long)s_xp, llama_pet_level());
        return true;
    }
    return false;
}
