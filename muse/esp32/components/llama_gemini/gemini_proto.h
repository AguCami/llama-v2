/*
 * Mensajes de Gemini Live (la API "BidiGenerateContent" por WebSocket), sin
 * nada de la placa: arma el JSON que va y lee el que vuelve. Se prueba en la
 * PC (tests/test_gemini_proto.c).
 *
 * Los nombres de los campos son los de la API de Gemini, tal como los usa la
 * biblioteca oficial google-genai (_live_converters.py).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- lo que va -------------------------------------------------------------- */

typedef struct {
    const char *model;        /* "gemini-3.1-flash-live-preview" (sin "models/") */
    const char *voice;        /* "Puck", "Kore", ... o NULL: la de la API */
    const char *instructions; /* la personalidad: systemInstruction */
    const char *looks;        /* los looks de la llama, para describir cambiar_look */
    bool google_search;       /* buscar en Google (la clave tiene que tenerlo: facturacion) */
} gp_setup_t;

/* El primer mensaje de la sesion. Hay que liberarlo con free(). */
char *gp_setup_json(const gp_setup_t *s);

/* Audio del microfono: PCM de 16 bits, 16 kHz, mono. Escribe el mensaje en
 * out y devuelve su largo, o 0 si no entra en cap (gp_audio_msg_cap). */
size_t gp_audio_msg(char *out, size_t cap, const int16_t *pcm, size_t frames);
size_t gp_audio_msg_cap(size_t frames);

/* Con la deteccion de voz automatica apagada, el boton dice cuando empieza y
 * cuando termina lo que dice la persona. */
extern const char GP_ACTIVITY_START[];
extern const char GP_ACTIVITY_END[];

/* Un turno de texto (clientContent): para que la llama hable sola, como un
 * recordatorio. Hay que liberarlo con free(). */
char *gp_text_turn(const char *text);

/* La respuesta a una funcion que pidio el modelo; se queda con response.
 * Hay que liberarla con free(). */
char *gp_tool_response(const char *id, const char *name, cJSON *response);

/* ---- lo que vuelve ---------------------------------------------------------- */

typedef struct {
    void (*setup_complete)(void *ctx);
    /* Voz de la respuesta: PCM de 16 bits a 24 kHz, mono. */
    void (*audio)(void *ctx, const int16_t *pcm, size_t frames);
    void (*out_text)(void *ctx, const char *text);   /* lo que va diciendo */
    void (*in_text)(void *ctx, const char *text);    /* lo que entendio */
    void (*turn_complete)(void *ctx);
    void (*interrupted)(void *ctx);
    void (*tool_call)(void *ctx, const char *id, const char *name, const cJSON *args);
    void (*go_away)(void *ctx);
} gp_handler_t;

/* Lee un mensaje del servidor y llama a lo que corresponda. false si no es
 * JSON. Los callbacks que falten se saltean. */
bool gp_parse(const char *json, size_t len, const gp_handler_t *h, void *ctx);

/* ---- utilidades ------------------------------------------------------------- */

size_t gp_b64_encode(const uint8_t *in, size_t n, char *out);   /* out: 4*ceil(n/3) bytes, sin 0 */
size_t gp_b64_decode(const char *in, size_t n, uint8_t *out);   /* out: 3*n/4 bytes alcanza */

/* De 24 kHz a 16 kHz (dos muestras cada tres), con un filtro pasabajos para
 * que lo que pasa de 8 kHz no vuelva como ruido. Guarda estado entre pedazos. */
typedef struct {
    int16_t hist[6];
    int n;          /* cuantas muestras de entrada lleva, modulo 3 */
} gp_resampler_t;

/* out necesita lugar para (n*2)/3 + 2 muestras. Devuelve cuantas escribio. */
size_t gp_resample_24_16(gp_resampler_t *r, const int16_t *in, size_t n, int16_t *out);

#ifdef __cplusplus
}
#endif
