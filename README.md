# Muse Gadget en la Waveshare ESP32-S3-Touch-LCD-1.83

Este repositorio adapta el SDK abierto de Meta para gadgets Muse
([facebookincubator/muse-gadget-sdk](https://github.com/facebookincubator/muse-gadget-sdk),
licencia Apache-2.0) a la placa **Waveshare ESP32-S3-Touch-LCD-1.83** (SKU 32790).

Con el firmware de Muse la placa se empareja con la app Muse por BLE, se une al
Wi-Fi y muestra el avatar con interfaz táctil. Con el botón BOOT le hablás y la
respuesta sale por el parlante.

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
| `muse/esp32/components/muse/avatar/` | La llama: sprite, animación, pelajes y accesorios intercambiables (tres toques la cambian) |
| `muse/tools/` | Conversión del dibujo de Higgsfield al sprite y grabación de la demo en el simulador |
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

Después:

1. Sacá un token del SDK en <https://gadgets.muse.ai/settings/sdk-tokens>.
   Todo gadget lo necesita para emparejarse.
2. En la app Muse (iOS o Android), activá el modo desarrollador y andá a
   Ajustes > Dispositivos. La placa aparece como `MuseGadget-XXXXXX`.

Detalles, controles y lo que falta verificar: [`muse/README.md`](muse/README.md).
