# Tutoriales guiados

Camino **de cero a juego**, en orden. Cada tutorial enlaza el **código funcional** y la **demo real** del repo que lo valida. Empieza por el 01 si vienes de cero; si ya conoces `App`, ve directo al [Tutorial 03](#tutoriales-del-contrato-d) para el contrato de juego D.

| # | Tutorial | Aprende |
|---|---|---|
| 01 | [01_hola_mundo.md](01_hola_mundo.md) | Backend Amiga, `App`, `start()`/`run()`, `g_eng_run_status`. |
| 02 | [02_bucle_vblank_y_frame.md](02_bucle_vblank_y_frame.md) | `init`/`update`/`render`, `app.frame()`, el latido de VBlank. |

## Tutoriales del contrato D

Estos tutoriales usan el contrato D (`#include <eng/api/game_api.hpp>`) y las capas del API documentadas en [02_niveles](../02_niveles/README.md). El [API completo de intenciones](../02_niveles/01_api_completo_de_intenciones.md) es la referencia de todas las llamadas que aparecen.

| # | Tutorial | Aprende | Código real |
|---|---|---|---|
| 03 | [03_primer_juego_contrato_d.md](03_primer_juego_contrato_d.md) | `run_game`, `GameDisplay`, escenas, `Screen`, sprites, assets/input/audio por nombre y `present()`. | [700_arkanoid](../../../../games/700_arkanoid/src/main.cpp) |
| 04 | [04_escenario_scroll_parallax.md](04_escenario_scroll_parallax.md) | `run_stage_game`, `BackgroundLayer`, `StageSurface`, `StageApp` y el hook DPF `stage_begin_dpf`. | [228_parallax_stage](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp) |
| 05 | [05_audio_assets_hud_efectos.md](05_audio_assets_hud_efectos.md) | Assets tipados, `define_sfx`/`play_sfx`/`play_music`, HUD por sprites o `HudTextRow`, `BackgroundGradient`/`FrameEffects`, presupuesto y depuración. | [700_arkanoid](../../../../games/700_arkanoid) |

## Tutoriales por género

Después de esos fundamentos, estas guías construyen un juego real de cada familia y separan lo cubierto hoy de los huecos de API (enlazados al [`ROADMAP_GENEROS_2D.md`](../../../guides/roadmap/ROADMAP_GENEROS_2D.md)).

| Guía | Qué aprender |
|---|---|
| [generos/00_base_assets_tiled_ficheros.md](generos/00_base_assets_tiled_ficheros.md) | Manifiesto de assets, Tiled/cooker, carga por manifiesto vs runtime de ficheros, escenas y esqueleto común. |
| [generos/01_plataformas.md](generos/01_plataformas.md) | Plataformas clásico, Metroidvania y vertical arcade; física de caja, cámara, enemigos y presupuesto. |
| [generos/02_shooters.md](generos/02_shooters.md) | Shooters horizontal, vertical y omnidireccional; pools de proyectiles, patrones, oleadas y power-ups. |
| [generos/03_crpg.md](generos/03_crpg.md) | CRPG cenital, caballera e isométrico; `eng::rpg`, hechos, quests, combate, salas y Tiled. |
| [generos/04_beat_em_up.md](generos/04_beat_em_up.md) | Beat-em-up lateral; profundidad de suelo, hitboxes por frame, combos, oleadas y arena. |
| [generos/05_puzzles.md](generos/05_puzzles.md) | Puzzles de fichas, deslizamiento, lógica y aventura; estado, undo/redo, niveles y verificación. |

Ver también [niveles de abstracción](../02_niveles/README.md), [guías de operación](../../../build/BUILD_AND_RUN.md) y [procedimiento de demos y juegos](../../../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md). Volver al [índice del manual](../README.md).
