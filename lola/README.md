# Lola — avatar 3D para la placa ESP32-S3-Touch-LCD-1.83

Proyecto aparte de la llama: todo lo de Lola vive en esta carpeta y no modifica
nada del resto del repositorio.

![Lola desde cuatro ángulos](docs/vistas_3d.png)

![Poses](docs/poses.png)

La animación completa está en [`docs/lola.gif`](docs/lola.gif).

## Estado

- [x] Imagen base (`assets/ref/lola_base.png`), hecha a partir de sus fotos
- [x] Modelo 3D con textura (`assets/ref/lola.glb`, 30.000 triángulos)
- [x] Poses: parada, caminando, sentada, comiendo, durmiendo
- [x] Gestos: yoga (estirarse), pancita, patas en la pantalla
- [x] Vista interactiva (`web/`)
- [x] Lola real: vista interactiva hecha con videos (`real/`)
- [x] Lola en dibujo animado, calcada de esos videos (`dibujo/`) — descartada, se veía rara
- [x] Lola 3D nueva, hecha con cuadros de los videos (`assets/ref/lola2.glb`, página en `nueva/`)
- [ ] Juego y firmware para la placa

## Para retomar

1. Ajustar movimientos y manchas con más videos y fotos (el más útil: panza arriba).
   Diferencias conocidas: hocico corto y ancho, punta de la cola muy blanca, collar
   que de lejos se ve rosa.
2. Pasar los cuadros a 240x284 y medir cuántos entran en la memoria de la placa.
3. Juego: caricia -> pancita, despertar -> yoga, hambre o soledad -> patas en la
   pantalla, noche -> dormir. Probar primero en simulador.

## Herramientas

| Archivo | Qué hace |
|---|---|
| `tools/rig.py` | Esqueleto, piel y patas por cinemática inversa |
| `tools/poses.py` | Definición de cada pose y gesto |
| `tools/skin.py` | Almohadillas, pancita y ojos cerrados sobre la textura |
| `tools/luz.py` | Render con brillo en el pelo negro |
| `tools/mkpreview.py` | Genera `docs/poses.png` |
| `tools/mkweb.py` | Genera los cuadros de la vista interactiva (`web/`) y `docs/lola.gif` |
| `tools/video.py` | Recorta a Lola del fondo verde y retoca la panza |
| `tools/mkvideo.py` | Arma `real/` a partir de los videos (`python3 lola/tools/mkvideo.py CARPETA`); con `--dibujo`, `dibujo/` |
| `tools/dibujo.py`, `tools/ojos.py` | Estilo de dibujo animado y seguimiento de los ojos |

```bash
pip install numpy scipy pillow opencv-python-headless
python3 lola/tools/mkpreview.py
```

Usa el lector de GLB de `tools/` del proyecto original, sin modificarlo.
Las fotos y videos originales de Lola no se guardan en el repositorio.


Desde la Lola 3D nueva, `rig.py`, `poses.py`, `skin.py`, `luz.py`, `mkpreview.py` y `mkweb.py` trabajan con
`lola2.glb` y escriben `nueva/`. La primera versión (`lola.glb`, `web/`) queda guardada; para volver a
generarla hay que usar esas herramientas del commit 59272aa. `mkweb.py panza dormir` rehace sólo esas acciones.
