# Port de Muse Gadget a la Waveshare ESP32-S3-Touch-LCD-1.83

## Cómo está armado

El SDK de Meta (`facebookincubator/muse-gadget-sdk`) **no se copia** en este
repo. `setup.sh` lo clona en el commit de `UPSTREAM`, copia encima el árbol
`esp32/` de esta carpeta (la placa y el avatar) y aplica los parches de
`patches/`. La copia queda en `muse/muse-gadget-sdk/`, que git ignora.

Así el repo guarda solo lo nuestro y es fácil pasar a una versión nueva del
SDK: cambiás el commit en `UPSTREAM`, corrés `setup.sh --fresh` y, si el
parche ya no aplica, lo regenerás.

La placa se sumó siguiendo la receta del propio SDK
(`esp32/devices/AGENTS.md`, sección 6, "Boards with the full UI"):

- **Alias:** `lcd183`
- **Perfil:** `waveshare-s3-lcd183`
- **Kconfig:** `CONFIG_MUSE_BOARD_WAVESHARE_S3_LCD183`
- **ID:** `waveshare_s3_lcd183`

## Avatar: la llama

En lugar del personaje por defecto del SDK, el gadget muestra una llama
propia (`esp32/components/muse/avatar/`, carpeta que el SDK reserva para
avatares propios y que git ignora allá; acá sí se guarda).

![Looks de la llama](docs/img/looks.png)

- **Dibujo.** Ilustración generada con Higgsfield y reducida a un sprite de
  192×192 con 63 colores. El texto comprimido está en
  `tools/llama_sprite_192.txt`. `tools/gen_llama_sprite.py` lo convierte en
  `avatar/llama_sprite.inc`. La versión crema anterior quedó en
  `tools/llama_crema_192.txt`.
- **Animación, en `avatar/muse_pixel.c`.** No mueve el dibujo entero: cada
  parte (cabeza y cuello, orejas, cola, patas y cuerpo) se corre por separado
  con un desplazamiento suave, así el cuello se dobla en vez de cortarse.
  - **En reposo:** respira y cada tanto hace un gesto: mira alrededor, mueve
    la cola, sacude una oreja, da un saltito o se estira.
  - **Escuchando:** se inclina hacia adelante con las orejas paradas.
  - **Pensando:** mira para arriba y balancea la cabeza.
  - **Hablando:** asiente con la voz y abre la boca.
  - **Error:** niega con la cabeza.
  - **Apagada:** cabeza gacha, orejas caídas y respiración lenta.
  - **Al tocarla:** salta, aplastándose y estirándose.
  - Además parpadea y suelta partículas del color de cada estado.
- **Pelajes y accesorios, en `avatar/llama_looks.inc`:**
  - Pelajes: caramelo, nieve, chocolate, plata, rosa, menta y lavanda.
  - Accesorios: gorro de fiesta, corona, moño, flor, anteojos de sol y
    bufanda. Se pueden combinar.
  - Un look es un pelaje más sus accesorios.
  - **Tres toques seguidos sobre la llama** pasan al look siguiente, que
    queda guardado en NVS.
  - Para sumar un diseño: los accesorios son dibujos de pixel art escritos
    como texto (una letra por color) y los pelajes son un tono, una
    saturación y un brillo.
- **Estilos de dibujo.** `LLAMA_STYLE` vale 0 (nítido, el de siempre),
  1 (partículas) o 2 (bloques).
- **En el simulador** se pueden fijar las variables de entorno `LLAMA_LOOK`,
  `LLAMA_SKIN`, `LLAMA_ACC` (máscara de bits) y `LLAMA_STYLE`. Ejemplo:

  ```bash
  LLAMA_LOOK=5 MUSE_SIM_BOARD=lcd183 build/muse_simulator
  ```

- **Demo animada.** `tools/demo_simulador.py` graba una demo en MP4 y GIF
  con el simulador (`docs/img/llama_demo.gif`). Usa la línea de escenario
  `shot=ARCHIVO`, que agrega el parche `0002`.
- **Redibujo parcial.** El renderer implementa `muse_pixel_cell_rgb565`: le
  da a la interfaz una firma por celda para que redibuje justo lo que
  cambió. Sin eso quedaban restos en pantalla.

## Hardware y de dónde salió cada dato

Los pines salen del BSP oficial de Waveshare
(`waveshare/esp32_s3_touch_lcd_1_83` 2.0.0, en
`waveshareteam/Waveshare-ESP32-components`), de `pin_config.h` y del esquemático
del repo `waveshareteam/ESP32-S3-Touch-LCD-1.83`. Coinciden con los que usaba
el proyecto de la llama.

| Parte | Chip | Pines / dirección |
|---|---|---|
| Pantalla 240×284 | ST7789 por SPI2 | DC 4, CS 5, SCK 6, MOSI 7, RST 38, luz 40 (PWM) |
| Táctil | CST816S | I2C 0x15, RST 39, INT 13 |
| Bus I2C | — | SDA 15, SCL 14 |
| Parlante | ES8311 + amplificador | I2S MCLK 16, BCLK 9, WS 45, DOUT 8; amplificador en GPIO 46 |
| Micrófonos | ES7210 | I2S DIN 10 (MIC1 como voz, MIC2 como referencia) |
| Batería y botón PWR | AXP2101 | I2C 0x34 |
| Botón BOOT | — | GPIO 0 |

La placa también tiene una IMU QMI8658, un RTC PCF85063 y una ranura microSD.
Muse no los usa todavía.

## Controles

- **BOOT:** mantenelo apretado para hablar. También confirma el emparejamiento.
- **PWR:** botón auxiliar del menú. Para apagar la placa usá la opción de apagado (Power off) en Ajustes,
  y para prenderla de nuevo, PWR.
- **Pantalla táctil:** abre Ajustes y navega la interfaz.

## Estado: qué está verificado y qué no

Verificado:

- `setup.sh` clona el SDK, copia los archivos y aplica los parches sin errores.
- Las pruebas de host del SDK que tocan el registro de placas, la tabla de
  particiones, el flasheo y las herramientas (190 pruebas, todas pasan). La
  suite completa tarda más de 15 minutos y no se corrió entera.
- La interfaz se ve bien a 240×284 en el simulador del SDK. El parche 0001 agrega
  el perfil `lcd183` al simulador:

  ```bash
  cd muse-gadget-sdk/esp32/simulator && cmake -S . -B build -G Ninja && cmake --build build
  ```

  ```bash
  MUSE_SIM_BOARD=lcd183 build/muse_simulator
  ```

**Sin verificar.** No hubo ESP-IDF para compilar ni placa para probar:

1. **Compilación.** No se compiló: en el entorno donde se hizo el port no
   había ESP-IDF v6.0.3 y el registro de componentes de Espressif estaba
   bloqueado. Si falla, pasá el error y se corrige.
2. **Pantalla:**
   - El BSP de Waveshare no corre la imagen (gap 0, 0), y el port hace lo mismo.
   - Si ves una franja de basura arriba o abajo, probá
     `esp_lcd_panel_set_gap(s_panel, 0, 18)` en `display_start()`.
   - El reloj SPI está en 40 MHz. El BSP usa 24 MHz; si ves ruido en la
     imagen, bajalo en `LCD_PCLK_HZ`.
3. **Ubicación de los íconos de los botones** (`talk_hint` y `aux_hint`). La
   puse a ojo; ajustala para que coincida con BOOT y PWR.
4. **Micrófono.** Se toma el canal 0 del ES7210, igual que en la placa VN de
   1.83" del SDK, que usa los mismos chips. Si la voz se oye baja o con eco,
   probá `.mic_slot = 1`.
5. **Ahorro de energía.** Falta el bloque de suspensión liviana (light sleep)
   que tienen otras placas con AXP2101 (`sdkconfig.muse-waveshare-s3-18`). La
   pantalla se apaga, pero el chip no duerme.

## Próximos pasos posibles

- Gestos con la IMU (levantar para despertar). El SDK ya tiene
  `boards/qmi8658_motion.c`; solo hay que conectarlo.
- Medidor de batería en mV y "apagar al cargar" (`early_power`,
  `battery_shutdown_mv`).
- Agregar la placa a la tabla de `esp32/devices/README.md` y proponerla upstream
  con un pull request a Meta.
