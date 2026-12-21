/* Entre llama_gemini.c (arranque, Wi-Fi, consola) y llama_voice.c (la voz). */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* Como muse_voice_start: toma la cola de eventos del boton (muse_input). */
esp_err_t llama_voice_start(void *queue);
/* Hay una clave de la API cargada. */
bool llama_voice_has_key(void);
/* Lineas de consola de la voz (gemini.key=..., gemini?); false si no es suya. */
bool llama_voice_console(const char *line);

/* Actualizaciones por Wi-Fi (llama_ota.c). */
void llama_ota_start(void);
void llama_ota_net(bool up);
void llama_ota_check_now(void);
bool llama_ota_console(const char *line);
const char *llama_ota_status(void);

/* De muse_pixel.c (el avatar). */
void llama_avatar_set_look(int look);
int llama_avatar_look(void);
size_t llama_avatar_describe_looks(char *out, size_t cap);
void llama_avatar_set_mood(int mood);

/* Que la llama avise algo en voz alta, sin que nadie apriete (llama_voice.c).
 * El tipo dice que se escribe en pantalla y como se lo pide a Gemini. */
enum {
    LLAMA_ANN_RECORDATORIO,   /* text: que hay que recordar */
};
void llama_voice_announce(int kind, const char *text);
/* Hay un aviso esperando o sonando. */
bool llama_voice_busy(void);

/* Memoria de la familia (llama_memoria.c). */
void llama_mem_start(void);
bool llama_mem_console(const char *line);
struct cJSON *llama_mem_tool(const char *name, const struct cJSON *args);
/* Lo que recuerda, en renglones "- ...", para las instrucciones. */
size_t llama_mem_prompt(char *out, size_t cap);

/* Recordatorios y alarmas (llama_recordatorios.c). */
struct cJSON;
void llama_rec_start(void);
bool llama_rec_console(const char *line);
/* NULL si la funcion no es de recordatorios. */
struct cJSON *llama_rec_tool(const char *name, const struct cJSON *args);

/* El animo: hambre y mimos (llama_animo.c). */
enum { LLAMA_MOOD_FELIZ = 0, LLAMA_MOOD_HAMBRE = 1, LLAMA_MOOD_TRISTE = 2 };
void llama_animo_start(void);
void llama_animo_attention(void);
bool llama_animo_console(const char *line);
struct cJSON *llama_animo_tool(const char *name, const struct cJSON *args);
