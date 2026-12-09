/*
 * La voz de la llama con Gemini Live (CONFIG_LLAMA_GEMINI): arranca el gadget
 * sin Home Link ni la app Muse. Lo llama app_main en lugar de
 * muse_glue_start() y app_run().
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void llama_gemini_app_main(void);

#ifdef __cplusplus
}
#endif
