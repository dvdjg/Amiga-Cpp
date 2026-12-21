# Validación — 226 shooter G2.1 con sprites hardware

## Build y ejecución

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release
bash tools/run/run-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release --wait-ms 3000 --screenshot out/check226.png
node tools/debug/measure-fps.mjs 226_hw_sprite_shmup_showcase A500_release
```

Build `A500_release` OK; `run-demo` termina en `ok` con side-channel READY (`detail=0x22600`).

## Medida de rendimiento entregada

```text
[fps] 226_hw_sprite_shmup_showcase/A500_release | emulado=49.92 fps | host=49.87 fps | 142102 ciclos/frame (1.002 campos/frame) | por ventana=49.9/49.9/49.9/49.5/49.9/50.3/49.9/49.9 | cuantizacion=1 campos/frame | detail=0x22600
```

Sin trabajos de Blitter por frame. Todos los actores caben en los 8 canales hardware: jugador (par attached, 2 canales) + 2 enemigos (2 pares attached, 4 canales) + 2 proyectiles simples (2 canales).

## Iteraciones de rendimiento

- Primer montaje (7 entidades, `emit()` completo cada frame, 4 planos): 32,96 fps, 215239 ciclos/frame.
- Mismo camino con 2 planos: 34,25 fps, 207121 ciclos/frame. El cuello no era el DMA de playfield sino recomponer sprites cada frame.
- Uso de `SpriteDirector::refresh_positions()` con escena estable, 5 entidades y 8 placements: **49,92 fps**, 142102 ciclos/frame, 1,002 campos/frame. El motor no necesitó cambios: ya existía el camino estable, solo no se estaba usando en la demo.

## Correcciones tras revisión visual

- **Defectos de sprites al cruzar en Y:** `SpriteDirector::refresh_positions()` copiaba los placements sin reordenarlos; al cruzarse los actores, `present()` emitía WAITs de Copper fuera de orden y los sprites desaparecían o se corrompían. El motor ahora reordena por `vstart` (lider antes del par *attached*) dentro de `refresh_positions()`; cubierto por `HOST-485` (`test_refresh_sorts_crossing`). Medida tras el arreglo: **49,84 fps / 142323 ciclos/frame**.
- **Límite vertical:** las posiciones de sprite se mantienen en y≤191 con altura 16 (`display_top=44` + y + 16 ≤ 256; el `VSTART`/`VSTOP` de OCS es de 8 bits y no alcanza las líneas 256..311). El engine ahora expone `eng::graphics::sprite_vstart_in_range()` y el aviso bloqueante `SpriteWarning::VstartOutOfRange`; `HOST-485` cubre el contrato en compilación y en runtime, y la demo tiene `static_assert` sobre su sprite más bajo. Además `sprite_placements_layout_ok()` valida canal, rango vertical y hueco mínimo entre reusos; `refresh_positions` devuelve `false` si el movimiento rompe esas invariantes (para que el llamador recomponga con `emit`), y `HOST-485` lo barre con 400 pasos aleatorios de cruces en Y; el barrido destapó que un canal reutilizado podía solaparse tras moverse y ahora fuerza reemisión. La demo fija canales (`0`, `2/4` para los pares attached, `6/7` para proyectiles) para que el allocator no reuse canales entre actores que se cruzan y `refresh_positions` siga siendo válido cada frame (49,92 fps). Antes la nave en y=222 y los enemigos bajos se recortaban o desaparecían.
- **HUD de depuración:** añadido `eng::debug::HostHud` en `app.debug()` con nombre de demo, versión, frame renderizado, fps y `HWSPR 8CH`. Se llama cada frame; los fps aparecen al cerrar la primera ventana de ~1 s (en capturas con asentamiento 1600 ms se ve `F81 47.0FPS`).

- **Orden de `present` y esquinas:** `sprite_placements_sorted()` valida el orden `vstart`/lider attached; `SpriteDirector::emit()` avisa `PlacementOrder` si se rompe. El barrido de `HOST-485` amplía a 400 cruces aleatorios, esquinas `(0,0)`, `(304,0)`, `(0,180)`, `(304,180)` y recuperación con `emit` de reserva. Medida final de la demo: **49,91 fps / 142139 ciclos/frame**.
- **Arte:** rediseñadas las filas de jugador y enemigos para que las alas queden separadas del fuselaje y se lean como naves a 16x16; captura final con `F103 48.9FPS` en el HUD.

- **Defecto real de los sprites *attached*:** `cook_attached_pair()` espera 4 planos **contiguos** (`[p*h+y]`), pero la demo los empaquetaba intercalados por fila (`[y*4+p]`), como los sprites simples. Resultado: naves y enemigos se veían como columnas de píxeles dispersos. Corregido `build_sprite()` (4 planos contiguos; 2 planos DAT/DATB intercalados) y documentado en `Visual::pixels`; captura ampliada y VLM (`vision-final`, 4 frames) confirman naves limpias, sin halos ni artefactos. Medida: **49,92 fps**. Para que no se repita, `Visual::layout` distingue `InterleavedDma` de `PlanarContiguous`; `visual_is_attached_pair()` exige `PlanarContiguous` y `cook_attached_pair(const Visual&,...)` rechaza el layout equivocado. La demo escribe el arte con `HwSpriteWriter<4>`/`<2>` (sin tocar words a mano) y HOST-485 valida ambos escritores, el layout resultante y el rechazo del layout incorrecto. HOST-485, 072, 429, 432 y 002 pasan; 216 y 226 compilan; 226 sigue a 49,92 fps.

## Revisión visual

- Captura estática y secuencia de 4 frames (`sequence/frame_000..003.png`) revisadas a ojo: fondo azul/púrpura con dithering suave, estrellas blancas y sprites de colores brillantes distinguibles del fondo. La primera versión usaba plasma brillante con la misma paleta que los sprites y los camuflaba; se sustituyó por nebulosa oscura con dithering Bayer y sprites *attached* de 4 planos con alas separadas.
- Una primera pasada de paleta hacía que algunos frames cayeran casi a negro; se corrigió fijando valores mínimos de azul/púrpura en los colores 1 y 2 del fondo.
- La nave jugadora barre horizontalmente con seno de 64 frames; los enemigos caen a 2 px/frame desfasados 120 frames y oscilan ±120 px; los proyectiles suben a 7 px/frame en dos columnas desde la nave.
- Pendiente: regenerar `src/VISION.md` con `tools/analyze/vision-final.mjs` cuando el modelo de visión local esté disponible y revisar la secuencia completa a 50 fps en movimiento real.
