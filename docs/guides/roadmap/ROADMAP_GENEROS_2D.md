# Roadmap de géneros 2D: tutoriales, plantillas y huecos del API

Este roadmap recoge lo que falta para que los **tutoriales por género** ([`docs/engine/manual/01_tutoriales/generos/`](../../engine/manual/01_tutoriales/generos/README.md)) dejen de ser una mezcla de «ya se puede hacer así» y «esto todavía se escribe en el juego», y pasen a ser una **guía de producto** para plataformas, shooters, CRPG, beat-em-ups y puzzles sobre el API de juego A500/OCS. No duplica el estado de los dominios: enlaza [`ROADMAP_GAME_API.md`](ROADMAP_GAME_API.md), [`ROADMAP_TILED_WORLD_SUPPORT.md`](ROADMAP_TILED_WORLD_SUPPORT.md), [`ROADMAP_RPG.md`](ROADMAP_RPG.md), [`ROADMAP_JUEGO_SPRITES_BOBS.md`](ROADMAP_JUEGO_SPRITES_BOBS.md), [`ROADMAP_AUDIO.md`](ROADMAP_AUDIO.md), [`ROADMAP_HUD.md`](ROADMAP_HUD.md) y [`ROADMAP_RESOURCES.md`](ROADMAP_RESOURCES.md).

> **Estado base (2026-12-16):** API 2D A500 en beta usable. `App`/`Screen`, `DpfWorld`/`TileScroll`, `SpriteDirector` y `Animation` con presupuesto, `Level`/Tiled ortogonal bakeado, `eng::rpg` M0–M2 + piezas M3/M5 y slice 400; AGA/A1200 aplazado. Las cifras de fps son las de cada consumidor y no se extrapolan a un género completo. Ver [`analisis-cierre-api-juego.md`](analisis-cierre-api-juego.md).

## 0. Principio de diseño: componentes reutilizables, géneros como recetas

El API no crece con primitivas por género (`PlatformerBody`, `ShooterBody`, `FighterBody`…): crece con **elementos reutilizables** que cualquier juego compone. Los géneros son recetas, datos de contenido y demos que validan la composición.

- Movimiento y colisión: `KinematicBody`/`move_kinematic`/`probe_contact`, consultas de sólidos (`Level::rect_free`, tiles, rejillas), `eng::util::collision`/`Box`; gravedad, salto, vuelo o deslizamiento son política del juego.
- Tiempo e intenciones: `ActionBuffer` (pulsaciones con caducidad), `FrameTimer` (coyote, cooldown, invulnerabilidad), `IntentQueue`/`StateMachine`, `actor_animation_state`.
- Contenido: manifiesto de assets, Tiled/`Level`, `eng::rpg` (hechos, objetos, inventario, quests), `eng::sim`/`eng::ai` para mundo y NPCs, `Screen`/`HUD`/`ui` para presentación, audio y `res` para recursos.
- Los tutoriales de género muestran **cómo componer** esas piezas; si una capacidad falta, se añade al elemento reutilizable o al pipeline, no como primitiva cerrada de un género.
## 1. Matriz de géneros y estado real

| Género / variante | Se puede construir hoy | Consumidor / evidencia | Hueco principal (fase) |
|---|---|---|---|
| **Plataformas clásico** (Mario) | Nivel fijo con scroll, sólidos, salto/gravedad, enemigos, HUD, proyectiles; 2 px/frame DPF 3+3. | `games/500_caverna` (~49,9 fps), demos 203/204/205/215. | Helpers de física de plataformas, bloques interactivos, power-ups (`G1.1`). |
| **Metroidvania** | Salas cocidas, mapa Tiled, hechos persistentes, guardado por componentes. | `500_caverna` + `eng::rpg`; Tiled T5/T8 parcial. | Transiciones/streaming de salas con eviction, mapa de mundo, save/load de juego (`G1.2`). |
| **Plataformas vertical arcade** (Rainbow Islands) | Scroll Y (`Ring`), sprites y balas; `DpfWorld`/`TileScroll`. | Demos 110/205; sin vertical de plataformas. | Cámara vertical, oleadas, plataformas que suben, power-ups, demo a 50 fps (`G1.3`). |
| **Shooter horizontal** | `DpfWorld`/scroll X, proyectiles dinámicos, oleadas manuales, HUD, audio por nombre. | `500_caverna` (balas), 204/205/215. | Pool/patrones de bala, oleadas, power-ups, score/highscore, demo (`G2.1`). |
| **Shooter vertical** | Fondo con `Ring`/`TileScroll` y cámara Y; `DpfWorld` con Y. | Demo 110/205; sin shooter vertical de juego. | Scroll Y con parallax/estrellas, enemigos/oleadas, presupuesto 50 fps (`G2.2`). |
| **Shooter omnidireccional** | Movimiento/aim por `app.input()`/mensajes; cajas y actores. | Sin demo; patrón de actores de Caverna. | Mapeo de 8 direcciones/segundo eje, balanceo de disparo, arena y oleadas (`G2.3`). |
| **CRPG cenital / caballera** | Núcleo `eng::rpg` (M0–M2), combate/quests parciales, salas cocidas, A* en rejilla, HUD textual. | `games/400_rpg_slice` (~46 fps), `001_rpg_dungeon`. | Cierre M3/M5/M6, M4, UI inventario/diálogo/journal, integración Tiled (`G3.1`). |
| **CRPG isométrico** | `IsoProjection`/`IsoDepthKey` en host; sala cocida manual. | HOST-510; sin demo 214. | Cooker/presenter de sala iso, orden/picking, demo y scroll iso medido (`G3.2`). |
| **Beat-em-up** | `DpfWorld` + actores + cajas + animación + presupuesto. | Sin demo; patrón Caverna. | Hit/hurtbox por frame, estados/combo, oleadas, arena, orden por pie, demo (`G4`). |
| **Puzzles** | `Screen`, sprites, tilemaps, escenas, hechos/objetos RPG para aventura. | Sin demo dedicada; 400 para puzzle narrativo. | Framework de tablero/undo, animación de cascada, niveles/UI, save (`G5`). |
| **Otros** (run-and-gun, carreras, deportes, aventura, tablero, cartas) | Aventura (`eng::adv`), tablero (`eng::board`), cartas (`eng::cards`), simulación (`eng::sim`) tienen capas propias. | `games/`/`demos/features` según dominio. | Cada género nuevo añade una guía y su hueco aquí; no se promete plantilla hasta tener demo (`G6`). |

## 2. Fases y entregables

Las fases se ordenan por **dependencia y valor de producto**; no se solapan si una cambia el contrato que consume la siguiente. Cada una termina con un gate reproducible (host + demo A500 + visión) y actualiza su tutorial y este roadmap.

### G0 — Base común: assets, Tiled y ficheros para juegos

**Objetivo:** que un programador pueda configurar arte/Tiled, cargarlo por nombre y, cuando el juego lo necesite, traer contenido desde fichero sin escribir fontanería.

1. **G0.1 — Carga tipada desde fichero (J1/R6):** `eng::res::FileBuffer<Capacity>` (HOST-525) ya da lectura asíncrona a buffer fijo con `bytes()`/`view<Tag>()`; `AssetRuntime::chip_view<Tag>` + `eng::graphics::planar_bitmap_view`, `eng::graphics::decode_sprite_view` y `eng::playfield::decode_tilemap_view` (HOST-332) decodifican bitmap/sprite/tilemap desde Chip; `TilemapFile` (HOST-526) compone dos `FileBuffer` y devuelve el `TilemapView` asíncrono; las muestras usan `AssetRuntime::bytes<AudioTag>`; `eng::res::PaletteFile<MaxColors>` (HOST-527) añade la paleta asíncrona big-endian con validación de tamaño/truncado y `eng::LevelFile<Capacity>` (HOST-528) envuelve `FileBuffer` + `Level::open` para bundles completos. La demo 216 carga un terreno propio de `DH1:` (banco + celdas + paleta, sin paleta compilada) con `TilemapFile` y `PaletteFile` y lo liga a `TileScroll`, bombeando la E/S en el hook `prestart()` de `run_demo` antes del takeover porque este apaga las IRQ que AmigaDOS necesita; el `StripComposer` ya ajusta `DIWSTOP` a la altura del viewport (HOST-245) para no dejar basura en las filas inferiores. La demo 217 carga un `MapBundle` real por bandas desde `DH1:` con `LevelFile` (bootstrap directo como 213, `prestart()` antes del takeover) y presenta Beginning Fields con streaming; falta llevar `app.load<T>` a fichero con presupuesto Chip/Fast y resolver la E/S asíncrona por frame con display propio (`App`); hoy el manifiesto de compilación (`game.hpp:418`) es el camino estable y `asset_cache`/`Vfs` cubren bytes y páginas de Tiled. Gate: HOST de carga asíncrona + demo que carga un asset desde `DH1:` sin bloquear el frame; documentar en `00_base_assets`.
2. **G0.2 — Tiled general (T5/T6):** composición automática de capas `Overlay`/`Occluder`/`Parallax` y objetos con propiedades tipadas; `Level::open` ya decodifica automáticamente los objetos lógicos de `EGMP` a una tabla fija (128, HOST-507) y `Level::configure_layers_from_animator` monta los bindings vivos del `TileAnimator` (`AnimatedOverlay` con prioridad automática y `Occluder` para las capas de `occluder_mask`; demo 207, HOST-507); `cook-map.mjs` emite además `layer_bindings.h` con `kTiledLayerOccluderMask`/`kTiledLayerCoverLayer` derivados de `render.modes`/`layers`/`objects` y `kTiledParallaxPlane`/`kTiledParallaxDiv` desde `render.parallax` tipado (`{plane, div|factor}`, validado en `validate-cook-plan.mjs`; `tools/tiled/layer-bindings.mjs`, `test-cook-plan.mjs`); las demos 207/214 configuran bindings vivos y parallax soft-DPF del plano desde esos metadatos. Faltan la composición general de capas vivas, el parallax multi-capa fuera del plano soft-DPF y las propiedades tipadas por objeto. Gate: demo Tiled multicapa con overlays + colisión + visión; actualizar `TILED_MAP_RUNTIME.md` y `LEVEL_API_STATUS.md`.
3. **G0.3 — Páginas/streaming con eviction (T8/R6):** `TilePageSlots::assign` desaloja la víctima LRU también de `TilePageCache` (antes quedaba `Ready` sin slot), expone `last_evicted`/`evictions`/`assignments` y `TilePagePrefetcher` recarga páginas `Ready` sin slot además de medir `requested_pages`/`completed_pages`/`bytes_completed` (HOST-507/515). La demo 217 cruza las 5 bandas de Beginning Fields desde `DH1:` con 4 slots + staging, ventana de prefetch con guarda envolvente y swap en sitio por slices; mide `miss/evict/pages/KB` en HUD y `measure-fps` (41,97 fps tras eliminar el touch LRU por lectura de tile; excepción documentada sobre suelo de 25 fps por scroll de 6 planos + swap cooperativo). Falta llevar el swap a Blitter/DMA o recortar el scroll para alcanzar 50 fps y probar eviction sobre otras páginas/geometrías.
4. **G0.4 — Plantilla de juego y manifiesto de nivel:** unificar el esqueleto de `games/000_template` con el flujo de manifiesto+Tiled del tutorial base, sin `INCBIN` manual en el `main.cpp` de juego; gate `demo-docs`/`asset-manifests` y demo mínima compilando.

### G1 — Plataformas

**G1.1 — Plataformas clásico:** el engine aporta piezas reutilizables (`KinematicBody`/`move_kinematic`/`probe_contact`, `playfield::TileBoxQuery`, `ActionBuffer`, `FrameTimer`; HOST-524) y Caverna compone con ellas gravedad, salto, coyote y buffer para el jugador (49,9 fps; collision/animation gates PASS); plataformas de un solo sentido con `move_kinematic_axes` + `OneWayTileQuery` (HOST-524) y navegación por tiles con `TileNavGrid`/A* y margen de agente (HOST-535) ya cubiertas; plataformas móviles (`MovingPlatform`, HOST-524), flags de tile (`TileFlagView`: solid/one-way/ladder/hazard, HOST-535) y campo de flujo sobre la malla (`TileNavGrid::build_flow` + `ai::flow_next`, HOST-535) añadidos; demo 227 entrega nivel fijo 320x208 con colisión one-way, plataforma móvil, flags y enemigo A* a 49,82 fps; faltan scroll, bloques/power-ups interactivos y monedas recogibles. Gate: demo de nivel con bloques, monedas y power-ups; 50 fps y colisión A/B (sin atravesar sólidos).

**G1.2 — Metroidvania:** salas como bundles/`Level` o escenas, transiciones con puertas/triggers, mapa de mundo, habilidades como hechos (`FactStore`), guardado/carga de partida con menú y E/S de fichero; depende de G0.3 y de `ROADMAP_RPG` (hechos/save). Gate: demo de tres salas con una puerta que exige habilidad, mapa y save/load; validar 50 fps en transición.

**G1.3 — Vertical arcade (Rainbow Islands):** cámara Y con límite superior, spawn de plataformas/oleadas, power-ups y proyectiles de arco; medir X+Y si hay parallax (hoy ~25 fps) y degradar a un eje si no cabe. Gate: demo vertical de plataformas a 50 fps con secuencia y visión.

### G2 — Shooters

**G2.1 — Núcleo de shooter:** `eng::scene::ProjectilePool<S, Capacity>` (HOST-529) aporta pool fijo con vida por ticks, reciclaje, `release` y emisión por tabla (`emit_directions`/`emit_fan`) genérica sobre escalar; `eng::scene::WaveDirector<MaxWaves>` (HOST-530) cubre oleadas por tabla con intervalos y catch-up y `eng::scene::emit_pattern` (HOST-531) cubre single/spread3/spread5/ring8/ring16/spiral por tabla Q8; `ShotRequestQueue` (`request_emit`/`flush`, HOST-531) encola patrones hasta haber hueco; `TimedUpgrade<MaxLevel, DurationTicks>` y `ScoreBoard` (HOST-532) cubren mejoras temporales/permanentes y score/récord; `shot_aim_index`/`emit_aimed` (HOST-531) resuelven el apuntado por producto escalar sin atan2; `ShooterSession<S, MaxShots, MaxWaves>` (HOST-533) compone pool, cola, oleadas, mejoras y marcador sin render/HUD/audio; faltan HUD con `eng::hud`/`Screen`, SFX de disparo/impacto con presupuesto de voces y la demo horizontal integrada. Gate: demo horizontal con oleadas y fuego mantenido a 50 fps estables y flicker 0; probar peor patrón. Un primer intento con `BobLayer` opaco (32 actores: 13-14 fps; 6 actores: 46,8 fps, 1,068 campos/frame) se retiró por no cumplir el presupuesto; la demo debe **reutilizar la infraestructura ya existente** `SpriteDirector` + `SpritePass`/`App::add_sprite_pass` (referencia 225) o batching de BOBs, no disenar un render nuevo ni aceptar 40-47 fps ni flicker. Primer corte entregado en 226 (`SpriteDirector` con 5 entidades/8 canales HW: nave y 2 enemigos *attached* de 4 planos, 2 proyectiles simples, fondo de 2 planos con nebulosa dither y estrellas): 49,92 fps y 142102 ciclos/frame usando `refresh_positions()` en escena estable tras el `emit` inicial; el `emit` completo por frame costaba 32-34 fps. Quedan HUD con `eng::hud`/`Screen`, SFX con presupuesto de voces y pulir el arte de los sprites.

**G2.2 — Shooter vertical:** fondo con scroll Y, estrellas/parallax, enemigos y oleadas; prohibido prometer 50 fps sin medir X+Y real. Gate: demo vertical con secuencia, sin artefactos y presupuesto de actores.

**G2.3 — Omnidireccional:** mapeo de 8 direcciones o segundo eje (ratón/pad2) documentado, aim independiente, arena/oleadas y balanceo de disparo; gate: demo con dos modos de control y medición.

**G2.4 — Audio de acción:** validar 1 música + varios SFX simultáneos con el mixer/configuración real y decidir voces; depende de `ROADMAP_AUDIO` (`B3` de `analisis-cierre`). Gate: 12 s sin underrun y coste real.

### G3 — CRPG

**G3.1 — Cerrar M3/M5/M6 y M4:** actualizar `ROADMAP_RPG` con `combat.hpp`/`quest.hpp` existentes y el slice 400; cerrar combate/quests con demo verificada, añadir tienda/precio/reputación/party (M4), diálogo/journal y UI con `eng::hud`/`eng::ui`; integrar `Level`/Tiled + `eng::rpg` + save de partida y menú. Gate: vertical slice de aldea+bosque+mazmorra con 50 fps (hoy ~46) y visión oficial.

**G3.2 — Isométrico (T7):** cooker de sala iso (bitmap/sala con paleta y objetos), presenter/orden con `IsoProjection`/`IsoDepthKey`, picking, colisión por `(u,v)` y demo 214; scroll iso continuo queda como N3b solo si el presupuesto lo permite. Gate: demo de sala iso con actores/props ordenados, visión y medición; actualizar `TILED.md`/`TILED_MAP_RUNTIME.md`.

**G3.3 — UI CRPG:** inventario/equipo/journal/diálogo/tienda con enlaces a `eng::rpg` (sin duplicar estado) y navegación por teclado/ratón; depende de `ROADMAP_HUD`/`ROADMAP_GUI`. Gate: demo que abre inventario y diario, usa objeto y ve el cambio; sin artefactos.

### G4 — Beat-em-up

**G4.1 — Combate reutilizable:** modelo de `Fighter`/`Hitbox` ligado a frames de `Animation`, ventanas Active/Recover, un solo impacto por swing, hitstop/knockback/stun, input buffer y combos por tabla; hoy son lógica de juego. Gate: tests host de estados/impacto y demo con combo.

**G4.2 — Oleadas y arena:** `WaveDirector` por tabla, cámara con `camera_lock`, límites de banda de suelo, spawn/despawn y orden por pie (`foot_y`); reutilizar `MapLogicsObjectsView`/Tiled para triggers. Gate: demo de pasillo con tres oleadas y jefe; 50 fps con todos los actores vivos.

**G4.3 — SFX/2 jugadores:** pool de sfx de golpe/daño/muerte compartiendo mixer y segunda entrada; gate de audio + demo 2P si el presupuesto lo permite.

### G5 — Puzzles

**G5.1 — Tablero reutilizable:** `Board` fijo con celdas y reglas puras, selección/arrastre, undo/redo acotado y serialización; no depende de actores por celda. Gate: tests host de reglas y demo de Sokoban/match-3 mínimo.

**G5.2 — Animación y cascadas:** máquina de estados de intercambio/gravedad/cascada con tiempo de frames, sin heap y con presupuesto de blits; gate: secuencia de una jugada completa + visión.

**G5.3 — Niveles, progreso y UI:** formato de nivel de puzzle cocido/validado (JSON→bytes o Tiled con propiedades tipadas), selector de niveles, pistas, récords y guardado; depende de G0/G3.3/RPG save. Gate: demo con 3 niveles, progreso persistente y reanudación.

### G6 — Cierre de guías y géneros futuros

- **G6.1 — Validar los tutoriales:** cada tutorial de género debe tener al menos un consumidor/demo medido, una secuencia de visión y sus comandos reproducibles; actualizar la tabla de estado de `generos/README.md` y este roadmap.
- **G6.2 — Nuevos géneros:** run-and-gun, carreras/deportes, aventura gráfica (`eng::adv`), tablero (`eng::board`), cartas (`eng::cards`) y simulación (`eng::sim`) enlazan sus propios roadmaps; no crear una guía de género sin una demo que la valide.
- **G6.3 — Mantener la verdad documental:** `RPG_LAYER`, `ROADMAP_RPG`, `LEVEL_API_STATUS`, `ROADMAP_TILED_WORLD_SUPPORT` y `ROADMAP_GAME_API` deben reflejar el código real (hay piezas recientes como `combat.hpp`, `quest.hpp` y el slice 400 que no aparecen como cerradas en los resúmenes antiguos); el gate documental es `doc-index` + `links` + `md-wrap` + `encoding`.

## 3. Orden recomendado y dependencias

```text
G0.1 carga tipada/R6 ──► G0.2 Tiled general ──► G0.3 páginas/eviction
   │                         │                        │
   ├─► G1.2 Metroidvania ◄───┘                        │
   ├─► G3.1 CRPG (RPG M3-M6 + Tiled) ◄────────────────┘
   ├─► G3.2 Isométrico (T7, depende de G0.2)
   ├─► G2.1/G2.2 Shooters ──► G2.4 audio
   ├─► G4 Beat-em-up (combate + oleadas)
   └─► G5 Puzzles (tablero + niveles)
```

1. **Ahora:** G0.1/G0.2 (desbloquean casi todos los géneros), G3.1 (cerrar RPG/CRPG con demo) y G1.1 (extraer la física de Caverna a una base reutilizable).
2. **Después:** G2.1/G2.2, G4.1/G4.2 y G5.1, cada uno con su demo/gate; G3.2 isométrico tras G0.2.
3. **Al final:** G6.2 nuevos géneros y G6.3 sincronización documental continua.

## 4. Criterio de cierre de un género

Un género se considera **guía estable** (no solo tutorial) cuando: (1) existe una plantilla o demo en `games/`/`demos/` que compila con la fachada; (2) sus assets salen de manifiesto/Tiled sin `INCBIN` manual en `main.cpp`; (3) tiene gates de build/run/secuencia/visión y una medición de fps reproducible; (4) sus carencias están solo en los roadmaps de dominio enlazados y no en el texto del tutorial; (5) el tutorial explica el camino corto y el escape de nivel B/C sin duplicar `04_referencia/` ni `05_arquitectura/`.

## 5. Estado del API y estimación de cierre

**Estado actual (commit `8500aa16` + G2.1 núcleo):** el camino A500/OCS validado tiene fachada de juego (`App`, `Level`, `TileScroll`, `SpriteDirector`, `HudStrip`/`Engine`, input, audio, `eng::rpg`/`eng::adv`), carga de contenido (`FileBuffer`, `TilemapFile`, `PaletteFile`, `LevelFile`, `prestart()`), scroll con streaming y eviction (217, 41,97 fps con excepción documentada) y núcleo lógico de shooter cubierto por host tests (`ProjectilePool`, `ShotPattern`/`ShotRequestQueue`, `WaveDirector`, `TimedUpgrade`, `ScoreBoard`, `ShooterSession`). Es suficiente para prototipos y demos verticales, pero **no es un SDK general cerrado**.

**Estimación por bloques de trabajo (no horas):**
- **1 bloque** para un juego A500 jugable de un género concreto con calidad de demo: cerrar G2.1 con la demo horizontal sobre `ShooterSession` (render con sprites/BOB, HUD con `eng::hud`/`Screen`, SFX con presupuesto de voces, 50 fps medidos, visión/pass C) o cerrar G1.1 con nivel, bloques/power-ups y demo de plataformas.
- **2–3 bloques** para las deudas transversales: `app.load<T>` desde fichero con presupuesto Chip/Fast, E/S asíncrona por frame con `App`/takeover, Tiled general (parallax multicapa, propiedades tipadas por objeto, composición general de capas) y swap de la 217 por Blitter/DMA para acercarla a 50 fps.
- **2–3 bloques** para cerrar CRPG G3.1 (M3/M5/M6 + demo + save) y el pipeline de guardado/ajustes.
- **6–10 bloques en total** para un API general robusto para varios géneros 2D (G0–G3 + una segunda vertical de género); G4/G5 y G6.2 son bloques posteriores.

**Contrato de rendimiento del API:** el API debe permitir juegos A500 a **50 fps PAL estables y flicker 0** como norma, no como caso favorable. Cada primitiva de juego debe declarar y medir su coste por actor/elemento (p. ej. `BobLayer` opaco ≈2 jobs Blitter por actor: con 6 actores ya baja a ~46,8 fps; 32 actores ~13 fps), y las demos con decenas de proyectiles deben usar **sprites hardware, batching/union-clear o doble buffer**, nunca aceptar 40–47 fps ni flicker. Los presupuestos 25 fps solo valen para efectos intrínsecamente cargantes y documentados; no para el camino general de juego.

**Prioridad inmediata:** G2.1 presentación con render de alto rendimiento (sprites HW o batching; 50 fps + flicker 0) → G1.1 vertical de plataformas → deudas G0.1/G0.2/G0.3 → G3.1. Cada bloque debe cerrar con suite host, gates documentales, build/run, secuencia, visión/pass C y medición de fps; las excepciones de presupuesto (como 217) se documentan en el `VALIDATION.md` de la demo.

Volver a los [tutoriales por género](../../engine/manual/01_tutoriales/generos/README.md) · [índice de roadmaps](README.md) · [índice maestro de docs](../../README.md).
