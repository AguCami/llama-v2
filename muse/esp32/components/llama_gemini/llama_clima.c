/*
 * El clima de hoy y de maniana, de Open-Meteo (open-meteo.com: gratis y sin
 * clave). "Llevo campera?", "Va a llover?".
 *
 * Gemini llama a clima con el lugar; el ultimo lugar queda guardado, asi la
 * proxima vez alcanza con "como esta el dia?".
 *
 * Tambien esta aca llama_http_get, el GET que usan otros modulos.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* strcasestr */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"

/* Buffers grandes en PSRAM: la RAM interna hace falta para conectar. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LLAMA_PSRAM EXT_RAM_BSS_ATTR
#else
#define LLAMA_PSRAM
#endif
#include "llama_priv.h"
#include "muse_wifi.h"

static const char *TAG = "llama.clima";

int llama_http_get(const char *url, char *out, size_t cap)
{
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
        .buffer_size = 2048,
        .user_agent = "LlamaGadget/1.0 (https://github.com/AguCami/llama-v2)",
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        return -1;
    }
    int len = -1;
    if (esp_http_client_open(c, 0) == ESP_OK) {
        esp_http_client_fetch_headers(c);
        int st = esp_http_client_get_status_code(c);
        size_t o = 0;
        int n;
        while (o + 1 < cap && (n = esp_http_client_read(c, out + o, cap - 1 - o)) > 0) {
            o += (size_t)n;
        }
        out[o] = 0;
        len = st == 200 ? (int)o : -1;
        if (st != 200) {
            ESP_LOGW(TAG, "GET %.60s: HTTP %d", url, st);
        }
    }
    esp_http_client_cleanup(c);
    return len;
}

/* Para la URL: espacios y letras con tilde como %XX. */
static void url_enc(const char *in, char *out, size_t cap)
{
    static const char HEX[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < cap; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' ||
            *p == '.') {
            out[o++] = (char)*p;
        } else {
            out[o++] = '%';
            out[o++] = HEX[*p >> 4];
            out[o++] = HEX[*p & 15];
        }
    }
    out[o] = 0;
}

/* Codigos WMO de Open-Meteo. */
static const char *cielo(int c)
{
    if (c == 0) return "despejado";
    if (c <= 2) return "algo nublado";
    if (c == 3) return "nublado";
    if (c == 45 || c == 48) return "con niebla";
    if (c >= 51 && c <= 57) return "con llovizna";
    if (c >= 61 && c <= 67) return "con lluvia";
    if (c >= 71 && c <= 77) return "con nieve";
    if (c >= 80 && c <= 82) return "con chaparrones";
    if (c >= 85 && c <= 86) return "con nevadas";
    if (c >= 95) return "con tormenta";
    return "variable";
}

static double num(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

static double day(const cJSON *daily, const char *k, int i)
{
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(daily, k);
    const cJSON *v = cJSON_GetArrayItem(a, i);
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

/* Buscar el lugar: "Cordoba" o "Cordoba, Argentina" (lo que va despues de la
 * coma solo sirve para elegir entre los que se llaman igual). */
static bool geocode(const char *lugar, char *buf, size_t cap, double *lat, double *lon, char *name, size_t ncap)
{
    char q[96], enc[200], url[320];
    strlcpy(q, lugar, sizeof q);
    char *hint = strchr(q, ',');
    if (hint) {
        *hint++ = 0;
        while (*hint == ' ') hint++;
    }
    url_enc(q, enc, sizeof enc);
    snprintf(url, sizeof url, "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=5&language=es", enc);
    if (llama_http_get(url, buf, cap) < 0) {
        return false;
    }
    cJSON *j = cJSON_Parse(buf);
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "results");
    const cJSON *pick = NULL, *it;
    cJSON_ArrayForEach(it, res) {
        if (!pick) {
            pick = it;
        }
        const cJSON *country = cJSON_GetObjectItemCaseSensitive(it, "country");
        const cJSON *adm = cJSON_GetObjectItemCaseSensitive(it, "admin1");
        if (hint && *hint &&
            ((cJSON_IsString(country) && strcasestr(country->valuestring, hint)) ||
             (cJSON_IsString(adm) && strcasestr(adm->valuestring, hint)))) {
            pick = it;
            break;
        }
    }
    bool ok = pick != NULL;
    if (ok) {
        *lat = num(pick, "latitude");
        *lon = num(pick, "longitude");
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(pick, "name");
        const cJSON *country = cJSON_GetObjectItemCaseSensitive(pick, "country");
        snprintf(name, ncap, "%s%s%s", cJSON_IsString(n) ? n->valuestring : lugar,
                 cJSON_IsString(country) ? ", " : "", cJSON_IsString(country) ? country->valuestring : "");
    }
    cJSON_Delete(j);
    return ok;
}

cJSON *llama_clima_tool(const char *name, const cJSON *args)
{
    if (strcmp(name, "clima")) {
        return NULL;
    }
    cJSON *r = cJSON_CreateObject();
    if (!muse_wifi_connected()) {
        cJSON_AddStringToObject(r, "error", "sin internet");
        return r;
    }
    const cJSON *l = cJSON_GetObjectItemCaseSensitive(args, "lugar");
    char lugar[96] = "";
    nvs_handle_t h;
    if (cJSON_IsString(l) && l->valuestring[0]) {
        strlcpy(lugar, l->valuestring, sizeof lugar);
    } else if (nvs_open("llama", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof lugar;
        nvs_get_str(h, "lugar", lugar, &n);
        nvs_close(h);
    }
    if (!lugar[0]) {
        cJSON_AddStringToObject(r, "error", "no se de que lugar: pregunta en que ciudad viven");
        return r;
    }
    LLAMA_PSRAM static char buf[6144];
    double lat, lon;
    char where[96];
    if (!geocode(lugar, buf, sizeof buf, &lat, &lon, where, sizeof where)) {
        cJSON_AddStringToObject(r, "error", "no encontre ese lugar o no pude conectarme");
        return r;
    }
    if (nvs_open("llama", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, "lugar", lugar);
        nvs_commit(h);
        nvs_close(h);
    }
    char url[400];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
             "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,precipitation"
             "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,weather_code"
             "&timezone=auto&forecast_days=2",
             lat, lon);
    if (llama_http_get(url, buf, sizeof buf) < 0) {
        cJSON_AddStringToObject(r, "error", "no pude conseguir el clima");
        return r;
    }
    cJSON *j = cJSON_Parse(buf);
    const cJSON *cur = cJSON_GetObjectItemCaseSensitive(j, "current");
    const cJSON *daily = cJSON_GetObjectItemCaseSensitive(j, "daily");
    if (!cur || !daily) {
        cJSON_Delete(j);
        cJSON_AddStringToObject(r, "error", "respuesta rara del clima");
        return r;
    }
    cJSON_AddStringToObject(r, "lugar", where);
    cJSON *ahora = cJSON_AddObjectToObject(r, "ahora");
    cJSON_AddNumberToObject(ahora, "temperatura_c", (int)(num(cur, "temperature_2m") + 0.5));
    cJSON_AddNumberToObject(ahora, "sensacion_c", (int)(num(cur, "apparent_temperature") + 0.5));
    cJSON_AddStringToObject(ahora, "cielo", cielo((int)num(cur, "weather_code")));
    cJSON_AddNumberToObject(ahora, "viento_kmh", (int)(num(cur, "wind_speed_10m") + 0.5));
    static const char *const DIAS[] = { "hoy", "manana" };
    for (int i = 0; i < 2; i++) {
        cJSON *d = cJSON_AddObjectToObject(r, DIAS[i]);
        cJSON_AddNumberToObject(d, "maxima_c", (int)(day(daily, "temperature_2m_max", i) + 0.5));
        cJSON_AddNumberToObject(d, "minima_c", (int)(day(daily, "temperature_2m_min", i) + 0.5));
        cJSON_AddNumberToObject(d, "probabilidad_lluvia", (int)day(daily, "precipitation_probability_max", i));
        cJSON_AddStringToObject(d, "cielo", cielo((int)day(daily, "weather_code", i)));
    }
    /* El consejo lo da la placa con los numeros: Gemini solo a veces los
     * interpreta bien ("hace frio" con 26 grados). */
    double sens = num(cur, "apparent_temperature"), tmin = day(daily, "temperature_2m_min", 0);
    int lluvia = (int)day(daily, "precipitation_probability_max", 0);
    char consejo[160];
    const char *ropa = sens < 10   ? "hace frio: campera abrigada, gorro y bufanda"
                       : sens < 16 ? "esta fresco: campera o buzo"
                       : sens < 21 ? "esta templado: un buzo liviano por las dudas"
                                   : "esta lindo y calido: ropa liviana, no hace falta campera";
    snprintf(consejo, sizeof consejo, "%s%s%s", ropa,
             sens >= 16 && tmin < 14 ? "; a la noche refresca, un buzo para mas tarde" : "",
             lluvia >= 50 ? "; puede llover: paraguas o piloto" : "");
    cJSON_AddStringToObject(r, "consejo", consejo);
    cJSON_Delete(j);
    ESP_LOGI(TAG, "clima de %s", where);
    return r;
}
