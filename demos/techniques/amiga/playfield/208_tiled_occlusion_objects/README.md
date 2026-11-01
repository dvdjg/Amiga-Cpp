# 208 - Objetos Tiled con profundidad y occluders

> **Cierre 2026-10-31:** **49,87 fps**, 142.243 ciclos/frame, 1,003 campos. Los props estáticos se pintan una vez, la cámara fija no recompone la Copperlist por frame, el HUD se actualiza a ~3 Hz y el bucle usa el VBlank por IRQ. Solo se reestampan los props que quedan delante del actor y lo intersectan. Las sombras se omiten del bake y se materializan una vez como **half-bright EHB** (OR de la máscara keep 1bpp en el plano 5) con `ShadowMaskLayer::paint_cpu_ehb_halfbright` antes de props/actores; `LevelStats` publica `S` (ruta), `M` (geometría) y `B` (bytes) en el HUD. El actor pasa por debajo del cartel cuando su pie es menor que 203; no hay ocultación binaria. El `MapBundle` v3 incluye `EGMP` v2 con el `Collider` tipado, la máscara de colisión, su shape, la geometría de sombra y `page_tiles`; el gate T6 ya no depende de `logic_objects.h`/`collision*.h`.

Demo de la capa de objetos del pipeline Tiled: la casa se cuece en la base y tres objetos viven en runtime. El árbol ordenado por `foot_y` sirve para comprobar el orden props/actores; la farola y el cartel de madera marcados como `occluder` se pintan después de los actores.

**Estado:** optimización de props estáticos y bucle por IRQ aplicada; las cifras antiguas de 24,97/26,49 fps ya no aplican.

## Cocinar los assets

```bash
node tools/tiled/cook-map.mjs \
  "../../../Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.objects.cook-plan.json \
  --profiles ehb --dither none \
  --out out/assets/tiled/beginning-fields-objects --select ehb
```

La paleta la genera `cook-map` desde la composición completa del mapa (capas, animaciones y objetos) y la cuantiza a 32 bases EHB; no hay paleta fija en el repositorio.

El plan cuece todo por defecto y deja como runtime el árbol 43 (`foreground`, a la izquierda de la casa), la farola 143 (`occluder`) y el cartel 89 (`occluder`, abajo a la izquierda). `selected/` contiene `map.bundle`, `object_sheet.bin`, `object_masks.bin`, `object_pair.bin` y `objects.json`; `objects.h` se sigue generando para consumidores legacy, pero 208 lee los metadatos desde `EOBJ` y solo enlaza las hojas de píxeles. Los props usan `object_pair.bin` (hoja par interleaved, un blit cookie-cut por objeto); el actor móvil usa la misma hoja par con save-under por Blitter. La posición de los props se resuelve con `graphics/map_sprite.hpp` (`place_map_sprite` + `draw_map_sprite`): mundo → ventana → anillo, con anchor superior-izquierda y partición en la costura; la demo no repite esas cuentas.

## Compilar y ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/208_tiled_occlusion_objects --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/208_tiled_occlusion_objects --config A500_release
```

La cámara fija (`X=200`, `Y=50`) muestra la casa, el árbol ordenado (id 43), la farola occluder (id 143) y el cartel (id 89). Un explorador recorre la ruta XY: pasa por delante del cartel, cruza detrás del árbol y pasa por detrás del guardia horneado. El guardia se repinta como overlay solo durante ese cruce; el actor nunca se oculta de golpe.

## Búsqueda previa

- `eng::map::MapObjectsView` / `MapObjectView` (`engine/include/eng/map/objects.hpp`): tabla cocinada y `upper_bound_foreground`; no existe otra vista de objetos Tiled.
- `eng::playfield::XLimitedPlayfield::add_world_bitmap_masked`: blit planar enmascarado del corkscrew; se mantiene como alternativa de actores.
- `eng::graphics::Sprite` + `BobMaskPack::InterleavedPair` + `bob_save_box`/ `bob_restore_box`: hoja par de un solo blit y save-under; es el camino de props y del actor móvil, apoyado en el `BobTarget` de `scene.sprite_context()`.
- `eng::scene::BobLayer`/`BobEmitter` y `eng::scene::ActorStore`/ `build_sprite_intents` se revisaron; no encajan con el orden intercalado de props/actores de esta demo sin duplicar la ordenación por `foot_y`.
- `eng::graphics::planar_patch` es 4bpp fijo; el arte del actor se cocina/empaqueta en 6 planos.

## Flicker de alta frecuencia

```bash
node tools/vision-review/flicker-highfreq.mjs \
  --demo demos/techniques/amiga/playfield/208_tiled_occlusion_objects \
  --config A500_release --frames 12 --require-ok
```

Captura frames consecutivos (paso 1) y ejecuta el detector de bandas alternas y el frame-diff temporal. Resultado actual: bandas OK, 0 candidatos, `blocks_low` máximo 0. El test detecta flicker de un frame de cada dos; no sustituye una captura dentro del barrido de pantalla (scanout).

## Telemetría opcional

La build normal no paga instrumentación. Para diagnosticar operaciones de Blitter y fases:

```bash
EXTRA_DEFINES="-DDEMO_BLIT_STATS=1" bash tools/build/build-demo.sh <demo> --release
EXTRA_DEFINES="-DDEMO_PROF=1" bash tools/build/build-demo.sh <demo> --release
```

`DEMO_BLIT_STATS` añade al HUD `J` (jobs), `W` (palabras) y los contadores de props/actores/occluders; `DEMO_PROF` instrumenta las secciones de update/execute/compose para `tools/debug/profile.mjs`. El código queda fuera cuando no se define, por lo que la build normal no tiene coste adicional.

La telemetría general (`-DENG_METRICS=1`) registra `object_draws`, `actor_draws`, `actor_restores` y `guard_overlays`, además de los contadores Tiled comunes. No añade coste en release y se lee por el mismo canal lateral:

```bash
EXTRA_DEFINES="-DENG_METRICS=1" bash tools/build/build-demo.sh <demo> --release
bash tools/run/run-demo.sh <demo> --config A500_eng_metrics1_release \
  --telemetry-samples 8 --telemetry-interval-ms 100
node tools/debug/metrics-report.mjs <demo> A500_eng_metrics1_release
```

El informe muestra el bloque de contadores y el anillo de eventos; el runner ya lo deja también en `run-report.json`.

- Perfil actual (`DEMO_PROF` y `measure-fps`): **49,87 fps**, 142.243 ciclos/frame, 1,003 campos; los props estáticos no se redibujan, el actor conserva save-under y solo se reestampan los props que quedan delante. El HUD y el bucle por IRQ completan el margen para 1 campo.

La demo abre el `MapBundle` con `eng::Level` y liga `MapObjectsView` al nivel; el dibujo ordenado de props/actores y su save-under siguen siendo expl?citos.
