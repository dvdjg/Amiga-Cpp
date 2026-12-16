# Tutorial: CRPG cenital, caballera e isométrica

Un CRPG combina **mundo persistente** (hechos, objetos, inventario, equipo, atributos, reloj, guardado), **interacción** (hablar, coger, usar, abrir, comprar, combatir) y **presentación** (mapa, personajes, HUD, diálogo/tienda). El engine ya ofrece el núcleo `eng::rpg` y un vertical slice de referencia, `games/400_rpg_slice` (aldea, bosque, torreón, quests cruzadas, combate con `resolve_damage`, inventario y HUD) además de la demo `demos/features/rpg/amiga/001_rpg_dungeon` (interacción, forja, llave, hambre). Este tutorial explica cómo montar las tres cámaras y qué queda en el roadmap.

> **Estado:** `eng::rpg` tiene M0–M2 cerrados y piezas de M3/M5 (`combat.hpp`, `quest.hpp`, `world.hpp`) ejercitadas por `games/400_rpg_slice`; M4 (sociedad/economía), diálogo/journal completo, UI de CRPG y el presenter isométrico están pendientes. El slice 400 mide ~46,3 fps, no 50 (`games/400_rpg_slice/VALIDATION.md`). Ver [`ROADMAP_RPG.md`](../../../../guides/roadmap/ROADMAP_RPG.md) y [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).

## 1. Tres cámaras, un mismo núcleo lógico

```text
Cenital (Zelda/Ultima)       Caballera 3/4                    Isométrica
┌─────────────┐              ┌─────────────┐                  ╱╲  ╱╲
│ □ □ □ □ □   │              │  /|  /|  /| │                 ╱  ╲╱  ╲
│ □ @ □ □ □   │              │ / | / | / | │                ╲  ╱╲  ╱
│ □ □ □ ■ □   │              │/  |/  |/  | │                 ╲╱  ╲╱
└─────────────┘              └─────────────┘                  u,v lógicos
  mover en 4/8 direcciones     Y dibuja profundidad         IsoProjection + IsoDepthKey
```

La lógica de juego debe vivir en **coordenadas lógicas** (`tx,ty` o `u,v`), no en píxeles de pantalla. El render traduce a pantalla según la cámara; en isométrico, `eng::map::IsoProjection<S>` (`engine/include/eng/map/iso.hpp:31`) proyecta `(u,v,elevation)` y `IsoDepthKey` (`iso.hpp:87`) da el orden de dibujo. La colisión y el pathfinding se hacen sobre la rejilla lógica; el arte se dibuja en la proyección elegida.

## 2. Núcleo RPG: qué usar

| Necesidad | Pieza actual | Fuente |
|---|---|---|
| Hechos persistentes de mundo/quest | `FactStore<MaxFacts>`, `FactSet` | `engine/include/eng/rpg/facts.hpp:36` |
| Objetos tipo + instancia y catálogo | `ItemDef`, `ItemInstance`, `ItemStore` | `engine/include/eng/rpg/items.hpp:56`, `:69` |
| Bolsa, equipo y atributos derivados | `ItemBag`, `Equipment`, `StatSheet`, `recompute_stats` | `inventory.hpp:27`, `equipment.hpp:34`, `stats.hpp:43` |
| Recetas y afijos/mejora | `Recipe`, `craft`, `apply_affix`, `reinforce` | `craft.hpp:36`, `affix.hpp` |
| Reloj de mundo | `WorldClock` | `clock.hpp:32` |
| Guardado determinista por componente | `save_all`/`load_all` | `save.hpp:234` |
| Entidades, suelo, cerraduras, uso | `WorldEntity`, `pick_up`/`drop_item`, `LockSet` | `world.hpp:69`, `interaction.hpp` |
| Combate por fases | `Vitality`, `resolve_damage` | `combat.hpp:45`, `:115` |
| Quests declarativas sobre hechos | `QuestBook`, `QuestRuntime`, `quest_tick` | `quest.hpp:67`, `:143` |

El estado de juego se declara con capacidades fijas en BSS (por ejemplo `FactStore<64>`, `ItemStore<128>`, `ItemBag<16>`), sin heap. Las tablas de contenido (tipos de objeto, recetas, afijos, quests) son `constexpr` en ROM al principio; el núcleo recibe `Span` sobre ellas. El presupuesto típico ronda 1,6 KB de estado + ~130 B por actor (`RPG_LAYER.md` §9).

### 2.1 Un bucle mínimo de CRPG

Incluye las cabeceras de dominio que uses (`<eng/rpg/facts.hpp>`, `items.hpp`, `inventory.hpp`, `equipment.hpp`, `stats.hpp`, `clock.hpp`, `craft.hpp`, `affix.hpp`, `combat.hpp`, `quest.hpp`, `save.hpp`, `world.hpp`, `interaction.hpp`) y `<eng/map/iso.hpp>` si vas a isométrico; `eng/api/api.hpp` no incluye `eng::rpg` ni `iso.hpp` (ver `engine/include/eng/api/api.hpp`). El bloque siguiente es un **fragmento de estado** (las tablas `kQuest*` son contenido del juego y no se muestran):

```cpp
struct Crpg {
    eng::rpg::FactStore<64> facts {};
    eng::rpg::ItemStore<128> items {};
    eng::rpg::QuestRuntime<8> quests {};
    eng::rpg::QuestBook quest_book {kQuestDefs, kQuestStages, kQuestConds, kQuestActs};
    eng::rpg::Vitality hero_hp {.hp = 20u, .hp_max = 20u};
    eng::rpg::StatSheet<16> hero_stats {};
    eng::rpg::WorldClock clock {};

    void update(auto& app) {
        eng::rpg::advance_minutes(clock, 1u); // 1 minuto de juego
        // 1) input → intenciones (moverse, usar, atacar, hablar)
        // 2) resolver reglas del juego y mutar facts/items/stats
        // 3) quest_tick(facts, quest_book, quests, *this)
        // 4) presentar estado; el render no calcula reglas
    }
};
```

Las reglas viven en funciones/sistemas, no en el `render`. Un ataque usa `resolve_damage` y `apply_damage` (`combat.hpp:115`); el resultado se convierte en hechos (`Died`, `WolfKills`, `DoorOpened`) y las quests/tiendas/guardias reaccionan leyendo el `FactStore`, sin llamarse entre sí. El slice 400 usa exactamente ese patrón en `games/400_rpg_slice/src/main.cpp:521` (`RpgSlice`), `:526` (`QuestBook`), `:527` (`CombatTables`), `:1016` (`resolve_damage`) y `:1383` (`quest_tick`).

## 3. Presentación cenital y caballera

Para **cenital** (4/8 direcciones) y **caballera 3/4** (personaje de perfil sobre un plano con profundidad), el camino actual más corto es una **sala/imagen cocinada** más parches de actores, como hace `games/400_rpg_slice` (sala de 20×14 tiles de 16 px, tres salas pre-cocinadas, actores por streaming, HUD fusionado). Alternativas según el tamaño:

- **Sala pequeña / prototipo:** un `tilemap` del manifiesto (`kind:"tilemap"`) o una imagen planar `kind:"bitmap"` y `Screen::bitmap(...)`; los actores se dibujan con `Screen::sprite`/`MapSpriteCache` o con `SpriteDirector`. El juego mantiene `tx/ty` y mueve sprites de 16×16.
- **Mundo con scroll:** `DpfWorld` (fondo + capa FG + actores) para cenital/caballera; `Level`/`LevelPresenter` si el mapa viene de Tiled y necesitas colisión/objetos/animaciones. La colisión se consulta por `rect_free` o por tu rejilla de sólidos; el jugador/cámara usan `Camera2D`/`set_camera`.
- **Profundidad 3/4:** ordena actores y props por `pie` (Y del pie) antes de dibujar; en `SpriteDirector` puedes usar `z`/prioridad y en un render por `MapSpriteCache` ordenar por `foot_y`. El objeto Tiled `foreground`/`occluder` ya lleva `foot_y`/`sort_key` en `MapObjectsView` (ver `tools/tiled/README.md` y `208_tiled_occlusion_objects`).
- **Movimiento:** el slice 400 mueve por casillas de 16 px con `eng::util::astar` sobre una rejilla de 32×16 para el guion/NPCs (`games/400_rpg_slice/src/main.cpp:82`, `:594`); para un jugador libre, integra velocidad entera y resuelve caja 16×16 contra sólidos. No uses `float` en el bucle caliente.

### 3.1 Tiled y assets del CRPG

1. **Mapa:** en Tiled separa `Base` (suelo/paredes), `Overlay` (decoración transparente) y `ObjectGroup` (spawn de NPCs, cofres, puertas, triggers). Cocina con `tools/tiled/cook-map.mjs` y un `cook-plan` que declare la paleta y el papel de cada capa; consulta `TILED_MAP_RUNTIME.md` §3–§5 y `TILED.md`.
2. **Objetos:** los props de arte (`foreground`/`occluder`) se cuecen con `cook-objects.mjs`/`map-objects.mjs`; los objetos lógicos (`spawn`, `trigger`, `collider`, `door`, `mechanism`, `decor`) viajan en `EGMP` y se consultan con `Level::logic_objects()` (`engine/include/eng/level.hpp:406`). Las propiedades personalizadas de Tiled se conservan en el parser, pero el runtime solo las expone si tu tabla/cooker las tipa.
3. **Retratos, iconos, fuentes:** `kind:"bitmap"`/`kind:"sprite"` y la paleta del manifiesto; el HUD de juego usa `eng::hud` o `Screen::text_words`. La UI de ventanas (`eng::ui`) está en roadmap: hoy inventario/journal se dibujan con `Screen`/HUD y se enlazan a datos de `eng::rpg` sin duplicar el estado.
4. **Audio:** música por escena (`app.play_music`), SFX por nombre (`app.play_sfx`); consulta el presupuesto de voces en `ROADMAP_AUDIO.md`.

## 4. CRPG isométrico

`eng::map::IsoProjection` y `IsoDepthKey` están implementados y testeados en host (HOST-510), pero **no hay aún un presenter isométrico general** ni la demo de sala iso (T7 de `ROADMAP_TILED_WORLD_SUPPORT.md` está parcial). Para un prototipo hoy:

```cpp
eng::map::IsoProjection<eng::s32> iso {
    .origin_x = 160, .origin_y = 32, .half_width = 16, .half_height = 8};
eng::s32 u = 3, v = 2, sx = 0, sy = 0;
iso.project(u, v, 0, sx, sy);          // celda lógica → pantalla
eng::map::IsoDepthKey key {u + v, 0, entity_id};
// ordena actores/props por key antes de dibujar; picking por iso.pick_diamond(...)
```

Lo estable es cocer la sala iso en host (un PNG/banco planar de la sala, con paleta fija) y usar la proyección para mover/ordenar sprites y para el picking; la colisión y el pathfinding se resuelven en `(u,v)`. No esperes todavía scroll iso continuo ni capas isométricas automáticas de Tiled: el runtime objetivo N3 (sala iso y scroll medido) está en `TILED_MAP_RUNTIME.md` §1 y el roadmap T7. Para **caballera** el camino es ortogonal + arte 3/4 y orden por pie, no hace falta proyección iso.

## 5. Qué falta y cómo continuar

- **M3/M5:** `combat.hpp` y `quest.hpp` existen y el slice 400 los usa; falta actualizar el estado de `ROADMAP_RPG` y validar el vertical slice como cierre formal (M6). El diálogo/quest runtime puede reutilizar `eng::adv` cuando llegue M5 (ver `ROADMAP_RPG.md` y `ADVENTURE_LAYER.md`).
- **M4:** tienda/precios con `eng::sim::Economy`, robo/reputación, party y guardias; todavía no hay motores.
- **UI CRPG:** inventario/equipo/journal/tienda/diálogo con `eng::hud`/`eng::ui`; el slice 400 usa HUD textual y banda fusionada, no widgets completos.
- **Isométrico:** presenter/cooker de sala y demo; `IsoProjection`/`IsoDepthKey` ya están.
- **Tiled y streaming:** capas vivas generales, páginas con eviction y carga desde fichero sin bloquear; `FileTilePageSource` y prefetch existen, pero el visor estable es el bake residente (`LEVEL_API_STATUS.md`).
- **Rendimiento:** el slice 400 está en ~46 fps por coste de publicación/eventos y HUD; el objetivo de 50 fps sigue abierto. No presentes un CRPG como verificado a 50 fps sin medir su propia escena.

Todo lo anterior, con fases y gates, está en [`ROADMAP_RPG.md`](../../../../guides/roadmap/ROADMAP_RPG.md), [`ROADMAP_TILED_WORLD_SUPPORT.md`](../../../../guides/roadmap/ROADMAP_TILED_WORLD_SUPPORT.md) y [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).

Volver a la [base común](00_base_assets_tiled_ficheros.md) · [índice de géneros](README.md) · [roadmap de géneros](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).
