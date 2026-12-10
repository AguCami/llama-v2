/*
 * Arranque del gadget con la voz de Gemini (CONFIG_LLAMA_GEMINI), sin Home
 * Link ni la app Muse.
 *
 * Muse delega en Home Link (main/) el Wi-Fi, el BLE y la cuenta. Aca no hay
 * nada de eso: este archivo hace de "Link" (muse_link_ops_t) solo para el
 * Wi-Fi, con la red que se elige en Ajustes de la pantalla (muse_settings la
 * guarda), y deja todo lo demas como un gadget sin vincular. La interfaz, el
 * avatar, el audio y los botones son los del SDK (muse_app_run); la voz es
 * llama_voice.c en lugar de muse_voice.c.
 *
 * Consola USB (lineas que empiezan con '>'):
 *   >llama.wifi=RED,CLAVE   conecta a esa red y la guarda
 *   >gemini.key=CLAVE       la clave de la API de Gemini (vacia la borra)
 *   >gemini?                estado de la conexion
 *   >ota?                   version y actualizaciones; >ota.check busca ya
 */
#include "llama_gemini.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "llama_priv.h"
#include "muse_board.h"
#include "muse_bootguard.h"
#include "muse_clock.h"
#include "muse_input.h"
#include "muse_link.h"
#include "muse_mem.h"
#include "muse_settings.h"
#include "muse_state.h"

static const char *TAG = "llama";

/* ---- Wi-Fi -------------------------------------------------------------------- */

#define MAX_APS 20

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static muse_wifi_status_t s_st = { .state = MUSE_WIFI_OFF };
static muse_wifi_ap_t s_aps[MAX_APS];
static int s_naps;
static uint32_t s_scan_gen;
static volatile bool s_scanning;
static volatile bool s_want;        /* hay una red elegida y el Wi-Fi esta prendido */
static int s_fails;
static esp_timer_handle_t s_retry;
static bool s_sntp;

static void set_status(muse_wifi_state_t state, const char *detail)
{
    portENTER_CRITICAL(&s_lock);
    s_st.state = state;
    strlcpy(s_st.detail, detail ? detail : "", sizeof s_st.detail);
    if (state != MUSE_WIFI_CONNECTED) {
        s_st.ip[0] = 0;
        s_st.rssi = 0;
    }
    portEXIT_CRITICAL(&s_lock);
}

static void retry_cb(void *arg)
{
    (void)arg;
    if (s_want) {
        esp_wifi_connect();
    }
}

/* La hora por internet, para el reloj de la pantalla y para "que hora es". */
static void time_synced(struct timeval *tv)
{
    int64_t ms = (int64_t)tv->tv_sec * 1000 + tv->tv_usec / 1000;
    /* El desfase de la zona horaria, en minutos, para el reloj del SDK. */
    time_t now = tv->tv_sec;
    struct tm loc, utc;
    localtime_r(&now, &loc);
    gmtime_r(&now, &utc);
    int off = (int)((mktime(&loc) - mktime(&utc)) / 60);
    muse_clock_set(ms, true, (int16_t)off, true, 1 /* 24 horas */, true);
    ESP_LOGI(TAG, "hora sincronizada");
}

static void start_sntp(void)
{
    if (s_sntp) {
        return;
    }
    s_sntp = true;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.sync_cb = time_synced;
    esp_netif_sntp_init(&cfg);
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        llama_ota_net(false);
        llama_msg_net(false);
        const wifi_event_sta_disconnected_t *d = data;
        if (!s_want) {
            return;
        }
        s_fails++;
        char why[40];
        bool bad_pass = d->reason == WIFI_REASON_AUTH_FAIL || d->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                        d->reason == WIFI_REASON_HANDSHAKE_TIMEOUT;
        if (d->reason == WIFI_REASON_NO_AP_FOUND) {
            set_status(s_fails > 3 ? MUSE_WIFI_NOT_NEARBY : MUSE_WIFI_CONNECTING, "No encuentro la red");
        } else if (bad_pass && s_fails > 2) {
            set_status(MUSE_WIFI_FAILED, "¿Clave incorrecta?");
        } else {
            snprintf(why, sizeof why, "Reintentando (%d)", d->reason);
            set_status(MUSE_WIFI_CONNECTING, why);
        }
        /* 2, 4, 8... hasta 60 s entre intentos. */
        int64_t wait_ms = 2000LL << (s_fails < 5 ? s_fails - 1 : 5);
        esp_timer_stop(s_retry);
        esp_timer_start_once(s_retry, (wait_ms > 60000 ? 60000 : wait_ms) * 1000);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        uint16_t n = 0;
        esp_wifi_scan_get_ap_num(&n);
        wifi_ap_record_t *rec = n ? calloc(n, sizeof *rec) : NULL;
        if (rec && esp_wifi_scan_get_ap_records(&n, rec) != ESP_OK) {
            n = 0;
        }
        if (!rec) {
            esp_wifi_clear_ap_list();
            n = 0;
        }
        muse_wifi_ap_t aps[MAX_APS];
        int k = 0;
        for (int i = 0; i < n; i++) {
            const char *ssid = (const char *)rec[i].ssid;
            if (!ssid[0]) {
                continue;
            }
            int j = 0;
            while (j < k && strcmp(aps[j].ssid, ssid)) j++;
            if (j < k) {
                continue;   /* la misma red en otro canal: ya esta la mas fuerte (vienen ordenadas) */
            }
            if (k == MAX_APS) {
                break;
            }
            strlcpy(aps[k].ssid, ssid, sizeof aps[k].ssid);
            aps[k].rssi = rec[i].rssi;
            aps[k].secure = rec[i].authmode != WIFI_AUTH_OPEN;
            k++;
        }
        free(rec);
        portENTER_CRITICAL(&s_lock);
        memcpy(s_aps, aps, sizeof(aps[0]) * k);
        s_naps = k;
        s_scan_gen++;
        portEXIT_CRITICAL(&s_lock);
        s_scanning = false;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        wifi_ap_record_t ap;
        int rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
        portENTER_CRITICAL(&s_lock);
        s_st.state = MUSE_WIFI_CONNECTED;
        snprintf(s_st.ip, sizeof s_st.ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_st.rssi = rssi;
        s_st.detail[0] = 0;
        portEXIT_CRITICAL(&s_lock);
        s_fails = 0;
        ESP_LOGI(TAG, "Wi-Fi conectado: " IPSTR, IP2STR(&e->ip_info.ip));
        start_sntp();
        llama_ota_net(true);
        llama_msg_net(true);
    }
}

static void wifi_init(void)
{
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));   /* la red la guarda muse_settings */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL));
    const esp_timer_create_args_t t = { .callback = retry_cb, .name = "llama_wifi" };
    ESP_ERROR_CHECK(esp_timer_create(&t, &s_retry));
    ESP_ERROR_CHECK(esp_wifi_start());
}

/* ---- el "Link": solo Wi-Fi ------------------------------------------------------ */

static void op_wifi_status(muse_wifi_status_t *out)
{
    portENTER_CRITICAL(&s_lock);
    *out = s_st;
    portEXIT_CRITICAL(&s_lock);
}

/* Prendido o apagado, u otra red: vuelve a leer Ajustes y se conecta. */
static void op_wifi_apply(void)
{
    char ssid[MUSE_SSID_MAX + 1], pass[MUSE_PASS_MAX + 1];
    muse_settings_wifi(ssid, pass);
    s_want = false;
    esp_timer_stop(s_retry);
    esp_wifi_disconnect();
    if (!muse_settings_wifi_on()) {
        set_status(MUSE_WIFI_OFF, "");
        return;
    }
    if (!ssid[0]) {
        set_status(MUSE_WIFI_NO_NETWORK, "Elige una red en Ajustes");
        return;
    }
    wifi_config_t cfg = { 0 };
    /* Sin el cero final si ocupan todo: una red de 32 letras es valida. */
    memcpy(cfg.sta.ssid, ssid, strnlen(ssid, sizeof cfg.sta.ssid));
    memcpy(cfg.sta.password, pass, strnlen(pass, sizeof cfg.sta.password));
    cfg.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    cfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    cfg.sta.pmf_cfg.capable = true;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    portENTER_CRITICAL(&s_lock);
    strlcpy(s_st.ssid, ssid, sizeof s_st.ssid);
    portEXIT_CRITICAL(&s_lock);
    set_status(MUSE_WIFI_CONNECTING, "Conectando...");
    s_fails = 0;
    s_want = true;
    esp_wifi_connect();
}

static esp_err_t op_wifi_scan(void)
{
    wifi_scan_config_t sc = { .show_hidden = false };
    s_scanning = true;
    esp_err_t err = esp_wifi_scan_start(&sc, false);
    if (err != ESP_OK) {
        s_scanning = false;
        ESP_LOGW(TAG, "no pude buscar redes: %s", esp_err_to_name(err));
    }
    return err;
}

static bool op_wifi_scanning(void)
{
    return s_scanning;
}

static int op_wifi_scan_results(muse_wifi_ap_t *out, int max, uint32_t *gen)
{
    portENTER_CRITICAL(&s_lock);
    int n = s_naps < max ? s_naps : max;
    memcpy(out, s_aps, sizeof(out[0]) * n);
    if (gen) {
        *gen = s_scan_gen;
    }
    portEXIT_CRITICAL(&s_lock);
    return n;
}

static int op_wifi_saved(muse_wifi_saved_t *out, int max)
{
    char ssid[MUSE_SSID_MAX + 1];
    muse_settings_wifi(ssid, NULL);
    if (!ssid[0] || max < 1) {
        return 0;
    }
    strlcpy(out[0].ssid, ssid, sizeof out[0].ssid);
    out[0].hidden = false;
    return 1;
}

static void op_wifi_forget(const char *ssid)
{
    (void)ssid;   /* hay una sola guardada */
    muse_settings_set_wifi("", "");
}

/* "Token guardado" = hay clave de Gemini: asi la pantalla muestra el microfono. */
static bool op_has_key(void)
{
    return llama_voice_has_key();
}

/* Nunca vinculada a Muse: si no, el SDK intenta conectarse a Meta todo el
 * tiempo y arriba dice "Can't reach Muse". */
static bool op_no_muse(void)
{
    return false;
}

static const muse_link_ops_t s_ops = {
    .wifi_status = op_wifi_status,
    .wifi_apply = op_wifi_apply,
    .wifi_scan = op_wifi_scan,
    .wifi_scanning = op_wifi_scanning,
    .wifi_scan_results = op_wifi_scan_results,
    .wifi_saved = op_wifi_saved,
    .wifi_forget = op_wifi_forget,
    .hatch_linked = op_no_muse,
    .token_stored = op_has_key,
};

/* ---- consola ---------------------------------------------------------------------- */

static bool console_line(const char *line)
{
    if (!strncmp(line, "llama.wifi=", 11)) {
        char buf[MUSE_SSID_MAX + MUSE_PASS_MAX + 2];
        strlcpy(buf, line + 11, sizeof buf);
        char *comma = strchr(buf, ',');
        const char *pass = "";
        if (comma) {
            *comma = 0;
            pass = comma + 1;
        }
        muse_settings_set_wifi_on(true);
        muse_settings_set_wifi(buf, pass);
        printf("llama: Wi-Fi '%s' guardado\n", buf);
        return true;
    }
    if (llama_ota_console(line)) return true;
    if (llama_rec_console(line)) return true;
    if (llama_animo_console(line)) return true;
    if (llama_mem_console(line)) return true;
    if (llama_timer_console(line)) return true;
    if (llama_noche_console(line)) return true;
    if (llama_pet_console(line)) return true;
    if (llama_msg_console(line)) return true;
    if (llama_noticias_console(line)) return true;
    return llama_voice_console(line);
}

/* ---- el reloj: lo que corre cada tanto ------------------------------------------------ */

static void reloj_task(void *arg)
{
    (void)arg;
    for (unsigned n = 1;; n++) {
        vTaskDelay(pdMS_TO_TICKS(250));
        llama_timer_tick();
        if (n % 4 == 0) {
            llama_animo_tick();
            llama_pet_tick();
        }
        if (n % 8 == 0) {
            llama_rec_tick();
        }
        if (n % 20 == 0) {
            llama_noche_tick();
        }
    }
}

/* ---- arranque ------------------------------------------------------------------------ */

static void boot_task(void *arg)
{
    (void)arg;
    muse_app_run(muse_board_get());
    /* La interfaz y el audio estan andando: el guardia de arranque cuenta
     * desde aca (sano a los 30 s, sin chequeo de BLE: no hay). */
    muse_bootguard_arm();
    llama_ota_start();
    llama_rec_start();
    llama_animo_start();
    llama_mem_start();
    llama_timer_start();
    llama_noche_start();
    llama_pet_start();
    llama_msg_start();
    xTaskCreate(reloj_task, "llama_reloj", 4096, NULL, 3, NULL);
    ESP_LOGI(TAG, "listo. Wi-Fi en Ajustes, clave con >gemini.key=...");
    vTaskDelete(NULL);
}

void llama_gemini_app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    setenv("TZ", CONFIG_LLAMA_TZ, 1);
    tzset();

    /* Antes que el Wi-Fi y la pantalla fragmenten la RAM interna. */
    muse_input_power_init();
    muse_link_register(&s_ops);
    muse_input_set_console_hook(console_line);
    muse_app_set_voice(llama_voice_start);
    wifi_init();

    /* En el nucleo de la interfaz, como lo hace el SDK: ahi se instala la
     * interrupcion del SPI de la pantalla. */
    if (xTaskCreatePinnedToCore(boot_task, "llama_boot", 8192, NULL, 5, NULL, MUSE_UI_CORE) != pdPASS) {
        ESP_LOGE(TAG, "no pude arrancar");
    }
}
