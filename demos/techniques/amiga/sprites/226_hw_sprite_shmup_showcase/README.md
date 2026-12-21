# Demo 226: shooter G2.1 sobre sprites hardware y nebulosa OCS

Escena de shooter automática para A500/OCS que usa **8 canales de sprite hardware**: nave jugadora y dos enemigos como pares *attached* de 4 planos (15 colores) y dos proyectiles como sprites simples de 2 planos. El fondo es un bitmap de 2 planos generado una sola vez en Chip con campo de estrellas, nebulosa con dithering Bayer 4x4 y paleta ciclada por Copper; no hay trabajos de Blitter por frame.

La clave de rendimiento es usar el camino público de composición estable de `SpriteDirector`: se hace un `emit` inicial en `init`, y en cada frame se mueven los actores y se llama `refresh_positions()` antes de `present()`. Así se actualizan posiciones y placements sin recomponer canales, paletas ni el reporte completo. La demo también sirve de banco de medida: el `emit` completo cada frame daba 32-34 fps; con `refresh_positions()` sostiene 49,9 fps PAL.

## Ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release
bash tools/run/run-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release --keep-running
node tools/debug/measure-fps.mjs 226_hw_sprite_shmup_showcase A500_release --json
# Validación visual recurrente: secuencia + VLM local
bash tools/run/run-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release --settle-ms 1500 --sequence-frames 4 --sequence-interval-ms 500
node tools/analyze/vision-final.mjs 226_hw_sprite_shmup_showcase out/run/226_hw_sprite_shmup_showcase/A500_release/sequence --demo-dir demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --frames 4
```

Revisar también una captura ampliada (2x) además del VLM: el modelo de visión pasó por alto un empaquetado erróneo de planos *attached* que sí se veía al ampliar la imagen. El arte de la demo se escribe con `eng::graphics::HwSpriteWriter<4>` / `HwSpriteWriter<2>`: el escritor empaqueta el layout y `visual()` devuelve el `Visual` ya etiquetado (`PlanarContiguous` para attached, `InterleavedDma` para sprites simples). `visual_is_attached_pair()` y `cook_attached_pair()` rechazan un `Visual` de 4 planos sin `PlanarContiguous`; un layout mal declarado ya no se cocina como basura.

## Arquitectura

- `SpriteDirector<8, 8, 4, 4, 64, 8>` con 5 entidades (jugador, 2 enemigos, 2 proyectiles) y 8 placements.
- Sprites *attached* de 4 planos para jugador y enemigos; sprites simples de 2 planos para proyectiles.
- Fondo de 320x256 en 2 planos: nebulosa azul/púrpura con dithering ordenado, 140 estrellas y paleta de fondo animada; los colores 17..31 de los sprites son una rampa brillante estática para mantener el contraste.
- Ningún BOB, compuesto ni trabajo de Blitter: solo DMA de sprites, 2 planos de playfield y Copper.
- HUD de depuración de host (`eng::debug::HostHud` en `app.debug()`): nombre de demo, versión, frame renderizado, fps y `HWSPR 8CH`. No consume planos ni DMA.
- `SpriteDirector::refresh_positions()` mantiene los placements ordenados por `vstart` al cruzar actores en Y, requisito para que `present()` emita WAITs de Copper crecientes (regresión cubierta en `HOST-485`).

## Rendimiento medido

```text
226_hw_sprite_shmup_showcase/A500_release | emulado=49.92 fps | host=49.87 fps | 142102 ciclos/frame (1.002 campos/frame)
```

## Nota de validación

La versión inicial con `emit()` completo por frame medía 32,96 fps (215239 ciclos/frame) con 7 entidades; reducir planos no cambiaba el cuello de botella. Cambiar a `refresh_positions()` con escena estable lo llevó a 49,92 fps sin tocar el motor. Ver `VALIDATION.md`.
