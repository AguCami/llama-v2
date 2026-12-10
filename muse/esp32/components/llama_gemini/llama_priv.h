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
/* Estrellitas alrededor de la llama un rato. */
void llama_avatar_sparkle(void);
/* El premio que trae ese nivel ("el pelaje dorado"), o NULL. */
const char *llama_avatar_premio(int nivel);

/* Que la llama avise algo en voz alta, sin que nadie apriete (llama_voice.c).
 * El tipo dice que se escribe en pantalla y como se lo pide a Gemini. */
enum {
    LLAMA_ANN_RECORDATORIO,   /* text: que hay que recordar */
    LLAMA_ANN_TEMPORIZADOR,   /* text: para que era */
    LLAMA_ANN_NOCHE,          /* hora de dormir: despues de hablar, se duerme */
    LLAMA_ANN_DIA,            /* buenos dias */
    LLAMA_ANN_MENSAJE,        /* text: "De quien|mensaje" (de quien puede faltar) */
};
void llama_voice_announce(int kind, const char *text);
/* Hay un aviso esperando o sonando. */
bool llama_voice_busy(void);

/* GET por HTTPS a un buffer (llama_clima.c). Devuelve el largo o -1; out
 * termina en 0. */
int llama_http_get(const char *url, char *out, size_t cap);

/* Memoria de la familia (llama_memoria.c). */
void llama_mem_start(void);
bool llama_mem_console(const char *line);
struct cJSON *llama_mem_tool(const char *name, const struct cJSON *args);
/* Lo que recuerda, en renglones "- ...", para las instrucciones. */
size_t llama_mem_prompt(char *out, size_t cap);

/* El clima (llama_clima.c). */
struct cJSON *llama_clima_tool(const char *name, const struct cJSON *args);

/* Noticias de actualidad (llama_noticias.c). */
struct cJSON *llama_noticias_tool(const char *name, const struct cJSON *args);
bool llama_noticias_console(const char *line);

/* Temporizador (llama_temporizador.c). */
void llama_timer_start(void);
bool llama_timer_console(const char *line);
struct cJSON *llama_timer_tool(const char *name, const struct cJSON *args);
/* Lo que se escribe abajo mientras corre ("Dientes 1:45"), o false. */
bool llama_timer_caption(char *out, size_t cap);

/* Buenos dias y buenas noches (llama_noche.c). */
void llama_noche_start(void);
bool llama_noche_console(const char *line);
struct cJSON *llama_noche_tool(const char *name, const struct cJSON *args);
/* Es hora de dormir (los mensajes esperan a la maniana). */
bool llama_noche_ahora(void);
size_t llama_noche_prompt(char *out, size_t cap);

/* La mascota que crece: puntos, estrellas y nivel (llama_mascota.c). */
void llama_pet_start(void);
bool llama_pet_console(const char *line);
struct cJSON *llama_pet_tool(const char *name, const struct cJSON *args);
void llama_pet_xp(int pts, int why);
enum { LLAMA_XP_CHARLA, LLAMA_XP_COMIDA, LLAMA_XP_ESTRELLA, LLAMA_XP_TEMPORIZADOR };
int llama_pet_level(void);
void llama_pet_progress(int *have, int *need);
int llama_pet_stars(void);
size_t llama_pet_prompt(char *out, size_t cap);

/* Mensajes de la familia por ntfy.sh (llama_mensajes.c). */
void llama_msg_start(void);
void llama_msg_net(bool up);
bool llama_msg_console(const char *line);
/* El tema de ntfy.sh de esta llama ("llama-xxxxxxxxxx"). */
const char *llama_msg_topic(void);
/* El tema y su QR, en Ajustes > Acerca de (lv_obj_t *). */
void llama_msg_about(void *list);

/* Recordatorios y alarmas (llama_recordatorios.c). */
struct cJSON;
void llama_rec_start(void);
bool llama_rec_console(const char *line);
/* NULL si la funcion no es de recordatorios. */
struct cJSON *llama_rec_tool(const char *name, const struct cJSON *args);

/* Lo que corre cada tanto, todo en una sola tarea (llama_gemini.c): cada
 * tarea propia se lleva RAM interna que hace falta para conectar. */
void llama_timer_tick(void);   /* 250 ms */
void llama_animo_tick(void);   /* 1 s */
void llama_pet_tick(void);     /* 1 s */
void llama_rec_tick(void);     /* 2 s */
void llama_noche_tick(void);   /* 5 s */

/* El animo: hambre y mimos (llama_animo.c). */
enum { LLAMA_MOOD_FELIZ = 0, LLAMA_MOOD_HAMBRE = 1, LLAMA_MOOD_TRISTE = 2 };
void llama_animo_start(void);
void llama_animo_attention(void);
bool llama_animo_console(const char *line);
struct cJSON *llama_animo_tool(const char *name, const struct cJSON *args);
