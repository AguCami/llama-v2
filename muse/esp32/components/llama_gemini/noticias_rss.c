/*
 * Lee un feed RSS de noticias (Bing Noticias o Google News) y arma la lista
 * para Gemini: titulo, resumen, fuente y hace cuanto salio. Sin nada de la
 * placa: se prueba en la PC (tests/test_noticias.c).
 */
#include "noticias_rss.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lo que hay entre <tag> y </tag> dentro de [p, end), o NULL. */
static const char *field(const char *p, const char *end, const char *tag, size_t *len)
{
    char open[32], close[32];
    snprintf(open, sizeof open, "<%s>", tag);
    snprintf(close, sizeof close, "</%s>", tag);
    const char *a = strstr(p, open);
    if (!a || a >= end) {
        return NULL;
    }
    a += strlen(open);
    const char *b = strstr(a, close);
    if (!b || b > end) {
        return NULL;
    }
    *len = (size_t)(b - a);
    return a;
}

static size_t put_utf8(char *o, unsigned cp)
{
    if (cp < 0x80) {
        o[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        o[0] = (char)(0xc0 | cp >> 6);
        o[1] = (char)(0x80 | (cp & 63));
        return 2;
    }
    if (cp < 0x10000) {
        o[0] = (char)(0xe0 | cp >> 12);
        o[1] = (char)(0x80 | (cp >> 6 & 63));
        o[2] = (char)(0x80 | (cp & 63));
        return 3;
    }
    o[0] = (char)(0xf0 | cp >> 18);
    o[1] = (char)(0x80 | (cp >> 12 & 63));
    o[2] = (char)(0x80 | (cp >> 6 & 63));
    o[3] = (char)(0x80 | (cp & 63));
    return 4;
}

/* Copia texto de XML: saca CDATA y etiquetas, traduce &amp; &#243; etc.,
 * junta espacios. Corta en cap - 1 (sin partir una letra). */
size_t nrss_text(const char *in, size_t n, char *out, size_t cap)
{
    size_t o = 0;
    bool space = false;
    for (size_t i = 0; i < n && o + 5 < cap;) {
        if (!strncmp(in + i, "<![CDATA[", 9)) {
            i += 9;
            continue;
        }
        if (!strncmp(in + i, "]]>", 3)) {
            i += 3;
            continue;
        }
        char c = in[i];
        unsigned cp = 0;
        size_t used = 1;
        if (c == '<') {   /* una etiqueta (en las descripciones de Google) */
            while (i < n && in[i] != '>') i++;
            i++;
            space = true;
            continue;
        }
        if (c == '&') {
            const char *semi = memchr(in + i, ';', n - i < 10 ? n - i : 10);
            if (semi) {
                size_t k = (size_t)(semi - (in + i));
                if (in[i + 1] == '#') {
                    cp = in[i + 2] == 'x' ? (unsigned)strtoul(in + i + 3, NULL, 16)
                                          : (unsigned)strtoul(in + i + 2, NULL, 10);
                } else if (!strncmp(in + i, "&amp;", 5)) cp = '&';
                else if (!strncmp(in + i, "&lt;", 4)) cp = '<';
                else if (!strncmp(in + i, "&gt;", 4)) cp = '>';
                else if (!strncmp(in + i, "&quot;", 6)) cp = '"';
                else if (!strncmp(in + i, "&apos;", 6)) cp = '\'';
                else if (!strncmp(in + i, "&nbsp;", 6)) cp = ' ';
                if (cp) {
                    used = k + 1;
                }
            }
        }
        if (!cp) {
            cp = (unsigned char)c;
            if (cp >= 0x80) {   /* UTF-8 de varios bytes: se copia tal cual */
                size_t len = cp >= 0xf0 ? 4 : cp >= 0xe0 ? 3 : 2;
                if (o + len >= cap - 1) break;
                if (space && o) out[o++] = ' ';
                space = false;
                for (size_t k = 0; k < len && i + k < n; k++) out[o++] = in[i + k];
                i += len;
                continue;
            }
        }
        i += used;
        if (cp == '\n' || cp == '\r' || cp == '\t' || cp == ' ' || cp == 0xa0) {
            space = true;
            continue;
        }
        if (space && o) out[o++] = ' ';
        space = false;
        o += put_utf8(out + o, cp);
    }
    out[o] = 0;
    return o;
}

/* Dias desde 1970-01-01 (Howard Hinnant). */
static int64_t days_civil(int y, int m, int d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

/* "Wed, 09 Dec 2026 06:50:00 GMT" -> hora unix; 0 si no se entiende. */
int64_t nrss_date(const char *s)
{
    static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mon[4] = "";
    int d, y, hh, mm, ss;
    const char *comma = strchr(s, ',');
    if (sscanf(comma ? comma + 1 : s, "%d %3s %d %d:%d:%d", &d, mon, &y, &hh, &mm, &ss) != 6) {
        return 0;
    }
    const char *m = strstr(MONTHS, mon);
    if (!m || !mon[0]) {
        return 0;
    }
    int month = (int)(m - MONTHS) / 3 + 1;
    return days_civil(y, month, d) * 86400 + hh * 3600 + mm * 60 + ss;
}

static void age_text(int64_t secs, char *out, size_t cap)
{
    if (secs < 0) secs = 0;
    if (secs < 3600) snprintf(out, cap, "hace %d minutos", (int)(secs / 60));
    else if (secs < 2 * 3600) snprintf(out, cap, "hace una hora");
    else if (secs < 86400) snprintf(out, cap, "hace %d horas", (int)(secs / 3600));
    else if (secs < 2 * 86400) snprintf(out, cap, "ayer o anteayer (hace %d horas)", (int)(secs / 3600));
    else snprintf(out, cap, "hace %d dias", (int)(secs / 86400));
}

int nrss_parse(const char *xml, int64_t now, int max_age_days, cJSON *list, int max)
{
    int n = 0;
    const char *p = xml;
    while (n < max && (p = strstr(p, "<item>"))) {
        const char *end = strstr(p, "</item>");
        if (!end) break;
        size_t len;
        const char *v;
        char title[200] = "", desc[240] = "", src[64] = "", date[48] = "";
        if ((v = field(p, end, "title", &len))) nrss_text(v, len, title, sizeof title);
        if ((v = field(p, end, "description", &len))) nrss_text(v, len, desc, sizeof desc);
        if ((v = field(p, end, "News:Source", &len)) || (v = field(p, end, "source", &len)))
            nrss_text(v, len, src, sizeof src);
        if ((v = field(p, end, "pubDate", &len))) nrss_text(v, len, date, sizeof date);
        p = end + 7;
        /* Google News pone la descripcion con el mismo titulo: no suma. */
        if (desc[0] && !strncmp(desc, title, strlen(title) > 30 ? 30 : strlen(title))) {
            desc[0] = 0;
        }
        int64_t t = date[0] ? nrss_date(date) : 0;
        if (t && now && max_age_days > 0 && now - t > (int64_t)max_age_days * 86400) {
            continue;   /* vieja */
        }
        if (!title[0]) continue;
        cJSON *it = cJSON_CreateObject();
        cJSON_AddStringToObject(it, "titulo", title);
        if (desc[0]) cJSON_AddStringToObject(it, "resumen", desc);
        if (src[0]) cJSON_AddStringToObject(it, "fuente", src);
        if (t && now) {
            char a[48];
            age_text(now - t, a, sizeof a);
            cJSON_AddStringToObject(it, "cuando", a);
        }
        cJSON_AddItemToArray(list, it);
        n++;
    }
    return n;
}

void nrss_query(const char *in, char *out, size_t cap)
{
    static const char HEX[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < cap; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' ||
            *p == '.') {
            out[o++] = (char)*p;
        } else if (*p == ' ') {
            out[o++] = '+';
        } else {
            out[o++] = '%';
            out[o++] = HEX[*p >> 4];
            out[o++] = HEX[*p & 15];
        }
    }
    out[o] = 0;
}
