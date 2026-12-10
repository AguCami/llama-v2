/*
 * Mensajes de Gemini Live: ver gemini_proto.h.
 */
#include "gemini_proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- base64 ----------------------------------------------------------------- */

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t gp_b64_encode(const uint8_t *in, size_t n, char *out)
{
    size_t o = 0, i = 0;
    for (; i + 2 < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (uint32_t)in[i + 1] << 8 | in[i + 2];
        out[o++] = B64[v >> 18];
        out[o++] = B64[v >> 12 & 63];
        out[o++] = B64[v >> 6 & 63];
        out[o++] = B64[v & 63];
    }
    if (i < n) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0);
        out[o++] = B64[v >> 18];
        out[o++] = B64[v >> 12 & 63];
        out[o++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        out[o++] = '=';
    }
    return o;
}

static int b64_val(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;   /* tambien la variante para URLs */
    if (c == '/' || c == '_') return 63;
    return -1;
}

size_t gp_b64_decode(const char *in, size_t n, uint8_t *out)
{
    uint32_t acc = 0;
    int bits = 0;
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        int v = b64_val(in[i]);
        if (v < 0) {
            if (in[i] == '=') break;
            continue;   /* saltos de linea y espacios */
        }
        acc = acc << 6 | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[o++] = (uint8_t)(acc >> bits);
        }
    }
    return o;
}

/* ---- remuestreo ------------------------------------------------------------- */

size_t gp_resample_24_16(gp_resampler_t *r, const int16_t *in, size_t n, int16_t *out)
{
    /* Pasabajos [1 2 1]/4 a 24 kHz (y centrada en la muestra anterior), y de
     * cada tres filtradas salen dos: la primera y el promedio de la segunda y
     * la tercera, que es la posicion 1,5. */
    size_t o = 0;
    int x1 = r->hist[0], x2 = r->hist[1], ylast = r->hist[2];
    for (size_t i = 0; i < n; i++) {
        int x = in[i];
        int y = (x2 + 2 * x1 + x) / 4;
        x2 = x1;
        x1 = x;
        if (r->n == 0) {
            out[o++] = (int16_t)y;
        } else if (r->n == 2) {
            out[o++] = (int16_t)((ylast + y) / 2);
        }
        ylast = y;
        r->n = r->n == 2 ? 0 : r->n + 1;
    }
    r->hist[0] = (int16_t)x1;
    r->hist[1] = (int16_t)x2;
    r->hist[2] = (int16_t)ylast;
    return o;
}

/* ---- lo que va -------------------------------------------------------------- */

const char GP_ACTIVITY_START[] = "{\"realtimeInput\":{\"activityStart\":{}}}";
const char GP_ACTIVITY_END[] = "{\"realtimeInput\":{\"activityEnd\":{}}}";

static const char AUDIO_HEAD[] = "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
static const char AUDIO_TAIL[] = "\"}}}";

size_t gp_audio_msg_cap(size_t frames)
{
    return sizeof AUDIO_HEAD + (frames * 2 + 2) / 3 * 4 + sizeof AUDIO_TAIL;
}

size_t gp_audio_msg(char *out, size_t cap, const int16_t *pcm, size_t frames)
{
    if (cap < gp_audio_msg_cap(frames)) {
        return 0;
    }
    size_t o = sizeof AUDIO_HEAD - 1;
    memcpy(out, AUDIO_HEAD, o);
    /* La API quiere little endian, que es como esta en memoria en el ESP32
     * (y en la PC). */
    o += gp_b64_encode((const uint8_t *)pcm, frames * 2, out + o);
    memcpy(out + o, AUDIO_TAIL, sizeof AUDIO_TAIL);
    return o + sizeof AUDIO_TAIL - 1;
}

static cJSON *fn(cJSON *list, const char *name, const char *desc)
{
    cJSON *f = cJSON_CreateObject();
    cJSON_AddStringToObject(f, "name", name);
    cJSON_AddStringToObject(f, "description", desc);
    cJSON_AddItemToArray(list, f);
    return f;
}

static cJSON *params(cJSON *f)
{
    cJSON *p = cJSON_AddObjectToObject(f, "parameters");
    cJSON_AddStringToObject(p, "type", "OBJECT");
    return cJSON_AddObjectToObject(p, "properties");
}

static void prop(cJSON *props, const char *name, const char *type, const char *desc)
{
    cJSON *p = cJSON_AddObjectToObject(props, name);
    cJSON_AddStringToObject(p, "type", type);
    cJSON_AddStringToObject(p, "description", desc);
}

char *gp_setup_json(const gp_setup_t *s)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *setup = cJSON_AddObjectToObject(root, "setup");
    char model[96];
    snprintf(model, sizeof model, "models/%s", s->model);
    cJSON_AddStringToObject(setup, "model", model);

    cJSON *gen = cJSON_AddObjectToObject(setup, "generationConfig");
    cJSON *mod = cJSON_AddArrayToObject(gen, "responseModalities");
    cJSON_AddItemToArray(mod, cJSON_CreateString("AUDIO"));
    if (s->voice && s->voice[0]) {
        cJSON *speech = cJSON_AddObjectToObject(gen, "speechConfig");
        cJSON *vc = cJSON_AddObjectToObject(speech, "voiceConfig");
        cJSON *pv = cJSON_AddObjectToObject(vc, "prebuiltVoiceConfig");
        cJSON_AddStringToObject(pv, "voiceName", s->voice);
    }

    if (s->instructions && s->instructions[0]) {
        cJSON *si = cJSON_AddObjectToObject(setup, "systemInstruction");
        cJSON *parts = cJSON_AddArrayToObject(si, "parts");
        cJSON *part = cJSON_CreateObject();
        cJSON_AddStringToObject(part, "text", s->instructions);
        cJSON_AddItemToArray(parts, part);
    }

    /* Lo que la llama puede hacer en el aparato. */
    cJSON *tools = cJSON_AddArrayToObject(setup, "tools");
    cJSON *tool = cJSON_CreateObject();
    cJSON_AddItemToArray(tools, tool);
    cJSON *decls = cJSON_AddArrayToObject(tool, "functionDeclarations");
    static char desc[1200];   /* fuera de la pila: la lista de looks es larga */
    snprintf(desc, sizeof desc,
             "Cambia el pelaje y los accesorios de la llama que se ve en la pantalla. Usala cuando la persona "
             "pida otro look, otro color o un accesorio. Looks: %s",
             s->looks ? s->looks : "");
    cJSON *f = fn(decls, "cambiar_look", desc);
    prop(params(f), "look", "INTEGER", "Numero del look; -1 para pasar al siguiente.");
    params(fn(decls, "estado_bateria", "Cuanta bateria le queda al aparato y si se esta cargando."));
    params(fn(decls, "fecha_y_hora", "La fecha y la hora de ahora, en Argentina."));
    f = fn(decls, "cambiar_volumen", "Cambia el volumen del parlante.");
    prop(params(f), "volumen", "INTEGER", "De 0 (mudo) a 100 (al maximo).");
    cJSON *pp;
    f = fn(decls, "poner_recordatorio",
           "Pone un recordatorio o alarma: a esa hora la llama suena y lo avisa en voz alta. Usa en_minutos "
           "para 'en un rato' o hora para una hora del reloj.");
    pp = params(f);
    prop(pp, "texto", "STRING", "Que hay que recordar, corto (por ejemplo 'sacar la torta del horno').");
    prop(pp, "en_minutos", "NUMBER", "Dentro de cuantos minutos.");
    prop(pp, "hora", "STRING", "A que hora, HH:MM en formato 24 h (hora local); si ya paso hoy, es manana.");
    prop(pp, "todos_los_dias", "BOOLEAN", "Si se repite todos los dias a esa hora.");
    params(fn(decls, "ver_recordatorios", "Lista los recordatorios y alarmas puestos, con su numero."));
    f = fn(decls, "borrar_recordatorio", "Borra un recordatorio por su numero (de ver_recordatorios).");
    prop(params(f), "numero", "INTEGER", "El numero del recordatorio; 0 borra todos.");
    f = fn(decls, "dar_de_comer", "Le dan de comer a la llama: se le pasa el hambre y se pone contenta.");
    prop(params(f), "comida", "STRING", "Que le dieron (pasto, zanahoria, manzana, galleta...).");
    params(fn(decls, "estado_animo",
              "Como esta la llama: contenta, con hambre o triste, y hace cuantas horas no come o no le hacen "
              "mimos."));
    f = fn(decls, "recordar_dato",
           "Guarda en la memoria de la llama algo importante y duradero que le contaron de la familia "
           "(nombres, edades, cumpleanos, mascotas, gustos, la escuela, en que ciudad viven). Lo sigue sabiendo "
           "en las proximas charlas.");
    pp = params(f);
    prop(pp, "dato", "STRING", "Una frase corta en tercera persona, por ejemplo 'Tomi tiene 6 anos'.");
    prop(pp, "reemplaza", "INTEGER", "Numero de un dato viejo que este corrige (opcional).");
    f = fn(decls, "olvidar_dato", "Borra un dato de la memoria por su numero.");
    prop(params(f), "numero", "INTEGER", "El numero del dato; 0 borra todo.");
    f = fn(decls, "clima", "El clima de ahora, de hoy y de manana en un lugar (temperatura, cielo y lluvia).");
    prop(params(f), "lugar", "STRING",
         "Ciudad y pais, por ejemplo 'Cordoba, Argentina'. Si se omite, el ultimo lugar que se pidio.");
    f = fn(decls, "noticias",
           "Busca las noticias mas recientes de un tema (resultados de partidos, actualidad, economia, "
           "espectaculos): titulares con su resumen, fuente y hace cuanto salieron.");
    prop(params(f), "tema", "STRING",
         "Que buscar, con palabras que identifiquen bien el tema, por ejemplo 'Belgrano de Cordoba futbol' "
         "o 'dolar blue'. Vacio: lo principal de Argentina.");
    f = fn(decls, "temporizador",
           "Pone una cuenta regresiva que se ve en la pantalla; al terminar suena y la llama avisa. Solo uno a "
           "la vez: uno nuevo reemplaza al anterior.");
    pp = params(f);
    prop(pp, "minutos", "NUMBER", "Minutos.");
    prop(pp, "segundos", "NUMBER", "Segundos (se suman a los minutos).");
    prop(pp, "motivo", "STRING", "Para que es, en una o dos palabras ('dientes', 'ordenar').");
    params(fn(decls, "cancelar_temporizador", "Saca el temporizador."));
    params(fn(decls, "ver_temporizador", "Cuanto le falta al temporizador."));
    f = fn(decls, "horario_de_dormir",
           "Guarda a que hora la llama se va a dormir y a que hora se despierta todos los dias. De noche no "
           "conversa; a la manana saluda.");
    pp = params(f);
    prop(pp, "dormir", "STRING", "Hora de dormir, HH:MM en formato 24 h.");
    prop(pp, "despertar", "STRING", "Hora de despertarse, HH:MM en formato 24 h.");
    params(fn(decls, "quitar_horario_de_dormir", "Saca el horario de dormir."));
    f = fn(decls, "dar_estrella",
           "Le da una estrella a la persona por acertar en un juego o aprender algo; la llama suma puntos.");
    prop(params(f), "motivo", "STRING", "Por que la gano, corto.");
    params(fn(decls, "nivel_mascota",
              "El nivel de la llama como mascota, sus estrellas, los premios ganados y el proximo premio."));

    if (s->google_search) {
        cJSON *gs = cJSON_CreateObject();
        cJSON_AddObjectToObject(gs, "googleSearch");
        cJSON_AddItemToArray(tools, gs);
    }

    /* El boton marca cuando habla la persona: sin deteccion automatica. */
    cJSON *rt = cJSON_AddObjectToObject(setup, "realtimeInputConfig");
    cJSON *aad = cJSON_AddObjectToObject(rt, "automaticActivityDetection");
    cJSON_AddBoolToObject(aad, "disabled", 1);

    /* Que devuelva el texto de lo que oyo y de lo que dice: los subtitulos. */
    cJSON_AddObjectToObject(setup, "inputAudioTranscription");
    cJSON_AddObjectToObject(setup, "outputAudioTranscription");

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

char *gp_text_turn(const char *text)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *cc = cJSON_AddObjectToObject(root, "clientContent");
    cJSON *turns = cJSON_AddArrayToObject(cc, "turns");
    cJSON *t = cJSON_CreateObject();
    cJSON_AddStringToObject(t, "role", "user");
    cJSON *parts = cJSON_AddArrayToObject(t, "parts");
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "text", text);
    cJSON_AddItemToArray(parts, p);
    cJSON_AddItemToArray(turns, t);
    cJSON_AddBoolToObject(cc, "turnComplete", 1);
    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

char *gp_tool_response(const char *id, const char *name, cJSON *response)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *tr = cJSON_AddObjectToObject(root, "toolResponse");
    cJSON *list = cJSON_AddArrayToObject(tr, "functionResponses");
    cJSON *r = cJSON_CreateObject();
    if (id) {
        cJSON_AddStringToObject(r, "id", id);
    }
    cJSON_AddStringToObject(r, "name", name);
    cJSON_AddItemToObject(r, "response", response ? response : cJSON_CreateObject());
    cJSON_AddItemToArray(list, r);
    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

/* ---- lo que vuelve ---------------------------------------------------------- */

static const char *str_at(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static void parse_parts(const cJSON *parts, const gp_handler_t *h, void *ctx)
{
    const cJSON *part;
    cJSON_ArrayForEach(part, parts) {
        const cJSON *blob = cJSON_GetObjectItemCaseSensitive(part, "inlineData");
        const char *data = blob ? str_at(blob, "data") : NULL;
        if (!data || !h->audio) {
            continue;
        }
        size_t n = strlen(data);
        uint8_t *pcm = malloc(n / 4 * 3 + 3);
        if (!pcm) {
            continue;
        }
        size_t bytes = gp_b64_decode(data, n, pcm);
        h->audio(ctx, (const int16_t *)pcm, bytes / 2);
        free(pcm);
    }
}

bool gp_parse(const char *json, size_t len, const gp_handler_t *h, void *ctx)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;
    }
    if (cJSON_GetObjectItemCaseSensitive(root, "setupComplete") && h->setup_complete) {
        h->setup_complete(ctx);
    }
    const cJSON *sc = cJSON_GetObjectItemCaseSensitive(root, "serverContent");
    if (sc) {
        const cJSON *t;
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(sc, "interrupted")) && h->interrupted) {
            h->interrupted(ctx);
        }
        if ((t = cJSON_GetObjectItemCaseSensitive(sc, "inputTranscription")) && h->in_text && str_at(t, "text")) {
            h->in_text(ctx, str_at(t, "text"));
        }
        const cJSON *turn = cJSON_GetObjectItemCaseSensitive(sc, "modelTurn");
        if (turn) {
            parse_parts(cJSON_GetObjectItemCaseSensitive(turn, "parts"), h, ctx);
        }
        if ((t = cJSON_GetObjectItemCaseSensitive(sc, "outputTranscription")) && h->out_text && str_at(t, "text")) {
            h->out_text(ctx, str_at(t, "text"));
        }
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(sc, "turnComplete")) && h->turn_complete) {
            h->turn_complete(ctx);
        }
    }
    const cJSON *tc = cJSON_GetObjectItemCaseSensitive(root, "toolCall");
    if (tc && h->tool_call) {
        const cJSON *call;
        cJSON_ArrayForEach(call, cJSON_GetObjectItemCaseSensitive(tc, "functionCalls")) {
            const char *name = str_at(call, "name");
            if (name) {
                h->tool_call(ctx, str_at(call, "id"), name, cJSON_GetObjectItemCaseSensitive(call, "args"));
            }
        }
    }
    if (cJSON_GetObjectItemCaseSensitive(root, "goAway") && h->go_away) {
        h->go_away(ctx);
    }
    cJSON_Delete(root);
    return true;
}
