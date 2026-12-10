# Port de Muse Gadget a la Waveshare ESP32-S3-Touch-LCD-1.83

## Cómo está armado

El SDK de Meta (`facebookincubator/muse-gadget-sdk`) **no se copia** en este
repo. `setup.sh` lo clona en el commit de `UPSTREAM`, copia encima el árbol
`esp32/` de esta carpeta (la placa y el avatar) y aplica los parches de
`patches/`. La copia queda en `muse/muse-gadget-sdk/`, que git ignora.

Además del SDK, este repo suma su propio componente,
`esp32/components/llama_gemini/`: la voz con Gemini Live en lugar de Muse (ver
[Voz: Gemini](#voz-gemini-en-lugar-de-muse)).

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

- **Dibujo y animación, en `avatar/muse_pixel.c`.** Pixel art dibujado por
  código en una grilla de 64×64, igual que el personaje del SDK: no hay
  imagen. La llama está hecha de partes (cuerpo, patas, cola, cuello,
  cabeza, orejas, hocico, copete, ojos y boca) y cada una se mueve, gira o
  cambia de forma por su cuenta. La lana se sombrea con luz de arriba y
  borde oscuro.
  - **En reposo:** respira, parpadea y cada tanto hace un gesto: mira a los
    costados, sacude una oreja, inclina la cabeza, mastica, guiña un ojo y
    mueve la cola, da un saltito o se estira y bosteza.
  - **Escuchando:** orejas paradas, ojos grandes, asiente con tu voz.
  - **Pensando:** mira para arriba y balancea la cabeza.
  - **Hablando:** abre la boca con la voz y mueve la cabeza con las sílabas.
  - **Error:** ojos en X, niega con la cabeza.
  - **Apagada:** se duerme, con la cabeza gacha, las orejas caídas y Zzz.
  - **Al tocarla:** salta con ojos felices o de corazón y suelta corazones.
  - Alrededor, partículas del color de cada estado.
- **Pelajes y accesorios, en `avatar/llama_looks.inc`:**
  - Pelajes: caramelo, nieve, chocolate, plata, rosa, menta y lavanda.
  - **59 accesorios**, casi todos hechos con Higgsfield: 33 para la cabeza
    (sombreros, gorros, coronas, cuernos y más), 19 para las orejas (flores,
    frutas, bichitos y adornos), 5 para el cuello, los anteojos y la bufanda.
    Se pueden combinar, pero de a uno por lugar: cabeza, oreja izquierda,
    oreja derecha, cuello y cara. Elegir otro sombrero saca el que estaba.
    Ver [`tools/accesorios/`](tools/accesorios/README.md) y el
    [catálogo](docs/img/accesorios.png).
  - Un look es un pelaje más sus accesorios. Hay 19 armados; la voz los
    recorre con "otro look".
  - El look se elige en la rueda de personalización o por voz, y queda
    guardado en NVS (`accs64`, una máscara de 64 bits; lee también la
    `accs` de 32 bits de versiones anteriores). Tocar la llama ya no lo
    cambia.
  - En la rueda, los accesorios van por lugar y por nivel, de a 11 por
    página; la última opción (la flecha, con "Cabeza 1/3", "Oreja izq"...)
    pasa a la siguiente.
  - Para sumar un diseño: los accesorios son dibujos de pixel art escritos
    como texto (una letra por color) y los pelajes son un color de lana.
- **Estilos de dibujo.** `LLAMA_STYLE` vale 2 (píxeles con borde, el de
  siempre), 0 (bloques lisos) o 1 (partículas que titilan).
- **En el simulador** se pueden fijar las variables de entorno `LLAMA_LOOK`,
  `LLAMA_SKIN`, `LLAMA_ACC` (máscara de bits, hasta 64; por ejemplo
  `LLAMA_ACC=0x200` para la galera) y `LLAMA_STYLE`. Ejemplo:

  ```bash
  LLAMA_LOOK=5 MUSE_SIM_BOARD=lcd183 build/muse_simulator
  ```

- **Demo animada.** `tools/demo_simulador.py` graba una demo en MP4 y GIF
  con el simulador (`docs/img/llama_demo.gif`). Usa la línea de escenario
  `shot=ARCHIVO`, que agrega el parche `0002`.
- **Redibujo parcial.** El renderer implementa `muse_pixel_cell_rgb565`: le
  da a la interfaz una firma por celda para que redibuje justo lo que
  cambió. Sin eso quedaban restos en pantalla.

## Actualizaciones por Wi-Fi

La llama se actualiza sola con el firmware que está en `firmware/` de este
repo, en la rama `claude/gallant-knuth-rpipev`
(`esp32/components/llama_gemini/llama_ota.c`):

- Con Wi-Fi, al minuto y medio de conectarse y después cada 6 horas
  (`CONFIG_LLAMA_OTA_HOURS`), mira qué versión tiene
  `firmware/llama-lcd183.bin` (`CONFIG_LLAMA_OTA_URL`). Lee solo la
  cabecera, no baja todo.
- Si es más nueva que la suya, espera a que esté quieta un minuto y medio,
  la baja al otro espacio de la flash (con «Actualizándome… N%» en pantalla)
  y se reinicia.
- El firmware nuevo arranca a prueba: si se cuelga antes de estar sano (30 s
  andando), el bootloader vuelve solo al anterior.
- Solo se instalan imágenes firmadas con la clave del SDK
  (`dev_signing_key.pem`).
- A mano: Ajustes > About > «Buscar actualizacion», o `>ota.check` por la
  consola. `>ota?` dice la versión y el estado.

**Publicar una versión nueva:** subir el número en `esp32/version.txt`,
compilar y copiar `build-muse-waveshare-s3-lcd183/muse-gadget.bin` a
`firmware/llama-lcd183.bin`. Al subirlo a la rama, las placas lo toman en la
próxima búsqueda. Para grabar por cable se usa la imagen completa
(`merge-bin`), no este archivo.

## Voz: Gemini en lugar de Muse

La app Muse no está en todos los países (en Argentina no aparece en el Play
Store), así que por defecto la llama conversa con **Gemini Live**, la API de
voz en tiempo real de Google, que tiene un nivel gratuito. Está en
`esp32/components/llama_gemini/` y se apaga con `CONFIG_LLAMA_GEMINI`
(menú "Llama: voz con Gemini" de `menuconfig`).

- **Cómo se usa:** mantenés apretado BOOT o la pantalla, hablás y soltás. La
  llama escucha (orejas paradas), piensa (muestra lo que entendió) y contesta
  con voz, con la boca al ritmo y subtítulos. Si apretás mientras habla, se
  calla y te escucha. Un toque corto la hace saltar, como siempre.
- **Puesta en marcha:**
  1. Una clave gratis de <https://aistudio.google.com/apikey>.
  2. Ajustes > Wi-Fi en la pantalla, o por la consola
     `>llama.wifi=RED,CLAVE`.
  3. La clave por la consola USB: `>gemini.key=TU_CLAVE`. Queda guardada en
     la placa (NVS). También se puede poner en `CONFIG_LLAMA_GEMINI_API_KEY`,
     pero entonces queda dentro del firmware.
  4. `>gemini?` dice si hay clave, si la sesión está abierta y el último
     error que mandó Google.
- **Qué puede hacer además de conversar** (funciones que Gemini llama solo):
  cambiar el look de la llama ("ponete la corona"), decir la batería, la
  fecha y la hora (por internet, zona `CONFIG_LLAMA_TZ`, Argentina por
  defecto) y cambiar el volumen.
- **Personalidad:** una llamita compañera de charla para un adulto, que habla
  de vos (rioplatense), con humor y de igual a igual; respuestas cortas para
  el parlante, salvo que la charla dé para más. Está en `INSTRUCTIONS`, en `llama_voice.c`.
- **Recordatorios y alarmas por voz** (`llama_recordatorios.c`): "avísame en
  10 minutos que saque la torta", "despiértame todos los días a las 7". Gemini
  usa `poner_recordatorio`, `ver_recordatorios` y `borrar_recordatorio`; se
  guardan en NVS (hasta 8). A la hora, la pantalla se prende, suena una
  campanita y la llama lo dice con su voz (sin Wi-Fi, solo campanita y texto).
  Necesitan la hora de internet. Consola: `>rec?` y `>rec.test=texto`.
- **Ánimo** (`llama_animo.c`): con 8 h sin comer tiene hambre (boca seria,
  mastica); con 18 h sin que nadie le hable ni la toque, o 24 h sin comer, se
  pone triste (orejas caídas, ojos a media asta y una lagrimita). Se le pasa
  dándole de comer por voz (`dar_de_comer`) o con mimos (tocarla, hablarle).
  Gemini lo sabe con `estado_animo` y lo cuenta con ternura, sin culpar a
  nadie. Consola: `>animo?` y `>animo=hambre|triste|feliz|auto` para probar.
- **Memoria** (`llama_memoria.c`): lo importante que le cuentan de la familia
  (nombres, edades, mascotas, gustos, la ciudad) lo guarda con
  `recordar_dato` (hasta 16 datos, en NVS) y va en las instrucciones de cada
  charla, así al otro día saluda por el nombre. `olvidar_dato` borra.
  Consola: `>mem?`, `>mem.borrar`.
- **Clima** (`llama_clima.c`): de Open-Meteo (gratis, sin clave). El consejo
  de ropa y paraguas lo calcula la placa con los números, no Gemini.
  Google Search adentro de Gemini Live necesita facturación en la clave; si
  la tiene, `>gemini.google=1` lo prende (si no, la sesión se corta con
  "quota exceeded").
- **Noticias** (`llama_noticias.c`, `noticias_rss.c`): "¿ganó Belgrano?",
  "¿qué pasa con el dólar?". La placa baja los titulares más recientes de
  Bing Noticias (RSS, uso personal; si falla, Google News) y Gemini los
  cuenta. Solo sabe lo que dicen título y resumen. Consola:
  `>noticias=tema`. Prueba en la PC: `tests/test_noticias.c`.
- **Temporizador** (`llama_temporizador.c`): "dos minutos para lavarme los
  dientes": cuenta regresiva abajo, frases de ánimo y saltitos; al terminar,
  campanita y festejo. Consola: `>timer=segundos,motivo`, `>timer?`.
- **Buenos días y buenas noches** (`llama_noche.c`): con `horario_de_dormir`
  a la hora de dormir dice buenas noches y apaga la pantalla (si la tocás,
  conversa igual). A la mañana saluda con el día, los
  recordatorios y el clima. Consola: `>noche?`, `>noche=21:00-07:30`,
  `>noche=no`, `>noche.test=dormir|despertar`.
- **Juegos y aprender**: adivinanzas, trivia, sonidos de animales, palabras
  encadenadas, inglés, cuentas. Al acertar, `dar_estrella` (estrellitas
  alrededor de la llama).
- **Mascota que crece** (`llama_mascota.c`): charlas (2), comida (5),
  estrellas (10) y temporizadores (5) suman puntos, con tope por día. De
  entrada hay 10 accesorios; cada nivel del 2 al 20 trae dos o tres más
  (y los pelajes dorado y galaxia en el 3 y el 5). Los que faltan se ven
  apagados con su nivel y no se dibujan aunque un look los pida. La tabla
  de niveles está en `tools/accesorios/gen_inc.py` (`NIVEL`). El nivel está arriba a la izquierda del menú de nubes. Consola:
  `>mascota?`, `>mascota.xp=N`.
- **Mensajes de la familia** (`llama_mensajes.c`): por ntfy.sh. Cada llama
  tiene un tema al azar; en Ajustes › Más › Acerca de está con un código QR.
  Lo que se publica ahí (con la app ntfy o desde el navegador; el título es
  quién lo manda) la llama lo dice en voz alta. De noche espera a la mañana.
  Consola: `>msg?`, `>msg.nuevo` (otro tema), `>msg.test=texto`.
- **Pantalla en español y con los colores de la llama** (parche `0008`):
  `CONFIG_MUSE_UI_LANG_ES` traduce estados, avisos, el menú y las páginas de
  Ajustes a español neutro; las fuentes `fonts/muse_font_es_*.c` (Montserrat
  con á é í ó ú ü ñ ¿ ¡, hechas con `lv_font_conv`) están en el overlay.
  `CONFIG_MUSE_UI_LLAMA_LOOK` cambia el violeta del SDK por la paleta de la
  llama: fondo cacao, tarjetas caramelo, texto crema y títulos rosa. El
  simulador web arranca igual (opción `MUSE_SIM_LANG_ES`).
- **Modelo y voz:** `CONFIG_LLAMA_GEMINI_MODEL`
  (`gemini-3.1-flash-live-preview`) y `CONFIG_LLAMA_GEMINI_VOICE` (`Aoede`, voz de chica).
- **Cómo funciona por dentro:**
  - El parche `0003` agrega `muse_app_set_voice()` al SDK, para que otra voz
    tome los eventos del botón en lugar de `muse_voice.c`. En `main.c`, con
    Gemini se arranca `llama_gemini_app_main()` en lugar de Home Link: no hay
    BLE ni cuenta de Meta. El modo seguro (SAFE) sigue usando Home Link para
    recuperarse.
  - `llama_gemini.c` maneja el Wi-Fi con la red que guarda Ajustes, la hora
    (SNTP) y la consola.
  - `llama_voice.c` abre un WebSocket a
    `generativelanguage.googleapis.com` cuando apretás y lo deja abierto 2
    minutos. Lo que decís mientras conecta se guarda y se manda apenas está
    lista. El botón marca el principio y el fin de lo que decís
    (`activityStart` y `activityEnd`), así una pausa no te corta.
  - Gemini contesta a 24 kHz y el parlante va a 16 kHz: se convierte con un
    filtro pasabajos.
  - `gemini_proto.c` arma y lee los mensajes, sin nada de la placa. Su
    prueba corre en la PC:

    ```bash
    cd esp32/components/llama_gemini/tests && cc -I.. -I<cJSON> test_gemini_proto.c ../gemini_proto.c <cJSON>/cJSON.c -lm -o t && ./t
    ```

- **Qué no hace:** no funciona sin internet. De la charla recuerda lo que
  guardó con `recordar_dato`; el resto, mientras la sesión está abierta.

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

- **BOOT:** mantenelo apretado para hablar. Con Muse, también confirma el emparejamiento.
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

- La voz de Gemini, en la PC: los mensajes que arma `gemini_proto.c` pasan su
  prueba y la validación con los tipos de la biblioteca oficial `google-genai`.
  `llama_voice.c` y `llama_gemini.c` compilan sin avisos contra los
  encabezados reales del SDK.
- La voz de Gemini contra el servicio real, desde la PC, con una clave del plan
  gratuito. Se mandaron los mensajes exactos que arma el firmware: el setup,
  el inicio y el fin del habla, y la pregunta grabada a 16 kHz. Gemini:
  - entendió «Hola llama, ¿qué hora es? Y ponete la corona»;
  - llamó a `fecha_y_hora` y a `cambiar_look` con el look 3, que es el
    correcto (nieve con corona);
  - contestó con voz en rioplatense.
  La respuesta se decodificó con `gp_parse` y `gp_resample_24_16` del firmware.

- El firmware compila con ESP-IDF v6.0.3 para `lcd183`, sin avisos: 2,3 MB, en
  una partición de 4 MB.
- `tools/llama_en_vivo.html`: abrila en Chrome para hablarle a la llama en vivo
  con el micrófono de la PC. Manda los mismos mensajes que el firmware: el
  setup, generado con `gp_setup_json`, sale de las `INSTRUCTIONS` de
  `llama_voice.c`. Si las cambiás, hay que regenerarlo. La clave se escribe en
  la página y queda en el navegador.

- `tools/llama_simulador.html`: la interfaz de la placa (240×284) en el
  navegador, con doble clic. Es el simulador del SDK compilado a WebAssembly
  (parche `0004`): el mouse es el dedo y los botones de al lado cambian el
  estado. Se regenera con `tools/simulador_web.sh`, con Emscripten activado.

- **Dos llamas para elegir** en la rueda (solapa «Llama»): la clásica, dibujada
  por partes, y la nueva, un dibujo de Higgsfield
  (`tools/arte/llama_nueva_fuente.png`) pasado a la grilla de 64×64 con
  `tools/gen_llama_nueva.py`. `tools/gen_llama_nueva_partes.py` la corta en
  piezas como las de la clásica (orejas, cabeza, cuerpo, cola y tres patas),
  cada una con relleno escondido bajo la vecina para que al moverse no se abra
  un hueco. Tiene ojos y boca propios (`avatar/llama_nueva_draw.inc`) y usa los
  mismos pelajes y accesorios.

**Sin verificar.** No hubo placa para probar:

1. **Arranque.** El firmware compila, pero nunca corrió. En QEMU se reinicia
   antes de cargar el programa, probablemente porque no emula la PSRAM octal
   de la placa.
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

## Para seguir en otra conversación

- **Rama:** `claude/gallant-knuth-rpipev`. Placa: Waveshare ESP32-S3-Touch-LCD-1.83.
- **Para quién es:** un adulto en Argentina; la llama habla de vos.
- **Publicar una versión:** subir `muse/esp32/version.txt`, copiar `esp32/` sobre
  `muse-gadget-sdk/esp32/` (`cp -R ../../esp32/. ./`), compilar con
  `ninja -C build-muse-waveshare-s3-lcd183` (ESP-IDF v6.0.3), copiar
  `muse-gadget.bin` a `muse/firmware/llama-lcd183.bin`, commit y push: la placa
  se actualiza sola (o Ajustes › Más › Acerca de › Buscar actualización).
- **Cambios al SDK:** van como parches en `muse/patches/` (el SDK no se sube).
- **La clave de Gemini** está solo en la placa (`>gemini.key=`); nunca en el repo.
- **Antes de publicar cambios de voz o de diseño:** mostrar pruebas o capturas
  del simulador (`muse/tools/llama_simulador.html`).

## Próximos pasos posibles

- Gestos con la IMU (levantar para despertar). El SDK ya tiene
  `boards/qmi8658_motion.c`; solo hay que conectarlo.
- Medidor de batería en mV y "apagar al cargar" (`early_power`,
  `battery_shutdown_mv`).
- Agregar la placa a la tabla de `esp32/devices/README.md` y proponerla upstream
  con un pull request a Meta.
