# Tests HOST — scene

Categoría `scene` de la batería host (L1). El índice de categorías está en [../README.md](../README.md) y la taxonomía en [docs/testing/TAXONOMY.md](../../../docs/testing/TAXONOMY.md).

## Catálogo

| ID | Test | Qué cubre |
|----|------|-----------|
| HOST-066 | [route_camera](066_route_camera/README.md) | `eng/scene/route_camera.hpp`: fases de la ruta, círculo sobre `radius_scale` (vía `eng::SineTable`), espejo `mirror_x` y modo salto dentro de límites. |
| HOST-072 | [actor](072_actor/README.md) | Sistema de objetos (`scene/actor.hpp`): almacén generacional, políticas de transparencia y fondo, anclaje/offset, geometría y emisión de los `BlitJob` del BOB (matriz por job), save-under por buffer, orden por superficie/`z`, sprites (intents, tiras, plantilla→intenciones, degradación a BOB) y necesidades de Copper ancladas con prioridad. Absorbe el antiguo HOST-071. |
| HOST-327 | [world](327_world/README.md) | `eng/scene/world.hpp`: mundo retenido (`World`/`Layer`) — `add_layer` (rechazo anulable), `count`/`full`, `layer`/`find` y la cámara de la capa (`scroll_x`). |
| HOST-329 | [world_actors](329_world_actors/README.md) | `eng/scene/world.hpp` (actores): `reset_actors`/`add_actor` con representación elegida, acceso por `ActorId` y `emit` al `FramePlan` (jobs de BOB). |
| HOST-335 | [sprite_actor](335_sprite_actor/README.md) | Descriptor único de objeto: `Sprite`↔`Visual`/`ActorDesc` (`actor_desc_from_sprite`); `Sprite` declara `sheet_bytes`/`mask_bytes` y `Visual` transporta frames. |
| HOST-336 | [world_layers](336_world_layers/README.md) | `eng/scene/world.hpp`: contenido de capa (actores vs **tilemap** vía `TileLayer`), `add_tile_layer`/`kind`/`is_tilemap` (F4b). |
| HOST-337 | [layer_plan](337_layer_plan/README.md) | `eng/scene/world.hpp`: regiones con **técnica genérica** (modo `SceneMode` × scroll `ScrollKind` + `region_cost`) y capa declarativa; «la capa pide, el planner dispone» (F4c-modelo). |
| HOST-343 | [scroll_plan](343_scroll_plan/README.md) | `eng/scene/scroll_plan.hpp`: scroll adaptativo — degrada `CopperSplit→CopperRing→Fine` por Copper y estima memoria de la ventana (F7.3). |
| HOST-345 | [region_plan](345_region_plan/README.md) | `eng/scene/scroll_plan.hpp`: `plan_region` — elige el scroll efectivo de una `WorldRegion` por presupuesto (Copper/Chip) con coste y memoria (F4c/decisión). |
| HOST-346 | [scroll_ring](346_scroll_ring/README.md) | `eng/scene/scroll_plan.hpp`: geometría del anillo de scroll (`scroll_ring`) y bandas cruzadas (`ring_crossed`) — base de los drivers con guardas (F7.3). |
| HOST-347 | [ring_split](347_ring_split/README.md) | `eng/scene/scroll_plan.hpp`: `ring_split` — split vertical del anillo (vista cruza el final); base del materializador XYUnlimited/CopperSplit (F7.3). |
| HOST-354 | [scene_facade](354_scene_facade/README.md) | `eng/scene/display.hpp` (display declarativo + efectos sobre Copper) y `eng/scene/bobs.hpp` (`BobLayer`/`BobActor`) — el juego no nombra registros ni `BlitJob`. |
| HOST-355 | [fast_bobs](355_fast_bobs/README.md) | `eng/scene/bobs.hpp::FastBobLayer`: Fast BOBs (copia con padding `$F0`) con degradación a clear + cookie-cut `$CA` por movimiento excesivo o solape. |
| HOST-356 | [raster_layout](356_raster_layout/README.md) | `eng/scene/display.hpp::RasterLayout`: pantalla por **bandas** (DPF 3+3 + franja de 0 planos para copper chunky) sobre `ModeSwitchZone`. |
| HOST-390 | [ring_camera](390_ring_camera/README.md) | `eng/scene/virtual_scene.hpp::Camera2D::reset_ring`: cámara **toroidal** (posición en `[0, period)` por envoltura X/Y, vs. `reset` acotada que recorta). |
| HOST-391 | [sprite_scene](391_sprite_scene/README.md) | `eng/api/sprites.hpp::SpriteScene`: fachada de sprites de nivel A (alta de `ActorDesc` + `emit` → HW sprites + BOB fallback) — F7.7. |
| HOST-405 | [scene_plan](405_scene_plan/README.md) | Planner (etapa 1 §7): `eng/scene/plan.hpp` — `ScenePlan`/`LayerPlan` (`Role`+`Placement`+`ScrollPlan`) y `choose_strategy` (`Single`/`Dpf`/`Bands`/`Unsupported`). |
| HOST-406 | [dpf_plan](406_dpf_plan/README.md) | Planner (etapa 2 §7): `eng/scene/dpf_plan.hpp` — `apply_dpf_plan`: siembra geometría/paleta/roles del DPF en `XlimitedSceneConfigT` desde un `ScenePlan`. |
| HOST-407 | [band_plan](407_band_plan/README.md) | Planner (etapa 3 §7): `eng/scene/band_plan.hpp` — `plan_bands`: valida el layout de bandas (split-screen) y produce los tramos `{top,height,rol}`. |
| HOST-408 | [banded_target](408_banded_target/README.md) | Planner (etapa 4 §7): `eng/scene/banded_target.hpp` — `for_each_band_part`: reparte un rect de pantalla entre bandas (draw **split-aware**). |
| HOST-411 | [raster_plan](411_raster_plan/README.md) | Planner (§7): `eng/scene/raster_plan.hpp` — `plan_raster_layout`: deriva un `RasterLayout` (Single/Dpf/Bands) de un `ScenePlan`; convergencia planner↔bajo nivel. |
| HOST-429 | [composite_actor](429_composite_actor/README.md) | Sprite compuesto (F1): `eng/scene/composite_actor.hpp` — avance de secuencias por ticks (loop/`next`/`finished`), geometría de partes con espejo, hitboxes del frame (o `bounds`), intents de Sprite HW (par *attached* derivado) y BOBs por parte. |
| HOST-430 | [trajectory](430_trajectory/README.md) | Movimiento de juego (F2): `eng/scene/{trajectory,formation,entity_pool}.hpp` — polilínea y ruta Bézier (posición/tangente) genéricas sobre el escalar, oleadas con delay y pool de entidades (spawn/avance/culling/fin). |
| HOST-432 | [composite_scene](432_composite_scene/README.md) | Fachada de sprites compuestos (F1 nivel A): `eng/api/objects.hpp` — alta/estado/`tick`/hitboxes, política de materialización por parte (Sprite HW/BOB), par *attached* cocinado en pool Chip, `present` al Copper y degradación controlada. |
| HOST-435 | [formation_v](435_formation_v/README.md) | Generadores de ola en V (F2.1): `eng/scene/formation.hpp` — `gen_formation_v` (V clásica: simetría, delays hacia las puntas, apertura en Y, `open_down`) y `gen_formation_v_sine` (brazos con trayectorias en espejo); genéricos sobre el escalar (`s32`/`float`) y bordes de buffer. |
| HOST-438 | [rope_mechanisms](438_rope_mechanisms/README.md) | Mecanismos de escena F6: `eng/scene/rope.hpp` (cuerda/puente verlet, contacto de actor) y `eng/scene/mechanisms.hpp` (muelle comprimible, catapulta carga/disparo, puerta deslizante, destructible y caja sólida AABB) — genéricos sobre el escalar (`s32`/`float`/`s16`). |
| HOST-485 | [sprite_director](485_sprite_director/README.md) | Fachada por intención `eng/scene/sprite_director.hpp`: `VisualId`/`SceneAssets`, `SpriteHint`, simple+compuesto con ledger compartido, attached/tira/política BOB, gap de 1 línea, `BandPalette` con `top + scroll_y`, `SpriteLoadReport` unificado y `evaluate_static` en `constexpr`. |
| HOST-491 | [cpu_actor](491_cpu_actor/README.md) | Actor CPU (`scene/actor_store.hpp` + `graphics/cpu_blit.hpp`): `force_cpu`, copia planar 16-bit con X no alineada, `ClearRect`/`CookieCut` y reporte `cpu` en `SpriteDirector`. |
| HOST-492 | [playfield_layer](492_playfield_layer/README.md) | Capa PF (`scene/playfield_layer.hpp`): planificación DPF/PF2 como región (`Layer`/`ScenePlan`), no como actor; rechazo sin DPF o con PF ocupado. |
| HOST-497 | [sprite_bank](497_sprite_bank/README.md) | `SpriteBank` (DATA Chip prestada y configuración por slot), parcheo POS/CTL y `SpriteDirector::set_position`. |
| HOST-503 | [arc_path](503_arc_path/README.md) | **ArcPath**: distancia acumulada Q8, muestreo en vertices, interpolacion subpixel y recorte fuera de rango. |
| HOST-523 | [animation_timing](523_animation_timing/README.md) | graphics::Animation + scene::actor_tick: frames por ticks de juego, offset de frame y loop. |
| HOST-524 | [kinematic_motion](524_kinematic_motion/README.md) | Componentes reutilizables `eng/scene/kinematic.hpp` (`KinematicBody`/`move_kinematic`/`probe_contact`), `eng/field/tile_box_query.hpp` (`TileBoxQuery`), `core/util/action_buffer.hpp` y `frame_timer.hpp`; receta de plataformas compuesta en el consumidor. |
| HOST-529 | [projectile_pool](529_projectile_pool/README.md) | `scene/projectile_pool.hpp`: `ProjectilePool<S, Capacity>` fijo, vida por ticks, reciclaje, `release`, rechazo al llenarse y patrones por tabla (`emit_directions`/`emit_fan`) con `s16` y `float`. |
| HOST-530 | [wave_director](530_wave_director/README.md) | `scene/wave_director.hpp`: `WaveDirector<MaxWaves>` con tabla `WaveDef`, intervalos, catch-up de ticks, `reset`, oleadas vacías y límite de capacidad. |
| HOST-531 | [shot_pattern](531_shot_pattern/README.md) | `scene/shot_pattern.hpp`: `emit_pattern` con `Single`/`Spread3`/`Spread5`/`Ring8`/`Ring16`/`Spiral` sobre tabla Q8 de 16 direcciones, `s16` y `float`, `ShotRequestQueue` (`request_emit`/`flush`) y truncado por capacidad. |
| HOST-532 | [player_state](532_player_state/README.md) | `scene/player_state.hpp`: `TimedUpgrade<MaxLevel, DurationTicks>` (niveles, expiración, permanente, tope) y `ScoreBoard` (score, récord, commit, load_high, reset). |
