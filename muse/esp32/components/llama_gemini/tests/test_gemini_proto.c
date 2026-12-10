/*
 * Prueba en la PC de gemini_proto.c (sin la placa):
 *
 *   cc -I.. -I<cJSON> test_gemini_proto.c ../gemini_proto.c <cJSON>/cJSON.c -lm -o t && ./t
 *
 * Si se le pasa un archivo, escribe ahi el mensaje de inicio, para mirarlo.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gemini_proto.h"

static int fails;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #c);         \
            fails++;                                                     \
        }                                                                \
    } while (0)

/* ---- base64 ---------------------------------------------------------------- */

static void test_b64(void)
{
    char out[64];
    uint8_t back[64];
    CHECK(gp_b64_encode((const uint8_t *)"", 0, out) == 0);
    size_t n = gp_b64_encode((const uint8_t *)"Ma", 2, out);
    CHECK(n == 4 && !memcmp(out, "TWE=", 4));
    n = gp_b64_encode((const uint8_t *)"Man", 3, out);
    CHECK(n == 4 && !memcmp(out, "TWFu", 4));
    n = gp_b64_encode((const uint8_t *)"M", 1, out);
    CHECK(n == 4 && !memcmp(out, "TQ==", 4));
    for (int len = 0; len < 40; len++) {
        uint8_t in[40];
        for (int i = 0; i < len; i++) in[i] = (uint8_t)(i * 37 + len);
        n = gp_b64_encode(in, len, out);
        CHECK(n == (size_t)(len + 2) / 3 * 4);
        size_t m = gp_b64_decode(out, n, back);
        CHECK(m == (size_t)len && !memcmp(in, back, len));
    }
    CHECK(gp_b64_decode("TW\nFu", 5, back) == 3 && !memcmp(back, "Man", 3));
}

/* ---- mensajes de audio ------------------------------------------------------ */

static void test_audio_msg(void)
{
    int16_t pcm[4] = { 1, -1, 256, 0x7fff };
    char buf[256];
    CHECK(gp_audio_msg(buf, 10, pcm, 4) == 0);
    size_t n = gp_audio_msg(buf, sizeof buf, pcm, 4);
    CHECK(n > 0 && n == strlen(buf));
    cJSON *j = cJSON_Parse(buf);
    CHECK(j != NULL);
    cJSON *a = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "realtimeInput"), "audio");
    CHECK(!strcmp(cJSON_GetObjectItem(a, "mimeType")->valuestring, "audio/pcm;rate=16000"));
    const char *d = cJSON_GetObjectItem(a, "data")->valuestring;
    uint8_t back[8];
    CHECK(gp_b64_decode(d, strlen(d), back) == 8);
    CHECK(!memcmp(back, "\x01\x00\xff\xff\x00\x01\xff\x7f", 8));
    cJSON_Delete(j);
    cJSON *s = cJSON_Parse(GP_ACTIVITY_START), *e = cJSON_Parse(GP_ACTIVITY_END);
    CHECK(s && e);
    cJSON_Delete(s);
    cJSON_Delete(e);
}

/* ---- inicio ----------------------------------------------------------------- */

static void test_setup(const char *dump)
{
    gp_setup_t s = { "gemini-3.1-flash-live-preview", "Puck", "Sos una llama \"buena\".", "0: caramelo" };
    char *js = gp_setup_json(&s);
    CHECK(js != NULL);
    cJSON *j = cJSON_Parse(js);
    CHECK(j != NULL);
    cJSON *setup = cJSON_GetObjectItem(j, "setup");
    CHECK(!strcmp(cJSON_GetObjectItem(setup, "model")->valuestring, "models/gemini-3.1-flash-live-preview"));
    cJSON *gen = cJSON_GetObjectItem(setup, "generationConfig");
    CHECK(!strcmp(cJSON_GetArrayItem(cJSON_GetObjectItem(gen, "responseModalities"), 0)->valuestring, "AUDIO"));
    cJSON *pv = cJSON_GetObjectItem(
        cJSON_GetObjectItem(cJSON_GetObjectItem(gen, "speechConfig"), "voiceConfig"), "prebuiltVoiceConfig");
    CHECK(!strcmp(cJSON_GetObjectItem(pv, "voiceName")->valuestring, "Puck"));
    cJSON *aad = cJSON_GetObjectItem(cJSON_GetObjectItem(setup, "realtimeInputConfig"), "automaticActivityDetection");
    CHECK(cJSON_IsTrue(cJSON_GetObjectItem(aad, "disabled")));
    cJSON *decls = cJSON_GetObjectItem(cJSON_GetArrayItem(cJSON_GetObjectItem(setup, "tools"), 0), "functionDeclarations");
    CHECK(cJSON_GetArraySize(decls) == 20);
    CHECK(cJSON_GetArraySize(cJSON_GetObjectItem(setup, "tools")) == 1);   /* sin Google */
    CHECK(strstr(cJSON_GetObjectItem(cJSON_GetArrayItem(decls, 0), "description")->valuestring, "0: caramelo"));
    CHECK(cJSON_GetObjectItem(setup, "outputAudioTranscription") != NULL);
    s.google_search = true;
    char *js2 = gp_setup_json(&s);
    cJSON *j2 = cJSON_Parse(js2);
    cJSON *tools2 = cJSON_GetObjectItem(cJSON_GetObjectItem(j2, "setup"), "tools");
    CHECK(cJSON_GetArraySize(tools2) == 2);
    CHECK(cJSON_GetObjectItem(cJSON_GetArrayItem(tools2, 1), "googleSearch") != NULL);
    cJSON_Delete(j2);
    free(js2);
    if (dump) {
        FILE *f = fopen(dump, "w");
        fputs(js, f);
        fclose(f);
    }
    cJSON_Delete(j);
    free(js);

    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "porcentaje", 72);
    js = gp_tool_response("fc-1", "estado_bateria", r);
    j = cJSON_Parse(js);
    cJSON *fr = cJSON_GetArrayItem(cJSON_GetObjectItem(cJSON_GetObjectItem(j, "toolResponse"), "functionResponses"), 0);
    CHECK(!strcmp(cJSON_GetObjectItem(fr, "id")->valuestring, "fc-1"));
    CHECK(cJSON_GetObjectItem(cJSON_GetObjectItem(fr, "response"), "porcentaje")->valueint == 72);
    cJSON_Delete(j);
    free(js);
}

/* ---- respuestas ------------------------------------------------------------- */

static struct {
    int setup, turns, interrupted, away, frames, calls;
    int16_t first;
    char out[128], in[128], call[64], call_id[16];
    int look;
} got;

static void on_setup(void *c) { (void)c; got.setup++; }
static void on_audio(void *c, const int16_t *p, size_t n)
{
    (void)c;
    if (!got.frames && n) got.first = p[0];
    got.frames += (int)n;
}
static void on_out(void *c, const char *t) { (void)c; strncat(got.out, t, sizeof got.out - strlen(got.out) - 1); }
static void on_in(void *c, const char *t) { (void)c; strncat(got.in, t, sizeof got.in - strlen(got.in) - 1); }
static void on_turn(void *c) { (void)c; got.turns++; }
static void on_int(void *c) { (void)c; got.interrupted++; }
static void on_away(void *c) { (void)c; got.away++; }
static void on_call(void *c, const char *id, const char *name, const cJSON *args)
{
    (void)c;
    got.calls++;
    snprintf(got.call, sizeof got.call, "%s", name);
    snprintf(got.call_id, sizeof got.call_id, "%s", id ? id : "");
    const cJSON *l = cJSON_GetObjectItem(args, "look");
    got.look = cJSON_IsNumber(l) ? l->valueint : -99;
}

static void test_parse(void)
{
    gp_handler_t h = { on_setup, on_audio, on_out, on_in, on_turn, on_int, on_call, on_away };
    const char *m;
    CHECK(!gp_parse("no es json", 10, &h, NULL));
    m = "{\"setupComplete\":{}}";
    CHECK(gp_parse(m, strlen(m), &h, NULL) && got.setup == 1);
    /* 3 muestras: 0x0102, -2, 7 */
    m = "{\"serverContent\":{\"modelTurn\":{\"parts\":[{\"inlineData\":{\"mimeType\":\"audio/pcm;rate=24000\","
        "\"data\":\"AgH+/wcA\"}}]}}}";
    CHECK(gp_parse(m, strlen(m), &h, NULL) && got.frames == 3 && got.first == 0x0102);
    m = "{\"serverContent\":{\"outputTranscription\":{\"text\":\"Hola, \"}}}";
    gp_parse(m, strlen(m), &h, NULL);
    m = "{\"serverContent\":{\"outputTranscription\":{\"text\":\"che!\"},\"turnComplete\":true}}";
    gp_parse(m, strlen(m), &h, NULL);
    CHECK(!strcmp(got.out, "Hola, che!") && got.turns == 1);
    m = "{\"serverContent\":{\"inputTranscription\":{\"text\":\"que hora es\"}}}";
    gp_parse(m, strlen(m), &h, NULL);
    CHECK(!strcmp(got.in, "que hora es"));
    m = "{\"serverContent\":{\"interrupted\":true}}";
    gp_parse(m, strlen(m), &h, NULL);
    CHECK(got.interrupted == 1);
    m = "{\"toolCall\":{\"functionCalls\":[{\"id\":\"fc-9\",\"name\":\"cambiar_look\",\"args\":{\"look\":3}}]}}";
    gp_parse(m, strlen(m), &h, NULL);
    CHECK(got.calls == 1 && !strcmp(got.call, "cambiar_look") && !strcmp(got.call_id, "fc-9") && got.look == 3);
    m = "{\"goAway\":{\"timeLeft\":\"10s\"}}";
    gp_parse(m, strlen(m), &h, NULL);
    CHECK(got.away == 1);
    /* Un mensaje sin cero al final, cortado en len. */
    m = "{\"setupComplete\":{}}basura";
    CHECK(gp_parse(m, 20, &h, NULL) && got.setup == 2);
}

/* ---- remuestreo ------------------------------------------------------------- */

static double tone_level(const int16_t *x, size_t n, double f, double fs)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < n; i++) {
        re += x[i] * cos(2 * M_PI * f * i / fs);
        im += x[i] * sin(2 * M_PI * f * i / fs);
    }
    return 2 * sqrt(re * re + im * im) / n;
}

static void test_resample(void)
{
    enum { N = 24000 };
    static int16_t in[N], out[N];
    for (int i = 0; i < N; i++) in[i] = (int16_t)(10000 * sin(2 * M_PI * 1000 * i / 24000.0));
    /* De a pedazos desparejos, como llegan de la red. */
    gp_resampler_t r = { 0 };
    size_t o = 0;
    for (int i = 0; i < N;) {
        int n = 1 + (i * 7) % 701;
        if (i + n > N) n = N - i;
        o += gp_resample_24_16(&r, in + i, n, out + o);
        i += n;
    }
    CHECK(o == 16000);
    double a1k = tone_level(out + 100, 15800, 1000, 16000);
    CHECK(a1k > 9000 && a1k < 10100);   /* 1 kHz pasa casi entero */
    for (int i = 0; i < N; i++) in[i] = (int16_t)(10000 * sin(2 * M_PI * 10000 * i / 24000.0));
    gp_resampler_t r2 = { 0 };
    o = gp_resample_24_16(&r2, in, N, out);
    double alias = tone_level(out + 100, 15800, 6000, 16000);   /* 10 kHz se doblaria a 6 kHz */
    CHECK(alias < 1500);
    printf("remuestreo: 1 kHz queda en %.0f de 10000; 10 kHz se cuela como %.0f\n", a1k, alias);
}

int main(int argc, char **argv)
{
    test_b64();
    test_audio_msg();
    test_setup(argc > 1 ? argv[1] : NULL);
    test_parse();
    test_resample();
    printf(fails ? "%d fallas\n" : "todo bien\n", fails);
    return fails != 0;
}
