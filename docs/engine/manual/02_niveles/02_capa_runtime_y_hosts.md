# Capa 2 — Runtime y hosts del API

La capa de runtime convierte el contrato D (lo que el juego pide) en el ciclo del `App` y del backend. Es la primera capa interna: conoce el tipo del juego por plantilla, posee la pila de escenas, prepara memoria/display/audio y conduce el frame. El juego no incluye estas cabeceras por su cuenta: le llegan a través de `game_api.hpp`.

```
main()
  |
  +-- run_game(game, display) -----------------> GameApiHost<Game> ------+
  |                                                                    |
  +-- run_stage_game(game, display) -----------> ScrollStageHost<Game> -+
                                                                        |
                                                                        v
                                                    App<Backend, Host> (game.hpp:140)
                                                      |  set_display / start
                                                      |  init/update/render + hooks
                                                      |  pila de escenas
                                                      |  audio, entrada, overlay
                                                      v
                                                 Backend (capa 4)
```

## 1. Puntos de entrada

| Punto de entrada | Fichero | Qué hace |
|---|---|---|
| `eng::run_game` | [game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) `:386` | Construye `GameApiHost<Game>`, adapta el display a layout `Interleaved`, llama a `run_demo`/`App::run` y devuelve el código de salida. |
| `eng::run_stage_game` | [game_stage_runtime.hpp](../../../../engine/include/eng/api/game_stage_runtime.hpp) `:576` | Construye `ScrollStageHost<Game>`, adapta el display a `Interleaved` y conduce el escenario. |
| `eng::App<Backend, Host>` | [game.hpp](../../../../engine/include/eng/api/game.hpp) `:140` | Composition root: display, escena planar, hooks, cola de trabajos, memoria, audio, bucle de frames. |
| `eng::amiga::run_demo` | [platform/amiga/entry.hpp](../../../../engine/include/eng/platform/amiga/entry.hpp) | Bootstrap de plataforma: memoria, takeover, espera de VBlank y llamada al host. |

El contrato de cada host es por plantilla y sin despacho dinámico: no hay `virtual`, heap ni RTTI. El objeto de juego se construye en el `main` y debe sobrevivir toda la llamada; el `GameDisplay` se pasa por referencia constante y el host conserva una copia en el `App`.

## 2. `GameApiHost`: escena planar

`GameApiHost<Demo>` ([game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) `:51`) adapta un juego con métodos opcionales `init`, `update` y `render` al ciclo del `App`.

| Fase | Qué hace | Referencia |
|---|---|---|
| Construcción | Guarda la referencia al juego y toma la identidad del `GameDisplay` para el overlay (`name`, `number`, `version_major`, `version_minor`). | `game_api_runtime.hpp:54` |
| `init` | Inicializa el audio con `audio_config_for(AudioMode::Game)` (Amiga), registra el manifiesto generado con `eng_game_register_assets` si existe e instala los ganchos de frame; después llama a `demo.init(app)`. | `game_api_runtime.hpp:76` |
| `update` | Reenvía `demo.update(app)` si existe. | `game_api_runtime.hpp:99` |
| `render` | Dibuja las capas de fondo registradas (`draw_background_layers`) y reenvía `demo.render(app)` si existe. | `game_api_runtime.hpp:107` |
| Overlay de host | `HostHud` se dibuja cada 128 frames, con el primer dibujo a los 60 frames, para no cruzar a UaeLib cada 8 frames (DT-052). | `game_api_runtime.hpp:121` |

En host/contrato (`!ENG_AMIGA`), `detail::HostBackend` ([game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) `:307`) proporciona memoria, audio y assets simulados; `run_game` ejecuta `kHostContractFrames` frames y devuelve 0. Así se validan firmas, pila de escenas, capas y ciclo de vida sin emulador.

El camino Amiga llama a `run_demo` con `VblankWait::Active` y layout `Interleaved`: los sprites cookie-cut de la API D usan hojas par interleaved y se blitean en un job sobre bitplanes intercalados. El juego no elige layout ni backbuffer.

## 3. `ScrollStageHost`: escenario de scroll

`ScrollStageHost<Game>` ([game_stage_runtime.hpp](../../../../engine/include/eng/api/game_stage_runtime.hpp) `:116`) conduce un juego de escenario con `StageApp` (`game_stage_runtime.hpp:50`). Su modelo:

```
init(app)
  |-- audio_init(AudioMode::Game) + manifiesto + hooks    (Amiga)
  |-- game.init(StageApp)
  |-- stage_begin_dpf(app)?  --sí--> motor DPF del juego (m_dpf = true)
  |                         --no--> materializa primera BackgroundLayer
  |                                  sobre BitmapStage / FlatScrollLayer
  v
update(app) -> game.update(StageApp); sincroniza cámara del motor (si no DPF)
render(app) -> game.render(StageApp); en host copia capas por CPU (CpuBlit)
```

| Pieza | Responsabilidad | Referencia |
|---|---|---|
| `StageApp` | Fachada reducida: `surface()`, `add_background_layer()`, `input()`, `assets()`, `effect_caps()`, `frame()`, audio por nombre. No expone `screen()` ni `present()`. | `game_stage_runtime.hpp:50` |
| Tabla de capas | Hasta `kMaxLayers = 4` `BackgroundLayer` no propietarias, con su `BackgroundPlan` resuelto. | `game_stage_runtime.hpp:118`, `:233` |
| Materialización Amiga | Si no hay `stage_begin_dpf`, configura `app.bitmap_stage()` y llama a `BitmapStage::begin(app, plan)`; copia el bitmap de la capa al campo y toma el display. | `game_stage_runtime.hpp:139` |
| Hook DPF | `if constexpr (requires { m_game.stage_begin_dpf(app); })`; si el juego lo implementa, el host no materializa capa y marca `m_dpf = true`. | `game_stage_runtime.hpp:163` |
| Host/contrato | Mantiene un framebuffer simulado y `render_host()` compone las capas en orden de `depth` con `effective_scroll_x()`. | `game_stage_runtime.hpp:300` |

La regla de convivencia está en [display-hosts.md](../../../engine/architecture/display-hosts.md): un juego usa `run_game` (planar) o `run_stage_game` (escenario), nunca ambos en la misma unidad; `GameDisplay` es común y el host de escenario toma la geometría real de su capa/plan.

## 4. `App`: el ciclo que comparten los hosts

`App` ([game.hpp](../../../../engine/include/eng/api/game.hpp) `:140`) es el composition root que usan tanto `run_game` como `run_stage_game` y las demos imperativas.

| Método / miembro | Declaración | Papel en la capa |
|---|---|---|
| `set_display` | `game.hpp:271` | Guarda `GameDisplay` antes de `start()`. |
| `start` | `game.hpp:196` | Valida el display, compone la escena planar, reserva recursos y toma el display; falla con `StartError`. |
| `run` | `game.hpp:164` | Bucle de frames por VBlank (o `frames` acotado en host). |
| `push_scene`, `pop_scene`, `set_scene` | `game.hpp:294`, `:322`, `:332` | Pila de escenas sin heap; la escena de la cima sustituye `update`/`render` del juego. |
| `frame`, `input`, `assets`, `screen`, `present` | `game.hpp:339`, `:364`, `:651`, `:1296`, `:1329` | Servicios del frame para el juego planar. |
| `audio_init`, `play_music`, `stop_music`, `define_sfx`, `play_sfx` | `game.hpp:441`, `:471`, `:487`, `:509`, `:528` | Audio de juego por nombre; no exige el tipo concreto del backend. |
| `effect_caps`, `set_frame_effects`, `pulse_palette`, `set_fine_scroll` | `game.hpp:1241`, `:1216`, `:1195`, `:1174` | Intenciones de efectos que se aplican en VBlank. |
| `frame_budget` | `game.hpp:610` | Informe `FrameBudgetReport` de Blitter, bus, sprites, audio y Chip. |
| `device` | `game.hpp:1154` | Escape agrupado (memoria, Blitter, Copper, raster) para demos de bajo nivel. |
| `bitmap_stage`, `add_scroll_layer`, `add_sprite_pass` | `game.hpp:911`, `:922`, `:968` | Costuras de motores de escenario usadas por `ScrollStageHost` y demos/plataformas. |
| Hooks de frame | `FrameHooks` (`game.hpp:346`) | `before_update`, `after_update`, `after_render`, `on_vblank`; los usan los hosts para entrada, audio y overlay. |

`App` no conoce el contrato D por nombre: recibe un tipo de host con métodos opcionales y lo llama mediante `if constexpr`. Esa es la razón de que el mismo `App` sirva al host planar, al host de escenario, al host de contrato y a las demos que lo usan directamente.

## 5. Frontera y errores

- **Propiedad:** el `main` posee el juego y el display; el host posee capas y estado de runtime; el `App` posee su escena planar y los motores que arranca; el backend posee memoria, display y audio. Nada de esto se copia por valor salvo `GameDisplay` y los handles ligeros (`GameAssets`, `Sprite`, `StageSurface`).
- **Códigos de fallo:** `App::start()` devuelve `Expected<void, StartError>`; `GameApiHost`/`ScrollStageHost` propagan el fallo de arranque y marcan el estado de plataforma (`mark_failed`/`mark_ready`) donde existe. La firma del juego es `init(auto& app)`; un fallo de recurso se expresa devolviendo `false` en los métodos que lo permiten (`add_background_layer`, `stage_begin_dpf`) o dejando el handle vacío.
- **Tiempo:** un `update`/`render` debe caber en un VBlank PAL (50 Hz). El host de overlay evita trabajo de host en caliente y el `App` aplica peticiones de paleta/scroll en el VBlank; el coste y la disciplina están en [METODO_OPTIMIZACION.md](../../../guides/optimization/METODO_OPTIMIZACION.md).
- **Contrato de host/contrato:** sin emulador se ejecuta un número fijo de frames; no sustituye a la validación en Amiga ni a la captura/visión. Las pruebas de referencia son `tests/host/contract/541_stage_contract`, `tests/host/ui/542_scroll_stage_host` y `tests/host/ui/234_app_screen`.

Ver también [GAME_API_V1_SPEC.md](../../../engine/architecture/GAME_API_V1_SPEC.md), [PORTABLE_INTENTS.md](../../../engine/architecture/PORTABLE_INTENTS.md) y [la capa de motores](03_capa_motores_y_planificacion.md). Volver a [niveles de abstracción](README.md) o al [índice del manual](../README.md).
