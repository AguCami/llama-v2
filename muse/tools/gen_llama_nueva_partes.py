#!/usr/bin/env python3
"""Corta la llama nueva (avatar/llama_nueva.inc) en piezas que se mueven solas,
como la clasica: orejas, cabeza, cuerpo, cola y tres patas.

Cada pieza lleva relleno escondido debajo de la vecina (el cuerpo sigue hacia
arriba bajo la cabeza, las patas bajo el cuerpo, las orejas y la cola bajo lo
que las tapa), asi al moverse no se abre un hueco negro en la union.

Escribe avatar/llama_nueva_partes.inc. Correr despues de gen_llama_nueva.py:
    python3 muse/tools/gen_llama_nueva_partes.py
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
AV = os.path.join(HERE, "..", "esp32", "components", "muse", "avatar")
G = 64


def load():
    s = open(os.path.join(AV, "llama_nueva.inc")).read()
    rows = re.findall(r'"([^"]{64})"', s.split("NUEVA_ROWS")[1])
    assert len(rows) == G
    return [list(r) for r in rows]


def part_of(x, y, c):
    """A que pieza va la celda (x, y) del dibujo."""
    if c == ".":
        return None
    if y >= 57:
        return "pata_i" if x <= 31 else ("pata_m" if x <= 38 else "pata_d")
    if y >= 41:
        # La cola: lo que asoma a la derecha del cuerpo.
        right = {41: 44, 42: 43, 43: 42, 44: 43, 45: 44, 46: 44, 47: 44, 48: 45, 49: 45}
        if y in right and x >= right[y]:
            return "cola"
        return "cuerpo"
    # Orejas: arriba a los costados, hasta donde empieza el pelo de la cabeza.
    if y <= 18 and x <= 23:
        return "oreja_i"
    if y <= 21 and x <= 20:
        return "oreja_i"
    if y <= 18 and x >= 41:
        return "oreja_d"
    if y <= 21 and x >= 43:
        return "oreja_d"
    return "cabeza"


def main():
    rows = load()
    parts = {}
    for y in range(G):
        for x in range(G):
            p = part_of(x, y, rows[y][x])
            if p:
                parts.setdefault(p, {})[(x, y)] = rows[y][x]

    # Rellenos escondidos ("_" = solo donde quedo un hueco al dibujar).
    hidden = {k: {} for k in parts}
    body = parts["cuerpo"]
    # El cuerpo sigue 5 filas hacia arriba, bajo la cabeza, con su pelo.
    for y in range(36, 41):
        for x in range(23, 41):
            hidden["cuerpo"][(x, y)] = "i"
    # Las patas siguen 4 filas hacia arriba, bajo la panza.
    for name in ("pata_i", "pata_m", "pata_d"):
        cells = parts[name]
        top = min(y for _, y in cells)
        xs = sorted(x for x, y in cells if y == top)
        for x in range(xs[0], xs[-1] + 1):
            for y in range(top - 4, top):
                hidden[name][(x, y)] = "f"
    # La cola, 2 columnas hacia adentro del cuerpo.
    for (x, y), c in list(parts["cola"].items()):
        for dx in (1, 2):
            if (x - dx, y) not in parts["cola"]:
                hidden["cola"][(x - dx, y)] = "j"
    # Las orejas, 3 filas hacia abajo, bajo la cabeza.
    for name in ("oreja_i", "oreja_d"):
        cells = parts[name]
        bottom = max(y for _, y in cells)
        # Solo donde abajo hay cabeza: quieta, el relleno queda tapado.
        for x in [x for x, y in cells if y == bottom]:
            for dy in (1, 2, 3):
                if part_of(x, bottom + dy, rows[bottom + dy][x]) == "cabeza":
                    hidden[name][(x, bottom + dy)] = "l"
    # La cabeza, 3 filas hacia abajo, sobre el cuello.
    for x in range(20, 44):
        for dy in (0, 1, 2):
            hidden["cabeza"][(x, 41 + dy)] = rows[41 + dy][x] if rows[41 + dy][x] != "." else "."

    out = ["/* Las piezas de la llama nueva: generado por muse/tools/gen_llama_nueva_partes.py, no editar a mano.",
           " * Mayusculas: relleno escondido, solo se pinta donde quedo un hueco. */", ""]
    order = ["cola", "pata_i", "pata_m", "pata_d", "cuerpo", "oreja_i", "oreja_d", "cabeza"]
    meta = []
    for name in order:
        cells = dict(parts[name])
        for k, v in hidden[name].items():
            if k not in cells and v != ".":
                cells[k] = v.upper()
        xs = [x for x, _ in cells]
        ys = [y for _, y in cells]
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        w, h = x1 - x0 + 1, y1 - y0 + 1
        ident = "NP_" + name.upper()
        out.append(f"static const char {ident}[{h}][{w + 1}] = {{")
        for y in range(y0, y1 + 1):
            out.append('    "' + "".join(cells.get((x, y), ".") for x in range(x0, x1 + 1)) + '",')
        out.append("};")
        meta.append(f"    {{ {x0}, {y0}, {w}, {h}, {w + 1}, &{ident}[0][0] }},   /* {name} */")
    out.append("")
    out.append("enum { " + ", ".join("NPK_" + n.upper() for n in order) + ", NPK_COUNT };")
    out.append("static const struct { int8_t x, y, w, h, stride; const char *rows; } NP_PARTS[NPK_COUNT] = {")
    out += meta
    out.append("};")
    open(os.path.join(AV, "llama_nueva_partes.inc"), "w").write("\n".join(out) + "\n")

    # Vista para revisar: cada pieza con su letra.
    if "-v" in sys.argv:
        tag = {n: str(i) for i, n in enumerate(order)}
        for y in range(8, 63):
            line = ""
            for x in range(G):
                p = part_of(x, y, rows[y][x])
                line += tag[p] if p else "."
            print(f"{y:2d} {line}")


if __name__ == "__main__":
    main()
