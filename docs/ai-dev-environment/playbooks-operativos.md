# Playbooks operativos (consulta bajo demanda)

Recetas cortas por tipo de tarea. El contrato diario está en [`AGENTS.md`](../../AGENTS.md); el detalle completo de reglas en [`agents-referencia-interna.md`](agents-referencia-interna.md). Abrir solo la sección de la tarea en curso y los documentos canónicos que enlaza.

## A. Crear o arreglar un juego/demo D

1. **Leer y presupuestar**: `AGENTS.md` §0.1, [`PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`](../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md) §1 y [`GAME_API_V1_SPEC.md`](../engine/architecture/GAME_API_V1_SPEC.md). Escribir tabla de bytes de Chip, palabras DMA/campo, jobs y palabras de Blitter por frame, ciclos CPU y peor caso; si no cabe a 50 Hz, cambiar el diseño antes de codificar.
2. **Elegir ruta de render**: sprites HW/BOB y fondos estáticos con restauración por caja mínima; scroll por `run_stage_game`/`BackgroundLayer`/`FlatScrollLayer` o DPF `StageTilemap`/`TilemapWorld`; nunca copia full-screen ni `fill_box` por partícula.
3. **Probar en host primero**: materializar tiles/mapas/sprites con `TilemapWorld` y tests `tests/host/ui/` (p. ej. `557_bitmap_regions`, `542_scroll_stage_host`, `234_app_screen`); `bash tools/run-host-tests.sh <test>`.
4. **Integrar D**: solo `#include <eng/api/game_api.hpp>` o fachada de escenario en la lógica; `node tools/check/api-contract.mjs`; build release/debug con `bash tools/build/build-demo.sh <ruta> --release`.
5. **Evidencia real**: preparar runner con `run-demo.sh`, capturar con `node tools/run/live-capture.mjs <juego> --config A500_release --out <dir> --settle-ms N --frames 6 --interval-ms M --no-prepare`, revisar PNG/secuencia a ojo y con VLM local; `motion-audit --ollama --require-vlm`; nunca usar `--sequence-frames` (fallback GDB) para juzgar fluidez.
6. **Cerrar**: `bash tools/check/game-quality-gate.sh <juego>` PASS (60 s, 6/6 ventanas ≥49 fps, estável, `VISION.md`, `quality.json`), actualizar `VALIDATION.md`/`INTENT.md`/`README.md`, tests host/on-target afectados y commit/push si se pidió.

## B. Migrar un juego al API D / escenario / DPF (500, 206)

1. **Delimitar slice**: elegir una capa verificable (fondo/tiles, actores, HUD, audio) y declarar qué queda fuera; no migrar dos sistemas a la vez.
2. **Mapear al contrato**: `StageTilemap` (320×208, tile 16×16, 3+3 planos, anillo 240, ≤256×32 celdas, ≤128 tiles), `StageApp::add_sprite/move_sprite/remove_sprite` (16 slots HW, sprites 16×16×2) y `TilemapWorld` para host; ver [`GAME_API_V1_SPEC.md`](../engine/architecture/GAME_API_V1_SPEC.md) §6.2/§6.3 y [`display-hosts.md`](../engine/architecture/display-hosts.md).
3. **Reutilizar assets**: manifiestos y generadores en `tools/assets/` (`gen-caverna-assets.cpp`, `gen-caverna-actors.cpp`); staging fuera de pantalla a 0; validar visualmente con captura antes de seguir.
4. **Sustituir internals**: retirar `DpfWorld`/`LevelPresenter`/`dyncall` de la ruta D según `api-contract`; altas de actores antes de `init` (tras materializar `TilemapWorld`); no usar `app.surface()` (token `surface` prohibido).
5. **Comparar prestaciones**: `analyze-fps` 60 s 6/6, presupuesto en `VALIDATION.md`, `screen-regions`/live capture; conservar paridad visual con el original (referencia 500/206) y anotar deuda en [`ROADMAP_DEUDA_TECNICA.md`](../guides/roadmap/ROADMAP_DEUDA_TECNICA.md).

## C. Optimizar rendimiento (CPU/Blitter/DMA)

1. **Medir antes**: `analyze-fps`, perfil de frame (`winuae_profile`/Frame Profiler), contadores de jobs/Blitter y presupuesto §0.1; identificar el cuello real (CPU, Blitter, DMA de bitplanes, sprites, esperas de Copper).
2. **Un cambio por hipótesis**: comparar contra línea base con la misma build/escena/duración; anotar antes/después; si no mejora o rompe estabilidad, revertir.
3. **Máximo 2 lanzamientos de WinUAE por hipótesis**; entre medias usar tests host, `--warp` solo para carga, no para medir fps.
4. **Prioridad**: eliminar copias full-screen/`fill_box` masivos, agrupar jobs, usar scroll hardware/DPF/tiles, sprites HW/BOB agrupados, save-under mínimo, Coper/IRQ solo lo necesario; consultar [`METODO_OPTIMIZACION.md`](../guides/optimization/METODO_OPTIMIZACION.md) y `agents-referencia-interna.md` §0.1/§3.
5. **Cerrar**: 60 s 6/6 con dispersión baja, `VALIDATION.md` actualizado con la medida y el presupuesto, sin artefactos nuevos en live capture/VLM.

## D. Bug visual o de hardware (Copper, sprites, Blitter, DMA, colisiones)

1. **Reproducir mínimo**: fijar build, escena y frame; captura live determinista; describir qué píxel/fila/registro difiere de la intención.
2. **Leer fuente antes de experimentar**: para Chipset/Copper/Blitter/DMA/collision, leer `../WinUAE-DBG/` (fichero:línea) y AHRM (`docs/reference/ahrm/`) según `amiga-chipset-debug`; citar la fuente en el diagnóstico.
3. **Aislar**: una hipótesis, cambio mínimo, prueba host o registro/memoria puntual; máximo 2 lanzamientos de emulador antes de perfilar o replantear.
4. **Validar**: PNG/secuencia live revisada a ojo y VLM, motion-audit si es dinámico, `VALIDATION.md` con la causa y la medida; registrar el hallazgo en `docs/debugging/` si es reutilizable (kebab-case e indexado).

## E. Documentación, gates y cierre

1. **Formato**: editar en UTF-8 sin BOM/LF; párrafos e ítems en una línea lógica (sin hard-wrap); enlaces relativos; documentos nuevos indexados en `docs/README.md`/README de carpeta; nada de historia en referencias.
2. **Antes de commit**: `node tools/check/encoding.mjs`, `node tools/check/md-wrap.mjs`, `node tools/check/links.mjs`, `node tools/check/doc-index.mjs`, `node tools/check/entrypoints.mjs`, `node tools/check/agents-compact.mjs`, `node tools/check/api-contract.mjs`; suite `bash tools/run-host-tests.sh` si toca engine y `bash tools/test-on-target.sh` si toca Amiga.
3. **Reorganizar sin perder**: contenido retirado de un doc operativo se mueve a la referencia interna/canónica y se enlaza; comprobar que toda sección histórica sigue localizable.
4. **Cierre**: evidencia real y alcance (lo no probado, SIN VERIFICAR), presupuesto/VALIDATION/VISION actualizados, bloqueos con opciones, próximos pasos recomendados (3–5) y commit/push si corresponde. Convención de commits y rama en `agents-referencia-interna.md` §1.9.
