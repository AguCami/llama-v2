# Accesorios de la llama, hechos con Higgsfield

De los 59 accesorios de `esp32/components/muse/avatar/llama_looks.inc`, 55
salen de imágenes de pixel art generadas con Higgsfield (modelo
`gpt_image_2_6`), una por accesorio, sobre fondo magenta. Los otros cuatro son
los anteojos, la estrella y la aureola, dibujados a mano, y la bufanda, que la
dibuja el programa. Estos scripts las pasan a la grilla de la
llama: una letra por color, `.` transparente.

![Los accesorios](../../docs/img/accesorios.png)

## Archivos

- `spec.py`: la lista. Nombre, identificador (`ACC_...`), lugar, tamaño en
  celdas y la descripción que se le pasó a Higgsfield.
- `ref/NN.png`: la imagen de cada accesorio, achicada a 256 px.
- `conv.py`: recorta el fondo y los adornos sueltos y saca el contorno de la
  imagen. Después la reduce al tamaño del accesorio, con una celda por color.
- `build.py`: arma una paleta común y le pone el contorno de siempre (`k`).
  Escribe `out.json` y `preview.png`.
- `manual.json`: dibujos que se dejan a mano. Son los anteojos, la estrella y
  la aureola de antes, porque a ese tamaño la versión generada no los mejoraba.
- `gen_inc.py`: escribe la paleta y la tabla `LLAMA_ACCS` en `llama_looks.inc`.
  No toca los pelajes, los premios ni los looks.
- `catalogo.py`: dibuja `docs/img/accesorios.png` a partir de `llama_looks.inc`.

## Rehacerlos

```bash
cd muse/tools/accesorios
python3 conv.py && python3 build.py && python3 gen_inc.py ../../esp32/components/muse/avatar/llama_looks.inc
python3 catalogo.py
```

Hace falta Python con Pillow, NumPy y SciPy.

## Lugares

| Lugar | Dónde va |
| --- | --- |
| `CIMA` | Sobre la cabeza, centrado y apoyado arriba del copete |
| `OREJA_I`, `OREJA_D` | En la oreja izquierda o derecha |
| `CUELLO` | En el cuello, debajo de la cabeza (frame `FRAME_CUELLO`) |
| `CARA` | Sobre los ojos: los anteojos. La llama nueva usa `LLAMA_ANTEOJOS_N` |
| `ESTRELLA`, `AUREOLA` | Los lugares de esos dos premios |

Cada lugar tiene su posición en la llama clásica (`x`, `y`) y en la nueva
(`nx`, `ny`). La bufanda no tiene dibujo: el programa la dibuja alrededor del
cuello.

## Para sumar uno

1. Agregá una línea a `spec.py`. Pueden ser hasta 64 accesorios, porque cada
   uno es un bit de la máscara de 64 bits que se guarda en NVS. No cambies el
   orden: la posición de cada uno en la lista es su bit.
2. Generá la imagen en Higgsfield con `PROMPT` de `spec.py`, completado con
   la descripción. Guardala en `ref/NN.png`.
3. Corré los pasos de arriba y mirá `preview.png` y el catálogo.
