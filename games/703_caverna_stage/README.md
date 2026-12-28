# 703 - CAVERNA STAGE (corte de migración D de 500)

Corte inicial de migración de `500_caverna` a la ruta D de escenario/DPF: juego D-only (`<eng/api/game_api.hpp>` + `eng::run_stage_game`) que declara un `eng::StageTilemap` DPF 3+3 con los tilemaps/paleta de 500 (`cave`, `terrain`, `pal`) y deja que el host materialice `TilemapWorld`/Xlimited con scroll hardware (Copper/anillo/punteros), sin copias de pantalla completa ni cabeceras internas.

```bash
bash ./tools/build/build-demo.sh games/703_caverna_stage --release
bash ./tools/run/run-demo.sh games/703_caverna_stage --config A500_release --wait-ms 1500 --settle-ms 900 --screenshot out/tmp/703_caverna_play.png
bash tools/check/game-quality-gate.sh games/703_caverna_stage
```

## Qué incluye este corte

- `StageTilemap`: `background` (`cave`), `foreground` (`terrain`), `palette` (`pal`) resueltos con `app.assets().tileset/tileset/palette`; geometría 320×208, tile 16×16, 3+3 planos, anillo 240 y cámara `scroll_x`/`scroll_y`.
- Host DPF: `ScrollStageHost::set_tilemap` construye `TilemapWorld` propiedad del `App` con bancos D convertidos a bloques interleaved y callbacks de fila sobre el banco contiguo; el scroll lo hace el hardware/Copper por frame (0 jobs de juego por frame).
- Entrada D: flechas/pads izquierda-derecha cambian dirección, arriba/abajo velocidad (2/4 px/frame); `Escape` llama `app.request_stop()`.
- Assets de `500_caverna` reutilizados por manifiesto propio; `terrain_tiles.dat` local con las filas de staging 14..19 vacías (la copia de 500 las tenía con terreno y aparecía un bloque en la parte alta al hacer scroll de anillo; ver `VALIDATION.md`).

## Pendiente de la migración completa (no incluido aún)

- Actores D de escenario (jugador, enemigos, proyectiles) sobre `TilemapWorld`/sprites HW; física/colisiones de 500; HUD de juego; audio; gates de 500. Este corte valida solo la ruta D de **mundo tilemap/DPF + cámara + scroll hardware** con presupuesto medido; el `main` de `500_caverna` sigue con la fachada interna `DpfWorld` hasta cerrar esa API de actores.
