# VALIDACIÓN - 702 SCROLL STAGE

Escena D de escenario (`#include <eng/api/game_api.hpp>` + `eng::run_stage_game`): una `eng::BackgroundLayer` sobre bitmap procedural de 640×256×3; `BitmapStage`/`FlatScrollLayer` mueve la cámara con scroll hardware (punteros/Copper/BPLCON1), **sin copias de pantalla completa por frame**.

## Presupuesto por frame (A500/OCS)

Presupuesto PAL: **~142.102 ciclos/frame** a 50 Hz; display de 3 planos 320×256 = **15.360 palabras/campo** de DMA de bitplanes (3 × 5.120).

- **Chip**: activo `bg` 640×256×3 = **61.440 B** (interleaved); `FlatScrollPlayfield` reserva el bitmap de mundo de 640×256×3 = **61.440 B** y dos copperlists de 4.096 B (8.192 B); total ≈ **131 KB** de Chip más el resto del perfil del engine. `.exe` release: ver `out/demos/702_scroll_stage/A500_release/`.
- **Jobs de Blitter por frame**: **0** en el bucle. El scroll solo actualiza la cámara (`bg.scroll_x`) y `FlatScrollLayer` parchea/reemite punteros `BPLxPT`, `BPLCON1` y módulos vía Copper; la copia inicial del bitmap al bitmap de mundo del escenario se hace **una vez** en `init` (61.440 B), no cada frame.
- **DMA/CPU**: 15.360 palabras/campo de bitplanes + ~decenas de palabras de Copper; la CPU de juego solo incrementa `scroll_x`, satura 0..320 y llama `app.surface()` (sin bucles por píxel ni reservas).
- **Medido (release, 20 s)**: `analyze-fps` **PASS**, mediana **49,92 fps**, **6/6** ventanas, dispersión **0,45**, `stable=true`, 142.102 ciclos/frame (1,002 campos/frame). Gate de calidad 60 s: ver ejecución de `tools/check/game-quality-gate.sh`.

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Build | `bash tools/build/build-demo.sh games/702_scroll_stage --release` | OK |
| Contrato D | `node tools/check/api-contract.mjs games/702_scroll_stage/src` | OK (solo `game_api.hpp`) |
| FPS 20 s | `bash games/700_arkanoid/analyze-fps.sh games/702_scroll_stage A500_release --no-build --duration-ms 20000` | **PASS**: 49,92 fps, 6/6 ventanas, dispersión 0,45 |
| Captura live + dinámica | `bash tools/check/game-quality-gate.sh games/702_scroll_stage` | Captura live, `motion-audit` scroll horizontal PASS y `VISION.md` con fondo synthwave correcto (planeta, sol, cordilleras, mar; sin bandas negras ni dither corrupto) |
| Captura | `out/tmp/702_scroll_play.png` | Fondo 640×256 correctamente compuesto tras corregir `fetch_bytes` del host a 42 B (DDF $30/$D0) |

## Notas

- El host de escenario (`ScrollStageHost::materialize`) usa `fetch_bytes = view_w/8 + 2` (42 B para 320 px con DDF `$30/$D0`), no 44; con 44 el `BPL1MOD` y la ventana de 640 px desalineaban las filas (patrón de dither diagonal). Corregido y verificado por captura.
- La ruta DPF 3+3 con dos playfields sigue disponible vía `stage_begin_dpf` en la demo 228; 702 es el consumidor D-only de la ruta de escenario F1 con `BackgroundLayer` y scroll hardware de un playfield.
- `vision-dynamics.json` declara scroll horizontal (`min_shift_px=2`, dirección `left`) y VLM local; `game-quality-gate.sh` exige 60 s con 6/6 ventanas y secuencia live no vacía.
