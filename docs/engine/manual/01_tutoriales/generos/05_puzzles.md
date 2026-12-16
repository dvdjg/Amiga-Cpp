# Tutorial: juegos de puzzles (fichas, lógica, deslizamiento y aventura)

Un puzzle 2D es un **estado discreto** con reglas deterministas, una representación visual clara y una entrada sencilla; el reto no es el número de fps sino la **legibilidad de la interacción** y la **gestión de estados** (pistas, deshacer, niveles, progreso). El engine ofrece dibujo inmediato (`Screen`), sprites/actores, tilemaps, temporizadores por frame y el núcleo de hechos/objetos de `eng::rpg` para puzzles de aventura o inventario. No hay una librería de puzzles genérica; este tutorial propone el camino actual y deja las carencias en el roadmap.

> **Estado:** no existe un framework de puzzles (tablero, match/cascada, undo/redo, editor de niveles) ni un demo de referencia. La fachada sí cubre render, input, audio, guardado y estados; las piezas que faltan están en [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md) (`G5`).

## 1. Familias y modelo de datos

| Familia | Ejemplos | Estado típico | Render recomendado hoy |
|---|---|---|---|
| Deslizamiento / caja | Sokoban, empujar bloques | rejilla `u8` + posición del jugador | `Screen`/`bitmap` o `TilemapView` con sprites |
| Conexión / tuberías | Pipe Mania, circuitos | celdas con orientación/conexiones | `bitmap` por celda o `SpriteDirector` |
| Match/cascada | match-3, líneas | matriz de fichas + gravedad/refill | `SpriteDirector` o `Screen` por celdas |
| Lógica / deducción | Sudoku, Nonogram, Mastermind | tablero + reglas por restricciones | `Screen` + `text_words` / HUD |
| Puzzle de aventura | llaves, inventario, palancas | `FactStore` + `ItemBag` + `LockSet` | `Screen`/`HUD` + `rpg` (como `400_rpg_slice`) |
| Física / reacción | corte de cuerda, dominó | estado continuo pequeño | `Box`/`Vec2` en mundo + actores |

Separa siempre **datos** (`Board<PuzzleCell>`, `u8[W*H]`), **reglas puras** (funciones que reciben el tablero y una intención y devuelven éxito/cambios) y **presentación** (lee el tablero y dibuja). Así el tablero se puede probar en host con tests y guardar con `ByteWriter`/`ByteReader` sin tocar el render.

```cpp
// Esqueleto ilustrativo: completa el empuje de cajas y la condición de meta.
struct Cell { eng::u8 kind = 0u; eng::u8 flags = 0u; }; // kind: vacío, pared, caja, meta…
struct Board { Cell cell[16 * 16] {}; eng::s16 player = 0; };
static_assert(sizeof(Board) <= 600u); // capacidad fija; sin heap

bool try_move(Board& b, eng::s8 dx, eng::s8 dy) {
    const eng::s32 nx = b.player % 16 + dx;
    const eng::s32 ny = b.player / 16 + dy;
    if (nx < 0 || ny < 0 || nx >= 16 || ny >= 16) return false;
    const eng::u16 ni = static_cast<eng::u16>(ny * 16 + nx);
    if ((b.cell[ni].kind & 1u) != 0u) return false; // pared
    // si hay caja, comprobar la celda siguiente y empujarla; si no, mover jugador
    return true;
}
```

## 2. Assets y pipeline

- **Piezas e iconos:** un atlas `kind:"sprite"`/`kind:"bitmap"` con celdas de 16×16 (o 24×24/32×32) y una hoja de estados (normal, seleccionada, bloqueada). Cuantiza con `tools/amiga-tiles/README.md`; la paleta y el layout X-Limited se generan en host.
- **Tablero:** si el puzzle es una rejilla de tiles, usa `kind:"tilemap"` (banco + ids + paleta) y `app.load<TilemapView>` (`engine/include/eng/api/game.hpp:418`), o `MapBundle` si quieres Tiled/capas. Para un tablero de sprites, cada ficha es un `VisualId` o un `Sprite` con frames y se dibuja con `Screen::sprite`/`SpriteDirector`.
- **Tiled para puzzles:** los `objectgroup` sirven para niveles de Sokoban/aventura (spawn, cajas, metas, puertas), pero el parser conserva propiedades y el runtime actual expone `MapLogicObjectsView` si el `cook-plan` las tipa (`LEVEL_API_STATUS.md`). Para un editor de niveles casero, guarda el tablero como JSON/bytes cocidos y cárgalo con el manifiesto o la caché de recursos; no añadas XML al juego (`ROADMAP_GENEROS_2D.md` `G0`/`G5`).
- **Texto e iconos:** `Screen::text_words` para glifos 1 bpp o `eng::hud` para contadores/paneles; la UI de menús de niveles puede ser una escena (`app.push_scene`, `game.hpp:228`) con `Screen`.
- **Sonido:** `app.play_sfx("click"/"match"/"win")` y `app.play_music("puzzle")`; recuerda que el mixer es de voces limitadas y que los SFX simultáneos compiten con la música (`ROADMAP_AUDIO.md`).

## 3. Entrada, animación y presentación

- **Entrada por mensajes:** `app.input()` o el puerto del mini-OS; para el ratón usa la posición/click que entrega el agregador, no `JOY0DAT`/`VPOSR`. En un tablero, el cursor/selección es estado del juego (`sel_x/sel_y`), no un sprite de sistema.
- **Cursor y feedback:** la celda seleccionada se resalta con un frame de sprite o un `fill_box`/`frame`; el cambio debe ser visible en una secuencia de frames (no solo un color de paleta momentáneo).
- **Animaciones:** para intercambios/cascadas usa una máquina de estados (`Idle → Swap → Resolve → Fall → Idle`) con temporizadores de frames; `Animation`/`ActorAnimationBudget` sirven si las fichas son actores, pero para un tablero pequeño suele ser más simple dibujar en `render` según el estado y no crear un actor por celda. Si usas `SpriteDirector`, respeta `max_sprite_data_updates`/`max_bob_jobs`.
- **Undo/redo:** guarda un historial fijo de jugadas (`Move`/`Board` delta) con capacidad acotada; no uses `std::vector` ni heap. Un `UndoStack<64>` con `Board` compacto o deltas de 8 B es suficiente. Rehacer se descarta al hacer una jugada nueva.
- **Pistas y bloqueo:** `hint_frames`/`locked` en el estado del nivel; un `LevelDef` con `goal`, `par` y reglas por tabla. La victoria es un estado (`Solved`) que dispara un `Fact`/evento y una escena de resultado; no una llamada directa a la UI.
- **Progreso y save:** nivel actual, estrellas/tiempo y opciones en un `SaveData` fijo; serializa con `ByteWriter`/`ByteReader` (`engine/include/eng/core/util/binary.hpp`) y escribe por la E/S del mini-OS cuando el guardado en fichero esté disponible en tu build (ver `ROADMAP_RESOURCES.md`).

## 4. Puzzles de aventura y lógica con `eng::rpg`

Para un puzzle de inventario/llaves/palancas reutiliza el núcleo RPG en vez de inventar otro: `FactStore` para hechos (`puerta_abierta`, `palanca_1`), `ItemBag`/`Equipment` para objetos, `LockSet` para cerraduras y `ItemDef.use_effect` para efectos de uso (`engine/include/eng/rpg/facts.hpp:36`, `inventory.hpp:27`, `interaction.hpp`). El combate/quests (`combat.hpp`, `quest.hpp`) permiten puzzles narrativos con condiciones y recompensas; el slice 400 (`games/400_rpg_slice`) es el ejemplo real de cadena de hechos y quests cruzadas. Para puzzles puros (Sudoku, Sokoban), `eng::rpg` sería sobrecarga: basta un `Board` y reglas puras.

## 5. Huecos y roadmap (`G5`)

1. **Framework de tablero:** interfaz común de `Board`/reglas/undo, iteración de celdas y helpers de selección/arrastre; hoy cada juego lo escribe.
2. **Animador de intercambio/cascada:** contrato para animaciones de celdas y resolución determinista (muy común en match-3), sin actores por celda si no hacen falta.
3. **Formato de niveles de puzzle:** JSON/bytes cocidos y validador de solvencia; el parser Tiled sirve para mapas, pero no hay un esquema de nivel de puzzle ni editor.
4. **UI de puzzle:** selector de niveles, récords, ajustes y ayuda con `eng::ui`/`eng::hud`; hoy se hace con `Screen`/HUD a mano.
5. **Guardado en fichero desde el juego:** el núcleo de `save` existe, pero el guardado/carga de partida con menú y E/S de fichero es de `ROADMAP_RPG`/`ROADMAP_RESOURCES` y no está cerrado como receta de juego.

## 6. Verificación

Escribe tests host de reglas puras (movimiento, empuje, undo, solución de niveles) y un test de render de una secuencia de jugadas; en A500 captura una secuencia de 8 frames con una jugada completa y pásala por `vision-final.mjs` (sin artefactos y con cambios visibles). Mide si el tablero es grande o usas animación; un puzzle no necesita 50 fps de física, pero sí respuesta de input en el frame y sin tirones al resolver cascadas.

Volver a la [base común](00_base_assets_tiled_ficheros.md) · [índice de géneros](README.md) · [roadmap de géneros](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).
