# 214 - Objetos animados Tiled genéricos

> **Estado (2026-11-05):** funcional. La demo carga Beginning Fields, selecciona por metadatos los grupos fusionados que ocupan más de un tile y dibuja la fogata como objeto animado sobre el fondo horneado. No presupone un tamaño de 32×32 ni un nombre concreto: el HUD muestra `V` (celdas visibles), `Q` (consultas del índice), `R` (celdas añadidas), `O` (objetos fusionados), `X/Y`, `A` (frame del grupo) y la geometría. **Medición:** visita completa **29,96 fps** (ventanas útiles 33-44); parada de fogata **49,87 fps** estables. `XLimitedPlayfield` usa el índice espacial incremental para construir `m_anim_visible`; HOST-517 y HOST-518 cubren el algoritmo.

Demo de la capa de **objetos animados sobre un fondo estático** dentro del pipeline Tiled. El cook-plan decide qué capas se cuecen; los grupos fusionados se descubren por sus dimensiones (`pixel_width`/`pixel_height` mayores que el tile) y se describen con `AnimatedObjectView` (grupo, primera celda, caja y modo opaco/enmascarado). La demo consume ese contrato; no busca la fogata por nombre.

## Compilar y ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/214_tiled_animated_object --debug
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/214_tiled_animated_object --config A500_debug
```

Para ver la fogata centrada:

```bash
EXTRA_DEFINES="-DDEMO_TOUR_STOP=2" \
  bash tools/build/build-demo.sh demos/techniques/amiga/playfield/214_tiled_animated_object --debug
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/214_tiled_animated_object \
  --config A500_demo_tour_stop2_debug
```

## Qué demuestra

- **Selección declarativa:** `collect_animated_objects` recorre los grupos del animador y devuelve los que superan un tile, con su caja, frame count y modo (`OpaqueBob`/`MaskedBob`). Cualquier animación fusionada del mapa entra por el mismo camino; no hay una rama `if (fire)`.
- **Fondo estático + objeto:** la base se cuece sin las celdas vivas; los frames del grupo fusionado se recomponen sobre el fondo de su celda y se copian como BOB opaco. Un grupo enmascarado puede usar el mismo contrato con cookie-cut/save-under.
- **Visibilidad incremental:** `XLimitedPlayfield::rebuild_anim_visible_indexed` alimenta `m_anim_visible` desde `TileVisibilityIndex`. El índice agrupa celdas por tile, actualiza la ventana solo al cruzar un tile y refresca `ring_y` dentro del tile sin reconstruir el mapa. `V/Q/R` permiten comprobarlo en el HUD.
- **Índice probado:** HOST-517 compara el índice contra un barrido completo con 2.048 celdas, wrap y movimientos sub-tile. HOST-518 cubre objetos fusionados de 32×32, 48×16 y 16×32, opacos y enmascarados.

## Búsqueda previa

- `eng::playfield::TileAnimator`, `TileAnimationGroupView` y `TileAnimationCellView` (`engine/include/eng/field/tile_animation.hpp`): fuente de grupos/celdas y frames.
- `eng::playfield::XLimitedPlayfield` (`engine/include/eng/field/xlimited_playfield.hpp`): parche de celdas visibles y save-under; consume el índice y conserva el camino completo como fallback.
- `eng::graphics::MapSprite` (`engine/include/eng/graphics/map_sprite.hpp`): posición mundo → ventana → anillo y dibujo del BOB; se reutiliza.
- `eng::playfield::TileVisibilityIndex` (`engine/include/eng/field/tile_visibility_index.hpp`): índice espacial reutilizable; probado con HOST-517.
- `eng::playfield::collect_animated_objects` (`engine/include/eng/field/animated_object.hpp`): colector genérico de grupos fusionados; probado con HOST-518.

## Deuda

- Añadir una segunda animación fusionada de tamaño distinto al mapa de prueba para validar la genericidad visual, no solo HOST-518.
- Repetir la validación canónica de visión con la cámara centrada en el objeto.
- El índice cae al barrido completo si el mapa visible supera `MaxVisibleTiles` o el animador no está configurado; el fallback está cubierto por el mismo contrato.
