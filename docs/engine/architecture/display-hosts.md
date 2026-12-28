# Hosts de display portable: contrato de escenario D (`StageSurface`/`StageGame`)

Contrato de la costura entre el contrato D de juego y los motores de escenario de scroll/DPF del engine (`BitmapStage`, `FlatScrollLayer`, `TilemapWorld`, `DpfWorld`, `XlimitedScene`, `FineScroll`). Completa [PORTABLE_INTENTS.md](PORTABLE_INTENTS.md) y el [ROADMAP_DISPLAY_PORTABLE.md](../../guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md): el juego declara intención (`BackgroundLayer`, `BackgroundGradient`, `FrameEffects`) y el host de escenario la resuelve con el motor de la máquina; no se reescribe `App` ni se añade despacho virtual.

```text
  Juego D planar (700, 500, ...)              Juego D de escenario (nuevo)
        run_game(game, display)                     run_stage_game(game, display)
                │                                            │
                ▼                                            ▼
      PlanarGameHost (GameApiHost)                  ScrollStageHost (F1)
      App::start() + escena planar                  App + BitmapStage / TilemapWorld / DpfWorld / XlimitedScene
      Screen + present()                            StageSurface + BackgroundLayer + SpriteLayer/HUD
                │                                            │
                └──────────── intención portable ────────────┘
                  BackgroundLayer → resolve_background_layer → SplitPlayfield /
                  HardwareFineScroll / CpuBlit / None (aprox. declarada)
```

## 1. Costuras reales de `App`

`App` (`engine/include/eng/api/game.hpp`) ya convive con el camino planar y con motores de escenario; lo que no expone es una fachada de juego de escenario que los unifique.

| Costura | Dónde | Qué hace | Referencia |
|---|---|---|---|
| `bind_scene` | `game.hpp:760` | Liga la escena planar propietaria (`Scene`); `screen()`/`present()` la usan. | 700, 500 |
| `own_world<T>` / `own<T>` | `game.hpp:842` / `game.hpp:866` | Construye y posee un objeto grande sin heap ni pila (almacén estático por tipo o Fast/Slow); `~App` lo destruye. | 500 (`TilemapWorld`), presenters |
| `bitmap_stage()` | `game.hpp:910` | Expone el `BitmapStage<Backend>` propiedad del `App`; el juego configura `config()`/`hud_config()` y llama `begin(app, plan)`. | 227 |
| `add_scroll_layer(layer)` | `game.hpp:921` | Arranca la capa (`ScrollLayer<Backend>`) con memoria y backend del `App` y la conduce cada frame. | 227, 500, 202/212 |
| `add_scroll_layer(layer, role, placement)` | `game.hpp:967` | Además la añade al `ScenePlan` del `App`, del que sale la estrategia de composición. | 227 |
| `add_sprite_pass(pass)` | `game.hpp:956` | Arranca y conduce la pasada de sprites antes que las capas de scroll (placements y plan de BOB listos). | 227 |
| `scene_layout(out)` | `game.hpp:999` | Deriva el `RasterLayout` de las vistas de banda de las capas registradas y la estrategia del plan. | planners |
| `takeover()` | `game.hpp:1159` | Instala la copperlist de la escena planar (`Scene`+`DrawTarget`); sin escena no hace nada. | 700 |
| `set_fine_scroll(pixels)` | `game.hpp:1173` | Retardo de `BPLCON1` (0..15) aplicado en el VBlank siguiente sobre la escena planar. | demos de scroll |
| `add_background_layer(layer)` | `game.hpp:1257` | Registra hasta 4 `BackgroundLayer` (intención D de capa con scroll/parallax). | contrato D |
| `draw_background_layers()` | `game.hpp:1267` | Ejecuta las capas registradas antes del render del juego: hoy `CpuBlit` por `Screen::bitmap`; omite `SplitPlayfield` (`game.hpp:1279`). | `GameApiHost::render` |
| `screen()` / `present()` | `game.hpp:1295` / `game.hpp:1328` | Contexto de dibujo de la escena planar y publicación (plan de Blitter, commit, swap). | 700, 500 |
| `pump_sprite_passes()` / `pump_scroll_layers()` | `game.hpp:1507` / `game.hpp:1515` | Avance por frame de pasadas y capas registradas (el `App` es el único que conoce su orden). | todas |
| `on_vblank` | `game.hpp:1584` | Aplica en el VBlank las peticiones armadas (`set_fine_scroll`, paleta, `FrameEffects`) y avanza capas. | todas |
| `FrameHooks` | `game.hpp:346` | Ganchos `before_update`/`after_update`/`after_render` con contexto opaco; los usa `GameApiHost` para input y overlay de host. | contrato D |

Lo que `App` **no** ofrece: un `StageSurface` ni un `run_stage_game`, ni un host que posea `TilemapWorld`/`DpfWorld`/`XlimitedScene` con la misma pila de escenas/input/audio que `GameApiHost`. La ausencia es de fachada, no del motor.

## 2. Qué ofrece cada motor de escenario

| Motor | Cabecera | Estrategia / técnica | Interfaz pública relevante | Consumidor de referencia |
|---|---|---|---|---|
| `BitmapStage<Backend>` | `engine/include/eng/field/bitmap_stage.hpp:27` | `Single`: una capa a banda completa (mundo bitmap + HUD opcional). | `config()`, `hud_config()`, `field()`, `hud()`, `begin(app, plan)`, `set_camera(x,y)`, `sprite_context()`, `set_sprite_placements()`, `attach_sprite_plan()`. | demo 227 |
| `FlatScrollLayer<Backend>` | `engine/include/eng/field/flat_scroll_layer.hpp:74` | Implementación de `BitmapStage`: `FlatScrollPlayfield` interleaved, compositor de doble buffer de Copper y `HudStrip`. | `begin(memory, backend)`, `frame(backend)`, `set_camera`, `field().bitmap()`, `hud()`, `debug_patch_hits()`/`debug_full_emits()`. | 227 vía `BitmapStage` |
| `TilemapWorld` | `engine/include/eng/scene/tilemap_world.hpp:40` | `Single`/`Dpf`: mundo de tiles con cámara acotada, capa de scroll y actores (`DpfWorld`/`SpriteDirector`). | `begin(app, plan)`, `set_camera(x,y)`, `world_width()/world_height()`, `add_actor`, `move_actor`, `advance_animations`. | `games/500_caverna` |
| `DpfWorld` | `engine/include/eng/scene/dpf_world.hpp:81` | DPF: BG con scroll + capa FG + actores (`SpriteDirectorPass`). | `config()`, `scene()`, `director()`, `layer()`, `pass()`, `begin(app)`, `set_camera`, `add_actor`, `move_actor`. | `500_caverna` (variante DPF) |
| `XlimitedScene` | `engine/include/eng/field/xlimited_scene.hpp:446` | XLimited (anillo/patch) con variantes `Single`/`Dual`/DPF/`Path`. | `begin(memory, cfg)`, `fill`, `pre_scroll`, `update`, `patch_animations`, `compose`, `install`, `takeover`, `set_raster`, `sprite_context`. | demos 202/212 |
| `FineScroll` | `engine/include/eng/api/effects/fine_scroll.hpp:32` | `HardwareFineScroll`: `BPLCON1` (fine 0..15) + `DDFSTRT` adelantado y blits de desplazamiento/columna entrante. | `attach(Config)`, `bplcon1()`, `ddfstrt()`, `step()`, `shift_job()`, `column_job()`. | drivers de tile scroll |
| `CanvasPlayfield` | `engine/include/eng/field/canvas_playfield.hpp:16` | Lienzo planar interleaved sin tiles (HUD/fondo estático). | `begin`/`clear`/`draw` sobre `Surface`. | HUD de 227/700 |

El vocabulario de intención vive en `engine/include/eng/api/game_api_types.hpp`: `BackgroundLayer` (`:370`), `BackgroundStrategy` (`:411`), `BackgroundPlan` (`:419`) y `resolve_background_layer` (`:428`). El resolvedor elige `SplitPlayfield` si hay scroll hardware y ≥1 plano libre, `HardwareFineScroll` si la capa es 1:1, `CpuBlit` si hay framebuffer (aproximado) y `None` en otro caso. `App::effect_caps()` (`game.hpp:1240`) consulta las capacidades del backend si las expone.

## 3. Contrato D de escenario

`StageSurface` (`engine/include/eng/api/game_api_types.hpp:455`) es el tipo de valor que el host de escenario expone al juego: `width`/`height` (ventana visible en píxeles), `camera_x`/`camera_y` (origen de la ventana en píxeles de mundo) y `planes` (planos del campo visible). `valid()` exige ancho múltiplo de 16, alto positivo y al menos un plano, la misma alineación que `BackgroundLayer`.

**Decisión de tipo:** `StageSurface` es un tipo nuevo y no reutiliza `Screen`. `Screen` es el contexto de dibujo de la escena planar (`Scene`/`DrawTarget` ligados por `App::bind_scene`) y no representa un bitmap de mundo con scroll ni la cámara de un motor DPF/Xlimited; forzar `Screen` sobre un stage mezclaría dos dueños de display y dos ciclos de presentación. El juego de escenario no dibuja con `Screen`: declara `BackgroundLayer`, mueve la cámara y coloca actores/HUD con el vocabulario de escenario. Si en el futuro se quiere primer plano D sobre un playfield de scroll, se hace con una capa D de actores/tiles sobre el mundo (`World`/`SpriteLayer`), no con `Screen`.

`StageGame` es el mismo *duck typing* que `run_game`: `init(auto& app)` obligatorio; `update(auto& app)` y `render(auto& app)` opcionales. El `app` del host de escenario expone `surface()` (`StageSurface`), `add_background_layer(BackgroundLayer&)`, `input()` (`eng::Input`), `assets()` (`GameAssets`), audio por nombre (`define_sfx`/`play_sfx`/`play_music`/`stop_music`) y `effect_caps()`; no expone `screen()` ni `present()`.

`run_stage_game(game, display)` (`engine/include/eng/api/game_api_runtime.hpp:418`) tiene la misma firma que `run_game` (`Game&`, `const GameDisplay&` → `int`) y se elige en compilación: en Amiga conduce el `ScrollStageHost` de la plataforma; en host/contrato ejecuta `detail::kHostContractFrames` frames. La definición y el host viven en `engine/include/eng/api/game_stage_runtime.hpp` (sección 4) y no alteran `run_game` ni el camino planar.

### Reglas de convivencia con `run_game`

- Una unidad de juego declara **un** arranque: `run_game` (escena planar con `Screen`) o `run_stage_game` (escenario con `StageSurface`). No se llama a ambos ni se mezclan `Screen` y stage en la misma escena.
- `GameDisplay` es común: geometría, paleta, capacidades y presupuesto de bus se declaran igual; el host de escenario toma viewport/planos/paleta de su `ScenePlan`/configuración de motor, no de `Screen`.
- `BackgroundLayer` es la única declaración de capas de fondo con scroll; el host aplica `resolve_background_layer` con las `EffectCaps` del backend y los planos libres. Orden de degradación: `SplitPlayfield` → `HardwareFineScroll` (solo 1:1) → `CpuBlit` → `None`, marcando `approximated` en `BackgroundPlan`.
- Los motores existentes se envuelven, no se reescriben: takeover, doble buffer, `pump_scroll_layers`, `on_vblank` y Copper siguen siendo del motor (`BitmapStage`/`FlatScrollLayer`/`TilemapWorld`/`DpfWorld`/`XlimitedScene`); el host solo conduce su ciclo de vida y traduce la intención D.
- El host planar (`GameApiHost` + `App::draw_background_layers`) conserva `CpuBlit` como fallback y omite `SplitPlayfield` mientras no haya takeover de escenario: para `SplitPlayfield`/`HardwareFineScroll` se usa `run_stage_game`.
- Los juegos existentes (700 planar; 500/227/202/212 con sus motores) no cambian.

## 4. Puertos y frontera de plataforma

El host de escenario es estático por backend (`template <class Backend>`), sin `virtual`, heap ni despacho dinámico: el `App` concreto se instancia en el `main`/bootstrap y el host lo recibe como plantilla. Cada plataforma implementa su `ScrollStageHost` y declara `EffectCaps`; el núcleo común (resolución de estrategia, degradación, orden de capas y reglas de convivencia) vive en el contrato D y se prueba en host con mocks. Las variantes Atari ST (Shifter + paleta CPU), Mega Drive (VDP planos A/B/CRAM) y Neo Geo (fix layer/sprites/paletas por línea, sin framebuffer) traducen la misma intención `BackgroundLayer`/`BackgroundGradient`/`FrameEffects` sin cambiar el juego.

### Implementación en `eng/api/game_stage_runtime.hpp` (F1)

`eng::detail::ScrollStageHost<Game>` implementa el host D de escenario:

- `eng::detail::StageApp<AppT, Owner>` es la fachada que recibe el `StageGame`: expone `surface()` (`StageSurface`), `add_background_layer()`, `input()`, `assets()`, `save()`, `request_stop()`, `stop_requested()`, `effect_caps()`, `frame()` y audio por nombre (`define_sfx`/`play_sfx`/`play_music`/`stop_music`); **no** expone `screen()` ni `present()`. El juego puede declarar `prestart(auto& app)` para leer `app.save()` con AmigaDOS vivo; `ScrollStageHost::prestart` lo reenvía antes del takeover. El test `HOST-542` comprueba con conceptos que ese vocabulario está presente y el sustrato planar ausente.
- En **host/contrato** (`!ENG_AMIGA`, `run_stage_game` con `HostBackend`): las `EffectCaps` simuladas (`framebuffer=true`, `hardware_scroll=false`) resuelven `CpuBlit`; el host mantiene un framebuffer simulado (6 planos interleaved sintéticos de 320×256) y `render_host()` copia por CPU la ventana visible de cada capa en orden ascendente de `depth`, con el `effective_scroll_x()` de la capa (parallax incluido). `surface()` devuelve ventana/planos de la capa principal y `camera_x = effective_scroll_x()`.
- En **Amiga** (`ENG_AMIGA`): `run_stage_game` conduce `run_demo(host, resolved, VblankWait::Active)`; el host llama `audio_init(audio_config_for(AudioMode::Game))`, registra el manifiesto generado (`eng_game_register_assets`), instala los ganchos de frame (input de plataforma + overlay de host `HostHud` con la cadencia 60/128 de `GameApiHost`) y, tras el `init` del juego, materializa la capa principal en `app.bitmap_stage()`: configura `world`/`view`/`planes`/`fetch_bytes`/paleta del `GameDisplay`/Copper, arranca con `BitmapStage::begin` (que registra la capa y hace takeover) y copia el bitmap de la capa al bitmap del campo (`copy_layer_bitmap`, interleaved o planar a interleaved). `update` sincroniza `BitmapStage::set_camera(effective_scroll_x())`; el `App::pump_scroll_layers` compone y publica el frame. `run_stage_game` deja el layout del display en `Interleaved` como `run_game`.
- Adaptadores y host **no** tocan `run_game` ni el camino planar. Sonda Amiga mínima (build + READY): `out/tmp/stage_smoke` con `run_stage_game` y una capa 336×16×2 en Chip (build `A500_debug` OK, `run-demo` READY, cámara avanzando por frame).

### Capacidades por máquina (F8)

Los perfiles portables viven en `engine/include/eng/platform/atari_st/effect_caps.hpp`, `megadrive/effect_caps.hpp` y `neogeo/effect_caps.hpp` y son datos `constexpr` + `resolve()` que llaman al mismo `resolve_background_layer` del contrato D:

| Máquina | `palette_patch` | `palette_scanline` | `hardware_scroll` | `framebuffer` | Plano/layer libre por defecto | Fondo 1:1 | Fondo parallax |
|---|---|---|---|---|---|---|---|
| Amiga (OCS/AGA) | sí | sí (Copper) | sí | sí | según capas | `SplitPlayfield`/`HardwareFineScroll` | `SplitPlayfield`/`CpuBlit` |
| Atari ST (Shifter) | sí | no (bandas CPU) | sí | sí | 0 | `HardwareFineScroll` | `CpuBlit` aproximado |
| Mega Drive (VDP) | sí | sí (HBlank/CRAM) | sí | no | 1 (plano B) | `SplitPlayfield` | `SplitPlayfield`; sin plano libre `None` |
| Neo Geo (LSPC) | sí | sí (IRQ/raster) | sí | no | 1 (fix layer) | `SplitPlayfield` | `SplitPlayfield`; sin layer libre `None` |

En Mega Drive y Neo Geo el resolvedor **no** cae a `CpuBlit` (no hay framebuffer): una capa parallax sin plano/layer libre queda en `None` aproximado. Los backends reales de esas máquinas no existen aún en este repo; el perfil y la selección de estrategia están fijados por `HOST-543` y los `ScrollStageHost` de cada máquina reutilizarán su `ScrollPlan`/VDP/LSPC con estes mismos valores.

## 5. Referencias

- [PORTABLE_INTENTS.md](PORTABLE_INTENTS.md): intenciones portables, capacidades y degradación.
- [ROADMAP_DISPLAY_PORTABLE.md](../../guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md): fases F0–F9, ownership de archivos y criterios de cierre.
- [GAME_API_V1_SPEC.md](GAME_API_V1_SPEC.md): contrato D congelado de `run_game` y tipos de juego.
- [DPF_WORLD.md](DPF_WORLD.md) y [PLAYFIELD_SCROLL_ARCHITECTURE.md](PLAYFIELD_SCROLL_ARCHITECTURE.md): motores de escenario y su modelo de playfields.
- Tests host: `tests/host/contract/541_stage_contract` (firmas de `StageSurface`/`run_stage_game` y convivencia), `tests/host/ui/542_scroll_stage_host` (`ScrollStageHost`/`StageApp`, `CpuBlit` simulado, orden de capas) y `tests/host/ui/234_app_screen` (ejecutor de `BackgroundLayer`); perfiles por máquina en `tests/host/contract/543_platform_effect_caps`.


### Actualizacion D v1.2 (703_caverna_stage)

`StageApp::set_tilemap(StageTilemap&)` y `ScrollStageHost::materialize_tilemap` materializan un mundo DPF 3+3 D-only desde dos `Tilemap`/`Palette` de assets (320x208, 16x16, anillo 240) con `TilemapWorld`/Xlimited interno; `games/703_caverna_stage` valida el corte con assets de 500 y `tools/check/game-quality-gate.sh` (49,92 fps, 6/6, live capture, motion/VLM). Es el primer corte de la migracion D de 500; actores/HUD/audio quedan pendientes. `games/702_scroll_stage` es el consumidor D-only de F1 (`BackgroundLayer` + `FlatScrollLayer`, sin copias por frame) y `tools/run/live-capture.mjs` + `tools/check/game-quality-gate.sh` son el gate de calidad asociado.
