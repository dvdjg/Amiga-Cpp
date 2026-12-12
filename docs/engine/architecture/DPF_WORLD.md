# `DpfWorld`: mundo de juego DPF canónico (A500)

`eng::scene::DpfWorld<Backend, MapT, ScrollConsts, …>` (`engine/include/eng/scene/dpf_world.hpp`, reexportado por `eng/api/api.hpp`) es la **fachada de nivel A** para un juego 2D de A500 con **fondo de tiles con scroll + capa de objetos FG + actores**. Posee el motor `XlimitedScene` (corcóscru/DPF 3+3), su adaptador `ScrollLayer` y la pasada `SpriteDirector`/`SpriteDirectorPass`, y los registra en el `App` con `begin(app, plan)`.

El juego **no nombra** `XlimitedScene`, `XlimitedScrollLayer`, `SpriteDirector`, `SpriteDirectorPass`, `FramePlan`, `RasterLayout`, `BPLxPT`, `CopperIntent` ni tipos del backend. La geometría y las capacidades se fijan en compilación (sin heap); el backend se instancia en `main()`.

## Cuándo usarlo

- Es la estrategia **`Dpf`** del planner de escenas (`ROADMAP_GAME_API.md` §7): dos capas a banda completa, BG con scroll y FG de objetos.
- Para single-playfield usar `eng::TileScroll`/`playfield::StripScrollLayer`; para bandas/split-screen, `scene::ScenePlan`/`RasterLayout` (nivel B).
- No sustituye al planner general (Single/Dpf/Bands automático), que sigue siendo deuda declarada.

## Ejemplo mínimo

```cpp
#include <eng/api/api.hpp>

using MapView = eng::playfield::FixedTileLayerMap<256>;

struct MyGame {
    // Capacidades en compilación: 16 actores, 10 visuales, 32 placements, 4 eventos de paleta.
    eng::scene::DpfWorld<eng::amiga::AmigaBackend, MapView, kScroll, 16u, 10u> world;

    void init(auto& app) {
        // 1) Plan declarativo: BG con scroll + FG tipo lienzo (PF2 delante).
        eng::scene::ScenePlan<2u> plan {};
        (void)plan.add(eng::scene::LayerRole::Background, {}, bg_scroll);
        (void)plan.add(eng::scene::LayerRole::Foreground,
                       eng::scene::LayerPlacement {0u, 0u, 2u}, fg_scroll);

        // 2) Datos del juego (mapas, paleta, callbacks de fila, arte de sprites).
        world.config().map.cells = bg_cells;
        world.config().map2.cells = fg_cells;
        world.config().fg_row_fn = &cave_row;
        world.config().bg_row_fn = &terrain_row;
        world.config().sprite_data_bytes = 10u * 64u;

        // 3) Arranque: siembra el plan, arranca la escena y registra capa + pasada.
        if (!world.begin(app, plan)) { /* fallo de arranque */ }

        // 4) Arte + actores (después de begin; la escena ya reservó el bloque DATA).
        auto words = world.sprite_words();
        write_art(words);
        const auto hero_visual = world.add_visual(hero_desc);
        m_hero = world.add_actor({.content = eng::scene::SpriteVisualRef::simple(hero_visual),
                                  .x = 100, .y = 80});
    }

    void update(auto& app) {
        world.set_camera(world.camera_x() + 2, world.camera_y());
        world.move_actor(m_hero, 100, 80);
        world.advance_animations();      // opcional: animación de contenido
    }
};
```

## Contrato de la fachada

| Llamada | Qué hace |
|---|---|
| `config()` | Config del motor: mapas, paleta, callbacks de fila, presupuesto de sprites y `sprite_data_bytes`. Se rellena antes de `begin`. |
| `begin(app)` | Siembra `config`, liga la cámara, registra la capa y la pasada en el `App`. |
| `begin(app, plan)` | Como `begin(app)`, pero siembra geometría/paleta/roles desde un `ScenePlan<2>` DPF. |
| `set_camera(x, y)` / `camera_x()` / `camera_y()` | Cámara de juego en píxeles de mundo; el motor la sigue por frame. |
| `sprite_words()` | Bloque DATA de sprites (Chip) para escribir el arte procedural; válido tras `begin`. |
| `add_visual(visual)` | Alta de contenido reutilizable (hoja/geometría/frames). |
| `add_actor(desc)` / `remove_actor(id)` | Alta/baja con `request_emit` automático: el canal nuevo se publica sin que el juego lo recuerde. |
| `move_actor(id, x, y)` | Posición de pantalla; el camino `refresh_positions` actualiza POS/CTL sin reemitir la estructura. |
| `advance_animations(ticks)` | Avanza animaciones de contenido (arte desacoplado del movimiento). |
| `report()` | `SpriteLoadReport` del último frame (HW/BOB/CPU, canales, reuso, palabras de Copper/Blitter, avisos). |
| `scene()` / `director()` / `config()` | Escape documentado para animador de tiles, bandas de paleta, save-under o presupuesto avanzado. |

## Gestión de hardware

- **Un motor, una pasada:** `App` ejecuta la pasada de sprites antes del scroll y ejecuta el plan de BOB entre el avance del scroll y `compose`. La fachada no duplica ese orden.
- **DMA de sprites:** `SpriteDirector` decide Sprite HW/BOB/CPU según `SpriteHint`, reutiliza canales por línea y pide emisión completa solo al alta/baja; el movimiento usa `refresh_positions` y parcheo por placement.
- **Scroll:** `XlimitedScene` mantiene el anillo, el walk horizontal y el staging; `App::add_scroll_layer` arranca y conduce la capa. La cámara es un `s32` de mundo, no un registro.
- **Presupuesto:** `report()` expone el coste de materialización; el `FramePlan` del host conserva su `BlitBudget` y el `AudioBudget` sigue en su plan.
- **Coste de fachada:** cero asignaciones por frame; el juego solo mueve la cámara y los actores. La Caverna mide **49,67 fps** (142 805 ciclos/frame, 1,007 campos, `stable=true`) con fuego mantenido y proyectiles dinámicos.

## Límites y evolución

- Es la estrategia **Dpf**; el planner que elige Single/Dpf/Bands y una geometría de juego por datos (editor/carga) siguen en `ROADMAP_GAME_API.md` §7.
- El arte de sprites se escribe en el bloque DATA de la escena (Chip); el manifiesto de assets cocinados y la carga desde disco son J1/J4.
- La cámara y el mapa deben respetar el ancho de mundo y el anillo declarados en `ScrollConsts`; los mapas toroidales y los límites de scroll se documentan en `PLAYFIELD_SCROLL_ARCHITECTURE.md`.

## Referencias

- [ROADMAP_GAME_API.md](../../guides/roadmap/ROADMAP_GAME_API.md) §7 (planner de escena) y §3 (display).
- [SPRITE_DIRECTOR.md](SPRITE_DIRECTOR.md) (actores/representación).
- [PLAYFIELD_SCROLL_ARCHITECTURE.md](PLAYFIELD_SCROLL_ARCHITECTURE.md) y [DISPLAY_COMPOSITION.md](DISPLAY_COMPOSITION.md).
- [games/500_caverna](../../../games/500_caverna/README.md) (consumidor real y medición).
