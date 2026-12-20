# Tutorial base por género: assets, Tiled, ficheros y esqueleto común

Este tutorial es la **base compartida** de las guías de género (`01_plataformas`, `02_shooters`, `03_crpg`, `04_beat_em_up`, `05_puzzles`). Explica cómo entrar por la fachada de juego, cómo se preparan los assets y los mapas de Tiled en host, cómo se cargan hoy en el Amiga y qué parte del flujo todavía es hoja de ruta. El objetivo es que un programador que llega nuevo no tenga que adivinar registros, punteros ni formatos de fichero.

> **Alcance vigente:** A500/OCS, PAL, objetivo de 50 fps. AGA/A1200 está aplazado. El contrato completo de la fachada y sus límites está en [`PUBLIC_GAME_API.md`](../../../architecture/PUBLIC_GAME_API.md), [`ROADMAP_GAME_API.md`](../../../../guides/roadmap/ROADMAP_GAME_API.md) y [`analisis-cierre-api-juego.md`](../../../../guides/roadmap/analisis-cierre-api-juego.md).

## 1. El bucle mental: pide juego, no registros

Un juego del engine implementa `init`, `update` y `render` sobre `eng::App`; `App` conduce el latido de VBlank, la pasada de sprites (antes del scroll), las capas de scroll y el `present` del frame. El juego declara **intenciones** (`SpriteDesc`, `Camera2D`, `TilemapView`, `ScenePlan`, `IntentQueue`) y el engine decide Copper, Blitter, sprites HW, BOBs o CPU. Ver `engine/include/eng/api/game.hpp:228` (`push_scene`), `game.hpp:279` (`input`), `game.hpp:941` (`screen`) y `engine/include/eng/scene/dpf_world.hpp:81` (`DpfWorld`).

```text
init(App&) ──► alta de assets, mapa, capas, actores y escena
                    │
update(App&) ──► input + simulación + cámara + alta/baja de actores
                    │
App ──────────► pasada de sprites + capas de scroll
                    │
render(App&) ─► Screen / HUD / overlays (sin tocar Copper ni bitplanes)
                    │
VBlank ───────► present / intercambio de buffers
```

El patrón mínimo de un juego actual es el de `games/000_template` y `games/500_caverna`: `main()` es el *composition root* (backend, `GameDisplay`, `run_demo`) y el juego se escribe con el vocabulario de dominio. Un fragmento de arranque válido para las guías es:

```cpp
#include <eng/api/api.hpp>
#include <eng/platform/amiga/entry.hpp>

#include "assets.manifest.hpp" // generado por gen-manifest.mjs

struct MiJuego {
    void init(auto& app) {
        auto& assets = app.game_assets();
        if (!mi_namespace::register_assets(assets)) {
            eng::amiga::mark_failed(eng::debug::BootFail::Game);
            return;
        }
        // app.load<eng::playfield::TilemapView>("mapa") y resto de contenido
    }
    void update(auto&) {}
    void render(auto&) {}
};

int main() {
    MiJuego game {};
    eng::GameDisplay display {};
    display.width = 320u;
    display.height = 208u;
    display.color_depth = 1u;
    return eng::amiga::run_demo(game, display, eng::amiga::VblankWait::Polling);
}
```

El fragmento anterior es el **esqueleto de integración**; cada tutorial de género añade el mapa, los actores, la cámara y las mecánicas. El nombre `mi_namespace::register_assets` es el `namespace` declarado en tu `assets.manifest.json` (no lo inventes a mano: lo emite `gen-manifest.mjs`).

## 2. Configurar assets: manifiesto, geometría y pipeline host

### 2.1 De dónde salen los assets

```text
assets/... (arte fuente, audio, bancos)
        │  tools/amiga-tiles / tools/tiled / generadores host
        ▼
out/assets/... (bancos, bundles, previews)
        │  tools/assets/gen-manifest.mjs
        ▼
src/assets.manifest.json ──► src/assets.manifest.hpp (generado)
        │                          │
        │                          ▼
        │                 app.game_assets() / app.load<T>()
        └─ también: tools/tiled/cook-map.mjs ──► selected/map.bundle + map_bundle.h
```

- **Imágenes/tiles:** `tools/amiga-tiles/README.md` describe cuantización, dither, paletas, layouts y bancos X-Limited. No se cuantiza ni se convierte PNG/TMX en el 68000; el Amiga recibe bytes ya cocinados.
- **Tiled:** el proyecto `.tmx`/`.tsx` es **formato de autoría**. El parser estructural `tools/tiled/parse-tmx.mjs` emite `eng.tiled-ir` v1; `compose-map.mjs`, `cook-map.mjs`, `cook-objects.mjs`, `cook-collision.mjs` y `cook-animations.mjs` producen el `MapBundle` y sus artefactos. Ver [`tools/tiled/README.md`](../../../../../tools/tiled/README.md) y [`TILED.md`](../../../../guides/roadmap/TILED.md).
- **Manifiesto de juego:** `assets.manifest.json` declara nombre de dominio, `kind`, ruta(s) y geometría; el generador emite `assets.manifest.hpp` con `INCBIN`, accesores y `register_assets(Assets&)`. El header es generado: **no se edita a mano**; el gate `node tools/check/asset-manifests.mjs` falla si diverge. Ver [`ASSET_MANIFEST.md`](../../../../tools/ASSET_MANIFEST.md) y `tools/assets/gen-manifest.mjs:1`.

### 2.2 Tipos del manifiesto

| `kind` | Contenido | Geometría que viaja en el JSON | Uso de juego |
|---|---|---|---|
| `bitmap` | imagen planar (fondo, sala, panel) | `width`, `height`, `planes`, `layout` | `Screen::bitmap(...)` o `app.load<...>` |
| `sprite` | hoja de BOB/actor (frames) | `width`, `height`, `planes`, `frames`, `frame_stride`, `layout`, `draw`, `mask_pack` | `Assets::sprite(name)`; `SpriteDesc` |
| `sample` | muestra SFX 8-bit con signo | `voices` (opcional); longitud múltiplo de 4 | `app.play_sfx(name)` |
| `music` | módulo (P61/Protracker según el pipeline) | — | `app.play_music(name)` |
| `palette` | palabras `COLORxx` | `colors` | `PaletteWords` de la capa |
| `tilemap` | banco de tiles + ids de mapa | `bank_stride_words`, `cols`, `rows` | `TilemapView` (`app.load<TilemapView>`) |

Las firmas actuales están en `engine/include/eng/api/assets.hpp:289` (`add_tilemap`), `assets.hpp:347` (`tilemap`) y `assets.hpp:360` (`load<T>`); el acceso de juego está en `engine/include/eng/api/game.hpp:402` (`game_assets`), `game.hpp:406` (`tilemap`) y `game.hpp:418` (`load<T>`). El sonido por nombre está en `game.hpp:359` (`play_music`) y `game.hpp:384` (`play_sfx`).

### 2.3 Ejemplo de `assets.manifest.json`

```json
{
  "namespace": "mi_juego",
  "assets": [
    { "name": "hero", "kind": "sprite", "path": "assets/amiga/sprites/mi_juego/hero.bpl",
      "width": 16, "height": 16, "planes": 2, "frames": 2, "frame_stride": 64,
      "layout": "interleaved", "draw": "cookie_cut", "mask_pack": "interleaved_pair" },
    { "name": "boom", "kind": "sample", "path": "assets/amiga/audio/boom.raw", "voices": 4 },
    { "name": "tema", "kind": "music", "path": "assets/amiga/audio/tema.p61" },
    { "name": "terrain", "kind": "tilemap", "bank": "ruta/terrain.bank",
      "tiles": "ruta/terrain.ids", "bank_stride_words": 48, "cols": 256, "rows": 32 },
    { "name": "pal", "kind": "palette", "path": "ruta/pal.dat", "colors": 32 }
  ]
}
```

Los `path`, `bank` y `tiles` son rutas relativas a la **raíz del repo** (así las consume `INCBIN`). `bank_stride_words` es el número de palabras por tile del banco (por ejemplo `cols*rows*planes` según el layout que emita tu pipeline); no lo deduzcas de `cols/rows` del mapa: cópialo del `tilebank` generado. El manifiesto de la demo 215 es un ejemplo real de `tilemap` + `palette` en `demos/techniques/amiga/playfield/215_asset_tilemap_scroll/src/assets.manifest.json`.

### 2.4 Generar y comprobar

```bash
node tools/assets/gen-manifest.mjs games/mi_juego/src/assets.manifest.json
node tools/check/asset-manifests.mjs
```

El primer comando reescribe el `.hpp` generado; el segundo es el gate de sincronización que también corre en la suite. No edites el `.hpp` para «arreglar» una ruta o una geometría: cambia el JSON y regenera. Para un asset que no use el manifiesto (por ejemplo, un banco cocinado de Tiled), cárgalo como asset de juego con `app.game_assets().tilemap`/`add_tilemap` o sigue el camino de `MapBundle` de la sección 3.

## 3. Tiled: autoría en host, bundle en el Amiga

El flujo recomendado para un mapa de Tiled es:

```bash
# 1. Ver el IR y los diagnósticos del proyecto Tiled (host)
node tools/tiled/parse-tmx.mjs "ruta/Mapa.tmx" --out out/tmp/mapa.ir.json

# 2. Componer capas/grupos/objetos para validar el arte bakeado (host)
node tools/tiled/compose-map.mjs "ruta/Mapa.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
  --out out/assets/tiled/mi-mapa

# 3. Cocinar perfiles (8c/16c/32c/EHB o custom), dither y selección
node tools/tiled/cook-map.mjs "ruta/Mapa.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
  --out out/assets/tiled/mi-mapa --profiles 16c,32c,ehb \
  --dither checker --select 32c
```

Un `cook-plan` mínimo para un mapa de juego con fondo estático, capa viva y objetos podría empezar así; consulta el esquema real y las reglas de cada capa en `tools/tiled/README.md`:

```json
{
  "profile": "a500-ocs",
  "palette": { "mode": "global", "colors": 32 },
  "layers": { "Fondo": "baked", "Terreno": "baked", "Props": "overlay" },
  "objects": { "Spawns": "decor" },
  "animations": { "mode": "patch", "max_visible_cells": 48 }
}
```

Los comandos exactos, opciones de `--palette`/`--planes` y el plan de cocina están documentados en [`tools/tiled/README.md`](../../../../../tools/tiled/README.md). El resultado `selected/map.bundle` se abre en el juego con `eng::Level::open(bytes, options)` (`engine/include/eng/level.hpp:60`): expone `base()`, `find_layer(name)`, `tile_at`, `visual_id_at`, `logic_objects()`, `objects()`, `collision()`, `rect_free()`/`sweep_free()` y `LayerPresenter` (`engine/include/eng/field/level_presenter.hpp:70`). Las capas, colisiones, objetos y animaciones que viajan en v2/v3 están descritos en [`TILED_MAP_RUNTIME.md`](../../../architecture/TILED_MAP_RUNTIME.md) y el estado real en [`LEVEL_API_STATUS.md`](../../../architecture/LEVEL_API_STATUS.md).

### 3.1 Qué Tiled se puede usar hoy

- **Ortogonal** finito o infinito con chunks y origen lógico; capas de tiles, grupos, `imagelayer`, `objectgroup`, objetos rect/polígono/polilínea/punto/tile-object, animaciones por tile, atlas y colecciones de imágenes, CSV/XML/base64 gzip/zlib y flips H/V/D en crudo.
- **Rechazos explícitos:** `zstd`, orientaciones hex/staggered y plantillas `template`; no se descartan en silencio. `TILED.md` detalla el subconjunto.
- **Objetos lógicos:** `EGMP` trae spawn/trigger/collider/door/mechanism/decor; `Level::open` los decodifica automáticamente a una tabla fija de hasta 128 y `logic_objects()` queda lista sin bindings manuales (si el mapa supera la capacidad, `open` devuelve `LevelError::LogicObjectCapacity`). `bind_logic_objects` sigue disponible para sustituirla por una tabla externa.
- **Capas vivas animadas:** si el bundle trae tablas `EANM`, `TileAnimator::configure_asset` + `Level::configure_layers_from_animator(animator, cover_layer, occluder_mask)` crea los bindings `AnimatedOverlay` (prioridad fondo/decor/foreground) y marca como `Occluder` las capas de la máscara (se pintan en `after_actors`); el parallax sigue siendo manual con `configure_layers`. `cook-map.mjs` genera `layer_bindings.h` con `kTiledLayerOccluderMask`/`kTiledLayerCoverLayer` y `kTiledParallaxPlane`/`kTiledParallaxDiv` a partir de los metadatos del cook-plan (`render.modes`/`layers`/`objects` y `render.parallax` tipado, `tools/tiled/layer-bindings.mjs`, `validate-cook-plan.mjs`); las demos 207 y 214 lo consumen y HOST-507 valida overlay y occluders.
- **Cocinado actual:** fondo bakeado opaco + banco/mapa + `EGMP` de gameplay/objetos/shapes, `EOBJ` de metadatos de arte y `EANM` de animaciones. Las capas vivas generales (`Overlay`/`Occluder`/`Parallax`) y el compositor automático de varias capas son trabajo en curso (T5/T6); las capas estáticas y los objetos de runtime son el camino estable.
- **Isométrico:** el parser lee el formato, pero el presenter isométrico y la sala cocida son T7 (hay proyección/clave de profundidad `eng::map::IsoProjection`/`IsoDepthKey` en `engine/include/eng/map/iso.hpp:31` y `:87`; falta el consumidor/demo). Para un prototipo iso hoy se cuece una sala 2D y se ordena con esas utilidades; ver [`03_crpg.md`](03_crpg.md).

### 3.2 Cargar el bundle y usarlo

El camino de contenido es `Level` + `LevelPresenter`/`App::add_level` (`engine/include/eng/level.hpp` y `engine/include/eng/api/game.hpp:688`), con `LevelOpenOptions` y arenas de objetos/polígonos cuando el bundle trae `EOBJ`/`EPOL`; el estado y los límites de cada pieza están en `LEVEL_API_STATUS.md`. Para un mapa simple que no necesite objetos ni animaciones, la puerta más corta es el `tilemap` del manifiesto + `eng::TileScroll` (`engine/include/eng/api/scroll.hpp:80`) o el patrón `DpfWorld` de `games/500_caverna/src/main.cpp:110`; las demos 203/204/205/206/207/208/213/214/215 son los consumidores de referencia.

## 4. Sistema de ficheros y carga en runtime: qué existe y qué no

Hay dos caminos que conviene no confundir:

| Camino | API | Qué hace hoy | Límite / siguiente paso |
|---|---|---|---|
| **Assets de compilación** | `app.game_assets()` (`game.hpp:402`), `app.load<T>()` (`game.hpp:418`) | Resuelve por nombre los assets del manifiesto `INCBIN`/generado, con geometría y registro tipado. | El contenido viaja en el binario/DH; no hay decodificación genérica de formatos desde disco para todos los tipos. |
| **Runtime de ficheros/caché** | `app.assets()` (`game.hpp:492`), `app.load_asset(path,size,policy,prio)`, `AssetCache`/`Vfs`, `FileTilePageSource` | Carga asíncrona, presupuesto, prioridad, estados y vista de bytes; las páginas de tiles Tiled pueden leerse por `FileTilePageSource`. | `load<T>` tipado desde disco para cualquier asset y el VFS normalizado de DOS están en R6/J1; ver [`ROADMAP_RESOURCES.md`](../../../../guides/roadmap/ROADMAP_RESOURCES.md) y [`FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md`](../../../architecture/FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md). |

Para un tilemap de dos ficheros (banco + celdas) ya cocinados, `eng::TilemapFile<BankCapacity, CellsCapacity>` (en `eng/api/world.hpp`) hace el `begin(bank, cells, stride, cols, rows, palette)`, reparte `on_msg` y devuelve `view()` listo para `TileScroll`/`DpfWorld` al estar `done()`; HOST-526 lo valida. Para la paleta, `eng::res::PaletteFile<MaxColors>` (en `eng/api/core.hpp`, HOST-527) lee un fichero big-endian de `2 * n` bytes, rechaza tamaños impares/truncados o mayores que la capacidad y entrega `PaletteWords` cuando `done()`. Para un `MapBundle` completo, `eng::LevelFile<Capacity>` (en `eng/api/world.hpp`, HOST-528) compone `FileBuffer` + `Level::open(bytes, options)` y deja `level()`/`bytes()` listos cuando `done()`, con `failed()` y `level().error()` si el fichero o el bundle no validan. La demo 216 carga así terreno (banco + celdas) y paleta propios desde `DH1:` (`prepare.sh` + `tools/assets/gen-216-terrain.mjs`) y los liga a `TileScroll`. La demo 217 lleva el caso `MapBundle` al límite: carga Beginning Fields por bandas con `LevelFile`, lo presenta con `PagedLevelPresenter` y 4 slots + staging, con eviction real y recarga en sitio desde `DH1:pages.bin`; su `VALIDATION.md` mide misses, bytes y fps (excepción documentada sobre el suelo de 25 fps). Con `App` y display propio, bombea `TilemapFile` en el hook `prestart()` de `run_demo`, que se ejecuta antes del takeover con AmigaDOS vivo: el takeover apaga las IRQ que AmigaDOS necesita para resolver la E/S; la carga asíncrona por frame bajo ese takeover sigue siendo deuda de G0.1. `StripComposer` ajusta `DIWSTOP` a `viewport_h` (`strip_diwstop_for_viewport`, HOST-245) para que un viewport de 208 líneas no muestre basura de las 48 filas que no existen en el anillo. Para un fichero completo (bundle de mapa Tiled, configuración o lote de datos), `eng::res::FileBuffer<Capacity>` (en `eng/api/core.hpp`) envuelve `AsyncRead` con un buffer fijo: `begin(path)`, `on_msg(FileDone)` por frame y `bytes()`/`view<Tag>()` cuando `done()`; después `level.open(file.bytes())`. Es reutilizable por cualquier género y cubre la lectura asíncrona sin gestionar el cookie de E/S. Para bitmaps planares cargados en Chip por `AssetRuntime` (pedidos con `MemoryRequest::Chip`), `assets.chip_view<eng::PlaneTag>(id)` certifica el banco y `eng::graphics::planar_bitmap_view(view, width, height, planes, layout)` valida geometría y tamaño sin copiar; HOST-332 lo cubre. Para hojas de sprite, `eng::graphics::decode_sprite_view(chip_view<eng::BobTag>(id), width, height, planes, frames, frame_stride)` valida la reserva y devuelve un `Sprite` listo para `draw` (HOST-332). Para un tilemap runtime, `eng::playfield::decode_tilemap_view(assets.bytes<eng::TileBankTag>(bank_id), assets.bytes<eng::MapCellsTag>(tiles_id), bank_stride_words, cols, rows)` valida palabra/geometría y devuelve `TilemapView` listo para `TileScroll`/`DpfWorld` (HOST-332). Para un juego de taller/pruebas, usa el manifiesto y los blobs incluidos; para contenido editable en runtime, usa `app.assets()`/VFS y presupuesta la carga fuera del frame. No uses `fopen`, DOS ni `AllocMem` en la lógica del juego: el mini-OS y los mensajes son la vía de E/S (`docs/engine/architecture/MINI_OS_IO.md`).

## 5. Esqueleto común de juego (escenas, cámara, actores, HUD)

1. **Estados:** `app.push_scene`/`pop_scene`/`set_scene` (`game.hpp:228`, `:266`); una escena de título, una de juego y una de game over; `enter` puede llamar `app.play_music("tema")` y `exit` limpiar estado.
2. **Mundo:** `DpfWorld` para fondo con scroll + capa FG + actores, o `TileScroll` para un fondo de tiras, o `Level`/`LevelPresenter` para un mapa Tiled. La cámara se expone con `Camera2D` o con el `track_camera`/`set_camera` del mundo; no se escribe `BPLCON1`.
3. **Actores:** `SpriteDirector` bajo `DpfWorld` (`add_actor`, `move_actor`, `remove_actor`, `advance_animations`); `Animation` (`engine/include/eng/graphics/animation.hpp:23`) da frames y duración; `ActorAnimationBudget` limita ticks, DATA y BOB (`engine/include/eng/api/budget.hpp`).
4. **Dibujo inmediato:** `Screen` (`clear`, `fill`, `frame`, `line`, `circle`, `pixel`, `text`, `sprite`, `bitmap`, `present`) para menús, HUD, piezas de puzzle o fondos cocinados; el `Screen` no ve planos ni punteros (`engine/include/eng/api/game.hpp:941`).
5. **Entrada:** `app.input()` (`input::InputAggregator`) o mensajes del mini-OS; el juego no lee `JOY0DAT`/`VPOSR` en el bucle.
6. **Validación:** build + run + `measure-fps` + secuencia + visión Ollama; ver [`PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`](../../../../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md) y [`DEMO_VISUAL_DEBUG.md`](../../../../guides/methodology/DEMO_VISUAL_DEBUG.md).

## 6. Guías por género y hoja de ruta

| Guía | Qué construye | Consumidor de referencia |
|---|---|---|
| [`01_plataformas.md`](01_plataformas.md) | Plataformas lateral (Mario/Rainbow Islands) y Metroidvania. | `games/500_caverna`, demos 203/204/205/215. |
| [`02_shooters.md`](02_shooters.md) | Shooter horizontal, vertical y omnidireccional. | Patrón `DpfWorld` + proyectiles de Caverna; demos 205/110/111. |
| [`03_crpg.md`](03_crpg.md) | CRPG cenital, caballera e isométrica. | `games/400_rpg_slice`, `demos/features/rpg/amiga/001_rpg_dungeon`. |
| [`04_beat_em_up.md`](04_beat_em_up.md) | Beat-em-up lateral con profundidad de suelo y oleadas. | Patrón de actores/caja de Caverna; sin demo dedicada todavía. |
| [`05_puzzles.md`](05_puzzles.md) | Puzzles de fichas, lógica, inventario y deslizamiento. | `Screen`, `DpfWorld`/`TilemapView`, `eng::rpg` para puzzles de aventura. |

Las carencias concretas de cada género, con prioridad y dependencias, viven en [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).

Volver al [índice de tutoriales](../README.md) · [índice del manual](../../README.md).
