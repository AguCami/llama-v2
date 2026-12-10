/* Lector de feeds RSS de noticias (noticias_rss.c). Sin nada de la placa. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"

/* Agrega a list hasta max noticias de xml ({titulo, resumen, fuente,
 * cuando}), salteando las de mas de max_age_days dias. Devuelve cuantas. */
int nrss_parse(const char *xml, int64_t now, int max_age_days, cJSON *list, int max);
/* Texto de XML a texto plano (entidades, CDATA, etiquetas). */
size_t nrss_text(const char *in, size_t n, char *out, size_t cap);
/* Fecha RSS ("Wed, 09 Dec 2026 06:50:00 GMT") a hora unix; 0 si no se entiende. */
int64_t nrss_date(const char *s);
/* Para la URL: espacios como +, el resto como %XX. */
void nrss_query(const char *in, char *out, size_t cap);
