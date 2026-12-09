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
