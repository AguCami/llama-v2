# Muse Gadget en la Waveshare ESP32-S3-Touch-LCD-1.83

Este repositorio adapta el SDK abierto de Meta para gadgets Muse
([facebookincubator/muse-gadget-sdk](https://github.com/facebookincubator/muse-gadget-sdk),
licencia Apache-2.0) a la placa **Waveshare ESP32-S3-Touch-LCD-1.83** (SKU 32790).

La placa muestra el avatar con interfaz táctil. Mantenés apretado el botón BOOT
(o la pantalla), le hablás, y la respuesta sale por el parlante con subtítulos.

Por defecto **la voz es Gemini Live, con la API gratuita de Google**, en lugar de
Muse: no hace falta la app Muse (que no está en todos los países) ni una cuenta de
Meta. El Wi-Fi se elige en Ajustes de la pantalla. Con `CONFIG_LLAMA_GEMINI`
apagado vuelve a ser un gadget Muse común, que se empareja con la app por BLE.

![Pantallas de Muse a 240×284](muse/docs/img/pantallas.png)

Las capturas salen del simulador de interfaz del SDK al tamaño de esta pantalla
(`MUSE_SIM_BOARD=lcd183`), no de la placa real.

En vez del personaje de Meta, el avatar es una llama kawaii con pelajes y
accesorios intercambiables (detalles en [`muse/README.md`](muse/README.md#avatar-la-llama)):

![Looks de la llama](muse/docs/img/looks.png)

Así se ve andando en el simulador del SDK: arranque, cambio de looks con triple
toque, escuchar, pensar, hablar, un mimo y apagado.

![Demo de la llama en el simulador](muse/docs/img/llama_demo.gif)

El SDK original no trae esta placa. Lo que agrega este repo está en [`muse/`](muse/):

| Archivo | Qué es |
|---|---|
| `muse/esp32/components/muse/boards/board_waveshare_s3_lcd183.c` | Soporte de la placa: pantalla ST7789, táctil CST816S, audio ES8311 + ES7210, PMU AXP2101, botones BOOT y PWR |
| `muse/esp32/devices/sdkconfig.muse-waveshare-s3-lcd183` | Configuración de ESP-IDF para la placa (PSRAM octal, 16 MB de flash, USB) |
| `muse/patches/0001-registrar-waveshare-s3-lcd183.patch` | Registra la placa en el Kconfig, el CMake, los componentes y las herramientas del SDK |
| `muse/patches/0002-simulador-capturas-en-escenario.patch` | Agrega al simulador `shot=ARCHIVO`, para sacar capturas en medio de un escenario |
| `muse/patches/0003-voz-alternativa-gemini.patch` | Deja que otra voz reemplace a la de Muse (`muse_app_set_voice`) y arranca la de Gemini en lugar de Home Link |
| `muse/patches/0004-simulador-web.patch` | Deja compilar el simulador para el navegador (WebAssembly): `muse/tools/llama_simulador.html` |
| `muse/patches/0005-rueda-de-la-llama.patch` | Agrega a la cara el botón de la rueda de personalización (`muse_pixel_ui_build`, en `avatar/llama_wheel.inc`) |
| `muse/patches/0006-teclado-pantalla-chata.patch` | En pantallas chatas chicas (la de 1,83") el campo de texto quedaba fuera de la pantalla, arriba del teclado: ahora va arriba, con la flecha para volver, y la clave se ve mientras se escribe (Hide la tapa). En el simulador, redes de Wi-Fi de mentira para probar esas pantallas |
| `muse/patches/0007-ajustes-about-extra.patch` | Deja que la app sume cosas a Ajustes > About (`muse_settings_about_extra`): ahí va el botón para buscar actualizaciones |
| `muse/patches/0008-espanol-y-colores-de-la-llama.patch` | Pantalla en español neutro (`CONFIG_MUSE_UI_LANG_ES`, con fuentes que tienen ñ, ¿, ¡ y tildes) y los colores de la llama en ajustes, menús e íconos (`CONFIG_MUSE_UI_LLAMA_LOOK`) |
| `muse/patches/0009-menu-de-nubes.patch` | Con `CONFIG_MUSE_UI_LLAMA_LOOK`, Ajustes empieza con el menú de nubes de la llama (`muse/esp32/components/muse/llama_nubes.inc`); tocar a la llama muestra la lista completa |
| `muse/esp32/components/llama_gemini/` | La voz con Gemini Live: Wi-Fi propio, sesión por WebSocket, micrófono, parlante, subtítulos y funciones (look, batería, hora, volumen) |
| `muse/esp32/components/muse/avatar/` | La llama: pixel art dibujado por código y animado por partes, con pelajes y accesorios intercambiables (tres toques la cambian) |
| `muse/tools/` | Grabación de la demo en el simulador |
| `muse/UPSTREAM` | Commit del SDK de Meta sobre el que se aplica |
| `muse/setup.sh` | Clona el SDK en esa versión, copia los archivos y aplica el parche |

El proyecto anterior (la mascota llama) quedó intacto en [`legado-llama/`](legado-llama/).

## Uso rápido

Necesitás **ESP-IDF v6.0.3** instalado y activado (`. $IDF_PATH/export.sh`).
El SDK no acepta otras versiones.

```bash
muse/setup.sh
```

```bash
cd muse/muse-gadget-sdk/esp32 && tools/muse/board.sh build lcd183
```

```bash
tools/muse/board.sh flash lcd183
```

Después, con la voz de Gemini (la opción por defecto):

1. Sacá una clave gratis de la API de Gemini en <https://aistudio.google.com/apikey>.
2. En la placa, andá a Ajustes > Wi-Fi y elegí tu red.
3. Cargá la clave por la consola USB (por ejemplo con `idf.py monitor`),
   escribiendo esta línea y Enter:

   ```text
   >gemini.key=TU_CLAVE
   ```

   Queda guardada en la placa. `>gemini?` muestra el estado.
4. Mantené apretado BOOT o la pantalla, hablá, y soltá.

Con Muse en lugar de Gemini (`CONFIG_LLAMA_GEMINI` apagado en `menuconfig`):

1. Sacá un token del SDK en <https://gadgets.muse.ai/settings/sdk-tokens>.
   Todo gadget lo necesita para emparejarse.
2. En la app Muse (iOS o Android), activá el modo desarrollador y andá a
   Ajustes > Dispositivos. La placa aparece como `MuseGadget-XXXXXX`.

Detalles, controles y lo que falta verificar: [`muse/README.md`](muse/README.md).
