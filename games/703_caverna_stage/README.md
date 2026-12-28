# 703 - CAVERNA STAGE (corte de migración D de 500)

Corte de migración de `500_caverna` a la ruta D de escenario/DPF: juego D-only (`<eng/api/game_api.hpp>` + `eng::run_stage_game`) con mundo `eng::StageTilemap` DPF 3+3 (cueva + terreno de 500), **jugador y ocho enemigos como sprites HW D**, colisión de cajas contra el tilemap, salto/gravedad y cámara con scroll hardware. Sin cabeceras internas, Copper/Blitter/planos en el juego ni copias de pantalla completa.

```bash
bash ./tools/build/build-demo.sh games/703_caverna_stage --release
bash ./tools/run/run-demo.sh games/703_caverna_stage --config A500_release --wait-ms 1500 --settle-ms 900 --screenshot out/tmp/703_caverna_play.png
bash tools/check/game-quality-gate.sh games/703_caverna_stage
```

## Qué incluye

- **Mundo DPF**: `StageTilemap` con `background` (`cave`), `foreground` (`terrain`) y `palette` (`pal`); 320×208, tile 16×16, 3+3 planos, anillo 240; `scroll_x`/`scroll_y` por cámara.
- **Actores HW D**: `StageApp::add_sprite(slot, bitmap16x16x2, x, y)`, `move_sprite` y `remove_sprite`; 9 sprites (jugador + 8 enemigos) con bitmaps 16×16×2 interleaved (DAT/DATB) e índices de paleta de 500.
- **Jugador**: caminar izquierda/derecha (2 px/frame), salto (Space/Up/fuego), gravedad y colisión AABB por celdas sólidas del `Tilemap` D; cámara con zona muerta/anclaje 152 y saturación al mapa (X 0..3776).
- **Auto-demo**: sin entrada humana el jugador avanza y salta los montículos; cualquier dirección/salto toma el control.
- **Entrada**: flechas/pads; `Escape` llama `app.request_stop()`.
- **Assets**: tilemaps/paleta de 500 en manifiesto propio y 5 bitmaps de actores (player/enemy1-3/bullet) generados desde `caverna_art` (`tools/assets/gen-caverna-actors.cpp`); `terrain_tiles.dat` de 500 corregido con staging 14..19 vacío.

## Pendiente de la migración completa (no incluido aún)

- IA/patrulla y animación de enemigos, colisión jugador-enemigo, proyectiles y chispas (API de actores con más frames/bajas), HUD de juego, audio y gates de 500. `500_caverna/src/main.cpp` sigue sobre `DpfWorld` interno hasta cerrar esos puntos.
