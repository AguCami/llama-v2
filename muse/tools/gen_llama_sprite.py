#!/usr/bin/env python3
"""Genera components/muse/avatar/llama_sprite.inc a partir de llama_sprite_192.txt.

llama_sprite_192.txt tiene tres lineas, tal como las escribe la conversion
hecha sobre la ilustracion de Higgsfield:
  PAL [r, g, b, ...]   63 colores; el indice 0 del sprite es transparente
  OX .. TW .. OY ..    donde quedo la llama dentro del cuadro de 192x192
  B64 ...              los 192x192 indices, comprimidos con zlib, en base64
"""
import base64, os, sys, zlib

here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, "llama_sprite_192.txt")
dst = os.path.join(here, "..", "esp32", "components", "muse", "avatar", "llama_sprite.inc")
lines = open(src).read().splitlines()
pal = [int(v) for v in lines[0][4:].strip(" []").split(",")]
px = zlib.decompress(base64.b64decode(lines[2].split()[1]))
S = 192
assert len(px) == S * S and len(pal) % 3 == 0

with open(dst, "w") as f:
    f.write("/* Generado por muse/tools/gen_llama_sprite.py: no editar a mano. */\n")
    f.write("#define LLAMA_S %d\n#define LLAMA_NPAL %d\n" % (S, len(pal) // 3 + 1))
    f.write("static const uint32_t LLAMA_PAL[LLAMA_NPAL] = {\n    0x000000,")
    for i in range(0, len(pal), 3):
        f.write(" 0x%02x%02x%02x," % tuple(pal[i:i + 3]))
    f.write("\n};\nstatic const uint8_t LLAMA_PX[LLAMA_S * LLAMA_S] = {\n")
    for y in range(S):
        f.write("    " + ",".join(str(v) for v in px[y * S:(y + 1) * S]) + ",\n")
    f.write("};\n")
print("escrito", os.path.normpath(dst))
