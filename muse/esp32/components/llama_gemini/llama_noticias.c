/*
 * Noticias de actualidad: "gano Belgrano ayer?", "que paso con el dolar?".
 *
 * Gemini llama a noticias con un tema; la placa baja los titulares mas
 * recientes de Bing Noticias (RSS, gratis, uso personal) y, si falla, de
 * Google News, y se los pasa con su fuente y hace cuanto salieron. Gemini
 * solo sabe lo que dicen el titulo y el resumen.
 *
 * Consola: >noticias=tema (las muestra)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_log.h"

#include "llama_priv.h"
#include "muse_wifi.h"
#include "noticias_rss.h"

static const char *TAG = "llama.noticias";

#define BODY_CAP (32 * 1024)
#define MAX_ITEMS 8
#define MAX_DAYS 14

static int fetch(const char *tema, cJSON *list)
{
    char q[200];
    nrss_query(tema, q, sizeof q);
    char *body = malloc(BODY_CAP);
    if (!body) {
        return -1;
    }
    char url[400];
    int n = -1;
    snprintf(url, sizeof url,
             "https://www.bing.com/news/search?q=%s&format=rss&setlang=es&cc=AR&mkt=es-AR"
             "&qft=sortbydate%%3d%%221%%22",
             q);
    if (llama_http_get(url, body, BODY_CAP) > 0 && strstr(body, "<item>")) {
        n = nrss_parse(body, time(NULL), MAX_DAYS, list, MAX_ITEMS);
    }
    if (n <= 0) {
        snprintf(url, sizeof url,
                 "https://news.google.com/rss/search?q=%s+when:7d&hl=es-419&gl=AR&ceid=AR:es-419", q);
        if (llama_http_get(url, body, BODY_CAP) > 0 && strstr(body, "<item>")) {
            n = nrss_parse(body, time(NULL), MAX_DAYS, list, MAX_ITEMS);
        }
    }
    free(body);
    return n;
}

cJSON *llama_noticias_tool(const char *name, const cJSON *args)
{
    if (strcmp(name, "noticias")) {
        return NULL;
    }
    cJSON *r = cJSON_CreateObject();
    if (!muse_wifi_connected()) {
        cJSON_AddStringToObject(r, "error", "sin internet");
        return r;
    }
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(args, "tema");
    const char *tema = cJSON_IsString(t) && t->valuestring[0] ? t->valuestring : "Argentina";
    cJSON *list = cJSON_CreateArray();
    int n = fetch(tema, list);
    if (n < 0) {
        cJSON_Delete(list);
        cJSON_AddStringToObject(r, "error", "no pude conectarme con las noticias");
    } else if (n == 0) {
        cJSON_Delete(list);
        cJSON_AddStringToObject(r, "noticias", "no encontre nada reciente de ese tema");
    } else {
        cJSON_AddStringToObject(r, "tema", tema);
        cJSON_AddItemToObject(r, "noticias", list);
    }
    ESP_LOGI(TAG, "%s: %d", tema, n);
    return r;
}

bool llama_noticias_console(const char *line)
{
    if (strncmp(line, "noticias=", 9)) {
        return false;
    }
    cJSON *a = cJSON_CreateObject();
    cJSON_AddStringToObject(a, "tema", line + 9);
    cJSON *r = llama_noticias_tool("noticias", a);
    char *js = cJSON_Print(r);
    printf("%s\n", js ? js : "?");
    free(js);
    cJSON_Delete(r);
    cJSON_Delete(a);
    return true;
}
