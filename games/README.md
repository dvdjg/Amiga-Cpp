# `games/` — juegos generados con el engine

El engine está en continua evolución; los **primeros juegos no se hacen en
repositorios separados**, sino en este repo bajo `games/`, para iterar engine +
juego juntos. Cuando un juego madure podrá extraerse a su propio repositorio.

La especificación completa está en `docs/STRUCTURE.md` (§9).

## Juegos

| Juego | Estado | Motor que ejercita |
|---|---|---|
| [`000_template`](000_template/README.md) | build → run OK (D-only) | Plantilla: `#include <eng/api/game_api.hpp>` + `run_game`, escenas D, `Screen`, `Anim`, input |
| [`100_chess`](100_chess/README.md) | build → run → analyze OK; pulido visual pendiente | `eng::board`: reglas 0x88, búsqueda negamax/αβ/TT y explicación NLG |
| [`101_go`](101_go/README.md) | build → run → analyze OK; pulido y pase/superko pendientes | `eng::board::go`: reglas (grupos/captura/ko), evaluación de territorio y `GoSearcher` |
| [`200_holdem`](200_holdem/README.md) | build → run → analyze OK; pulido visual pendiente | `eng::cards`: reglas Texas Hold'em No-Limit, side pots, showdown y bots (`decide_with_plan`, perfil N20) |
| [`300_sim_world`](300_sim_world/README.md) | build → run → analyze OK; pulido pendiente | `eng::sim`: ecosistema vivo con **LOD real (cámara)** y **planificación GOAP integrada** (`plan_tick`, caché + sufijo); overlay con nombre + versión + frames y sincronización por señal de VBlank (`os::init` + `run_frames`) |
| [`500_caverna`](500_caverna/README.md) | V0-V3 parcial: build/run OK; 49,67 fps con proyectiles | Slice 2D: `FixedTileLayerMap<256>`, cámara, jugador, DPF 3+3, `scene::DpfWorld` (BG+FG+actores) y proyectiles dinámicos; audio y colisión de balas pendientes |
| [`700_arkanoid`](700_arkanoid/README.md) | R1: juego jugable en solo D (título→juego→game over, 3 niveles, power-up, HUD, música), 49 fps PASS 20 s/60 s, secuencia+VISION, tamaño 344 696 B; R2 pendiente (SFX audibles, Copper/raster, <=500 líneas) | Juego de referencia de nivel D (`eng/api/game_api.hpp`): título→juego→game over, paddle/bola/ladrillos, power-up, HUD, música P61 + SFX, Copper/Blitter; 3 niveles y 49 fps PASS estable |
| [`701_pong`](701_pong/README.md) | build/run OK; 49,92 fps PASS 6/6 (60 s); fondo bitmap estático con restauración por regiones, sprites animados, `Projectiles` y rebote angular (sin scroll/DPF en el sustrato planar) | Contrato D (`eng/api/game_api.hpp`): `Screen::bitmap` con `source_y`, `Sprite`/`Anim`/`SpriteLayer`, `Projectiles`, `Collision::resolve`, `GameAssets`, `text_words`, `request_stop` |
| [`702_scroll_stage`](702_scroll_stage/README.md) | build/run OK; 49,92 fps PASS 6/6 (60 s); scroll hardware de fondo por `run_stage_game`/`BackgroundLayer` (sin copias por frame) | Contrato D de escenario: `StageSurface`, `BackgroundLayer`, `BitmapStage`/`FlatScrollLayer`, Copper/punteros por debajo; assets procedurales 640×256×3 |
| [`703_caverna_stage`](703_caverna_stage/README.md) | build/run OK; 49,92 fps PASS 6/6 (60 s); corte D de mundo/DPF 3+3 de `500_caverna` con `StageTilemap` + `run_stage_game`; actores/HUD/audio pendientes | Ruta D de escenario: `StageTilemap` (dos `Tilemap` + paleta + camara), `TilemapWorld`/Xlimited por debajo, assets de 500 reutilizados, 0 jobs de juego por frame |

## Estructura

```
games/
├── README.md                  → este fichero: qué juegos hay, estado, mecánicas
└── NNN_nombre/                → mismo esqueleto que una demo
    ├── src/                   → código C++ del juego (main.cpp + unidades)
    ├── README.md              → qué es, controles, estado, cómo build/run/analyze
    ├── analyze-sequence.sh    → (opcional) secuencia de verificación
    └── …                      → analizadores propios (como en demos/)
```

## Reglas

- Se invoca con las mismas tools que las demos:
  `bash tools/build/build-demo.sh games/NNN_nombre --debug --clean`,
  `bash tools/run/run-demo.sh games/NNN_nombre`, etc.
- Los assets propios del juego: fuente en `assets/<plataforma>/…`, generados en
  `out/assets/<juego>/…`, igual que en las demos.
- Cada juego documenta en su `README.md` qué mecánicas nuevas del engine fuerza
  (y por tanto qué cambios de motor trae), porque los primeros juegos descubren
  el engine.
- Cambios al engine que un juego exige se describen en
  `docs/guides/roadmap/ROADMAP_UNIFICADO.md` y en el README del juego.