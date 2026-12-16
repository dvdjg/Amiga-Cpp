# Tutorial: juegos de plataformas en A500

Cubre tres sabores del género sobre la misma base 2D: **plataformas clásico** (Mario: correr, saltar, enemigos, niveles), **Metroidvania** (mapa interconectado, habilidades que abren puertas, guardado) y **arcade vertical** tipo **Rainbow Islands** (pantalla que sube, plataformas, oleadas y power-ups). El consumidor de referencia actual es `games/500_caverna`; las demos 203/204/205/215 enseñan las piezas de scroll y tilemap por separado.

> **Estado:** el plataformas lateral de Caverna es jugable y está medido a ~49,9 fps (A500, DPF 3+3, 9 actores), pero no incluye Metroidvania ni scroll vertical arcade completos. Las carencias están en [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).

## 1. Qué construir

```text
Nivel (Tiled)                         Núcleo del juego
┌──────────────────────┐             ┌─────────────────────────────┐
│ tiles sólidos/decor  │──cook──►    │ jugador: caja + velocidad   │
│ objetos: spawn, gate │             │ enemigos: patrulla + daño   │
│ capas BG / FG / HUD  │             │ cámara que sigue al jugador │
└──────────────────────┘             │ estados: TITLE→PLAY→DEAD    │
                                     └──────────────┬──────────────┘
                                                     ▼
                         Screen/HUD + DpfWorld (BG scroll + FG + actores)
```

La cámara sigue al jugador y el scroll se delega en el motor (DPF/XLimited). El juego mantiene **posición de mundo** del jugador y de los enemigos y convierte a pantalla con la cámara; nunca mueve los actores en coordenadas de registro. El patrón de Caverna está en `games/500_caverna/src/main.cpp:110` (`DpfWorld`), `:476` (`init`), `:207` (`init_sprites`) y `:366` (`spawn_bullet`).

## 2. Assets y Tiled

1. **Arte de tiles:** prepara el tileset PNG en `assets/amiga/...` y cuantízalo a tu perfil OCS (8/16/32 colores, EHB o DPF 3+3) con el pipeline host de `tools/amiga-tiles/README.md`. El Amiga no convierte PNG ni paletas en tiempo de ejecución.
2. **Mapa Tiled:** usa capas separadas para `Background` (decoración no sólida), `Terrain` (colisión), `Foreground` (encima del jugador) y una capa de objetos/`objectgroup` para spawns, puertas y triggers. Marca los tiles sólidos en un `objectgroup` de colisión o con una propiedad que tu `cook-plan` conozca; el cooker actual lee `objectgroup` de colisión y `solid` en su subconjunto. Ver `tools/tiled/README.md` y `docs/guides/roadmap/TILED.md`.
3. **Cocina:** `node tools/tiled/cook-map.mjs "ruta/Nivel.tmx" --plan plan.json --out out/assets/tiled/nivel --profiles 16c,32c,ehb --dither checker --select 32c`. El bundle queda en `selected/` y se abre con `eng::Level` (`engine/include/eng/level.hpp:60`).
4. **Sin Tiled, camino corto:** para un tileset pequeño usa el manifiesto (`kind:"tilemap"` + `kind:"palette"`, como la demo 215) y `app.load<eng::playfield::TilemapView>("terrain")`; el engine pega el banco a X-Limited con `DpfWorld`. La configuración de ejemplo está en `demos/techniques/amiga/playfield/215_asset_tilemap_scroll/src/assets.manifest.json`.
5. **Sprites:** hero/animaciones como `kind:"sprite"` con `frames` y `frame_stride`; el juego solo crea `Visual`/`SpriteDesc` con el nombre y `Animation`. La geometría no se escribe en `main.cpp` (ver `docs/tools/ASSET_MANIFEST.md`).

El siguiente es un **fragmento de configuración** (no compila tal cual: faltan las constantes del mapa, `tile_row` y la geometría del anillo; el ejemplo completo y verificado es `games/500_caverna/src/main.cpp:476`):

```cpp
using MapView = eng::playfield::FixedTileLayerMap<kMapWidth>;
using World = eng::scene::DpfWorld<eng::amiga::AmigaBackend, MapView, kScroll,
                                   kMaxActors, kMaxVisuals, 1u, 1u, 32u, 4u>;
World m_world {};

void init(auto& app) {
    auto& assets = app.game_assets();
    if (!mi_juego::register_assets(assets)) return; // fallo de init
    const auto map = app.load<eng::playfield::TilemapView>("terrain");
    // Fragmento: completa geometría/anillo, empty_tile y el banco prebuilt o row_fn
    // como en games/500_caverna/src/main.cpp:476; aquí solo va la idea de config.
    m_world.config().map.cells = eng::Span<const eng::u16> {
        map.tiles, static_cast<eng::usize>(map.cols) * map.rows};
    m_world.config().map.width = map.cols;
    m_world.config().map.height = map.rows;
    m_world.config().fg_row_fn = &mi_juego::tile_row;
    m_world.config().palette = map.palette;
    if (!m_world.begin(app)) return; // fallo de init
    m_world.set_animation_budget(eng::ActorAnimationBudget {
        .update_every_frames = 8u, .ticks_per_update = 1u,
        .max_sprite_data_updates = 8u, .max_bob_jobs = 8u });
}
```

`DpfWorld::begin` registra la capa y la pasada de sprites en el `App` (`engine/include/eng/scene/dpf_world.hpp:129`, `:151`); `set_animation_budget` y `advance_animations` están en `:197` y `:201`. Si usas `LevelPresenter` en lugar de `DpfWorld`, el `App` conduce el nivel con `add_level` (`engine/include/eng/api/game.hpp:688`) y las consultas de colisión son `Level::rect_free`/`solid_at_world` (`engine/include/eng/level.hpp:526`, `:507`).

## 3. Mecánicas: jugador, colisión, enemigos, cámara

El patrón mínimo de Caverna es una caja 16×16 del jugador contra celdas sólidas, gravedad y salto con velocidad vertical:

```cpp
constexpr eng::s16 kGravity = 1;
constexpr eng::s16 kJump = -8;

bool box_hits_solid(eng::s32 x, eng::s32 y) {
    if (x < 0 || y < 0) return true;
    const eng::s32 tx0 = x >> 4, ty0 = y >> 4;
    const eng::s32 tx1 = (x + 15) >> 4, ty1 = (y + 15) >> 4;
    for (eng::s32 ty = ty0; ty <= ty1; ++ty)
        for (eng::s32 tx = tx0; tx <= tx1; ++tx)
            if (tile_is_solid(static_cast<eng::u16>(tx), static_cast<eng::u16>(ty)))
                return true;
    return false;
}
```

Caverna aplica primero el desplazamiento horizontal, revierte si choca con un sólido, después integra gravedad/salto y resuelve el eje vertical; también distingue `on_ground` y salta solo con la transición de pulsación. El código real está en `games/500_caverna/src/main.cpp:64` (`box_hits_solid`) y el bucle de física en `:476` (`init` y `update`). Para un juego mayor:

- **Colisión de tile:** usa `Level::rect_free()`/`move_rect()` si el mapa es un `MapBundle` Tiled; `move_rect` desliza por ejes y no resuelve penetración profunda, así que un plataformas exigente necesita un paso de contacto propio o un `rect_free` con muestreo fino (`LEVEL_API_STATUS.md`).
- **Unidades:** trabaja en píxeles de mundo (`s16`/`s32`) y enteros; evita `float` en el bucle caliente del 68000. El render interpola/coloca posiciones de pantalla cada frame.
- **Enemigos:** actor con `SpriteId`, posición de mundo, dirección, vida y temporizadores; la patrulla y el “bob” visual son independientes de la animación de arte. Caverna usa `animate_enemies` (cada 8 frames) y `ActorAnimationBudget` (`games/500_caverna/src/main.cpp:305`); el motor limita las actualizaciones DATA con `max_sprite_data_updates` (`engine/include/eng/scene/sprite_scene.hpp:188`).
- **Cámara:** `follow_camera()` calcula el objetivo desde la posición del jugador y llama `m_world.set_camera(x,y)`; el `DpfWorld` mueve la capa. Si usas `Level`/`TileScroll`, `Camera2D` y `track_camera`/`follow_camera` son el contrato (`engine/include/eng/api/scroll.hpp`).
- **Power-ups y estados:** modela `PlayerState` explícito (normal, daño, salto, invulnerable) y transiciones; no metas reglas dentro de `render`. El HUD de Caverna usa `HostHud` y `frame_budget()`; el de juego puede usar `eng::hud` o `Screen::text_words` (ver [`HUD_SYSTEM.md`](../../../architecture/HUD_SYSTEM.md) y [`ROADMAP_HUD.md`](../../../../guides/roadmap/ROADMAP_HUD.md)).

## 4. Tres variantes y qué falta

### 4.1 Plataformas clásico (Mario)

- **Hoy:** nivel fijo + scroll lateral, bloques sólidos, enemigos que patrullan, salto, HUD y proyectiles (Caverna). El tilemap Tiled puede alimentar `DpfWorld` o `Level` para la base y la colisión.
- **Añade en tu juego:** power-ups, monedas, bloques rompibles, checkpoints, vidas y puntuación; todo es estado de juego y actores sobre la misma fachada.
- **Brecha de API:** no hay helpers de física de plataformas (coyote time, buffers de salto, one-way platforms, moving platforms) ni un sistema de bloques/objetos interactivos; están en la hoja de ruta como `G1.1`.

### 4.2 Metroidvania

- **Hoy:** el mapa Tiled puede ser grande y el motor de tiles tiene `TilePagePrefetcher`/`PagedLayerView` y `Level::pin_page` (`engine/include/eng/level.hpp:228`, `:233`), pero el scroll X+Y simultáneo ronda 25 fps y la eviction real de páginas sigue pendiente (`LEVEL_API_STATUS.md`).
- **Tu juego debe añadir hoy:** salas conectadas (pueden ser varios `Level` o `MapBundle` cocidos), transiciones por puerta, inventario de habilidades que abren triggers, mapa de mundo y guardado; usa `eng::rpg::FactStore` (`engine/include/eng/rpg/facts.hpp:36`) para hechos persistentes y `WorldClock`/`save_all` si necesitas partida, o un save propio con `ByteWriter`.
- **Brecha de API (`G1.2`):** carga/descarga de salas y pages sin bloquear, guardado/carga por componentes en el juego, helpers de puertas/trigger y un mapa de mundo; coordinación con T5/T8 de `ROADMAP_TILED_WORLD_SUPPORT.md`.

### 4.3 Arcade vertical (Rainbow Islands)

- **Hoy:** `DpfWorld` admite `y_mode=Ring`, pero el presupuesto X+Y simultáneo no está a 50 fps; el scroll vertical puro sí es el modo recomendado para fondos de tiled. Para plataformas que suben, la cámara debe mover el mundo en Y y el jugador mantiene una ventana vertical.
- **Añade en tu juego:** oleadas de enemigos, generador de plataformas por patrón, power-ups, proyectiles de arco parabólico y límite de pantalla que sube. Usa tablas `constexpr` de oleadas y un pool fijo de actores, no `new`.
- **Brecha de API (`G1.3`):** un ejemplo vertical de plataformas con cámara Y y presupuesto medido, y helpers de spawn/oleada; enlaza con el tutorial de shooters vertical (`02_shooters.md`) para el patrón de scroll y balas.

## 4.1 Composición con piezas reutilizables (sin primitiva de género)

El engine no expone un `PlatformerBody` específico. El juego compone tres utilidades reutilizables en cualquier género: `eng::scene::KinematicBody` + `move_kinematic`/`probe_contact` (caja, velocidad y colisión por ejes contra una consulta de sólidos), `eng::util::ActionBuffer` (pulsaciones con caducidad en frames) y `eng::util::FrameTimer` (cuenta atrás de frames). Plataformas, top-down, shooters, acción y puzzles usan las mismas piezas con distinta configuración.

```cpp
eng::scene::KinematicBody body {.x = 40, .y = 48}; // caja de 16×16
eng::util::ActionBuffer<2> actions;  // ids de acción del juego
eng::util::FrameTimer coyote;
constexpr eng::u8 kJump = 0u;
using TileQuery = eng::playfield::TileBoxQuery<MiSolido, 16u, 16u>;
const TileQuery solid {.world_w = kMapPxW, .world_h = kMapPxH}; // o Level::rect_free
// Cada frame: input y condiciones del juego (no del engine).
if (jump_pressed) actions.press(kJump, 4u);
const bool grounded = eng::scene::has_contact(body.contacts, eng::scene::contact_down);
if (grounded) coyote.start(4u); else coyote.tick();
if (actions.available(kJump) && (grounded || coyote.active()) && actions.consume(kJump)) {
    body.vy = -8; coyote.clear();
}
body.vx = clamp(move_x, -2, 2);
body.vy += 1;
if (body.vy > 8) body.vy = 8;
(void)eng::scene::move_kinematic(body, solid);
(void)eng::scene::probe_contact(body, eng::scene::contact_down, solid);
actions.tick(); // una vez por frame de juego
```

`eng::playfield::TileBoxQuery<TileSolid, TileW, TileH>` adapta el predicado de celda sólida del tilemap a la misma consulta de caja que `KinematicBody` (HOST-524 lo cubre con 16 y 32 px); para mapas Tiled también sirve `!level.rect_free(x, y, w, h)`. La gravedad, el salto, el coyote y el buffer son **política del juego**; el cuerpo cinemático solo mueve con colisión y expone contactos (`contact_left/right/up/down`). El mismo `KinematicBody` sirve para un personaje top-down (velocidad en X/Y sin gravedad), una nave (velocidad libre) o una caja empujable. HOST-524 valida las tres piezas y una receta de plataformas; Caverna ya usa esta composición para el jugador (49,9 fps; collision/animation gates PASS). Plataformas de un solo sentido, bloques y power-ups siguen en `G1.1`; la demo de bloque/monedas aún no existe.
## 5. Presupuesto A500 y validación

- **Scroll:** 2 px/frame por defecto en Caverna; el ancho del mapa es `FixedTileLayerMap<256>` y el anillo de 240 px (`kScroll` en Caverna). Un scroll de 4 px/frame es una variante a medir, no el defecto.
- **Sprites/BOB:** `ActorAnimationBudget` (8 frames por tick, 1 tick, hasta 8 DATA/8 BOB) y `max_sprite_data_updates` del `SpriteBudget` limitan el pico; si el tope deja DATA pendiente se conserva la anterior y se reintenta (`engine/include/eng/scene/sprite_scene.hpp:188`). El HUD de depuración debe verse en host (`HostHud`) y la secuencia debe pasar el gate de frames.
- **Medición:** `node tools/debug/measure-fps.mjs 500_caverna A500_release --json`; 49,87–49,92 fps en el arte final con Animation en un enemigo. Cualquier nivel nuevo debe medir su propio peor frame, no heredar la cifra.
- **Validación:** `animation-gate.sh`, `collision-gate.sh` y visión formal Ollama; ver [`VALIDATION.md`](../../../../../games/500_caverna/VALIDATION.md) y [`PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`](../../../../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md).

Volver a la [base común](00_base_assets_tiled_ficheros.md) · [índice de géneros](README.md) · [roadmap de géneros](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).
