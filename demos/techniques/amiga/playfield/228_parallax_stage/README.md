# Demo 228: parallax DPF 3+3 por el host D de escenario (`run_stage_game`)

Demo de referencia de **F3/F4 del [`ROADMAP_DISPLAY_PORTABLE.md`](../../../../../docs/guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md)**: un juego D de escenario declara dos capas (`BackgroundLayer` lenta + rápida), aporta un motor DPF real (`eng::TilemapWorld`/`XlimitedScene`) por el hook `stage_begin_dpf` y `eng::run_stage_game` conduce el ciclo de vida (audio de juego, input por ganchos, overlay de host y capa registrada en `App`). Sin Copper, planos, `FramePlan` ni `XlimitedScene` en la lógica del juego.

## Ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/228_parallax_stage --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/228_parallax_stage --release
node tools/debug/measure-fps.mjs 228_parallax_stage A500_release --json
bash games/700_arkanoid/analyze-sequence.sh demos/techniques/amiga/playfield/228_parallax_stage --config A500_release --no-build --frames 6 --interval-ms 300 --wait-ms 1500 --demo-dir demos/techniques/amiga/playfield/228_parallax_stage
```

## Assets propios (`src/prebuild.sh`)

`src/prebuild.sh` ejecuta `assets/gen-art.mjs`, que genera `out/assets/228_parallax_stage/art.h` (determinista): paleta de 32 colores (16 DPF usados), 64 tiles 16×16 por capa (`glyph 0..15 × variant 0..3`, tablas `[tile][row][plane]`), y dos mapas de 64×16 celdas (PF1 disperso con transparencia, PF2 paisaje completo). El juego solo incluye ese header y pasa los callbacks de fila al motor; no hay binarios ni media versionados.

## Búsqueda previa

- **Capas con scroll/DPF**: se reutiliza `eng::scene::TilemapWorld`/`eng::scene::DpfWorld` (`engine/include/eng/scene/tilemap_world.hpp`, `dpf_world.hpp`) y `XlimitedScene` como motor ya existente; no se duplica Copper, anillo ni doble buffer (referencia: `games/500_caverna`, demo 202).
- **Host D de escenario**: se usa el nuevo `eng::run_stage_game`/`eng::detail::ScrollStageHost` (`engine/include/eng/api/game_stage_runtime.hpp`) y el hook `stage_begin_dpf`; no se reescribe `App` ni `run_game`.
- **Arte**: `assets/gen-art.mjs` es propio (tiles procedurales DPF); no reutiliza `games/700_arkanoid` ni assets de terceros.
- **Documento de referencia**: `docs/engine/architecture/display-hosts.md` (secciones 3–4) y `docs/guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md`.

## Resultado de validación

Ver [`VALIDATION.md`](VALIDATION.md): `measure-fps` 20 s → mediana **49,92 fps PASS** (1,001 campos/frame, 142 075 ciclos/frame, `stable=true`); `analyze-sequence.sh` 6 frames + `scene-regions`/VLM (`src/VISION.md`); `hw-trace` con `BPLCON0=0x6600` (6 planos, DPF), `BPLCON1` cambiando por frame, punteros `BPL1..6PT` en doble buffer y CRC por frame.
