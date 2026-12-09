#!/usr/bin/env bash
# Compila el simulador de la interfaz para el navegador y arma una sola página,
# muse/tools/llama_simulador.html, que se abre con doble clic.
#
# Necesita Emscripten activado (. emsdk/emsdk_env.sh) y el SDK preparado con
# muse/setup.sh. Sin red hacia GitHub se le pueden dar las fuentes locales:
#   EMCC_LOCAL_PORTS="sdl2=/ruta/a/SDL-2.32.10"   (el SDL de Emscripten)
#   LVGL_SRC=/ruta/a/lvgl-9.5.0
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
sim="$here/../muse-gadget-sdk/esp32/simulator"
cd "$here/.." && cp -R esp32/. muse-gadget-sdk/esp32/
extra=()
[[ -n "${LVGL_SRC:-}" ]] && extra+=("-DFETCHCONTENT_SOURCE_DIR_LVGL=$LVGL_SRC")
emcmake cmake -S "$sim" -B "$sim/build-web" -G Ninja -DCMAKE_BUILD_TYPE=Release "${extra[@]}" >/dev/null
cmake --build "$sim/build-web" --target muse_simulator
cat "$here/web/simulador_head.html" "$sim/build-web/muse_simulator.js" "$here/web/simulador_tail.html" \
    > "$here/llama_simulador.html"
echo "Listo: $here/llama_simulador.html"
