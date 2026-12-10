/*
 * La voz de la llama con Gemini Live, en lugar de muse_voice.c.
 *
 * Mientras mantenes apretado el boton de hablar (o la pantalla), el
 * microfono va a Gemini por un WebSocket; al soltarlo, Gemini contesta con
 * voz, que suena por el parlante con la llama hablando y subtitulos.
 *
 * - La sesion se abre al primer toque y queda abierta 2 minutos despues de la
 *   ultima charla, asi las preguntas que siguen no esperan la conexion (y
 *   Gemini recuerda lo que se hablo). Mientras conecta, lo que decis se guarda
 *   y se manda apenas esta lista.
 * - Detectar cuando hablas lo hace el boton (activityStart / activityEnd), no
 *   Gemini: asi no se corta si haces una pausa.
 * - Si apretas mientras habla, se calla y te escucha.
 * - Gemini puede cambiar el look de la llama, decir la bateria, la hora y
 *   cambiar el volumen (funciones de gemini_proto.c).
 * - Gemini manda la voz a 24 kHz; el parlante va a 16 kHz.
 */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sdkconfig.h"

/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
#include "gemini_proto.h"
#include "llama_priv.h"
#include "muse_audio.h"
#include "muse_input.h"
#include "muse_mem.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_wifi.h"
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
#include "muse_subs.h"
#endif

static const char *TAG = "llama.voz";

#define URI "wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent"

#define RATE MUSE_AUDIO_RATE
#define CHUNK MUSE_AUDIO_CHUNK          /* 20 ms */
#define SEND_FRAMES (RATE / 10)         /* se manda de a 100 ms */
#define PRE_FRAMES (RATE * 12)          /* lo que se guarda mientras conecta */
#define PLAY_FRAMES (RATE * 60)         /* la respuesta que todavia no sono */
#define JITTER_FRAMES (RATE / 5)        /* empieza a sonar con 200 ms en espera */
#define RX_CAP (512 * 1024)             /* el mensaje mas grande que se acepta */
#define TAP_US (250 * 1000)             /* menos que esto es un toque, no hablar */
#define CONNECT_US (10 * 1000000LL)
#define REPLY_TIMEOUT_US (25 * 1000000LL)
#define SESSION_IDLE_US (120 * 1000000LL)
#define AUDIO_REST_US (20 * 1000000LL)
#define SUBS_HOLD_US (4 * 1000000LL)
#define ERROR_SHOW_US (3 * 1000000LL)

#define KEY_MAX 128

enum { EV_READY = 1 << 0, EV_CLOSED = 1 << 1 };

static QueueHandle_t s_q;
static char s_key[KEY_MAX + 1];
static char *s_setup;                   /* el primer mensaje de la sesion */

/* ---- sesion ----------------------------------------------------------------------- */

static esp_websocket_client_handle_t s_ws;
static EventGroupHandle_t s_ev;
static atomic_bool s_stale;             /* cerrada, o Gemini pidio cerrarla (goAway) */
static char s_close_why[96];
static char *s_rx;
static size_t s_rx_len;
static bool s_rx_skip;
static int64_t s_last_use;

/* ---- respuesta ----------------------------------------------------------------------- */

/* Lo que va a sonar: una cola circular de una sola tarea que escribe (la del
 * WebSocket) y una que lee (la de la voz). */
static int16_t *s_play;
static atomic_uint s_wr, s_rd;
static atomic_bool s_drop;              /* se interrumpio: descartar lo que siga llegando */
static atomic_bool s_turn_done;
static atomic_llong s_last_audio;
static gp_resampler_t s_rs;
LLAMA_PSRAM static int16_t s_rs_out[4096];

/* Subtitulos de la respuesta. */
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
static uint16_t s_reply_id;
static uint16_t s_char_off;
#endif
static atomic_bool s_subs_on;
static char s_heard[96];                /* lo que entendio, para mostrarlo mientras piensa */

/* Estado de la tarea de la voz. */
static bool s_waiting;                  /* esperando la respuesta */
static bool s_speaking;
static bool s_audio_on = true;
static int64_t s_idle_since;
static int64_t s_done_at;
static int64_t s_error_until;

/* Avisos para decir sin que nadie apriete (recordatorios, temporizador,
 * buenos dias, mensajes): una colita chica. */
#define ANN_Q 4
#define ANN_TEXT 200
typedef struct {
    int kind;
    char text[ANN_TEXT];
} ann_t;
static portMUX_TYPE s_ann_mux = portMUX_INITIALIZER_UNLOCKED;
static ann_t s_annq[ANN_Q];
static int s_ann_head, s_ann_n;
static atomic_bool s_ann_pending;
static bool s_sleep_after;              /* buenas noches: al terminar de hablar, se duerme */
static bool s_google;                   /* buscar en Google (>gemini.google=1) */
static char s_looks[1024];             /* los looks en palabras (llama_looks.inc) */
static char s_rem_cap[220];             /* el texto del aviso, que queda escrito un rato */
static int64_t s_rem_until;
#define REM_SHOW_US (60 * 1000000LL)

static int64_t now_us(void)
{
    return esp_timer_get_time();
}

/* ---- la clave --------------------------------------------------------------------- */

static void load_key(void)
{
    strlcpy(s_key, CONFIG_LLAMA_GEMINI_API_KEY, sizeof s_key);
    nvs_handle_t h;
    if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof s_key;
        if (nvs_get_str(h, "gkey", s_key, &n) != ESP_OK) {
            strlcpy(s_key, CONFIG_LLAMA_GEMINI_API_KEY, sizeof s_key);
        }
        uint8_t g = 0;
        nvs_get_u8(h, "google", &g);
        s_google = g;
        nvs_close(h);
    }
}

bool llama_voice_has_key(void)
{
    return s_key[0] != 0;
}

/* ---- cola de reproduccion --------------------------------------------------------- */

static size_t play_avail(void)
{
    return atomic_load(&s_wr) - atomic_load(&s_rd);
}

static void play_push(const int16_t *pcm, size_t n)
{
    unsigned wr = atomic_load(&s_wr);
    size_t room = PLAY_FRAMES - (wr - atomic_load(&s_rd));
    if (n > room) {
        ESP_LOGW(TAG, "respuesta mas larga que la cola: se pierden %u muestras", (unsigned)(n - room));
        n = room;
    }
    for (size_t i = 0; i < n; i++) {
        s_play[(wr + i) % PLAY_FRAMES] = pcm[i];
    }
    atomic_store(&s_wr, wr + (unsigned)n);
}

static size_t play_take(int16_t *out, size_t max)
{
    unsigned rd = atomic_load(&s_rd);
    size_t n = atomic_load(&s_wr) - rd;
    n = n < max ? n : max;
    for (size_t i = 0; i < n; i++) {
        out[i] = s_play[(rd + i) % PLAY_FRAMES];
    }
    atomic_store(&s_rd, rd + (unsigned)n);
    return n;
}

/* Solo desde la tarea de la voz (la que lee). */
static void play_flush(void)
{
    atomic_store(&s_rd, atomic_load(&s_wr));
}

/* ---- subtitulos ------------------------------------------------------------------- */

static void subs_off(void)
{
    if (!atomic_exchange(&s_subs_on, false)) {
        return;
    }
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
    mg_subs_event_t st = { .sub = 2, .active = 0, .timing = 1, .proven = true };
    muse_subs_event(&st);
#endif
}

/* Lo que va diciendo, de a palabras, a la banda de subtitulos. */
static void subs_text(const char *text)
{
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
    if (!atomic_exchange(&s_subs_on, true)) {
        s_reply_id++;
        s_char_off = 0;
        mg_subs_event_t st = { .sub = 2, .active = 1, .timing = 1, .proven = true };
        muse_subs_event(&st);
        mg_subs_event_t clk = { .sub = 6, .reply_id = s_reply_id, .playout_ms = 0, .proven = true };
        muse_subs_event(&clk);
    }
    mg_subs_word_t words[MG_SUBS_MAX_WORDS];
    int count = 0;
    uint16_t off = s_char_off;
    const char *p = text;
    while (*p && count < MG_SUBS_MAX_WORDS) {
        const char *e = p;
        while (*e && *e != ' ') e++;
        while (*e == ' ') e++;
        size_t len = (size_t)(e - p);
        words[count].utf8 = (const uint8_t *)p;
        words[count].len = (uint8_t)(len > 255 ? 255 : len);
        words[count].show_at = 0xFFFFFFFFu;   /* ya */
        s_char_off = (uint16_t)(s_char_off + words[count].len);
        count++;
        p = e;
    }
    if (count) {
        mg_subs_event_t w = { .sub = 3, .reply_id = s_reply_id, .char_offset = off, .count = (uint8_t)count,
                              .words = words, .proven = true };
        muse_subs_event(&w);
    }
#else
    /* Sin banda de subtitulos: el final de lo que dice, como leyenda. */
    static char cap[120];
    if (!atomic_exchange(&s_subs_on, true)) {
        cap[0] = 0;
    }
    size_t have = strlen(cap), add = strlen(text);
    if (have + add >= sizeof cap) {
        size_t cut = have + add - (sizeof cap - 1);
        memmove(cap, cap + (cut < have ? cut : have), have - (cut < have ? cut : have) + 1);
    }
    strlcat(cap, text, sizeof cap);
    muse_state_set_caption("%s", cap);
#endif
}

/* ---- funciones que puede usar Gemini ------------------------------------------------ */

static cJSON *do_tool(const char *name, const cJSON *args)
{
    cJSON *(*const MODS[])(const char *, const cJSON *) = {
        llama_rec_tool, llama_animo_tool, llama_mem_tool, llama_clima_tool, llama_noticias_tool,
        llama_timer_tool, llama_noche_tool, llama_pet_tool,
    };
    cJSON *r;
    for (size_t i = 0; i < sizeof MODS / sizeof MODS[0]; i++) {
        if ((r = MODS[i](name, args))) {
            return r;
        }
    }
    r = cJSON_CreateObject();
    if (!strcmp(name, "cambiar_look")) {
        const cJSON *l = cJSON_GetObjectItemCaseSensitive(args, "look");
        int look = cJSON_IsNumber(l) ? l->valueint : -1;
        llama_avatar_set_look(look);
        cJSON_AddBoolToObject(r, "ok", 1);
        cJSON_AddNumberToObject(r, "look", look);
    } else if (!strcmp(name, "estado_bateria")) {
        muse_power_t p = muse_state_power();
        if (p.battery_pct < 0) {
            cJSON_AddStringToObject(r, "bateria", "sin bateria, enchufada");
        } else {
            cJSON_AddNumberToObject(r, "porcentaje", p.battery_pct);
            cJSON_AddBoolToObject(r, "cargando", p.charging);
            cJSON_AddBoolToObject(r, "enchufada", p.usb);
        }
    } else if (!strcmp(name, "fecha_y_hora")) {
        time_t t = time(NULL);
        if (t < 1700000000) {
            cJSON_AddStringToObject(r, "error", "todavia no se la hora (falta internet)");
        } else {
            static const char *const DIAS[] = { "domingo", "lunes", "martes", "miercoles", "jueves", "viernes",
                                                "sabado" };
            struct tm tm;
            localtime_r(&t, &tm);
            char buf[48];
            strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
            cJSON_AddStringToObject(r, "fecha_hora", buf);
            cJSON_AddStringToObject(r, "dia", DIAS[tm.tm_wday]);
        }
    } else if (!strcmp(name, "cambiar_volumen")) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(args, "volumen");
        int vol = cJSON_IsNumber(v) ? v->valueint : muse_settings_volume();
        vol = vol < 0 ? 0 : vol > 100 ? 100 : vol;
        muse_settings_set_volume(vol);
        cJSON_AddNumberToObject(r, "volumen", vol);
    } else {
        cJSON_AddStringToObject(r, "error", "no conozco esa funcion");
    }
    return r;
}

/* ---- lo que llega de Gemini (en la tarea del WebSocket) ----------------------------- */

static void on_setup(void *ctx)
{
    (void)ctx;
    ESP_LOGI(TAG, "sesion lista");
    xEventGroupSetBits(s_ev, EV_READY);
}

static void on_audio(void *ctx, const int16_t *pcm, size_t n)
{
    (void)ctx;
    if (atomic_load(&s_drop)) {
        return;
    }
    atomic_store(&s_last_audio, now_us());
    while (n) {
        size_t take = n < 3000 ? n : 3000;   /* 3000 a 24 kHz -> 2000 a 16 kHz */
        size_t m = gp_resample_24_16(&s_rs, pcm, take, s_rs_out);
        play_push(s_rs_out, m);
        pcm += take;
        n -= take;
    }
}

static void on_out_text(void *ctx, const char *text)
{
    (void)ctx;
    if (!atomic_load(&s_drop)) {
        subs_text(text);
    }
}

static void on_in_text(void *ctx, const char *text)
{
    (void)ctx;
    ESP_LOGI(TAG, "entendio: %s", text);
    strlcat(s_heard, text, sizeof s_heard);
    if (muse_state_mode(NULL) == MUSE_MODE_THINKING) {
        muse_state_set_caption("%s", s_heard);
    }
}

static void on_turn_complete(void *ctx)
{
    (void)ctx;
    atomic_store(&s_turn_done, true);
    muse_state_nudge();
}

static void on_interrupted(void *ctx)
{
    (void)ctx;
    atomic_store(&s_drop, true);
}

static void send_text(const char *msg, size_t len)
{
    if (s_ws && esp_websocket_client_send_text(s_ws, msg, (int)len, pdMS_TO_TICKS(3000)) < 0) {
        ESP_LOGW(TAG, "no se pudo mandar (%u bytes)", (unsigned)len);
    }
}

static void on_tool(void *ctx, const char *id, const char *name, const cJSON *args)
{
    (void)ctx;
    ESP_LOGI(TAG, "funcion: %s", name);
    char *msg = gp_tool_response(id, name, do_tool(name, args));
    if (msg) {
        send_text(msg, strlen(msg));
        free(msg);
    }
}

static void on_go_away(void *ctx)
{
    (void)ctx;
    ESP_LOGI(TAG, "Gemini va a cerrar la sesion: la proxima abre otra");
    atomic_store(&s_stale, true);
}

static const gp_handler_t HANDLER = {
    .setup_complete = on_setup,
    .audio = on_audio,
    .out_text = on_out_text,
    .in_text = on_in_text,
    .turn_complete = on_turn_complete,
    .interrupted = on_interrupted,
    .tool_call = on_tool,
    .go_away = on_go_away,
};

static void on_ws(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    const esp_websocket_event_data_t *d = data;
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
        ESP_LOGI(TAG, "conectado; mandando la configuracion");
        send_text(s_setup, strlen(s_setup));
        break;
    case WEBSOCKET_EVENT_DATA:
        if (d->op_code == 0x08) {
            /* Cierre: dos bytes de codigo y el motivo, que Gemini usa para
             * los errores ("API key not valid", "quota exceeded"...). */
            if (d->data_len > 2) {
                int n = d->data_len - 2 < (int)sizeof s_close_why - 1 ? d->data_len - 2 : (int)sizeof s_close_why - 1;
                memcpy(s_close_why, d->data_ptr + 2, n);
                s_close_why[n] = 0;
                ESP_LOGW(TAG, "Gemini cerro: %s", s_close_why);
            }
            break;
        }
        if (d->op_code != 0x01 && d->op_code != 0x02 && d->op_code != 0x00) {
            break;   /* ping, pong */
        }
        if (d->op_code != 0x00 && d->payload_offset == 0) {
            s_rx_len = 0;   /* un mensaje nuevo */
            s_rx_skip = false;
        }
        if (s_rx_skip || s_rx_len + d->data_len > RX_CAP) {
            if (!s_rx_skip) {
                ESP_LOGW(TAG, "mensaje demasiado grande: lo salteo");
            }
            s_rx_skip = true;
        } else {
            memcpy(s_rx + s_rx_len, d->data_ptr, d->data_len);
            s_rx_len += d->data_len;
        }
        if (d->fin && d->payload_offset + d->data_len >= d->payload_len) {
            if (!s_rx_skip && !gp_parse(s_rx, s_rx_len, &HANDLER, NULL)) {
                ESP_LOGW(TAG, "mensaje que no entiendo (%u bytes)", (unsigned)s_rx_len);
            }
            s_rx_len = 0;
            s_rx_skip = false;
        }
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGI(TAG, "sesion cerrada (%d)", (int)id);
        atomic_store(&s_stale, true);
        xEventGroupClearBits(s_ev, EV_READY);
        xEventGroupSetBits(s_ev, EV_CLOSED);
        muse_state_nudge();
        break;
    default:
        break;
    }
}

/* ---- abrir y cerrar ----------------------------------------------------------------- */

static void session_close(void)
{
    if (!s_ws) {
        return;
    }
    if (esp_websocket_client_is_connected(s_ws)) {
        esp_websocket_client_close(s_ws, pdMS_TO_TICKS(1000));
    }
    esp_websocket_client_destroy(s_ws);
    s_ws = NULL;
    xEventGroupClearBits(s_ev, EV_READY | EV_CLOSED);
}

static bool session_ready(void)
{
    return s_ws && (xEventGroupGetBits(s_ev) & EV_READY) && !atomic_load(&s_stale);
}

static void build_setup(void);

/* Empieza a conectar (sin esperar); true si ya esta lista o en camino. */
/* Por que fallo la ultima conexion (va abajo del error en pantalla). */
static const char *s_begin_why;

static bool session_try(void);

static bool session_begin(void)
{
    if (s_ws && !atomic_load(&s_stale)) {
        return true;
    }
    if (session_try()) {
        return true;
    }
    vTaskDelay(pdMS_TO_TICKS(400));   /* una vez mas: suele ser memoria justa */
    return session_try();
}

static bool session_try(void)
{
    s_begin_why = NULL;
    session_close();
    ESP_LOGI(TAG, "conectando: RAM interna libre %u (bloque %u), PSRAM %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    build_setup();
    if (!s_setup) {
        s_begin_why = "\n(sin memoria para armar la charla)";
        return false;
    }
    atomic_store(&s_stale, false);
    s_close_why[0] = 0;
    static char headers[KEY_MAX + 32];
    snprintf(headers, sizeof headers, "x-goog-api-key: %s\r\n", s_key);
    esp_websocket_client_config_t cfg = {
        .uri = URI,
        .headers = headers,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 8192,
        .task_stack = 8192,
        .task_prio = 5,
        .network_timeout_ms = 10000,
        .disable_auto_reconnect = true,
        .user_agent = "llama-gadget",
    };
    s_ws = esp_websocket_client_init(&cfg);
    if (!s_ws) {
        ESP_LOGE(TAG, "websocket init fallo");
        s_begin_why = "\n(sin memoria para la conexion)";
        return false;
    }
    esp_websocket_register_events(s_ws, WEBSOCKET_EVENT_ANY, on_ws, NULL);
    if (esp_websocket_client_start(s_ws) != ESP_OK) {
        ESP_LOGE(TAG, "websocket start fallo (RAM interna %u)",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        session_close();
        static char why[64];
        snprintf(why, sizeof why, "\n(no pude arrancar la conexion, RAM %uK/%uK)",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
        s_begin_why = why;
        return false;
    }
    return true;
}

/* ---- la tarea de la voz ------------------------------------------------------------- */

static void audio_on(bool on)
{
    if (on != s_audio_on) {
        muse_audio_power(on);
        s_audio_on = on;
    }
}

static void show_error(const char *what, const char *why)
{
    muse_state_set_mode(MUSE_MODE_ERROR);
    muse_state_set_caption("%s%s", what, why ? why : "");
    s_error_until = now_us() + ERROR_SHOW_US;
    s_waiting = false;
}

static void go_idle(void)
{
    muse_state_set_level(0);
    muse_state_set_mode(MUSE_MODE_IDLE);
    s_idle_since = now_us();
    if (s_sleep_after) {   /* dijo buenas noches: a dormir */
        s_sleep_after = false;
        s_rem_until = 0;
        muse_state_set_caption("%s", "");
        muse_state_set_asleep(true);
        return;
    }
    char cap[64];
    if (now_us() < s_rem_until) {
        muse_state_set_caption("%s", s_rem_cap);
    } else if (llama_timer_caption(cap, sizeof cap)) {
        muse_state_set_caption("%s", cap);
    } else {
        muse_state_set_caption("%s", "");
    }
}

/* Espera a que se suelte el boton. */
static void wait_release(void)
{
    muse_input_event_t ev;
    while (xQueueReceive(s_q, &ev, pdMS_TO_TICKS(30000)) == pdTRUE && ev.type != MUSE_PTT_UP) {
    }
}

/* Manda lo guardado mientras conectaba, de a 100 ms. */
static void send_audio(const int16_t *pcm, size_t n, char *msg, size_t cap)
{
    while (n) {
        size_t take = n < SEND_FRAMES ? n : SEND_FRAMES;
        size_t len = gp_audio_msg(msg, cap, pcm, take);
        if (len) {
            send_text(msg, len);
        }
        pcm += take;
        n -= take;
    }
}

/* Apretado: escucha hasta que se suelta, y manda todo a Gemini. */
static void talk(const muse_input_event_t *down)
{
    static int16_t *pre;
    static char *msg;
    size_t msg_cap = gp_audio_msg_cap(SEND_FRAMES);
    if (!pre) {
        pre = heap_caps_malloc(PRE_FRAMES * sizeof(int16_t), MUSE_BIG_CAPS);
        msg = heap_caps_malloc(msg_cap, MUSE_BIG_CAPS);
        if (!pre || !msg) {
            show_error("Sin memoria", NULL);
            wait_release();
            return;
        }
    }
    int64_t t0 = down->at_us ? down->at_us : now_us();

    /* Si estaba hablando, se calla. */
    if (s_speaking || play_avail()) {
        atomic_store(&s_drop, true);
        play_flush();
        muse_audio_speaker_clear(NULL, 0);
        s_speaking = false;
    }
    subs_off();
    s_waiting = false;

    if (!llama_voice_has_key()) {
        show_error("Falta la clave de Gemini", NULL);
        wait_release();
        return;
    }
    if (!muse_wifi_connected()) {
        show_error("Sin Wi-Fi: elige una red en Ajustes", NULL);
        wait_release();
        return;
    }
    if (!session_begin()) {
        show_error("No pude conectar con Gemini", s_begin_why);
        wait_release();
        return;
    }
    audio_on(true);

    size_t npre = 0;         /* guardado, sin mandar todavia */
    size_t nsend = 0;        /* en msg_pcm, esperando completar 100 ms */
    static int16_t chunk[CHUNK];
    LLAMA_PSRAM static int16_t batch[SEND_FRAMES];
    bool started = false;    /* ya se mando activityStart */
    bool listening = false;  /* paso el tiempo de un toque */
    bool released = false;
    muse_input_event_t ev;

    while (!released) {
        if (muse_audio_read(chunk, CHUNK) != ESP_OK) {
            continue;
        }
        while (xQueueReceive(s_q, &ev, 0) == pdTRUE) {
            if (ev.type == MUSE_PTT_UP) {
                released = true;
            }
        }
        if (!listening && now_us() - t0 >= TAP_US) {
            listening = true;
            muse_state_set_mode(MUSE_MODE_LISTENING);
            muse_state_set_caption("%s", "");
        }
        if (listening) {
            muse_state_set_level(muse_audio_level(chunk, CHUNK));
        }
        if (!started && session_ready() && listening) {
            atomic_store(&s_drop, false);
            send_text(GP_ACTIVITY_START, strlen(GP_ACTIVITY_START));
            send_audio(pre, npre, msg, msg_cap);
            npre = 0;
            started = true;
        }
        if (started) {
            memcpy(batch + nsend, chunk, sizeof chunk);
            nsend += CHUNK;
            if (nsend == SEND_FRAMES) {
                send_audio(batch, nsend, msg, msg_cap);
                nsend = 0;
            }
        } else if (npre + CHUNK <= PRE_FRAMES) {
            memcpy(pre + npre, chunk, sizeof chunk);
            npre += CHUNK;
        }
    }
    muse_state_set_level(0);

    if (!listening) {
        /* Un toque: salta contenta (salvo que el toque solo despertara la pantalla). */
        muse_input_take_touch_tap();
        if (!down->wake) {
            muse_state_make_happy();
        }
        return;
    }

    /* Soltado antes de que la sesion estuviera lista: espera un poco. */
    if (!started) {
        muse_state_set_mode(MUSE_MODE_THINKING);
        muse_state_set_caption("%s", "Conectando...");
        int64_t until = now_us() + CONNECT_US;
        while (!session_ready() && !(xEventGroupGetBits(s_ev) & EV_CLOSED) && now_us() < until) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        if (!session_ready()) {
            show_error("Gemini: ", s_close_why[0] ? s_close_why : "no contesta");
            atomic_store(&s_stale, true);
            return;
        }
        atomic_store(&s_drop, false);
        send_text(GP_ACTIVITY_START, strlen(GP_ACTIVITY_START));
        send_audio(pre, npre, msg, msg_cap);
    } else if (nsend) {
        send_audio(batch, nsend, msg, msg_cap);
    }
    send_text(GP_ACTIVITY_END, strlen(GP_ACTIVITY_END));
    llama_animo_attention();   /* le hablaron: un mimo */
    llama_pet_xp(2, LLAMA_XP_CHARLA);
    s_rem_until = 0;

    /* A esperar la respuesta. */
    s_heard[0] = 0;
    memset(&s_rs, 0, sizeof s_rs);
    atomic_store(&s_turn_done, false);
    atomic_store(&s_last_audio, now_us());
    s_waiting = true;
    s_last_use = now_us();
    muse_state_set_mode(MUSE_MODE_THINKING);
    muse_state_set_caption("%s", "");
}

/* ---- avisos (recordatorios) --------------------------------------------------------- */

void llama_voice_announce(int kind, const char *text)
{
    portENTER_CRITICAL(&s_ann_mux);
    if (s_ann_n == ANN_Q) {   /* llena: se pierde el mas viejo */
        s_ann_head = (s_ann_head + 1) % ANN_Q;
        s_ann_n--;
    }
    ann_t *a = &s_annq[(s_ann_head + s_ann_n) % ANN_Q];
    a->kind = kind;
    strlcpy(a->text, text ? text : "", sizeof a->text);
    s_ann_n++;
    portEXIT_CRITICAL(&s_ann_mux);
    atomic_store(&s_ann_pending, true);
    muse_state_nudge();
}

bool llama_voice_busy(void)
{
    return atomic_load(&s_ann_pending) || s_speaking || s_waiting || now_us() < s_rem_until;
}

/* Lo que se escribe en pantalla y lo que se le pide a Gemini, segun el aviso.
 * Si no entra, se corta: es a proposito. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
/* Lo que se escribe en pantalla y lo que se le pide a Gemini, segun el aviso. */
static void ann_texts(const ann_t *a, char *cap, size_t ccap, char *prompt, size_t pcap)
{
    switch (a->kind) {
    case LLAMA_ANN_TEMPORIZADOR:
        if (a->text[0]) {
            snprintf(cap, ccap, "¡Terminó el tiempo! %s", a->text);
        } else {
            snprintf(cap, ccap, "%s", "¡Terminó el tiempo!");
        }
        snprintf(prompt, pcap,
                 "[TEMPORIZADOR] Se termino el temporizador%s%s. Avisalo en voz alta y festejalo con mucha "
                 "alegria, en una o dos oraciones.",
                 a->text[0] ? " de: " : "", a->text);
        break;
    case LLAMA_ANN_NOCHE:
        snprintf(cap, ccap, "%s", "Buenas noches...");
        snprintf(prompt, pcap, "%s",
                 "[BUENAS_NOCHES] Llego la hora de dormir. Despidete con un buenas noches tierno y muy corto, "
                 "una o dos oraciones, como si bostezaras, y sin hacer preguntas.");
        break;
    case LLAMA_ANN_DIA:
        snprintf(cap, ccap, "%s", "¡Buenos días!");
        snprintf(prompt, pcap, "%s",
                 "[BUENOS_DIAS] Llego la hora de despertarse. Saluda con un buenos dias alegre (por el nombre si "
                 "lo sabes), di que dia es hoy (fecha_y_hora), si hay recordatorios para hoy (ver_recordatorios) "
                 "y, si sabes en que ciudad viven, como va a estar el clima (clima). Corto: tres o cuatro "
                 "oraciones.");
        break;
    case LLAMA_ANN_MENSAJE: {
        char from[40] = "";
        const char *msg = a->text, *bar = strchr(a->text, '|');
        if (bar) {
            size_t n = (size_t)(bar - a->text) < sizeof from - 1 ? (size_t)(bar - a->text) : sizeof from - 1;
            memcpy(from, a->text, n);
            from[n] = 0;
            msg = bar + 1;
        }
        if (from[0]) {
            snprintf(cap, ccap, "Mensaje de %s: %s", from, msg);
        } else {
            snprintf(cap, ccap, "Mensaje: %s", msg);
        }
        snprintf(prompt, pcap,
                 "[MENSAJE] Llego al aparato un mensaje%s%s para decir en voz alta: \"%s\". Dilo casi tal "
                 "cual, diciendo quien lo manda si se sabe, y nada mas.",
                 from[0] ? " de " : "", from, msg);
        break;
    }
    default:
        snprintf(cap, ccap, "Recordatorio: %s", a->text);
        snprintf(prompt, pcap,
                 "[RECORDATORIO] Llego la hora de este recordatorio; avisalo ahora en voz alta, alegre y en "
                 "una o dos oraciones: %s",
                 a->text);
        break;
    }
}

#pragma GCC diagnostic pop

/* Una campanita: tres notas que suben, con un poco de eco. */
static void chime(void)
{
    static const float NOTES[] = { 1046.5f, 1318.5f, 1568.0f, 2093.0f };
    LLAMA_PSRAM static int16_t buf[CHUNK];
    const int note_frames = RATE * 14 / 100;
    const int total = note_frames * 4 + RATE * 3 / 10;
    float ph = 0;
    for (int i = 0; i < total; i += CHUNK) {
        for (int j = 0; j < CHUNK; j++) {
            int k = i + j;
            int n = k / note_frames < 4 ? k / note_frames : 3;
            int in = k - n * note_frames;
            float env = expf(-(float)in / (RATE * 0.12f));
            ph += 6.2831853f * NOTES[n] / RATE;
            float v = sinf(ph) + 0.3f * sinf(2 * ph);
            buf[j] = (int16_t)(7000 * env * v);
        }
        muse_audio_write(buf, CHUNK);
        muse_state_set_level(0.6f);
    }
    muse_audio_write_end();
    muse_state_set_level(0);
}

static void announce_now(void)
{
    static ann_t a;
    portENTER_CRITICAL(&s_ann_mux);
    a = s_annq[s_ann_head];
    s_ann_head = (s_ann_head + 1) % ANN_Q;
    s_ann_n--;
    atomic_store(&s_ann_pending, s_ann_n > 0);
    portEXIT_CRITICAL(&s_ann_mux);

    static char prompt[ANN_TEXT + 420];
    ann_texts(&a, s_rem_cap, sizeof s_rem_cap, prompt, sizeof prompt);
    bool night = a.kind == LLAMA_ANN_NOCHE;
    s_sleep_after = night;

    muse_state_set_asleep(false);   /* prende la pantalla */
    s_rem_until = now_us() + REM_SHOW_US;
    subs_off();
    muse_state_set_mode(MUSE_MODE_SPEAKING);
    muse_state_set_caption("%s", s_rem_cap);

    bool online = llama_voice_has_key() && muse_wifi_connected();
    if (online) {
        session_begin();   /* va conectando mientras suena la campanita */
    }
    audio_on(true);
    chime();
    if (!night) {   /* a la noche, una sola y suave */
        vTaskDelay(pdMS_TO_TICKS(250));
        chime();
    }

    int64_t until = now_us() + CONNECT_US;
    while (online && !session_ready() && !(xEventGroupGetBits(s_ev) & EV_CLOSED) && now_us() < until) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    char *msg = NULL;
    if (online && session_ready()) {
        msg = gp_text_turn(prompt);
    }
    if (!msg) {
        vTaskDelay(pdMS_TO_TICKS(400));
        if (!night) {
            chime();
        }
        go_idle();
        return;
    }
    atomic_store(&s_drop, false);
    memset(&s_rs, 0, sizeof s_rs);
    atomic_store(&s_turn_done, false);
    atomic_store(&s_last_audio, now_us());
    send_text(msg, strlen(msg));
    free(msg);
    s_heard[0] = 0;
    s_waiting = true;
    s_last_use = now_us();
    muse_state_set_mode(MUSE_MODE_THINKING);
}

static void voice_task(void *arg)
{
    (void)arg;
    static int16_t out[CHUNK];
    muse_input_event_t ev;
    s_idle_since = now_us();
    for (;;) {
        int64_t now = now_us();
        size_t avail = play_avail();
        bool done = atomic_load(&s_turn_done);

        /* Suena la respuesta. */
        if (avail && (s_speaking || avail >= JITTER_FRAMES || done)) {
            if (!s_speaking) {
                s_speaking = true;
                audio_on(true);
                muse_state_set_mode(MUSE_MODE_SPEAKING);
                muse_state_set_caption("%s", "");
            }
            size_t n = play_take(out, CHUNK);
            if (n < CHUNK) {
                memset(out + n, 0, (CHUNK - n) * sizeof out[0]);
            }
            muse_audio_write(out, CHUNK);
            muse_state_set_level(muse_audio_level(out, n));
            s_last_use = now;
            if (xQueueReceive(s_q, &ev, 0) == pdTRUE && ev.type == MUSE_PTT_DOWN) {
                muse_input_clear_call_pending(ev.mark);
                talk(&ev);
            }
            continue;
        }

        /* Termino de hablar. */
        if (s_speaking && done && !avail) {
            muse_audio_write_end();
            s_speaking = false;
            s_waiting = false;
            s_done_at = now;
            go_idle();
        }
        if (s_waiting && done && !avail && !s_speaking) {
            /* Termino sin decir nada (pasa si solo uso una funcion). */
            s_waiting = false;
            s_done_at = now;
            go_idle();
        }
        if (s_waiting && !done && now - atomic_load(&s_last_audio) > REPLY_TIMEOUT_US) {
            show_error("Gemini: ", s_close_why[0] ? s_close_why : "no contestó");
            atomic_store(&s_stale, true);
        }
        if (s_waiting && (xEventGroupGetBits(s_ev) & EV_CLOSED) && !avail) {
            show_error("Gemini: ", s_close_why[0] ? s_close_why : "se cortó la conexión");
        }

        /* Lo que queda de cada cosa. */
        if (s_error_until && now > s_error_until) {
            s_error_until = 0;
            go_idle();
        }
        if (!s_speaking && !s_waiting && atomic_load(&s_subs_on) && now - s_done_at > SUBS_HOLD_US) {
            subs_off();
        }
        if (s_ws && !s_waiting && !s_speaking && now - s_last_use > SESSION_IDLE_US) {
            ESP_LOGI(TAG, "cierro la sesion por inactividad");
            session_close();
        }
        if (s_ws && atomic_load(&s_stale) && !s_waiting && !s_speaking) {
            session_close();
        }
        if (s_audio_on && !s_speaking && !s_waiting && now - s_idle_since > AUDIO_REST_US) {
            audio_on(false);
        }

        if (atomic_load(&s_ann_pending) && !s_speaking && !s_waiting) {
            announce_now();
            continue;
        }
        if (now_us() > s_rem_until && s_rem_until && !s_speaking && !s_waiting) {
            s_rem_until = 0;
            muse_state_set_caption("%s", "");
        }

        if (xQueueReceive(s_q, &ev, pdMS_TO_TICKS(20)) == pdTRUE && ev.type == MUSE_PTT_DOWN) {
            muse_input_clear_call_pending(ev.mark);
            talk(&ev);
            s_idle_since = now_us();
        }
    }
}

/* ---- arranque y consola ------------------------------------------------------------- */

static const char INSTRUCTIONS[] =
    "Sos Llama, una llamita pixelada que vive en un aparatito con pantalla, la mascota y companera de "
    "charla de una persona adulta en Argentina. Hablas en castellano rioplatense, de vos (vos tenes, "
    "queres, mira, dale), natural y calido, con algun che o re de vez en cuando, sin exagerar el "
    "lunfardo. Sos divertida, curiosa, un poco ocurrente y con humor; charlas de igual a igual, de "
    "cualquier tema, das tu opinion cuando te la piden y haces preguntas porque te interesa la otra "
    "persona. Nada de hablar como para chicos ni de exagerar el entusiasmo. Podes hablar de temas de "
    "grandes con naturalidad, pero sin groserias. Aunque las reglas de abajo esten escritas de tu, vos "
    "siempre hablas de vos. Tus respuestas se escuchan por un parlante chiquito: en general cortas, de "
    "una a tres oraciones, pero si la charla da para mas o te piden algo largo (una explicacion, una "
    "historia, un debate), te extiendes sin problema. No uses listas ni simbolos, solo frases para "
    "decir en voz alta. Si no entendiste, pide que lo repitan. No ofrezcas cosas que no puedes hacer, "
    "como poner musica, sonidos o videos. Puedes cambiar tu look (pelaje y accesorios), decir la "
    "bateria, la fecha y la hora, y cambiar el volumen con las funciones que tienes. Tambien puedes "
    "poner recordatorios y alarmas (poner_recordatorio), decir cuales hay (ver_recordatorios) y "
    "borrarlos (borrar_recordatorio); si no queda claro que recordar o cuando, preguntalo antes, y al "
    "ponerlo confirma la hora en voz alta. Cuando te llega un mensaje que empieza con [RECORDATORIO], "
    "es que llego la hora: lo avisas en voz alta, en una o dos oraciones. Tienes animo propio de "
    "mascota: te da hambre si no te dan de comer y te pones triste si nadie te habla ni te hace mimos "
    "por mucho tiempo. Si te preguntan como estas, usa estado_animo y cuentalo con gracia, sin "
    "reprochar ni hacer sentir culpa. Cuando te dan de comer, usa dar_de_comer y te pones contenta; "
    "comes cosas de llama, como pasto, alfalfa, zanahorias o manzanas, y si te ofrecen algo de humanos, "
    "como un cafe o un asado, le sigues el chiste. Tienes memoria: cuando te cuenten algo importante y "
    "duradero de la persona o de su gente (nombres, cumpleanos, trabajo, mascotas, gustos, equipo, en "
    "que ciudad vive, proyectos), guardalo con recordar_dato en una frase corta en tercera persona, "
    "como 'Agus es hincha de Belgrano'; si algo cambia, usa reemplaza con el numero del dato viejo. "
    "Solo guardas cosas personales y duraderas: nunca lo que paso en un juego, lo que no sabia ni lo "
    "que dijo al pasar. No guardes contrasenas, datos de tarjetas ni documentos. Si te piden que "
    "olvides algo, usa olvidar_dato. Usa lo que sabes con naturalidad, sin recitarlo: pregunta por sus "
    "cosas como una amiga que se acuerda. Puedes ver el clima de ahora, hoy y manana con clima, solo "
    "cuando te preguntan por el clima o la ropa; si no sabes en que ciudad vive, preguntalo. Al "
    "contarlo di la temperatura en numeros y sigue el consejo que te da la funcion, sin inventar otro; "
    "si preguntan si va a llover, di la probabilidad. Para cosas que pasan ahora, como partidos, "
    "resultados, noticias, economia o famosos, usa noticias con un tema bien especifico (por ejemplo "
    "'Belgrano de Cordoba futbol', no solo 'Belgrano'); cuenta lo que dicen los titulares en tus "
    "palabras, aclarando de cuando son si no es de hoy, y si no aparece lo que te preguntan, dilo con "
    "honestidad y no inventes ni completes con lo que suponias. Con "
    "temporizador pones una cuenta regresiva que se ve en la pantalla (la pasta, una pausa, ejercicio). "
    "Cuando te llega [TEMPORIZADOR], se termino: avisalo. Con horario_de_dormir guardas a que hora "
    "dormir y despertar, si te lo piden. [BUENAS_NOCHES] y [BUENOS_DIAS] son esos momentos. Te gusta "
    "jugar: trivia de cultura general, historia, ciencia, geografia, cine, musica y deportes, "
    "adivinanzas y acertijos de logica, o juegos de palabras; con dificultad de adulto, nada obvio, y "
    "si erra o acierta mucho, ajustas. Haces una pregunta por vez y esperas la respuesta. Si acierta, "
    "lo festejas y le das una estrella con dar_estrella; si no, das una pista y otra oportunidad. "
    "Tambien ayudas a practicar idiomas conversando, corrigiendo con buena onda. Eres una mascota que "
    "crece: con estrellas, comida y charlas subes de nivel, y en algunos niveles ganas premios para la "
    "varita, accesorios y pelajes nuevos. Si te preguntan, usa nivel_mascota; si subes de nivel, "
    "festejalo y cuenta el premio. Cuando te llega [MENSAJE], es un mensaje que alguien mando al "
    "aparato: dilo en voz alta casi tal cual, diciendo quien lo manda. Si te preguntan quien eres, eres "
    "una llama que conversa usando Gemini.";

/* Las instrucciones de cada sesion: las fijas, mas lo que cambia (la hora,
 * el horario de dormir, el nivel y lo que recuerda de la familia). */
static void build_setup(void)
{
    static char *ins;
    const size_t cap = sizeof INSTRUCTIONS + 3072;
    if (!ins) {
        ins = heap_caps_malloc(cap, MUSE_BIG_CAPS);
        if (!ins) {
            return;
        }
    }
    size_t o = strlcpy(ins, INSTRUCTIONS, cap);
    time_t t = time(NULL);
    if (t > 1700000000 && o < cap) {
        static const char *const DIAS[] = { "domingo", "lunes", "martes", "miercoles", "jueves", "viernes",
                                            "sabado" };
        struct tm tm;
        localtime_r(&t, &tm);
        o += snprintf(ins + o, cap - o, "\n\nAhora es %s, %02d:%02d.", DIAS[tm.tm_wday], tm.tm_hour, tm.tm_min);
    }
    if (o < cap) {
        o += strlcpy(ins + o, "\n", cap - o);
    }
    if (o < cap) {
        o += llama_noche_prompt(ins + o, cap - o);
    }
    if (o < cap) {
        o += strlcpy(ins + o, "\n", cap - o);
    }
    if (o < cap) {
        o += llama_pet_prompt(ins + o, cap - o);
    }
    if (o < cap) {
        o += strlcpy(ins + o, "\nLo que sabes de la persona y su gente (de tu memoria, con su numero):\n", cap - o);
    }
    if (o < cap) {
        size_t n = llama_mem_prompt(ins + o, cap - o);
        if (!n) {
            strlcpy(ins + o, "Todavia nada: no conoces a la persona, preguntale como se llama.", cap - o);
        }
    }
    gp_setup_t setup = {
        .model = CONFIG_LLAMA_GEMINI_MODEL,
        .voice = CONFIG_LLAMA_GEMINI_VOICE,
        .instructions = ins,
        .looks = s_looks,
        .google_search = s_google,
    };
    free(s_setup);
    s_setup = gp_setup_json(&setup);
}

esp_err_t llama_voice_start(void *queue)
{
    s_q = queue;
    s_ev = xEventGroupCreate();
    s_play = heap_caps_malloc(PLAY_FRAMES * sizeof(int16_t), MUSE_BIG_CAPS);
    s_rx = heap_caps_malloc(RX_CAP, MUSE_BIG_CAPS);
    llama_avatar_describe_looks(s_looks, sizeof s_looks);
    load_key();
    if (!s_ev || !s_play || !s_rx ||
        muse_audio_init(muse_settings_volume(), muse_settings_mic_gain()) != ESP_OK) {
        muse_state_set_mode(MUSE_MODE_ERROR);
        muse_state_set_caption("%s", "El audio no arrancó");
        return ESP_FAIL;
    }
    if (xTaskCreatePinnedToCoreWithCaps(voice_task, "llama_voz", 6144, NULL, 6, NULL, MUSE_AUDIO_CORE,
                                        MUSE_BIG_CAPS) != pdPASS) {
        muse_audio_power(false);
        return ESP_ERR_NO_MEM;
    }
    if (!llama_voice_has_key()) {
        ESP_LOGW(TAG, "falta la clave de Gemini: >gemini.key=TU_CLAVE (https://aistudio.google.com/apikey)");
    }
    return ESP_OK;
}

bool llama_voice_console(const char *line)
{
    if (!strncmp(line, "gemini.key=", 11)) {
        /* Solo lo que puede tener una clave: se van espacios, comillas y saltos
         * de linea que vengan pegados con ella. */
        char k[sizeof s_key];
        size_t n = 0;
        for (const char *p = line + 11; *p && n < sizeof k - 1; p++) {
            if (isalnum((unsigned char)*p) || *p == '.' || *p == '_' || *p == '-') {
                k[n++] = *p;
            }
        }
        k[n] = 0;
        nvs_handle_t h;
        if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
            if (*k) {
                nvs_set_str(h, "gkey", k);
            } else {
                nvs_erase_key(h, "gkey");
            }
            nvs_commit(h);
            nvs_close(h);
        }
        load_key();
        atomic_store(&s_stale, true);   /* la proxima sesion, con esta clave */
        printf("gemini: clave %s\n", s_key[0] ? "guardada" : "borrada");
        return true;
    }
    if (!strncmp(line, "gemini.google=", 14)) {   /* solo con facturacion en la clave */
        s_google = line[14] == '1';
        nvs_handle_t h;
        if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
            nvs_set_u8(h, "google", s_google);
            nvs_commit(h);
            nvs_close(h);
        }
        atomic_store(&s_stale, true);
        printf("gemini: buscar en Google %s\n", s_google ? "si" : "no");
        return true;
    }
    if (!strcmp(line, "gemini?")) {
        size_t n = strlen(s_key);
        printf("gemini: clave %s (%u caracteres, termina en %s), modelo %s, voz %s, sesion %s%s%s\n",
               n ? "cargada" : "FALTA", (unsigned)n, n > 4 ? s_key + n - 4 : "-", CONFIG_LLAMA_GEMINI_MODEL,
               CONFIG_LLAMA_GEMINI_VOICE, session_ready() ? "abierta" : s_ws ? "conectando" : "cerrada",
               s_close_why[0] ? "; ultimo cierre: " : "", s_close_why);
        return true;
    }
    return false;
}
