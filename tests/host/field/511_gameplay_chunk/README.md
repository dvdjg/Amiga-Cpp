# HOST-511: chunk `EGMP` de gameplay

Valida `eng::map::MapGameplayView`, el chunk big-endian que un `MapBundle` v3 lleva al final: objetos lógicos tipados, máscara de colisión por celda, shapes rectangulares, el chunk opcional `EOBJ` de arte/animación de objetos y el chunk `EPOL` de polígonos.

## Qué comprueba

1. Cabecera, offsets y rechazo de un chunk truncado.
2. Lectura por valor de un `MapLogicObjectView` (id, tipo, rectángulo).
3. `TileCollisionView` con celdas y wrap declarados en el chunk.
4. Shapes rectangulares y `shape_solid_at` en coordenadas de mundo.
5. El formato no depende de la endianness del host: los campos se leen BE.
6. `EOBJ`: objetos de arte, imágenes, animaciones y offsets de pares.
7. `EGMP` v2: geometría de sombra y `page_tiles`.
8. `EGMP` v3 + `EPOL`: polígono triangulado y vértices BE.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/field/511_gameplay_chunk
```

Salida esperada: `HOST-511 OK: chunk EGMP con objetos, colisión, shapes, EOBJ y sombra.`
