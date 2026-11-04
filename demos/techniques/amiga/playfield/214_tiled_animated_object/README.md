# 214 - Objetos animados Tiled genéricos

> **Estado (2026-11-04):** prototipo funcional. La demo carga Beginning Fields, selecciona por metadatos los grupos fusionados que ocupan más de un tile y dibuja la fogata como objeto animado sobre el fondo horneado. No presupone un tamaño de 32×32 ni un nombre concreto: el HUD muestra `O` (número de objetos fusionados detectados), `X/Y`, `A` (frame del grupo) y la geometría del objeto. **Medición:** visita completa 32,36 fps; parada de fogata 49,97 fps en el HUD. El índice espacial incremental está implementado en `engine/include/eng/field/tile_visibility_index.hpp` y probado en HOST-517; su conexión al render de la demo queda como deuda explícita porque la primera integración directa añadía ~0,9 M ciclos/frame.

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
- **Fondo estático + objeto:** la base se cuece sin las celdas vivas; los frames del grupo fusionado se recomponen sobre el fondo de su celda y se copian como BOB opaco. Si el grupo es enmascarado, el contrato permite usar el camino masked/save-under.
- **HUD:** `O=1` indica un objeto fusionado; `A` avanza con el frame del arte. El visor de la demo no depende de que el objeto sea la fogata: otro mapa con una antorcha 32×16 o un cofre 48×32 entra por el mismo colector.
- **Índice incremental (base para la siguiente fase):** `TileVisibilityIndex` agrupa celdas por tile y solo refresca la ventana cuando la cámara cruza un tile; HOST-517 comprueba contra un barrido completo, wrap y movimientos sub-tile. La demo no lo conecta todavía al render para no degradar la cadencia; la integración y el presupuesto de franjas quedan en `VALIDATION.md`.

## Búsqueda previa

- `eng::playfield::TileAnimator`, `TileAnimationGroupView` y `TileAnimationCellView` (`engine/include/eng/field/tile_animation.hpp`): fuente de grupos/celdas y frames.
- `eng::playfield::XLimitedPlayfield` (`engine/include/eng/field/xlimited_playfield.hpp`): parche de celdas visibles y save-under; no se duplica su lógica de visibilidad.
- `eng::graphics::MapSprite` (`engine/include/eng/graphics/map_sprite.hpp`): posición mundo → ventana → anillo y dibujo del BOB; se reutiliza.
- `eng::playfield::TileVisibilityIndex` (`engine/include/eng/field/tile_visibility_index.hpp`): índice espacial reutilizable; se prueba con HOST-517.
- `eng::playfield::collect_animated_objects` (`engine/include/eng/field/animated_object.hpp`): colector genérico de grupos fusionados; se prueba con HOST-518.

## Deuda

- El índice incremental aún no conduce `m_anim_visible` del renderer. La integración directa se midió y se retiró de esta demo por coste; el siguiente paso es actualizar por franjas de tile y mantener `ring_y` de las celdas que siguen visibles.
- `collect_animated_objects` detecta objetos por tamaño de grupo. Para objetos no alineados a la rejilla o mayores que el máximo de fusión, el camino correcto es un actor/sprite, no este colector.
- La demo reutiliza el tour de 207 para tener una parada de fogata; el movimiento de cámara y el HUD son deliberadamente modestos.
