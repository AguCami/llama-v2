#!/usr/bin/env bash
# Arma el firmware Muse Gadget para la Waveshare ESP32-S3-Touch-LCD-1.83.
#
# Clona el SDK de Meta (facebookincubator/muse-gadget-sdk) en la versión
# fijada en UPSTREAM, le copia los archivos propios de esta placa y aplica el
# parche que la registra. El resultado queda en ./muse-gadget-sdk (ignorado
# por git): ahí se compila y se flashea.
#
#   muse/setup.sh            # clona (o reutiliza) y aplica
#   muse/setup.sh --fresh    # borra la copia anterior y empieza de cero
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
sdk="$here/muse-gadget-sdk"
url="https://github.com/facebookincubator/muse-gadget-sdk.git"
rev=$(grep -v '^#' "$here/UPSTREAM" | head -n1 | tr -d '[:space:]')

if [[ "${1:-}" == "--fresh" ]]; then
    rm -rf "$sdk"
fi

if [[ ! -d "$sdk/.git" ]]; then
    git clone "$url" "$sdk"
fi

cd "$sdk"
git fetch --quiet origin "$rev" 2>/dev/null || true
# Vuelve a la versión fijada sin tocar nada si ya estaba aplicado.
if ! git diff --quiet || [[ -n "$(git status --porcelain)" ]]; then
    echo "Hay cambios en $sdk. Usá --fresh para empezar de cero." >&2
    exit 1
fi
git checkout --quiet "$rev"

cp -R "$here/esp32/." "$sdk/esp32/"
for p in "$here"/patches/*.patch; do
    git apply "$p"
done

echo
echo "Listo. Para compilar (ESP-IDF v6.0.3 activado):"
echo "  cd $sdk/esp32 && tools/muse/board.sh build lcd183"
echo "Para flashear:"
echo "  tools/muse/board.sh flash lcd183"
