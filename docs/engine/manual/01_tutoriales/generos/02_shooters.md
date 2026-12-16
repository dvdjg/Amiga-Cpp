# Tutorial: shooters en A500 (horizontal, vertical y omnidireccional)

Un shooter 2D comparte con el plataformas el fondo con scroll, los actores y la colisión, pero cambia el foco: **proyectiles**, **patrones de oleadas**, **power-ups**, **puntuación** y, en vertical, un campo que asciende. El tutorial separa los tres ejes de cámara y muestra el patrón que ya funciona en Caverna para balas dinámicas (`games/500_caverna/src/main.cpp:366`): un pool fijo de actores, alta/baja por `DpfWorld` y `request_emit` automático.

> **Estado:** el motor tiene scroll X/Y (`DpfWorld`/XLimited), alta/baja dinámica de actores, presupuesto de animación y colisión de caja. No hay todavía una capa de “shooter” con patrones de disparo, oleadas, power-ups, puntuación ni un demo vertical/horizontal dedicado; las carencias están en [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).

## 1. Los tres ejes de cámara

```text
Horizontal (R-Type/Gradius)       Vertical (1942/TwinBee)        Omnidireccional (Robotron/Assault)
  cámara X=f(frame)                 cámara Y=f(frame)              cámara fija o sigue al jugador
  jugador a la izquierda            jugador abajo, mira arriba     8 direcciones / 2 sticks
  balas +X, enemigos oleada         balas +Y, formaciones          360°, aim independiente
  fondo parallax X                  fondo parallax Y               arena + oleadas
```

El código de juego no distingue el motor por género: usa `DpfWorld` (BG con scroll + FG + actores) o `Level`/`TileScroll` para el fondo, y un `SpriteDirector` para jugador, enemigos, balas y power-ups. El rango de cámara y el sentido del scroll son **datos del nivel**, no registros.

- **Horizontal:** el patrón es el de Caverna y `DpfWorld`; la cámara avanza en X con `world.set_camera(x, 0)` (`games/500_caverna/src/main.cpp:476`). Usa un mapa de 256 tiles de ancho o un `TileScroll` horizontal (demostración 204/205/215).
- **Vertical:** `DpfWorld` soporta `AxisPolicy::Ring`; para un fondo que asciende, mueve la cámara en Y (`set_camera(0, y)`) y mantén el viewport fijo. La demo 110 `ylimited_shooter` y la 205 `xy_limited_scroll` son referencias de scroll; el presupuesto X+Y simultáneo ronda 25 fps (`LEVEL_API_STATUS.md`), así que un shooter vertical debe medir su caso real y preferir scroll en un eje.
- **Omnidireccional:** con un solo joystick en A500, elige entre **8 direcciones de movimiento** con disparo en la dirección de avance o **dos ejes** (mover con el pad, apuntar con el ratón/segundo control). El segundo joystick y el ratón entran por `app.input()`/mensajes del mini-OS (`engine/include/eng/api/game.hpp:279`); no se sondea `JOY0DAT`.

## 2. Assets y datos de nivel

- **Naves/enemigos:** hojas `kind:"sprite"` con frames; `Visual` + `Animation` y `SpriteDesc.animation`. El arte de un proyectil puede ser un `Visual` de 8×8 o 16×8 compartido por todo el pool (un solo `VisualId`), como el proyectil de Caverna.
- **Fondos:** `tilemap` del manifiesto (`kind:"tilemap"`, `app.load<TilemapView>`) o `MapBundle` Tiled. Para parallax, DPF 3+3 o un segundo campo con `bg()/fg()`; no prometas N capas si no caben en el presupuesto de bus (ver `DPF_WORLD.md` y `TILED_MAP_RUNTIME.md`).
- **Tiled:** usa objectgroups para `spawn_wave`, `powerup`, `gate` y `camera_lock`; el parser conserva propiedades y objetos (`tools/tiled/parse-tmx.mjs`), pero el runtime actual expone los objetos lógicos tipados que cueza el plan (`MapLogicObjectsView`, `eng::Level::logic_objects()` en `engine/include/eng/level.hpp:406`). Si necesitas datos de oleada propios, léelos de una tabla `constexpr` en ROM o de un JSON cocido a bytes; no añadas un parser XML al juego.
- **Audio:** `app.play_sfx(name, priority)` y `app.play_music(name)` (`engine/include/eng/api/game.hpp:359`, `:384`); el `sample` del manifiesto debe cumplir el contrato del mixer (longitud múltiplo de 4, `voices`). La mezcla simultánea de SFX y música está en [`GAME_AUDIO.md`](../../../architecture/GAME_AUDIO.md) y su presupuesto en [`ROADMAP_AUDIO.md`](../../../../guides/roadmap/ROADMAP_AUDIO.md).

## 3. Patrón de proyectiles y oleadas

El patrón de Caverna es un pool fijo de balas con handle de actor, posición de mundo, velocidad y vida (`games/500_caverna/src/main.cpp:366`). Un shooter necesita separar **datos de bala** de **arte** y reciclar. El siguiente es un **fragmento ilustrativo** (no compila tal cual: `m_world` y `m_shot_visual` vienen del juego):

```cpp
struct Shot {
    eng::scene::SpriteId actor {};
    eng::s16 wx = 0, y = 0;
    eng::s8 vx = 0, vy = 0;
    eng::u16 life = 0;
};

Shot m_shots[kMaxShots] {};
eng::u8 m_next_shot = 0;
eng::scene::VisualId m_shot_visual {};

void spawn_shot(eng::s16 wx, eng::s16 y, eng::s8 vx, eng::s8 vy) {
    Shot& s = m_shots[m_next_shot];
    if (++m_next_shot >= kMaxShots) m_next_shot = 0;
    if (s.actor.valid()) { (void)m_world.remove_actor(s.actor); s.actor = {}; }
    eng::scene::SpriteDesc d {};
    d.content = eng::scene::SpriteVisualRef::simple(m_shot_visual);
    d.hint.policy = eng::scene::SpritePolicy::Sprite;
    d.x = static_cast<eng::s16>(wx - m_world.camera_x());
    d.y = static_cast<eng::s16>(y - m_world.camera_y());
    s.actor = m_world.add_actor(d);
    s.wx = wx; s.y = y; s.vx = vx; s.vy = vy; s.life = 48u;
    if (s.actor.valid()) (void)m_world.move_actor(s.actor, d.x, d.y);
}
```

En `update`, recorre el pool, avanza `wx/y`, descuenta `life`, retira los que salen del mapa (`remove_actor`) y coloca los vivos con `move_actor`; una colisión AABB simple contra enemigos usa `eng::Box::overlaps` (como Caverna). El alta/baja de actores pide una **emisión completa** de la pasada de sprites (`SpriteDirectorPass::request_emit`); el coste es aceptable para balas dinámicas, pero mide el pico con `max_bob_jobs`/`max_sprite_data_updates` y evita reciclar en exceso.

**Patrones de disparo** (tabla de contenido, no `if` por enemigo):

```cpp
enum class Pattern : eng::u8 { Single, Aimed, Spread3, Ring8, Spiral };
struct Wave { eng::u8 enemy; eng::u8 pattern; eng::u8 count; eng::u8 period; };
constexpr Wave kWaves[] {
    {0u, static_cast<eng::u8>(Pattern::Spread3), 3u, 24u},
    {1u, static_cast<eng::u8>(Pattern::Ring8), 8u, 48u},
};
```

Para `Aimed`, calcula la dirección con una **tabla de seno/coseno** o `eng::math` en lugar de `atan2`/`float` en el bucle; para `Ring8`/`Spiral` precalcula los vectores por frame. Un patrón de oleada es una máquina de estados de `(índice, timer)` que solo llama `spawn` cuando vence; el presupuesto de actores se consulta con `m_world.report()`/`frame_budget()` y se degrada antes de superar el máximo.

## 4. Power-ups, puntuación y estado

- **Power-up:** un actor más con `kind` (`ExtraShot`, `Shield`, `Speed`, `Bomb`) y un temporizador en el estado del jugador; el nivel de disparo decide el patrón (`Single`/`Spread`/`Laser`) en una tabla. El arte y la duración viven en contenido, no en el `switch` de render.
- **Puntuación/highscore:** estado `u32` + tabla de récords; dibuja con `Screen::text_words` o `eng::hud` (no `printf`). El HUD de host (`HostHud`) es para diagnóstico, no para el marcador del jugador.
- **Vidas/estado:** `app.push_scene`/`set_scene` para título, juego y game over (`engine/include/eng/api/game.hpp:228`); el `enter` de la escena de título llama `app.play_music("title")` y el de juego `"stage1"`.
- **Guardado de récord:** si el juego lo necesita, un `save` propio por componentes con `ByteWriter`/`ByteReader`; la E/S de fichero va por el mini-OS, no por DOS directo.

## 5. Qué falta en el API y cómo pedirlo

El tutorial usa lo que existe, pero un shooter completo exige trabajo de juego o de engine. El roadmap de géneros fija estos hitos (`G2`):

1. **Helpers de balas y patrones:** pool, alta/baja y patrones por tabla; hoy se copian de Caverna en cada juego.
2. **Oleadas y disparo enemigo:** tabla de oleadas, spawners ordenados por cámara y control de cadencia; el parser Tiled conserva objetos, pero falta un consumidor de gameplay especializado.
3. **Scroll vertical y parallax de shooter:** demo A500 con fondo vertical, estrellas/parallax y presupuesto de 50 fps; el X+Y actual ronda 25 fps.
4. **Power-ups/upgrades y score/highscore:** piezas reutilizables o una plantilla de juego; el HUD y guardado se apoyan en `eng::hud` y `eng::rpg::FactStore`/save.
5. **Audio de acción:** SFX de disparo/impacto con límite de voces y mezcla con música; ver [`ROADMAP_AUDIO.md`](../../../../guides/roadmap/ROADMAP_AUDIO.md).

## 6. Verificación

Compila con `bash tools/build/build-demo.sh`, ejecuta con `run-demo.sh` y mide con `node tools/debug/measure-fps.mjs <id> A500_release --json`. Captura una secuencia de 8 frames con `--sequence-frames` y pásala por `vision-final.mjs`; el gate de animación debe ver cambios en todos los frames y sin artefactos. No declares un shooter “a 50 fps” con una captura estática ni con una sola bala: prueba fuego mantenido, oleada completa y el peor patrón.

Volver a la [base común](00_base_assets_tiled_ficheros.md) · [plataformas](01_plataformas.md) · [índice de géneros](README.md) · [roadmap de géneros](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).
