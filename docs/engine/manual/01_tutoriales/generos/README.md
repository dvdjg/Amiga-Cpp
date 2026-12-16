# Tutoriales por género (API de juego 2D)

Esta carpeta traduce la fachada `eng/api` a **cómo se construye un juego real** según su género. Cada tutorial es autónomo, cita el código/demos que lo validan y separa con claridad **lo que ya se puede escribir hoy** de **lo que falta en el roadmap**. La base común (assets, manifiesto, Tiled, ficheros, bucle y escenas) está en [`00_base_assets_tiled_ficheros.md`](00_base_assets_tiled_ficheros.md); léela primero.

> **Regla de honestidad:** un tutorial no convierte una carencia en promesa. Si una función no existe, se indica «falta» y se enlaza el hito de [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md) o del roadmap de dominio correspondiente. Las cifras de fps son las medidas del consumidor citado, no una garantía para tu escena.

## Principio: elementos reutilizables, no primitivas de género

Los tutoriales enseñan a **componer** piezas del engine (`App`, `Screen`, `KinematicBody`/`move_kinematic`, `ActionBuffer`, `FrameTimer`, `SpriteDirector`/`DpfWorld`, `Level`, `eng::rpg`, `eng::ai`, `HUD`, `AudioSystem`) con datos de contenido y una demo. El engine no debe añadir `PlatformerBody`, `ShooterBody` o `FighterBody`: las mecánicas propias del género (gravedad/salto, oleadas, combos, tableros, quests) son política/receta del juego o de una capa de contenido reutilizable.

## Mapa de géneros

| Guía | Géneros y ejemplos | Consumidor / demo real | Estado del tutorial |
|---|---|---|---|
| [`00_base_assets_tiled_ficheros.md`](00_base_assets_tiled_ficheros.md) | Base común: manifiesto, Tiled, ficheros, escenas, HUD. | `000_template`, `500_caverna`, 215, 215/assets.manifest. | Estable; huecos de carga tipada desde disco en `G0`. |
| [`01_plataformas.md`](01_plataformas.md) | Plataformas clásico (Mario), Metroidvania, Rainbow Islands. | `games/500_caverna`; demos 203/204/205/215. | Jugable lateral; Metroidvania/vertical en `G1`. |
| [`02_shooters.md`](02_shooters.md) | Horizontal (R-Type/Gradius), vertical (1942/TwinBee), omnidireccional (Robotron/Assault). | Proyectiles de Caverna; demos 110/111/205; `DpfWorld`. | Patrón de balas/dinámica; oleadas/power-ups/vertical en `G2`. |
| [`03_crpg.md`](03_crpg.md) | Cenital (Zelda/Ultima), caballera 3/4, isométrico (Ultima VII/Diablo). | `games/400_rpg_slice`, `001_rpg_dungeon`; `eng::rpg`, `eng::map::IsoProjection`. | M0–M2 cerrados; M3/M5 con piezas y slice; M4/iso/UI en `G3`. |
| [`04_beat_em_up.md`](04_beat_em_up.md) | Double Dragon, Golden Axe, Vigilante. | Patrón de actores/caja de Caverna; sin demo dedicada. | Base de sprites/scroll; combate/oleadas/arena en `G4`. |
| [`05_puzzles.md`](05_puzzles.md) | Sokoban, match-3, lógica, deslizamiento, puzzles de aventura. | `Screen`/`TilemapView`/`DpfWorld`; `eng::rpg` para aventura. | Render/input/estado; framework de tablero/UI/niveles en `G5`. |

## Qué aprenderás en cada uno

1. **Elegir cámara y composición:** lateral con DPF/scroll, vertical con un eje, cenital/caballera ortogonal, isométrico con proyección lógica y sala cocida.
2. **Configurar el contenido:** arte en `assets/`, Tiled como autoría, cocina en host y manifiesto de juego; nunca parsear TMX/PNG en el Amiga.
3. **Escribir la lógica sin bajar al metal:** `App`, `Screen`, `SpriteDirector`/`DpfWorld`, `Level`, `eng::rpg`, `ActorAnimationBudget`, `HostHud` y escenas.
4. **Presupuestar en A500:** 50 fps, 1 campo/frame, 2 px/frame, límites de sprites/DATA/BOB, DPF 3+3, y medición con secuencia/visión.
5. **Saber qué falta:** cada guía termina con los huecos de API y enlaza el roadmap de género y los roadmaps de dominio.

## Hoja de ruta y relación con otros roadmaps

- [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md): brechas y fases `G0`–`G6` por género, con gates y dependencias.
- [`ROADMAP_GAME_API.md`](../../../../guides/roadmap/ROADMAP_GAME_API.md): fachada de juego, assets, audio, escenas y planner.
- [`ROADMAP_TILED_WORLD_SUPPORT.md`](../../../../guides/roadmap/ROADMAP_TILED_WORLD_SUPPORT.md): Tiled por niveles N0–N4 (cooker, capas vivas, objetos, isométrico, streaming).
- [`ROADMAP_RPG.md`](../../../../guides/roadmap/ROADMAP_RPG.md): capa CRPG M0–M7.
- [`ROADMAP_JUEGO_SPRITES_BOBS.md`](../../../../guides/roadmap/ROADMAP_JUEGO_SPRITES_BOBS.md) y [`ROADMAP_HUD.md`](../../../../guides/roadmap/ROADMAP_HUD.md): sprites/BOBs y HUD.
- [`ROADMAP_AUDIO.md`](../../../../guides/roadmap/ROADMAP_AUDIO.md) y [`ROADMAP_RESOURCES.md`](../../../../guides/roadmap/ROADMAP_RESOURCES.md): sonido y carga de recursos.

Volver al [índice de tutoriales](../README.md) · [índice del manual](../../README.md).
