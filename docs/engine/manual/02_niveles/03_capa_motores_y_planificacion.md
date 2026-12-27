# Capa 3 — Motores y planificación del API

Esta capa es la que **materializa** las intenciones del contrato D: elige estrategia de composición, motores de escenario, sprites, HUD, audio y memoria. El juego no la nombra; la usan los hosts de la [capa 2](02_capa_runtime_y_hosts.md) y los adaptadores de assets. Si una necesidad del juego obliga a bajar hasta aquí, la solución de esa capa es una abstracción nueva del engine, no plomería en el juego.

```
Intención D                      Resolvedor / selector                     Motor concreto
----------------------------     -------------------------------------     -----------------------------------------
BackgroundLayer                  resolve_background_layer + EffectCaps     BitmapStage, FlatScrollLayer, TilemapWorld,
  SplitPlayfield /                                                         DpfWorld, XlimitedScene, FineScroll
  HardwareFineScroll /
  CpuBlit / None

Screen + Scene                   ScenePlan / composición planar            Surface, DrawTarget, Blitter/Copper
SpriteLayer / Sprite             SpriteDirector / SpriteBank               sprites HW o BOB según plan
FrameEffects / BackgroundGradient palette/copper/raster plans             cambios de paleta por línea/bandas/CPU
Audio por nombre                 GameAudio + AudioConfig                   AudioSystem, Ptx/P61, SfxMixer
HUD incremental                  HudStrip / HudTextRow                     franja o sprites
```

## 1. Resolución de intenciones portables

El vocabulario de capacidades es `EffectCaps` (`engine/include/eng/graphics/palette.hpp:199`) y `EffectSupport`/`resolve_effect_support` (`palette.hpp:220`). El resolvedor de capas es `resolve_background_layer(layer, caps, free_planes)` ([game_api_types.hpp](../../../../engine/include/eng/api/game_api_types.hpp) `:428`).

| Estrategia (`BackgroundStrategy`) | Condición de selección | Significado | Motor / técnica en Amiga |
|---|---|---|---|
| `SplitPlayfield` | `caps.hardware_scroll` y `free_planes >= 1` | La capa va en un playfield propio con scroll hardware. | DPF/Xlimited (`DpfWorld`, `TilemapWorld`, `XlimitedScene`). |
| `HardwareFineScroll` | Hay scroll hardware, no hay plano libre y `parallax_shift == 0` | Scroll fino sobre el playfield existente, solo a 1:1. | `BitmapStage`/`FlatScrollLayer` con `BPLCON1`/DDF. |
| `CpuBlit` | No hay scroll hardware o no cabe la estrategia ideal, pero `caps.framebuffer` | Copia/ventana por Blitter o CPU; `BackgroundPlan::approximated = true`. | `Screen::bitmap`/bucle de capas. |
| `None` | La capa no es válida o no hay forma de representarla | Omisión segura; `approximated = true`. | — |

`resolve_background_layer` no conoce Copper, Blitter ni VDP: solo decide estrategia y degradación. Las capacidades por máquina están en `engine/include/eng/platform/{atari_st,megadrive,neogeo}/effect_caps.hpp`; sus backends reales no existen todavía en este repo y el perfil queda fijado por tests (`tests/host/contract/543_platform_effect_caps`). La tabla de capacidades y la convivencia con `run_game` están en [display-hosts.md](../../../engine/architecture/display-hosts.md).

## 2. Motores de escenario

| Motor | Cabecera | Estrategia | Interfaz pública relevante | Consumidor de referencia |
|---|---|---|---|---|
| `BitmapStage<Backend>` | [field/bitmap_stage.hpp](../../../../engine/include/eng/field/bitmap_stage.hpp) `:27` | `Single`: bitmap de mundo + HUD opcional | `config()`, `hud_config()`, `field()`, `hud()`, `begin(app, plan)`, `set_camera(x, y)`, `sprite_context()`, `set_sprite_placements()`, `attach_sprite_plan()`. | `ScrollStageHost` sin DPF, demo 227. |
| `FlatScrollLayer<Backend>` | [field/flat_scroll_layer.hpp](../../../../engine/include/eng/field/flat_scroll_layer.hpp) `:74` | Implementación de `BitmapStage`: playfield interleaved, compositor de doble buffer de Copper y `HudStrip`. | `begin(memory, backend)`, `frame(backend)`, `set_camera`, `field().bitmap()`, `hud()`. | demo 227 vía `BitmapStage`. |
| `TilemapWorld` | [scene/tilemap_world.hpp](../../../../engine/include/eng/scene/tilemap_world.hpp) `:40` | `Single`/`Dpf`: tiles con cámara acotada, capa de scroll y actores. | `begin(app, plan)`, `set_camera(x, y)`, `world_width()`, `world_height()`, `add_actor`, `move_actor`, `advance_animations`. | `228_parallax_stage` (DPF), `500_caverna`. |
| `DpfWorld` | [scene/dpf_world.hpp](../../../../engine/include/eng/scene/dpf_world.hpp) `:81` | DPF: BG con scroll, capa FG y actores (`SpriteDirectorPass`). | `config()`, `scene()`, `director()`, `layer()`, `pass()`, `begin(app)`, `set_camera`, `add_actor`, `move_actor`. | `500_caverna`. |
| `XlimitedScene` | [field/xlimited_scene.hpp](../../../../engine/include/eng/field/xlimited_scene.hpp) `:446` | Anillo/patch (Single, Dual, DPF, Path). | `begin(memory, cfg)`, `fill`, `pre_scroll`, `update`, `patch_animations`, `compose`, `install`, `takeover`, `set_raster`, `sprite_context`. | demos 202/212. |
| `FineScroll` | [api/effects/fine_scroll.hpp](../../../../engine/include/eng/api/effects/fine_scroll.hpp) `:32` | `HardwareFineScroll`: `BPLCON1` 0..15 + DDF adelantado y blits de desplazamiento/columna. | `attach(Config)`, `bplcon1()`, `ddfstrt()`, `step()`, `shift_job()`, `column_job()`. | demos de tile scroll. |

`ScrollStageHost` es el selector de esta capa para el contrato D: sin hook de juego elige `BitmapStage`/`FlatScrollLayer` para la primera capa; si el juego define `stage_begin_dpf(app)`, le cede el motor DPF (`m_dpf = true`) y no materializa capa. `228_parallax_stage` es el ejemplo real: declara dos `BackgroundLayer` (`far` con `parallax_shift = 1`, `near` 1:1) y en `stage_begin_dpf` configura `TilemapWorld` con `ScenePlan<2>` (`Background` + `Foreground`) y `dpf.parallax_x = true`, `parallax_x_div = 2`. Ver [main.cpp](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp) y la explicación de contrato en [display-hosts.md](../../../engine/architecture/display-hosts.md).

### 2.1 Selección de motores y plano del frame

- **Escena planar (`run_game`)**: `App` posee la escena planar y `Screen`/`Stage` resuelven el dibujo contra su `DrawTarget`; `App` planifica los trabajos, los ejecuta y publica en el VBlank. Las costuras son `bind_scene` (`game.hpp:760`), `screen()` (`game.hpp:1296`) y `present()` (`game.hpp:1329`).
- **Escenario (`run_stage_game`)**: `App::bitmap_stage()` (`game.hpp:911`) arranca el motor de una capa; `App::pump_scroll_layers()` y `pump_sprite_passes()` (llamados por el `App` en el VBlank) avanzan las capas registradas. `App::add_background_layer`/`draw_background_layers` (`game.hpp:1258`, `:1268`) son el fallback `CpuBlit` del camino planar.
- **Layout del contrato D**: `run_game` y `run_stage_game` fijan `GameDisplay::layout = Interleaved` antes de `run_demo`; los sprites cookie-cut usan hoja par interleaved. El layout `Contiguous` sigue disponible para composiciones de bajo nivel que lo declaren.
- **Presupuesto de bus**: `GameDisplay::bus` es validado por `App::start()`; el modelo de bus y sus franjas están en [BUS_BUDGET.md](../../../engine/architecture/BUS_BUDGET.md).

## 3. Sprites, objetos y HUD

| Pieza | Cabecera | Papel |
|---|---|---|
| `SpriteBank` | [scene/sprite_bank.hpp](../../../../engine/include/eng/scene/sprite_bank.hpp) `:19` | Aloja las hojas de sprites cocinadas del manifiesto. |
| `SpriteDirector` | [scene/sprite_director.hpp](../../../../engine/include/eng/scene/sprite_director.hpp) `:90` | Planifica y emite los actores de una escena/world como sprites o BOB; lo usa el camino de escenario y la demo de referencia 227/500. |
| `SpriteDirectorPass` | [scene/sprite_pass.hpp](../../../../engine/include/eng/scene/sprite_pass.hpp) `:111` | Pasada de sprites ligada a `App` (`add_sprite_pass`, `game.hpp:968`). |
| `SpriteLayer` / `Actor` | [game_api_types.hpp](../../../../engine/include/eng/api/game_api_types.hpp) `:79`, `:90` | Vocabulario D para listas fijas de hasta 32 actores; `Screen::bobs` emite la capa. |
| `HudStrip` / `HudTextRow` | [hud/strip.hpp](../../../../engine/include/eng/hud/strip.hpp) `:101`, `:191` | Franja de HUD y actualización incremental por celdas de 16 px; el HUD caliente debe usar delta, no `clear`+`apply` por evento. |
| `CanvasPlayfield` | [field/canvas_playfield.hpp](../../../../engine/include/eng/field/canvas_playfield.hpp) `:16` | Lienzo planar interleaved sin tiles para HUD/fondo estático; `begin`/`clear`/`draw`. |

El juego D pinta su HUD con sprites pre-renderizados (`700_arkanoid`: `texts`, `digits`) o usa `HudTextRow` en la capa de motores cuando el patrón es de la demo de escenario (`227_platform_nav_level`). Reglas de coste y capacidades en [HUD_SYSTEM.md](../../../engine/architecture/HUD_SYSTEM.md) y [OBJECT_SYSTEM.md](../../../engine/architecture/OBJECT_SYSTEM.md).

## 4. Audio de juego

El contrato D solo usa nombres; esta capa traduce nombre → módulo/muestra → canal.

| Componente | Cabecera | Papel |
|---|---|---|
| `AudioMode` / `AudioConfig` | [audio/audio_mode.hpp](../../../../engine/include/eng/audio/audio_mode.hpp) `:22`, `:61` | Perfil de canales. `AudioMode::Game` reserva AUD1–AUD3 para música Protracker/P61 y AUD0 para el mezclador de SFX; `MusicOnly` evita el IRQ del mezclador. |
| `AudioSystem` | [audio/audio_system.hpp](../../../../engine/include/eng/audio/audio_system.hpp) `:69` | Orquesta música, mixer y reloj de audio del backend. |
| `PtPlayer` / `P61Player` | [audio/music_player.hpp](../../../../engine/include/eng/audio/music_player.hpp) `:282`, `:126` | Reproducción de módulos Protracker (.mod) y P61. |
| `SfxMixer` | [audio/sfx_mixer.hpp](../../../../engine/include/eng/audio/sfx_mixer.hpp) `:218` | Mezclador software de SFX sobre AUD0; coste medido con CIA-A Timer B. |
| `GameAudio` | [audio](../../../../engine/include/eng/audio) (backend) | Aplica `SfxSpec` (cooldown, prioridad, máximo de instancias, ducking) y poda por frame. |

`GameApiHost::init` y `ScrollStageHost::init` llaman a `app.audio_init(audio_config_for(AudioMode::Game))` antes de `game.init`; el juego solo llama a `define_sfx`/`play_sfx`/`play_music`/`stop_music`. El reloj de microsegundos del mini-SO usa CIA-A Timer B (ver [MINI_OS_TIME.md](../../../engine/architecture/MINI_OS_TIME.md)) y el tamaño del buffer del mixer se justifica en [GAME_AUDIO.md](../../../engine/architecture/GAME_AUDIO.md) y [AUDIO_MIXER.md](../../../engine/architecture/AUDIO_MIXER.md).

## 5. Memoria, assets y planificación de trabajos

- **Memoria tipada por banco:** el `MemoryManager` del backend separa Chip, Slow y Fast; los buffers que el hardware lee por DMA se reservan con `Block<Tag, MemoryKind::Chip>`/`ChipView<Tag>` y no se convierten en `Span` agnóstico. El detalle está en [MEMORY_MODEL.md](../../../engine/architecture/MEMORY_MODEL.md) y [INTERNAL_TYPE_SYSTEM.md](../../../engine/architecture/INTERNAL_TYPE_SYSTEM.md).
- **Assets cocinados:** el manifiesto generado registra `tilemap`, `sprite`, `music`, `sample`, `palette` y `bitmap`; `GameAssets` adapta las consultas por nombre al registro del backend. Los generadores y el formato de manifiesto viven en `tools/` y se enlazan desde [referencia de assets](../04_referencia/api/assets.md).
- **Plan del frame:** los motores generan trabajos (blits, cambios de Copper, copias C2P, composición de bandas) que `App` ejecuta y publica en el VBlank. Las reglas de coherencia de registros y presupuesto están en [DISPLAY_COMPOSITION.md](../../../engine/architecture/DISPLAY_COMPOSITION.md), [COHERENCIA_DE_SETUP.md](../../../engine/architecture/COHERENCIA_DE_SETUP.md) y [BUS_BUDGET.md](../../../engine/architecture/BUS_BUDGET.md).
- **Degradación:** `EffectCaps` + `BackgroundPlan::approximated` permiten bajar calidad de forma explícita (por ejemplo, `CpuBlit` cuando no hay scroll hardware) sin cambiar el contrato D. Una capa que resolvería a `None` se rechaza en `StageApp::add_background_layer` (`game_stage_runtime.hpp:233`).

## 6. Qué se puede usar desde un juego o demo avanzada

| Intención | Cabeza de capa | Cuándo bajar aquí |
|---|---|---|
| Aportar un motor DPF concreto | `stage_begin_dpf(app)` + `TilemapWorld`/`DpfWorld` | Cuando el juego necesita controlar mapa, tiles y actores de un escenario DPF (228, 500). |
| Usar el escenario bitmap sin DPF | `BackgroundLayer` + `run_stage_game` | Cuando basta una capa de mundo con scroll y no se necesita `Screen`. |
| Controlar el HUD incremental | `eng::hud::HudTextRow`, `HudStrip` | Cuando el HUD cambia cada frame y los sprites pre-renderizados no bastan. |
| Ajustar el audio por perfil | `audio_init(AudioConfig)`, `AudioMode::MusicOnly` | Cuando el juego no usa SFX o necesita canales distintos. |
| Escribir un motor o efecto nuevo | `eng/field`, `eng/scene`, `eng/graphics` | Cuando falta una abstracción que varios juegos necesitan; se añade al engine, no al juego. |

Volver a [API completo de intenciones](01_api_completo_de_intenciones.md), [runtime y hosts](02_capa_runtime_y_hosts.md), [plataforma y backend](04_capa_plataforma_y_backend.md) o [niveles de abstracción](README.md).
