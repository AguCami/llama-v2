/*
 * El animo de la llama: se pone con hambre si nadie le da de comer y triste
 * si nadie le hace caso por mucho tiempo.
 *
 * - Comer: se lo das por voz ("te doy una zanahoria"); Gemini llama a
 *   dar_de_comer.
 * - Mimos: tocarla en la pantalla, o hablarle.
 * - Con hambre: mastica seguido y pone la boca seria. Triste: ojos a media
 *   asta, orejas caidas y boca triste (avatar/muse_pixel.c). Cuando cambia,
 *   lo dice un ratito abajo ("Tengo hambre...").
 * - Gemini lo sabe con estado_animo, para contarlo con ternura si le
 *   preguntan como esta. Nunca reta ni hace sentir culpa (INSTRUCTIONS).
 *
 * Las horas se cuentan con la hora de internet y se guardan en NVS, asi que
 * apagarla no la "congela": si estuvo guardada dos dias, se va a extranar.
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

static const char *TAG = "llama.animo";

#define HAMBRE_H 8          /* horas sin comer para tener hambre */
#define TRISTE_COMIDA_H 24  /* ... y para ponerse triste */
#define TRISTE_MIMOS_H 18   /* horas sin que nadie le hable ni la toque */
#define SAVE_EVERY_S 600    /* los mimos se guardan cada tanto, no a cada toque */

static int64_t s_fed, s_att;     /* ultima comida, ultimo mimo (hora unix) */
static int64_t s_att_saved;
static volatile int s_mood = LLAMA_MOOD_FELIZ;
static volatile int s_forced = -1;   /* consola: animo=... */

static int64_t now_s(void)
{
    time_t t = time(NULL);
    return t > 1700000000 ? t : 0;
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_i64(h, "fed", s_fed);
        nvs_set_i64(h, "att", s_att);
        nvs_commit(h);
        nvs_close(h);
    }
    s_att_saved = s_att;
}

static void load(void)
{
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_i64(h, "fed", &s_fed);
        nvs_get_i64(h, "att", &s_att);
        nvs_close(h);
    }
    s_att_saved = s_att;
}

static int compute(void)
{
    if (s_forced >= 0) {
        return s_forced;
    }
    int64_t now = now_s();
    if (!now || !s_fed || !s_att) {
        return LLAMA_MOOD_FELIZ;
    }
    int64_t sin_comer = (now - s_fed) / 3600, sin_mimos = (now - s_att) / 3600;
    if (sin_mimos >= TRISTE_MIMOS_H || sin_comer >= TRISTE_COMIDA_H) {
        return LLAMA_MOOD_TRISTE;
    }
    if (sin_comer >= HAMBRE_H) {
        return LLAMA_MOOD_HAMBRE;
    }
    return LLAMA_MOOD_FELIZ;
}

static const char *mood_name(int m)
{
    return m == LLAMA_MOOD_TRISTE ? "triste" : m == LLAMA_MOOD_HAMBRE ? "con hambre" : "contenta";
}

static void update(bool say)
{
    int m = compute();
    if (m == s_mood) {
        return;
    }
    int was = s_mood;
    s_mood = m;
    llama_avatar_set_mood(m);
    ESP_LOGI(TAG, "ahora esta %s", mood_name(m));
    if (!say || muse_state_mode(NULL) != MUSE_MODE_IDLE) {
        return;
    }
    if (m == LLAMA_MOOD_HAMBRE) {
        muse_state_set_caption("%s", "Tengo hambre...");
    } else if (m == LLAMA_MOOD_TRISTE) {
        muse_state_set_caption("%s", "Te extrañé...");
    } else if (was != LLAMA_MOOD_FELIZ) {
        muse_state_make_happy();
    }
}

void llama_animo_attention(void)
{
    int64_t now = now_s();
    if (!now) {
        return;
    }
    s_att = now;
    if (!s_fed) {
        s_fed = now;
    }
    if (now - s_att_saved > SAVE_EVERY_S || s_mood == LLAMA_MOOD_TRISTE) {
        save();
    }
    update(true);
}

static void animo_task(void *arg)
{
    (void)arg;
    uint32_t seq = muse_state_happy_seq();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        int64_t now = now_s();
        if (now && (!s_fed || !s_att)) {   /* la primera vez: recien comida y mimada */
            s_fed = s_fed ? s_fed : now;
            s_att = s_att ? s_att : now;
            save();
        }
        uint32_t q = muse_state_happy_seq();
        if (q != seq) {   /* la tocaron (salta contenta): un mimo */
            seq = q;
            llama_animo_attention();
        }
        update(true);
    }
}

void llama_animo_start(void)
{
    load();
    s_mood = compute();
    llama_avatar_set_mood(s_mood);
    xTaskCreate(animo_task, "llama_animo", 3072, NULL, 2, NULL);
}

/* ---- las funciones de Gemini ---------------------------------------------------- */

cJSON *llama_animo_tool(const char *name, const cJSON *args)
{
    if (!strcmp(name, "dar_de_comer")) {
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(args, "comida");
        int64_t now = now_s();
        cJSON *r = cJSON_CreateObject();
        if (now) {
            s_fed = s_att = now;
            save();
        }
        if (s_forced >= 0) {
            s_forced = -1;
        }
        update(false);
        muse_state_make_happy();
        llama_pet_xp(5, LLAMA_XP_COMIDA);
        cJSON_AddBoolToObject(r, "ok", 1);
        cJSON_AddStringToObject(r, "comio", cJSON_IsString(c) ? c->valuestring : "algo rico");
        cJSON_AddStringToObject(r, "animo", mood_name(s_mood));
        ESP_LOGI(TAG, "comio %s", cJSON_IsString(c) ? c->valuestring : "algo");
        return r;
    }
    if (!strcmp(name, "estado_animo")) {
        int64_t now = now_s();
        cJSON *r = cJSON_CreateObject();
        cJSON_AddStringToObject(r, "animo", mood_name(s_mood));
        if (now && s_fed && s_att) {
            cJSON_AddNumberToObject(r, "horas_sin_comer", (double)((now - s_fed) / 3600));
            cJSON_AddNumberToObject(r, "horas_sin_mimos", (double)((now - s_att) / 3600));
        }
        return r;
    }
    return NULL;
}

bool llama_animo_console(const char *line)
{
    if (!strcmp(line, "animo?")) {
        int64_t now = now_s();
        printf("animo: %s; sin comer %lld h, sin mimos %lld h%s\n", mood_name(s_mood),
               now && s_fed ? (long long)((now - s_fed) / 3600) : -1LL,
               now && s_att ? (long long)((now - s_att) / 3600) : -1LL, s_forced >= 0 ? " (forzado)" : "");
        return true;
    }
    if (!strncmp(line, "animo=", 6)) {   /* para probar: feliz, hambre, triste o auto */
        const char *v = line + 6;
        s_forced = !strcmp(v, "hambre") ? LLAMA_MOOD_HAMBRE
                   : !strcmp(v, "triste") ? LLAMA_MOOD_TRISTE
                   : !strcmp(v, "feliz") ? LLAMA_MOOD_FELIZ : -1;
        update(true);
        printf("animo: %s\n", mood_name(s_mood));
        return true;
    }
    return false;
}
