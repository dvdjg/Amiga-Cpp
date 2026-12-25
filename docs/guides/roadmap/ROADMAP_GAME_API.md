# Roadmap de la fachada de juego (API de juego limpio)
> **Alcance vigente (2026-12-13): A500/OCS.** A1200/AGA no forma parte del cierre activo; se retomará cuando el API y el engine A500 estén maduros. Los perfiles AGA se mantienen documentados como referencia, no como objetivo de la fase.


Estado: **en curso (cierre A500)**. **Dirección vigente:** el plan prioritario para cerrar la API de juego 2D es
[`ROADMAP_API_JUGADOR_V1.md`](ROADMAP_API_JUGADOR_V1.md) (contrato Developer API v1 + juego de referencia
`games/700_arkanoid` + hilos H0–H7); este documento queda como referencia de la fachada existente. §1 (arranque cero-config) y §3 (ocultar composición/escena) cubiertos vía `App::start()` + `GameDisplay` declarativo y `run_demo` (213/227/500_caverna). §2 audio auto-conducido: `App::audio_init/play_music/stop_music/define_sfx/play_sfx` + `GameAudio` en el backend (música P61/Protracker en VBlank, política/ducking por frame, `audio-gate.sh` en Caverna); OctaMED/AHX fuera del cierre A500; sonda CIA-B de coste on-target ejecutada en WinUAE (emulador de confianza, `CAVERNA_CIA_PROBE`). §4 assets: manifiesto con `bitmap/sprite/music/sample/tilemap/palette`, `Assets::load<T>` (`HOST-538`), Caverna con 7 assets sin `INCBIN` en el juego. §5 `Anim` + colisión. §6 pila de escenas (`push_scene/pop_scene/set_scene`, HOST-240). §7: `DpfWorld` (DPF 3+3) y **`playfield::FlatScrollLayer`** (mundo bitmap + compositor + HUD overlay, registrada con `App::add_scroll_layer`; 227 ya no ve el compositor) + `TileScroll`; `eng::TilemapWorld`/`eng::BitmapStage` eligen estrategia `Single`/`Dpf` y cámara con `apply_scene_plan` (`HOST-539`) sin que el juego nombre `DpfWorld`/`FlatScrollLayer`. HUD: `HudStrip::clear` O(bytes) + **`HudTextRow` delta** (`HOST-536`). Presupuesto: `FrameBudgetReport::within_budget()`/`over_budget_flags()` (HOST-494). **Pendientes de cierre**: §9 plantilla/tutorial y migración de 213 a escenas; la geometría runtime se selecciona por `ScrollLadder`/`App::pick_scroll_engine` (HOST-412/413), el `App` posee `BitmapStage` y `TilemapWorld`, 206 usa `App::add_level` (49,88 fps), 000_template mide 49,92 fps y 500_caverna usa cámara con zonas muertas (DT-017/DT-032/DT-052 resueltas).
Origen: revisión honesta de lo que la demo 213 necesita escribir (ver
[`GAME_API_TWO_LEVELS.md`](../../engine/architecture/GAME_API_TWO_LEVELS.md)). El objetivo de este roadmap es que una
persona pueda **cerrar un juego 2D sin bajar al metal**: la "capa A" debe bastar.

## 0. Criterio de éxito: "tu primer juego en 30 líneas"

El contrato contra el que se juzga cada paso es este (hoy **no** compila; es el destino):

```cpp
#include <eng/game.hpp>   // una cabecera: App + Screen + assets + audio + input

struct MyGame {
    void init(eng::App& app) {
        m_hero = app.assets().sprite("hero");          // formato/Chip/alineación: cosa del engine
        app.audio().play_music("level1");              // registra su frame task y arma el DMA solo
        app.input().enable();                          // pad0/teclado
    }
    void update(eng::App& app) {
        if (app.input().left())  m_x -= 2;
        if (app.input().right()) m_x += 2;
        if (app.input().fire())  app.audio().play_sfx("boom");
        m_anim.update();
    }
    void render(eng::App& app) {
        app.screen().cls(eng::Colors::Blue);
        app.screen().text(8, 8, "SCORE 000");
        app.screen().sprite(m_hero, m_anim.frame(), m_x, m_y);
    }
};
ENG_GAME_MAIN(MyGame);
```

Todo lo que hoy **no** sea esto es trabajo de este roadmap: `configure_memory`, `res::load`, `Block<Tag, Chip>`,
`INCBIN`+memcpy, `0x5200`, `os::set_frame_task`, `p61_needs_sample_buffer`, `bob.sheet/width/...`, `#if ENG_AMIGA`.

**Evidencia del gap (port 122, 2026-10).** El efecto de `circles` (círculos concéntricos, original de 46 líneas con libgfx) se escribe en la fachada en **~12 líneas** (`GameDisplay` + `App::start` + bucle de `screen.circle`); el resto del fichero era bootstrap (backend + memoria + `g_eng_run_status`) y HUD. **Resuelto para demos de fachada** con `eng::amiga::run_demo(demo, display)` (`platform/amiga/entry.hpp`): memoria, display declarado imperativamente, `start`, bucle y `probe` del runner los pone el engine; `eng::debug::draw_hud` cubre la franja de nombre+versión+frames. La 122 quedó en ~100 líneas **sin una sola de plomería** (todo es efecto, HUD y comentarios didácticos). Queda pendiente migrar las demos de composición manual y un punto de extensión para perfiles de memoria propios. El detalle conceptual está en el README de `demos/techniques/amiga/effects/122_circles` y en `ROADMAP_API_COHERENCE.md` §2.2/F8.

**Premisa de coste** (canónica en [`CODING_STYLE.md`](../../engine/architecture/CODING_STYLE.md)): el API de juego es
de **coste ~cero en el bucle de animación** — la fachada no añade ciclos por frame; el **setup** (init, carga,
composición) puede ser lento; lo resoluble en compilación se resuelve con C++23 (`consteval`/`constexpr`,
`if constexpr`, `concept`, parámetros `constexpr`).

## 1. Arranque cero-config

- **Problema**: el juego llama `app.configure_memory({96k, 8k, 4k, 0})` y `comp::compose(...)` con `ocs_a500`,
  `SceneResources` y un `BPLCON0` crudo (`comp::display(res, 0x5200)` en 213).
- **Salida**: `App::start()` compone un display declarativo dentro del pool de memoria asignado por el
  composition root. El juego no nombra `SceneResources`, `ocs_a500` ni registros. Perfiles de producto
  A500/A1200 son valores por defecto; el composition root puede suministrar un `MemoryConfig` propio.
- **Política de RAM acordada**: asignar pools de juego desde presupuestos populares conocidos (A500:
  512 KiB Chip + 512 KiB Slow; A1200: 2 MiB Chip), dejando headroom explícito a Exec. Fast RAM no se
  presupone: un integrador que la detecte puede añadirla mediante el perfil personalizado. `AvailMem`
  solo consulta el mayor bloque contiguo antes de `AllocMem`; no reserva memoria ni garantiza que el
  bloque siga libre. `configure_game_memory()` selecciona perfil desde `HwInfo` y limita la reserva
  automática al bloque libre preservando headroom. Demo 214 ejercita selección automática y pasa
  `build -> run -> analyze` en WinUAE/A500. `App::start()` y `GameDisplay` componen y poseen la escena
  sobre un `MemoryManager` preconfigurado por el composition root; HOST-234 cubre éxito, errores tipados,
  reintento, `run(n)` finito y liberación de la escena. L1-001 ejecuta el ciclo completo en WinUAE y
  exige `DMACONR=0` más recuperación del pool Chip tras destruir `App`. HOST-394 valida selección
  automática y preflight puro. AGA/A1200 tiene cobertura host; el runner no ofrece un perfil AGA.

## 1.1 Materializador inicial de capas `World`

- **Alcance implementado**: `App::add_background(id, depth, bounds, color)` añade una capa opaca
  `WorldLayerKind::Fill`; `App` materializa esas regiones antes de `Game::render`, trasladándolas con
  la cámara y recortándolas al viewport. Profundidad ascendente con orden estable: el fondo se compone
  primero y los objetos del juego después.
- **Gate**: HOST-234 verifica cámara, recorte, profundidad y píxeles. Demo 214 usa `World` para limpiar
  el fondo móvil detrás de ambos BOBs y pasa el gate visual de WinUAE.
- **Límites de este hito**: no materializa tilemaps ni bitmap assets y no deduce DPF/planos de varias
  capas. Es un materializador CPU de regiones opacas, no el planner general de escenas.

## 2. Audio auto-conducido (el eslabón con más dolor)

- **Problema**: la música **no se conduce sola**. La 213 hace `app.memory_manager().chip().reserve<AudioTag>(need, 4)`,
  `p61_needs_sample_buffer`, `os::set_frame_task(&music_tick, this)` y (por el bug del playroutine) necesita que el
  engine re-arme el DMA. Un dev normal lo haría mal.
- **Salida**: `app.audio().play_music("level1")` hace **todo** — resuelve formato (P61/PT/MED), reserva en Chip, monta
  el buffer de descompresión, registra la tarea de frame y arma el DMA; `stop_music()` deshace. El juego nunca ve
  `os::*`, `_P61_dma`, `MusicFormat` ni `reserve<AudioTag>`.
- **Nota**: unificar el vocabulario (ver §8): `play_sfx`/`play_music` en `AudioSystem`; `sfx()` deja de exponerse a juego.
- **Progreso SFX**: `App::play_sfx(name, priority)` resuelve `assets().sample(name)` y lo entrega al mixer; el juego no construye `SfxSample` ni elige canal. `AudioSystem` acepta directamente `eng::AudioSample`, y HOST-494 compila el uso mínimo de la fachada.
- **Progreso**: ✅ el `App` **avanza la música en su latido** (`on_vblank` → `audio().update_music()`); la 213 ya **no** llama `os::set_frame_task` ni tiene `music_tick`/`m_audio`. ✅ `play_music` **resuelve el formato** (detección por cabecera) y el **buffer de descompresión P61** (el engine reserva en Chip si el módulo lo pide, `audio_system.hpp`): el juego no ve `p61_needs_sample_buffer` ni `reserve<AudioTag>`. ✅ `App::play_music(name)`/`stop_music()` atan `assets().music(name)` + `audio().play_music(...)`; la música **por escena** se hace en el `enter` (la siguiente `play_music` detiene la anterior, §6).

## 3. `Screen` de juego y ocultar el display

- **Estado (corrección de la revisión)**: las **primitivas ya existen** — `Screen::clear`, `fill(Box,color)`, `frame`, `line`, `circle`, `pixel`, `text`, `text_words`, `clear_box`, `sprite`, `erase_sprite`, `blit`, `c2p`. No es una carencia de API. `circle`/`pixel`/`text_words` se añadieron con el port 122 (F8 de `ROADMAP_API_COHERENCE.md`); `circle` se resuelve dentro de `Playfield` (punto medio, cualquier planos/color/layout) y `text_words` es la vía del HUD 1 bpp.
- **Problema real**: la demo 213 **no las usa** (copia `bitplanes().raw()` a mano) y el montaje del display mete
  `SceneResources`/`ocs_a500`/`BPLCON0` (`comp::display(res, 0x5200)`) en código de juego.
- **Salida**: el juego dibuja solo con `Screen`; el display se pide a alto nivel ("fondo 320x256, N planos, esta
  imagen/paleta") y `Scene`/`Band`/`BPLCON0`/copperlist quedan tras el motor y el escape.
- **Progreso**: ✅ `App::start()` compone la escena desde un `GameDisplay` **declarativo**
  (geometría + paleta + `intents` de copper por línea) y hace el `takeover`; la **213 ya no
  nombra** `SceneResources`, `planar`, `compose`, `ocs_a500`, `BPLCON0`, `bind_scene` ni
  `takeover`. Medido: 213 a **49,9 fps** (1 campo) tras la migración. El gradiente de la 213 se
  declara como `GameDisplay::intents` (etapa `composition::intents`), sin que el juego vea la
  copperlist. ⏳ el `GameDisplay` cubre un display planar base; multi-capa (DPF), tilemaps y el
  reparto de recursos siguen en el planner pendiente (§7).
- **Perfil de display**: `GameDisplay::limits` declara el **perfil de hardware** que valida `App::start` (OCS/A500 por defecto; `aga_a1200` queda aplazado fuera del cierre A500).

## 4. Assets tipados con formato resuelto

- **Estado (corrección)**: existen `App::assets()` (`res::AssetRuntime`), `AssetTable` (blobs por nombre/dominio) y
  `res::load<Tag>`. No faltan del todo.
- **Problema real**: la 213 **no los usa** (emplea `INCBIN` + `res::load` + un `memcpy` a `bitplanes().raw()`), y no
  hay accesores de **dominio** con el **formato** resuelto (`assets().sprite("hero")` → `Sprite`, `.music("n")`,
  `.sfx("n")`, `.tilemap("n")`).
- **Salida**: `auto hero = app.assets().sprite("hero"); app.audio().play_music(app.assets().music("n"));` — sin
  `INCBIN`, sin `Block<Tag>`, sin memcpy, sin `reserve<AudioTag>`.
- **Progreso**: ✅ `eng::Assets` (`eng/api/assets.hpp`): `add<Tag>` (copia a Chip) + `music/sprite/bytes/palette`
  **por nombre**; la 213 ya **no** usa `res::load` ni `Block<BobTag>/<MusicTag>` (sprite y música por nombre). ✅ el
  audio resuelve **formato** (detección por cabecera) y **buffer** (§2). ✅ bitmap planar por nombre conserva
  geometría/layout y se dibuja con `Screen::bitmap`; HOST-234 verifica datos y segmentación de jobs para
  interleaved 320×256×5, y WinUAE muestra el bitmap en la 213. ✅ el `INCBIN` **sale del código de juego** a un
   **manifiesto** (`demos/.../213/src/assets.manifest.hpp`) que expone los blobs por accesores
   (`abyss::img_data()`/`img_size()`…); el código de juego ya no tiene rutas de assets ni `INCBIN` (medido:
   49,9 fps y misma imagen). ✅ **generador implementado**: `tools/assets/gen-manifest.mjs` emite el header
   desde `assets.manifest.json` —blobs + **geometría** (dimensiones/planos/frames)— más
   `register_assets(Assets&)` que registra todo en una llamada; `Assets::add_sprite`/`sprite(name)` guardan y
   recuperan la **geometría del sprite**, así el juego escribe `m_assets.sprite("bob")` sin `desc`. La 213 usa
   ya el manifiesto generado (misma imagen, READY en WinUAE) y el gate `tools/check/asset-manifests.mjs`
   garantiza que el header no diverge del JSON (corre en `run-host-tests.sh`/`test-regression.sh`). Detalle:
   `docs/tools/ASSET_MANIFEST.md`. ⏳ falta el **pipeline binario cocinado** (UAF-R) para que el `path` sea un
   asset empaquetado en vez de un `.bpl` suelto (hoy `INCBIN`).
- **Muestras SFX en el manifiesto**: `kind:"sample"` valida longitud múltiplo de 4 B y, si se declara `voices`, el pico contra `floor(127/voices)`; `Assets::add_sample`/`sample(name)` las registran/entregan tipadas y `SampleBank` las indexa por **nombre** (`audio.bank().add("boom", ...)`, `audio.play("boom", frame)`).
- **Tilemap como asset**: `Assets::add_tilemap(name, banco, tiles, cols, rows, paleta)` copia los tres buffers a Chip y `Assets::tilemap(name)` devuelve un `TilemapView` listo para `TileScroll::set_tilemap`; HOST-520 cubre copia, geometría, paleta y nombres duplicados. `gen-manifest.mjs` soporta `kind:"tilemap"` (banco + ids), el backend Amiga expone `game_assets()`/`app.load<TilemapView>` y la Caverna ya consume `cave`/`terrain` desde su manifiesto; `app.assets()` sigue siendo el runtime de ficheros.
- **Decisión (geometría del sprite)**: el `desc` (ancho/alto/planos/frames/stride) **viaja en el manifiesto**
   (JSON) y el engine lo guarda al registrar (`Assets::add_sprite`); el código de juego no lo escribe. El formato
   binario de los blobs sigue siendo el del pipeline (UAF-R aparte).
- **Nota (carga desde disco, compresión ZX0 y librerías dinámicas)**: la carga de assets **en runtime** desde el
   sistema de archivos, la **descompresión ZX0** y la **carga/descarga de librerías dinámicas de Amiga**
   (código/datos en Chip/Fast/Slow) son un frente propio, ya definido en
   [`FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md`](../../engine/architecture/FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md) y
   planificado como **R6** de [`ROADMAP_RESOURCES.md`](ROADMAP_RESOURCES.md) (R6.1 VFS, R6.4 `.engz`, R6.5 ZX0
   genérico, R6.3 banco por segmento, R6.6 DynLoader). Este §4 cubre el borde **en tiempo de compilación**
   (manifiesto + `INCBIN`); R6 cubre el camino **en runtime**.

## 5. Actores, animación y colisión (2D)

- **Problema**: montar un BOB es campo a campo (`bob.sheet/width/height/planes/frame_count/frame_stride/layout/draw/mask_pack`);
  no hay animación ni colisión de juego (aunque exista `SpriteCollisionConfig`/`BobLayer`).
- **Salida**: `Sprite`+`Anim` (frames, duración, `update()`), un `BobLayer`/`Actor` con orden/prioridad, y consultas de
  colisión simples (caja/píxel). El juego escribe `sprite(anim,i,x,y)`.
- **Progreso**: ✅ **colisión de caja** ya existe (`eng::Box::overlaps`/`intersection`). ✅ **`eng::graphics::Anim`**
  (`anim.hpp`): secuencia de frames con duración por frame, bucle/`play_once`, `update()`/`frame()`/`reset()` (la
  demo escribe `screen().sprite(sheet, anim.frame(), x, y)`); sin reservas ni copias (vistas no propietarias).
  ✅ **animación ligada**: `scene::BobActor` lleva su `graphics::Anim` (vistas no propietarias); `BobLayer::tick()`
  la avanza y `emit` usa su frame (sin que el juego lleve el índice). ✅ **orden/prioridad**: `BobActor::z` y
  `BobLayer::emit` ordena por `z` (inserción estable, sin heap); la fachada lo expone con `Screen::bobs(layer)`
  sin que el juego vea `FramePlan`/`BobTarget`. HOST-354 lo cubre. ✅ **hojas heterogéneas**: `BobActor::sheet_index`
  elige entre las `BobLayer::kMaxSheets` hojas. ✅ **demo con gate visual**: `demos/techniques/amiga/os/215_app_bobs`
  (4 BOBs con `Anim`, orden por `z` —rojo delante del amarillo— y dos hojas; doble buffer sin tearing). ⏳ falta el
  `Anim` **desde el asset** (geometría incrustada por el pipeline, §4) y más hojas por capa si un juego lo pide.

## 6. Escenas/estados de juego

- **Problema**: no hay un gestor de estados (title→game→gameover) en la fachada.
- **Salida**: `app.set_scene(...)`/`push`/`pop` con `enter/exit/update/render`; la música por escena se apoya en §2.
- **Progreso**: ✅ `App::push_scene`/`pop_scene`/`set_scene`/`scene_depth` (`game.hpp`): pila de escenas
  **sin heap ni vtable** (thunks de puntero a función, capacidad fija `kMaxScenes`). La escena superior
  **sustituye** a `update`/`render` del `Game` (el `Game` sigue siendo el *composition root*); `enter`/`exit`
  en las transiciones; hooks opcionales detectados con `requires`. HOST-240 (dispatch, `enter`/`exit`,
  `set_scene`, hooks opcionales y capacidad). ✅ **música por escena**: `App::play_music(name)`/`stop_music()`
  (§2) permiten que el `enter` de cada escena arranque su tema y una escena sin música la silencie; la
  siguiente `play_music` detiene la anterior. ⏳ falta que la 213/plantilla usen una escena de título real.

## 7. Cámara y tilemap de juego

- **Problema**: `XlimitedScene`/`field` son potentísimos pero de bajo nivel (scroll, modulos, EHB).
- **Salida**: un `Tilemap`/`Camera` de juego que por debajo use ese motor; el juego escribe `camera.move(dx,dy)` y
  `map.tile(x,y)`.
- **Fachada DPF entregada**: `scene::DpfWorld` (`eng/scene/dpf_world.hpp`, en `api.hpp`) posee BG con scroll + capa FG + actores, registra capa y pasada en `App` y expone cámara/actores/animación/reporte; la Caverna está migrada y mide **49,67 fps** (142 805 ciclos/frame, `stable=true`). **Planner de intención (2026-12-23):** `scene::TilemapWorld` (`eng/scene/tilemap_world.hpp`, alias público `eng::TilemapWorld` en `api/scroll.hpp`) elige estrategia `Single`/`Dpf` y representación de cámara desde `ScenePlan`/`ScrollPlan` (`apply_scene_plan`, `HOST-539`): `map_period_words == 0` ⇒ mundo acotado con `Camera2D` y límites; `!= 0` ⇒ cámara libre/toroidal; rechaza `Bands`/`Unsupported`. `500_caverna` ya usa `eng::TilemapWorld` y no nombra `DpfWorld`; el **`App` posee** también el `TilemapWorld` (`app.own_world<World>()`, el juego conserva un `Ref`), con almacén estático en `.data` y placement new del engine. **Cámara de juego:** `500_caverna` usa zonas muertas X/Y (ventana segura ±32 px en X, 48 px arriba/abajo) para que el temblor del ratón o el relieve no inviertan el scroll ring cada frame: A/B sintético `dx=±2` por frame **40,02 → 49,52 fps PASS**; ratón real en WinUAE **49,52 fps PASS** (ver `games/500_caverna/VALIDATION.md`). **Escenario bitmap:** `playfield::BitmapStage<Backend>` (`eng/field/bitmap_stage.hpp`, alias `eng::BitmapStage`) encapsula `FlatScrollLayer` y aplica el `ScenePlan` (`Single`); `227_platform_nav_level` ya no nombra `FlatScrollLayer` y el **`App` posee** el escenario bitmap en `app.bitmap_stage()`; `SpriteDirectorPass::bind` permite enlazarlo tras el arranque. Quedan como deuda del §7.1 la geometría 100 % runtime y cerrar `eng::Level` Tiled en la fachada. **Sondas del cierre:** el scroll XLimited aislado oscilando ±2 px dentro de un tile mide 49,52 fps; cruzando una frontera de tile suma un bloque de relleno por campo y junto al refresco de actores cae a ~44 fps (el coste no es la inversión en sí, sino el bloque extra de frontera con sprites activos). El almacén `OwnedWorldStorage` debe vivir en `.data` (en `.bss` la reserva de bloques Chip de Caverna falla) y ocupa lo mismo que el antiguo `g_game`; alternativa `.bss` descartada con A/B. `eng::Level` ya está en `api/world.hpp`/`LevelPresenter`; 206 abre el bundle v3 con `EPOL` de 408 polígonos usando arenas del llamador (512 polígonos, 8192 vértices), registra el nivel con **`App::add_level(*presenter)`** y posee el presenter con **`App::own<Presenter>()` (Fast/Slow si existen; respaldo estático BSS en A500 base; **no exige el add-on Slow**; `Ref` en el juego; presenter 64 392 B), `App` local sin BSS condicional; mide **49,91 fps PASS** (HUD `tick`/`draw` cada 512, `VblankWait::Active`). 213 ya posee su presenter con `app.own<PagedLevelPresenter>()` en BSS estático (`Slow=0`), suena `theme.p61` desde `dh1:` con **`AudioMode::MusicOnly`** (sin SfxMixer ni IRQ de mixer) y mide **49,13 fps PASS** (`detail=0x21300001`, P61 avanzando) bajando la cámara a 1 px/frame; **queda pendiente la escena de título/estados con `App::push_scene`** (§6/§9) y regenerar `VISION.md`.
- **Progreso (interfaz de scroll)**: el vocabulario de juego ya no baja al metal. La capa declara su
  scroll con `scene::ScrollSpec` (técnica + **período del mapa** en words + velocidad) vía
  `Layer::set_scroll_spec(...)`; `scene::plan_region` deduce coste/memoria y el anillo correcto
  (`scroll_ring_words`), degradando si no cabe (`degrade_scroll`: `Strip → Fine → None`). La técnica
  `ScrollKind::Strip` (camino rápido de tiras, 50 fps) se dimensiona con
  `field::StripScrollGeometry<…, MapWords>`, que deriva `ring = visible + período` y **garantiza por
  `static_assert`** que la `span` del puntero es múltiplo del período del mapa (el fallo de contenido
  al envolver queda imposible por construcción; HOST-244 lo verifica con un invariante de **contenido**
  —ventana visible + palabra extra de fetch—, no solo de "pintado"). `Camera2D` (`move_by`/scroll) y
  `World::add_tile_layer`/`Layer::camera()`/`Layer::tilemap()` ya existen. ✅ el **driver del camino de
  tiras** es reutilizable: `field::StripScrollController<Geom, Map, Sink>` reúne CPU+Blitter
  (`plan_strip_frame` → `compose_column` → blit) y la demo 128 ya **no** reimplementa la lógica; HOST-244
  lo verifica end-to-end (contenido de la ventana + palabra extra). ✅ **capa de fachada**
  `field::StripScrollLayer<Geom, Map, Backend>`: agrupa buffers + controlador + compositor; el juego solo
  declara mapa/banco/paleta/tamaños y conduce con `frame()` (la demo 128 ya no ve el compositor). ✅ **`App`
  la conduce**: `App::add_scroll_layer(layer)` la arranca (memoria + backend) y la conduce por frame tras el
  `update` del juego (`pump_scroll_layers`); la capa implementa la **interfaz C++** `playfield::ScrollLayer<Backend>`
  (sin `void*` ni punteros a función; la memoria llega **tipada** por `MemoryManager&`); HOST-240 lo cubre con un mock. ✅ **asset de tilemap** `field::TilemapView` (banco + mapa + paleta) ligado con
  `StripScrollLayer::set_tilemap` (el juego no escribe el adaptador). ✅ **demo `App`** =
   `demos/techniques/amiga/playfield/204_app_strip_scroll` (App + capa de tiras; el juego no ve el compositor;
   scroll suave validado con Ollama). ✅ **seam público cerrado**: la fachada `eng/api/scroll.hpp`
   (incluida por `api.hpp`) expone el **vocabulario** (`eng::ScrollSpec`/`ScrollKind`/`Camera2D`) y los
   **motores** sin que el juego incluya `eng/field/*` (la 204/205 ya solo incluyen la fachada); la capa
   acepta la **cámara del juego** por `track_camera` (posición px, para mapas toroidales) o
   `follow_camera(camera)` (cualquier cámara con `x()`/`y()`, p. ej. `scene::Camera2D`, para mapas
   acotados). ⏳ el **planner de escena** (`apply_scene_plan`, `HOST-539`) elige `Single`/`Dpf` y la representación de cámara (`map_period_words == 0` ⇒ `Camera2D` acotada; `!= 0` ⇒ cámara libre/toroidal) mediante `eng::TilemapWorld`/`eng::BitmapStage`, sin que el juego nombre `DpfWorld`/`FlatScrollLayer`/`Strip`/`Xlimited` (Caverna y 227 ya los consumen); queda pendiente que el `App` posea el motor y la geometría 100 % runtime, y que el
   **pipeline** (§4) genere el banco ya empaquetado + el mapa como asset tipado (`app.assets().tilemap("n")`).
- **Tiled/Level**: `MapAssetView` v1 y `XlimitedScene` cubren un mapa bakeado, pero no hay `eng::Level` ni un asset de mapa en la fachada; la demo 206 monta el mapa y la escena a mano. El objetivo es que `Level` abra el bundle, conduzca cámara/capas/animación/objetos/colisión y exponga `stats`, sin que el juego nombre `MapAssetView`, `LayerView` ni `TileLayerStack`. Ver el estado y las brechas en [`ROADMAP_TILED_WORLD_SUPPORT.md`](ROADMAP_TILED_WORLD_SUPPORT.md) §2.1.

### Plan del planner de capas de mundo (F4)

El `App` ya materializa las capas **Fill** y **Bitmap** del `World` antes del `render` del juego
(`materialize_world_layers`) y conduce las capas de scroll registradas (`pump_scroll_layers`); lo que
falta es materializar una capa **Tilemap**. El planner cierra ese hueco, y tiene **tres decisiones**
hoy no cerradas (por eso el juego aún nombra el motor):

1. **Selección de motor vs geometría compile-time.** `StripScrollLayer`/`XlimitedScene` fijan su
   geometría en **tiempo de compilación** (viewport/tiles/anillo), así que el `App` no puede elegirlos
   con datos de runtime sin (a) un conjunto **canónico** de geometrías de juego, o (b) llevar la
   geometría a runtime. Vía barata: (a) — una geometría canónica para el camino de juego, dejando el
   resto a `eng/field` en las demos de técnica.
2. **Modelo de cámara por tipo de mapa.** `scene::Camera2D` **recorta** a un mundo acotado (mapa
   finito); un mapa **toroidal** necesita una posición px **sin recortar**. La fachada ya admite ambas
   (`follow_camera` vs `track_camera`), pero falta que el planner **elija** la representación desde
   `ScrollSpec` (`map_period_words == 0` ⇒ acotado; `!= 0` ⇒ toroidal).
3. **Ranura de la capa en el `App`.** La interfaz `playfield::ScrollLayer<Backend>` ya abstrae el motor.
   **`App::bitmap_stage()` posee ya** el escenario bitmap (`BitmapStage`/`FlatScrollLayer`, 227 migrado) y
   conduce su capa; falta que el `App` **posea** también el motor de tilemap (`TilemapWorld`, hoy miembro
   del juego) y le pase la cámara automáticamente.

**Pasos verificables** (cada uno con su gate): (a) ✅ `follow_camera`/`track_camera` (seam §7); (b)
`ScrollSpec::map_period_words` conduce la elección acotado/toroidal; (c) ✅ **asa uniforme**: el
**interfaz C++** `playfield::ScrollLayer<Backend>` (`field/scroll_layer.hpp`): `StripScrollLayer` la
implementa y `XlimitedScene` se adapta con `XlimitedScrollLayer<Scene, Backend>`; `App::add_scroll_layer`
conduce **cualquier** motor (tiras o corcóscru) por el mismo contrato, **sin `void*` ni punteros a
función** y con la memoria **tipada** (`MemoryManager&`). La demo **203** se migró a `App` + `handle()`
(F4: `World` Tilemap + motor declarado + `App`, sin `compose`/`FramePlan` en el juego) y mide
**49,92 fps** (142 102 ciclos/frame, idéntico al camino directo ⇒ asa a coste cero). (d)
✅ **tipo de fachada con geometría canónica de juego**: `eng::TileScroll<Backend, ViewportW,
ViewportH, Planes, YTravelPx, MapPeriodWords>` (`api/scroll.hpp`) — el juego declara su viewport,
planos, recorrido Y y período de mapa **sin nombrar** el motor ni la geometría del anillo; `set_tilemap`
**deriva los tamaños** (el juego no calcula bytes). La **204** ya lo usa (imagen del pueblito coherente,
READY). (e) ✅ **vocabulario declarativo común**: `playfield::ScrollPlan` (`field/scroll_plan.hpp`)
reúne **geometría + política + contenido**; el camino de tiras lo consume con
`StripScrollLayer::set_plan` (la 204 ya lo usa) y el corcóscru con `apply_scroll_plan(cfg, plan)`
(siembra geometría/paleta sin pisar lo no declarado; **HOST-399**). ⏳ queda el caso **secundario**
(config **no** conocida en compilación: editor/carga de disco), que exige llevar la geometría a
runtime; el caso habitual (**config conocida**, incluso una por nivel) ya se escribe declarando el
motor (`eng::TileScroll` / `XlimitedScrollLayer`) + el `ScrollPlan`.

### Modelo del planner: vocabulario general + composición acotada (decidido)

Para no caer en un «compilador de escena general» (sin cierre), el plano se separa en **intención**
(general) y **composición** (acotada):

- **Vocabulario de intención** (lo que el juego escribe): una *escena* es una lista de **capas**
  (`scene::LayerPlan`), cada una con:
  - **`Role`**: `Background` / `Foreground` / `Overlay` (semántica y orden de composición).
  - **`Placement`**: `Full` | `Band{top,height}` | `Field{Pf1,Pf2}` (dónde se ve).
  - **`ScrollPlan`** (ya existe, `field/scroll_plan.hpp`): geometría + política + contenido, **por
    campo**; más **`Parallax{plane,div}`** opcional (plano de fondo con offset propio).
- **Composición** (lo que hace el planner): mapea la lista a **una de tres estrategias** —y solo
  esas—, fallando rápido si no encaja (el resto es **escape** a `eng::field`/demos de técnica):
  | Estrategia | Cuándo | Mecanismo (ya existe) |
  |---|---|---|
  | `Single` | 1 campo a banda completa | `XlimitedScene` single / `Scene` |
  | `Dpf` | 2 capas FG+BG a banda completa, en su field | `XlimitedDualConfig` (PF1/PF2) |
  | `Bands` | ≥2 capas con `Placement::Band` apiladas | `copper::Plan` + `ModeSwitchZone` |
  Combinables (una banda puede ser a su vez Dpf). El mecanismo **ya existe** (203/205/112 lo usan a
  mano): el planner **unifica el disparo**, no inventa composición.

**Escenarios que cubre** (los 5 de diseño):
1. **DPF con distinto algoritmo por field** → dos capas `Field{Pf1}`/`Field{Pf2}` con su `ScrollPlan`
   (una `linear_display` = XUnlimited sin split, la otra corkscrew); estrategia `Dpf`.
2. **Split-aware (bobs/fills/CPU)** → el `DrawTarget` de cada **ventana** remapea Y por banda.
   *Riesgo real*: acotado exponiendo los tramos (top/bottom) y recortando en `fill`/`bob`/CPU.
3. **¿DPF o single?** → lo **deduce** el planner de las capas (2 capas a banda completa con roles
   FG/BG) o el juego lo **fija**; mismo vocabulario.
4. **RoboCod (1 fondo + 4 scroll, mismo field)** → capa `Background` con `Parallax{plane,div}`; o
   `Dpf`. *Riesgo real*: el blit interleaved borra el plano de fondo → requiere **blit por plano**.
5. **Split-screen (2 jugadores, mismo mapa)** → dos capas `Band{top,h}` cada una con su motor y su
   cámara (XUnlimited/YUnlimited por campo); estrategia `Bands`.

**Etapas** (cada una verificable): (1) ✅ vocabulario `LayerPlan`/`ScenePlan` + elección de estrategia
(HOST-405); (2) ✅ estrategia `Dpf` (`apply_dpf_plan`; HOST-406, demos 203/202/112 migradas); (3) ✅
`Bands` (split-screen): `plan_raster_layout` deriva el `RasterLayout` del plan + `plan_bands` valida
los tramos (HOST-411/407; **129** compone la multi-ventana y enruta objetos con `emit_banded`);
(4) ✅ split-aware (riesgo 2): `for_each_band_part`/`clip_to_band` (HOST-408; **129**); (5) ✅
`Parallax`/blit por plano (riesgo 4): `playfield::robocod_bg_frame` reúne la copia de fondo (ventana +
split + blanking + `bg_flip`) y la **112** lo usa (fondo coherente, READY). **Convergencia
planner↔`RasterLayout`**: `plan_raster_layout` (HOST-411) hace reutilizable el mismo vocabulario en
el camino de bajo nivel (127/129). **Geometría runtime (caso secundario / editor)**: la geometría del
anillo calculada en runtime (`runtime_scroll_geometry`, HOST-412 — equivale al NTTP) + la
`ScrollLadder` (HOST-413) permiten que el planner **elija el motor por geometría cargada** sin
refactorizar el NTTP; el refactor que hace al motor consumir geometría runtime es el escalón
siguiente.

## 8. Unificar el vocabulario

- **Problema**: `Scene` vs `scene::World` vs `graphics::composition::Scene`; `field` vs `graphics`;
  `DisplayDesc`/`Band`/`RasterLayout`/`SceneResources`; `AudioSystem::play_sfx` vs `SfxMixer::play_on`.
- **Salida**: un nombre por concepto en la capa pública; `field`→`playfield`; `Scene` reservado para el de **juego**.
  Regla ya escrita («una mecánica por eje, menos tipos») aplicada de verdad.
- **Progreso**: ✅ `scene` desambiguado (`D7` de `ENGINE_STRUCTURE_REVIEW.md`). ✅ la fachada de juego
  troceada por tema (`api/screen.hpp`, `api/display.hpp`, `api/world_render.hpp`; `api/game.hpp` de
  familia); ver `D13`. ✅ **`field`→`playfield` completado**: el namespace canónico es ahora
  `eng::playfield` (renombrado en todo el repo —engine, demos, tests—) y **`eng::field` queda como
  alias deprecado** (`namespace field = playfield;` en `field/playfield.hpp`) para código externo no
  migrado. ✅ **vocabulario de audio resuelto**: la fachada de juego expone `AudioSystem::play_sfx`
  (elige canal) / `play_sfx_on` (canal explícito) / `stop_sfx`; `SfxMixer::play_on` es la API
  **interna** del mezclador (solo la usan las demos de técnica de mezcla, 058/069/070/071). El juego
  no ve `play_on`.

## 9. Plantilla y tutorial

- **Problema**: no hay una vía "plantilla de juego" ni un tutorial de fachada.
- **Salida**: `games/template/` con los 8 primitivos y `docs/…/TU_PRIMER_JUEGO.md`. La **213 migrada a esa plantilla**
  es la validación: si la 213 queda **sin una sola línea técnica**, el API está listo.

**Tutoriales por género y huecos asociados:** las guías de [`docs/engine/manual/01_tutoriales/generos/`](../../engine/manual/01_tutoriales/generos/README.md) traducen esta fachada a plataformas, shooters, CRPG, beat-em-ups y puzzles; las carencias que requieren engine/plantilla/demo se planifican en [`ROADMAP_GENEROS_2D.md`](ROADMAP_GENEROS_2D.md) (fases `G0`–`G6`), sin duplicar las fases de este documento.
## 10. Orden de ataque (por dolor/valor)

1. **§2 Audio auto-conducido** (contenido, mecanismo ya conocido, el fallo más frecuente).
2. **§3 `Screen` de juego** (elimina el 90 % del bajo nivel de las demos/juegos).
3. **§4 Assets con formato resuelto** (mata `res::load`+`INCBIN`+buffer manual).
4. **§1 Arranque cero-config** (`ENG_GAME_MAIN`).
5. **§5 Actores/animación/colisión**.
6. **§6 Escenas/estados**, **§7 Cámara/tilemap**.
7. **§8 Unificación de vocabulario** (transversal; se hace al tocar cada módulo).
8. **§9 Plantilla + tutorial + migración de la 213** (la prueba de fuego, al final).

Cada paso se cierra cuando la 213 (o el "juego de 30 líneas" de §0) puede escribirlo sin la línea técnica que ese paso
elimina, y con la evidencia de siempre (build + run + suite + checks).

## 11. Modelo de memoria unificado (observación de diseño)

Principio: **todo componente que reserva memoria lo hace por las clases del engine** (`MemorySystem`
arenas / `MemoryManager` bancos), nunca `AllocMem` suelto. Estado:

- **Ya se cumple en el engine**: `Scene` (bitplanes/framebuffers), `copper::DoubleBuffer` (copperlist),
  `Bitmap`, `GlyphCache`, `SpriteManager`, `XlimitedScene` (tile banks), `TileScroll`, `SfxMixer` y
  `AudioSystem` (música) reservan de `memory.chip`/`memory.slow`; el único `AllocMem` es el del backend
  en `configure_memory`.
- **Hueco**: **63 demos** reservan su bloque de copper/bitplanes a mano
  (`backend.memory().chip.allocate_block<…>`) y montan la copperlist. Eso debería hacerlo el
  **componente** (una `Scene`/`Screen` dueña de su copperlist), no la demo: al migrar a la fachada ese
  `Block<Tag>` desaparece.
- **`configure_memory`** sigue siendo manual (§1): el juego no debería elegir pool ni tamaños.

## 12. Auditoría de coste del bucle (regla `CODING_STYLE`)

Camino `update`/`render` de la 213 revisado con la regla «coste ~cero en el bucle»:

- **`Screen::sprite`/`clear_box`/`blit`**: encolan un `BlitJob` en el `FramePlan` (array de capacidad fija, sin
  reservas); `Sprite::draw` calcula los jobs **sin divisiones**. OK.
- **`Screen::present`/`Scene::commit`**: ejecuta el plan (Blitter) y parchea los `BPLxPT` (unos `MOVE` de copper).
  Es el trabajo del frame, no sobrecarga. OK.
- **Efectos dinámicos en la ruta planar — RESUELTO**: la copperlist se construye **una sola vez** en el setup
  (`compose`) y por frame solo se parcheaban los `BPLxPT`; los `plan.add(...)` de efectos por frame
  (`Gradient::frame`, `SpriteLayer::frame`) **no se materializaban** (no-op silencioso: la animación se perdía).
  El `Plan` registra ahora, en su `materialize()`, la **palabra de dato** de cada intención materializada
  (`slot_word`/`slot_reg`/`slot_line`); el efecto la **ata** tras el materialize del setup
  (`RasterGradientEffect::bind_slots`) y por frame **parchea solo esas palabras** (`patch_into`), sin re-emitir.
  La API lo expone como `Gradient::bind(scene)` (setup) + `Gradient::patch(scene)` (frame). Verificado con
  **HOST-134** (los colores cambian de fase en su sitio, no solo la estructura). `SpriteLayer::emit_into`
  (emite O(líneas×canales)) queda como candidato al mismo tratamiento cuando se use por frame.
- **`AudioSystem::update_music`** (lo llama `App::on_vblank`): `P61_Music` + armado de DMA, una vez por VBlank. OK.
- **`App::on_vblank`**: `os::tick` (entrada/timers) + tick de audio + post del puerto. Acotado. OK.
- **Zonas de paleta (`scene::zone_color` en 030/040) — OK**: la lista se compone **una vez** en el setup
  (`scene::compose` + `palette_patchable(..., &zone)`) y por frame solo se **parchean** las palabras de color de
  la zona (`zone_color(sched, zone, i).set(...)`). Mismo patrón «construir una vez + parchear» que el degradado;
  no re-emite la copperlist. El `PaletteCycleEffect` (040) también parchea, no reconstruye.
- **`effects::Gradient::frame` — RESUELTO**: `RasterGradient` **precalcula en setup** una tabla `[fase][banda]`
  (`rebuild` en `configure`/`set_keys`/`set_cyclic`) y el bucle **solo copia la fila** de la fase (`phase_index`:
  **máscara** si `k` es potencia de dos, si no un `%`). Cero divisiones por banda (antes ~`5*bands`: el `div_wide` más
  los 3 `divs.w` de `lerp444`). Coste en RAM: `max_keys*max_bands*2` bytes (2 KB con los máximos). Equivalencia de
  colores verificada con **HOST-134**. Bonus: la tabla usa fases `0..k-1` → no sufre el truncado `s16` del original
  cuando `phase` es grande (la 213 usa `phase = frame`).

## 13. Relación con otros documentos

- Visión de las dos capas: [`GAME_API_TWO_LEVELS.md`](../../engine/architecture/GAME_API_TWO_LEVELS.md).
- Audio (contrato actual): [`MUSIC_PLAYER.md`](../../engine/architecture/MUSIC_PLAYER.md), [`GAME_AUDIO.md`](../../engine/architecture/GAME_AUDIO.md),
  [`AUDIO_MIXER.md`](../../engine/architecture/AUDIO_MIXER.md).
- Display/composición: [`DISPLAY_COMPOSITION.md`](../../engine/architecture/DISPLAY_COMPOSITION.md), [`OBJECT_SYSTEM.md`](../../engine/architecture/OBJECT_SYSTEM.md).
- 3D de juego (escena, assets, materiales, animación, colisiones y física): [`ROADMAP_3D_GAME_API.md`](ROADMAP_3D_GAME_API.md), con el renderer en [`ROADMAP_3D_BLITTER.md`](ROADMAP_3D_BLITTER.md).
- Estado global: [`ROADMAP_UNIFICADO.md`](ROADMAP_UNIFICADO.md).
