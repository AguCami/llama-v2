# La voz de la llama con Gemini Live (Google), en lugar de Muse.
# Sin CONFIG_LLAMA_GEMINI no compila nada.
set(srcs)
if(CONFIG_LLAMA_GEMINI)
    list(APPEND srcs "llama_gemini.c" "llama_voice.c" "gemini_proto.c" "llama_ota.c"
         "llama_recordatorios.c" "llama_animo.c" "llama_memoria.c" "llama_clima.c"
         "llama_temporizador.c" "llama_noche.c" "llama_mascota.c" "llama_mensajes.c"
         "llama_noticias.c" "noticias_rss.c")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    PRIV_REQUIRES muse muse_restart muse_gadget_ble esp_wifi esp_netif esp_event esp_timer nvs_flash lwip mbedtls esp_https_ota esp_http_client app_update
)
