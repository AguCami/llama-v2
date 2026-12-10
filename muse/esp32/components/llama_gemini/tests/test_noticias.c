/*
 * Prueba del lector de noticias en la PC:
 *   cc -I.. -I<cJSON> test_noticias.c ../noticias_rss.c <cJSON>/cJSON.c -o t && ./t [feed.xml]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "noticias_rss.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv)
{
    char out[128];
    nrss_text("Belgrano C&#243;rdoba &amp; Talleres", 37, out, sizeof out);
    CHECK(!strcmp(out, "Belgrano Córdoba & Talleres"));
    nrss_text("<![CDATA[<a href=\"x\">Hola</a>&nbsp;mundo]]>", 44, out, sizeof out);
    CHECK(!strcmp(out, "Hola mundo"));
    CHECK(nrss_date("Wed, 09 Dec 2026 06:50:00 GMT") == 1796799000LL);
    nrss_query("Belgrano Córdoba", out, sizeof out);
    CHECK(!strcmp(out, "Belgrano+C%C3%B3rdoba"));

    const char *xml =
        "<rss><channel><title>x</title>"
        "<item><title>Belgrano gan&#243; 2 a 1</title><description>El Pirata se impuso.</description>"
        "<pubDate>Wed, 09 Dec 2026 06:50:00 GMT</pubDate><News:Source>La Voz</News:Source></item>"
        "<item><title>Vieja</title><pubDate>Sat, 20 May 2017 09:55:00 GMT</pubDate></item>"
        "</channel></rss>";
    cJSON *list = cJSON_CreateArray();
    int n = nrss_parse(xml, 1796799000LL + 3 * 3600, 30, list, 8);
    CHECK(n == 1);
    cJSON *it = cJSON_GetArrayItem(list, 0);
    CHECK(!strcmp(cJSON_GetObjectItem(it, "titulo")->valuestring, "Belgrano ganó 2 a 1"));
    CHECK(!strcmp(cJSON_GetObjectItem(it, "fuente")->valuestring, "La Voz"));
    CHECK(!strcmp(cJSON_GetObjectItem(it, "cuando")->valuestring, "hace 3 horas"));
    cJSON_Delete(list);

    if (argc > 1) {   /* un feed de verdad */
        FILE *f = fopen(argv[1], "rb");
        static char buf[200000];
        size_t len = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        buf[len] = 0;
        if (f) fclose(f);
        list = cJSON_CreateArray();
        nrss_parse(buf, 1797000000LL, 30, list, 8);
        char *js = cJSON_Print(list);
        puts(js);
        free(js);
        cJSON_Delete(list);
    }
    printf(fails ? "%d fallas\n" : "todo bien\n", fails);
    return fails != 0;
}
