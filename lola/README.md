# Lola — avatar 3D para la placa ESP32-S3-Touch-LCD-1.83

Proyecto aparte de la llama: todo lo de Lola vive en esta carpeta y no modifica
nada del resto del repositorio.

![Lola desde cuatro ángulos](docs/vistas_3d.png)

## Estado

- [x] Imagen base (`assets/ref/lola_base.png`), hecha a partir de sus fotos
- [x] Modelo 3D con textura (`assets/ref/lola.glb`, 30.000 triángulos)
- [ ] Poses: parada, caminando, sentada, comiendo, durmiendo
- [ ] Gestos: panza arriba, estirarse, patas en la pantalla
- [ ] Juego y firmware para la placa

El modelo tiene la cabeza girada hacia un costado, como en la imagen base; hay
que enderezarla antes de renderizar las poses.

Las fotos y videos originales no se guardan en el repositorio.
