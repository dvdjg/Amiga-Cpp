# API completo de intenciones (contrato D)

El **contrato D** es la fachada de juego 2D del engine: el juego describe **qué quiere** (escenas, dibujo, sprites, mundo, audio, entrada, capas de fondo) sin nombrar chipset, registros, planos, Copper, Blitter ni el backend. Su include único es `#include <eng/api/game_api.hpp>` y su punto de entrada es `eng::run_game` o `eng::run_stage_game`. Este documento es el catálogo completo de esa superficie de intenciones; cómo se implementa por dentro se reparte entre [la capa de runtime y hosts](02_capa_runtime_y_hosts.md), [la capa de motores y planificación](03_capa_motores_y_planificacion.md) y [la capa de plataforma y backend](04_capa_plataforma_y_backend.md).

```
Juego (solo nombres de dominio)
  main() -> GameDisplay + objeto de juego
      |
      +-- run_game(game, display)         escena planar: Scene + Screen + present()
      |       GameApiHost -> App -> backend -> display
      |
      +-- run_stage_game(game, display)   escenario de scroll: StageSurface + BackgroundLayer
              ScrollStageHost -> BitmapStage / TilemapWorld / DpfWorld / XlimitedScene
```

La cabecera de entrada está en [game_api.hpp](../../../../engine/include/eng/api/game_api.hpp) y reúne los tipos de [game_api_types.hpp](../../../../engine/include/eng/api/game_api_types.hpp), [display.hpp](../../../../engine/include/eng/api/display.hpp), [screen.hpp](../../../../engine/include/eng/api/screen.hpp), [game.hpp](../../../../engine/include/eng/api/game.hpp), [game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) y [game_stage_runtime.hpp](../../../../engine/include/eng/api/game_stage_runtime.hpp). El contrato congelado de referencia es [GAME_API_V1_SPEC.md](../../../engine/architecture/GAME_API_V1_SPEC.md) y la hostería de escenario está detallada en [display-hosts.md](../../../engine/architecture/display-hosts.md).

## 1. Arranque y ciclo de vida

El `main` mínimo declara un `eng::GameDisplay`, construye el objeto de juego y llama a `eng::run_game`; el engine prepara memoria y display, inicializa el audio de juego, conduce la pila de escenas, llama a `update`/`render` una vez por frame y publica el frame.

```cpp
#include <eng/api/game_api.hpp>

struct MiJuego {
    void init(auto& app) { /* recursos y escena inicial */ }
    void update(auto& app) { /* lógica del frame */ }
    void render(auto& app) {
        auto s = app.screen();
        (void)s.clear(0u);
        app.present();
    }
};

int main() {
    eng::GameDisplay display {};
    display.color_depth = 4u;
    MiJuego game {};
    return eng::run_game(game, display);
}
```

| Intención | API | Declaración | Nota |
|---|---|---|---|
| Arrancar un juego planar | `eng::run_game(game, display)` | `game_api_runtime.hpp:386` | En Amiga conduce `run_demo` con espera de VBlank activa; en host/contrato ejecuta un número acotado de frames. |
| Arrancar un escenario de scroll | `eng::run_stage_game(game, display)` | `game_stage_runtime.hpp:576` | Usa `ScrollStageHost`; el juego recibe `StageSurface` en lugar de `Screen`. |
| Declarar el display | `eng::GameDisplay` | `display.hpp:34` | Geometría, planos, buffers, paleta, gradientes, perfil de hardware, presupuesto de bus e identidad del overlay. |
| Declarar la identidad | `GameDisplay::name/number/version_major/version_minor` | `display.hpp:77` | El motor compone el overlay de host con nombre, número, versión, frame y fps. |
| Elegir escena inicial | `app.push_scene(scene)` | `game.hpp:294` | La escena de la cima sustituye al `update`/`render` del objeto de juego. |
| Ciclo de vida de escena | `enter`, `exit`, `update`, `render` | `game_api_types.hpp:50` | `enter`/`exit` se llaman al empujar y sacar; `update` no dibuja; `render` dibuja y llama a `present()`. |
| Gestionar la pila | `app.push_scene`, `pop_scene`, `set_scene` | `game.hpp:294`, `game.hpp:322`, `game.hpp:332` | Pila sin heap ni vtable; la escena debe seguir viva. |
| Salir del frame | `app.present()` | `game.hpp:1329` | Ejecuta el plan, publica y espera el siguiente VBlank. |
| Número de frame | `app.frame()` | `game.hpp:339` | Empieza en 0 y avanza una vez por frame. |
| Salir ordenadamente | `app.request_stop()`, `app.stop_requested()` | `game.hpp:340` | Termina el bucle al acabar el frame actual; en Amiga restaura el SO y ejecuta `flush_saves()`. |
| Controlar el display en crudo | `app.set_display(display)`, `app.start()`, `app.run(frames)` | `game.hpp:271`, `game.hpp:196`, `game.hpp:164` | Camino imperativo de bajo nivel que usan demos y tutoriales; el juego D normal no lo necesita. |

### 1.1 `GameDisplay`: qué se declara antes de arrancar

| Campo | Tipo | Unidad / rango | Intención |
|---|---|---|---|
| `width`, `height` | `u16` | píxeles | Geometría base de la ventana. |
| `color_depth` | `u8` | 1..8 planos (`kMaxColorDepth = 8`) | Profundidad de color; por defecto 4. |
| `buffers` | `u8` | 1 o más según perfil | Número de buffers de composición. |
| `layout` | `graphics::PlaneLayout` | `Contiguous`/`Interleaved` | El contrato D fuerza `Interleaved` en el arranque para sprites cookie-cut. |
| `limits` | `graphics::composition::DisplayLimits` | `ocs_a500` por defecto, `aga_a1200` si está validado | Perfil de hardware que valida `App::start()`. |
| `palette` | `Palette32` | 32 colores RGB444 | Paleta del contrato D (`display.hpp:55`). |
| `gradients` | `Span<const BackgroundGradient>` | no propietaria | Efecto de fondo portable en vocabulario de dominio. |
| `intents` | `Span<const graphics::CopperIntent>` | no propietaria | Escape de raster para demos de bajo nivel; no es la vía del juego D. |
| `bus` | `hw::BusBudgetInput` | — | Presupuesto de bus declarado; `App::start()` falla con `StartError::BusOverBudget` si no cabe. |
| `hardware_cursor` | `bool` | — | Pide el puntero de ratón como sprite de hardware. |
| `name`, `number`, `version_major`, `version_minor` | `const char*`, `u16` | — | Identidad para el overlay de depuración del host. |

`StartError` (`display.hpp:79`) distingue `AlreadyStarted`, `MemoryUnavailable`, `InvalidDisplay`, `OutOfMemory`, `CompositionFailed` y `BusOverBudget`. Las funciones puras `scene_resources(display)` y `bus_budget_input(display)` traducen la declaración al vocabulario de composición y de presupuesto.

## 2. Escenas, objetos y sprites

| Intención | API | Declaración | Contrato |
|---|---|---|---|
| Declarar una escena | `struct MiEscena : eng::Scene` | `game_api_types.hpp:50` | Métodos `enter`, `exit`, `update`, `render` con `auto& app`; sin vtable ni heap. |
| Manejar un sprite | `eng::Sprite` | `game_api_types.hpp:69` | Handle opaco de asset; se obtiene con `app.assets().sprite("nombre")`. |
| Animar frames | `eng::Anim` | `game_api_types.hpp:75` | Secuencia de índices con duración en frames; el juego la avanza y pide `anim.frame()`. |
| Colocar un actor | `eng::Actor { sprite, x, y, frame, visible }` | `game_api_types.hpp:79` | Coordenadas de pantalla en píxeles; esquina superior izquierda. |
| Agrupar actores | `eng::SpriteLayer` | `game_api_types.hpp:90` | Lista fija de 32 actores; `add`, `clear`, `move`, `set_frame`, `set_visible`, `count`, `at`, `draw`. |
| Dibujar la capa | `screen.bobs(layer)` o `layer.draw(screen)` | `screen.hpp:282`, `game_api_types.hpp:154` | Cada actor visible se emite como sprite; el motor elige la técnica. |
| Dibujar un sprite suelto | `screen.sprite(sprite, x, y, frame)` | `screen.hpp:240` | Un blit por pieza; devuelve `false` si el destino lo rechaza. |

El juego no construye hojas de sprite ni interpreta su memoria: pide el asset por nombre y dibuja. `700_arkanoid` es el consumidor de referencia de escenas, `Scene`, `screen.sprite` y HUD por sprites; su `main` y su escena de título están en [games/700_arkanoid/src/main.cpp](../../../../games/700_arkanoid/src/main.cpp).

## 3. Dibujo planar: `Screen`

`app.screen()` (`game.hpp:1296`) devuelve un contexto de dibujo ligado a la escena planar; el juego llama a sus métodos en `render` y publica con `app.present()`. La superficie completa está en [screen.hpp](../../../../engine/include/eng/api/screen.hpp).

| Método | Declaración | Intención |
|---|---|---|
| `valid()`, `bounds()` | `screen.hpp:67`, `screen.hpp:69` | Comprobar que hay superficie y leer su caja. |
| `present()` | `screen.hpp:73` | Publicar el frame en el contexto. |
| `clear(color)` | `screen.hpp:77` | Limpiar todo el lienzo a un índice de paleta. |
| `fill(box, color)`, `fill_run(box, color)` | `screen.hpp:91`, `screen.hpp:98` | Rellenar una caja; `fill_run` emite una racha de rellenos. |
| `frame(box, color)` | `screen.hpp:103` | Dibujar el marco de una caja. |
| `line(x0, y0, x1, y1, color, ...)` | `screen.hpp:110` | Línea de un color. |
| `text(x, y, texto, color)` | `screen.hpp:119` | Texto con la fuente del engine. |
| `text_words(x, y, texto, color)` | `screen.hpp:146` | Variante de texto por palabras. |
| `pixel(x, y, color)` | `screen.hpp:125` | Escribir un píxel. |
| `circle(cx, cy, radius, color, ...)` | `screen.hpp:134` | Círculo relleno o contorno. |
| `fill_polygon(xs, ys, color)` | `screen.hpp:172` | Polígono relleno de 3..255 vértices; ruta por plano/Blitter o scanline CPU del destino. |
| `polygon(xs, ys, color)` | `screen.hpp:190` | Contorno de 1 px de un polígono cerrado. |
| `clear_box(box)`, `fill_box(box, color)` | `screen.hpp:153`, `screen.hpp:173` | Operaciones de caja por Blitter con máscaras para escenas que no pueden esperar a la composición completa. |
| `sprite(sprite, x, y, frame)` | `screen.hpp:240` | Dibujar un frame del asset. |
| `erase_sprite(sprite, x, y)` | `screen.hpp:258` | Recuperar el fondo de un sprite previamente pintado. |
| `bobs(layer, fine_scroll)` | `screen.hpp:268`, `screen.hpp:282` | Emitir una `SpriteLayer` o un `BobLayer` con scroll fino opcional. |
| `notify(ticket)` | `screen.hpp:290` | Aviso de finalización de un ticket asíncrono. |
| `blit(...)` | `screen.hpp:299` | Blit planar de bajo nivel. |
| `bitmap(view, destination, ...)` | `screen.hpp:313` | Copia de un bitmap planar a una caja destino. |
| `c2p(request)` | `screen.hpp:375` | Solicitud C2P para efectos por píxel. |
| `target()` | `screen.hpp:378` | Acceso al `playfield::DrawTarget` para adaptadores y demos avanzadas. |
| `done()`, `stamp(sheet)`, `clear_now(box)`, `copy_now(...)` | `screen.hpp:437`, `screen.hpp:448`, `screen.hpp:494`, `screen.hpp:529` | Servicios de sincronización y copias directas para rutas avanzadas. |

`Screen` es la vía de la escena planar (`run_game`). Un juego de escenario (`run_stage_game`) no llama a `screen()` ni a `present()`: usa `StageSurface` y `BackgroundLayer`, como se explica en la sección 5.

## 4. Mundo, tiles, cámara y colisión

| Intención | API | Declaración | Detalle |
|---|---|---|---|
| Pedir un tilemap | `app.assets().tileset("nombre")` | `game_api_types.hpp:526` | Devuelve `eng::Tilemap` no propietario; vacío si no existe. |
| Consultar celdas | `Tilemap::valid`, `cols`, `rows`, `tile_at` | `game_api_types.hpp:169` | `tile_at(col, row)` ajusta de forma toroidal si el mapa es válido. |
| Declarar un mundo | `eng::World` | `game_api_types.hpp:248` | Agrupa `Tilemap` y `Camera`; `set_tilemap`, `tilemap`, `camera`. |
| Mover la vista | `Camera::reset`, `reset_ring`, `move_by`, `set_position`, `center_on`, `set_scroll_x`, `set_scroll_y` | `game_api_types.hpp:198` | Coordenadas en píxeles de mundo; modo acotado o toroidal. |
| Leer la cámara | `Camera::scroll_x`, `scroll_y` | `game_api_types.hpp:231` | Esquina superior izquierda visible en píxeles de mundo. |
| Colisionar cajas | `Collision::overlaps`, `intersect`, `contains` | `game_api_types.hpp:280` | Funciones puras sobre `eng::Box`; bordes inclusivos. |
| Medir solape y resolver | `Collision::overlap_x`, `overlap_y`, `resolve` | `game_api_types.hpp:307` | `overlap_*` da píxeles de solape por eje; `resolve` devuelve `Resolution { axis, dx, dy }` con la separación mínima y `prefer = Axis::X`/`Y`. |
| Declarar una capa con scroll | `eng::BackgroundLayer` | `game_api_types.hpp:370` | Bitmap de mundo, `scroll_x`, `y`, `depth`, `parallax_shift`, `view_w`, `view_h`. |
| Validar la capa | `BackgroundLayer::valid` | `game_api_types.hpp:381` | Exige bitmap válido, ancho visible múltiplo de 16 y una palabra de guarda (`view_w + 16`). |
| Calcular desplazamiento | `effective_scroll_x`, `source_x`, `source_shift` | `game_api_types.hpp:385` | Aplica el divisor de parallax (`parallax_shift`) y separa palabra y desplazamiento fino. |
| Consultar soporte | `BackgroundLayer::support(effect_caps)` | `game_api_types.hpp:402` | Devuelve `EffectSupport` para la intención de scroll de fondo. |
| Resolver estrategia | `resolve_background_layer(layer, caps, free_planes)` | `game_api_types.hpp:428` | Elige `SplitPlayfield`, `HardwareFineScroll`, `CpuBlit` o `None`; marca `approximated` si degrada. |
| Leer la resolución | `BackgroundPlan { strategy, approximated }` | `game_api_types.hpp:419` | Resultado observable por el host y las pruebas. |
| Superficie de escenario | `eng::StageSurface` | `game_api_types.hpp:455` | `width`, `height`, `camera_x`, `camera_y`, `planes`; `valid()` exige ancho múltiplo de 16, alto positivo y al menos un plano. |

`BackgroundStrategy` (`game_api_types.hpp:411`) es vocabulario portable: `CpuBlit` es el fallback aproximado, `HardwareFineScroll` requiere paralaje 1:1 y `SplitPlayfield` reserva un playfield propio. El backend concreto (DPF, scroll fino, copia por Blitter/CPU) lo eligen los motores de la [capa 3](03_capa_motores_y_planificacion.md).

## 5. Contrato de escenario: `StageApp` y `BackgroundLayer`

El objeto de juego de escenario implementa el mismo `init/update/render` con `auto& app`, pero el `app` que recibe es un `StageApp` (`game_stage_runtime.hpp:50`), no el `App` planar. Expone solo el vocabulario de escenario:

| Operación | Firma | Declaración | Uso |
|---|---|---|---|
| Leer la superficie | `app.surface()` | `game_stage_runtime.hpp:59` | Devuelve `StageSurface` de la capa principal: ventana, cámara y planos. |
| Registrar una capa | `app.add_background_layer(layer)` | `game_stage_runtime.hpp:64` | Registra hasta 4 capas; falla si la tabla está llena, la capa no es válida o la estrategia es `None`. |
| Leer entrada | `app.input()` | `game_stage_runtime.hpp:71` | Estado lógico del frame, igual que en `run_game`. |
| Leer assets | `app.assets()` | `game_stage_runtime.hpp:74` | `GameAssets` tipado por nombre. |
| Guardado | `app.save()` | `game_stage_runtime.hpp:75` | `eng::SaveStore` ligado al backend; el juego puede declarar `prestart(auto& app)` para leer slots con AmigaDOS vivo (el host lo reenvía antes del takeover). |
| Salir ordenadamente | `app.request_stop()`, `app.stop_requested()` | `game_stage_runtime.hpp:112` | Termina el bucle al acabar el frame actual; `flush_saves()` persiste los slots al volver al SO. |
| Consultar capacidades | `app.effect_caps()` | `game_stage_runtime.hpp:78` | Capacidades del frontend para degradar o elegir ramas. |
| Frame actual | `app.frame()` | `game_stage_runtime.hpp:82` | Índice de frame del `App`. |
| Audio por nombre | `define_sfx`, `play_sfx`, `play_music`, `stop_music` | `game_stage_runtime.hpp:86`, `:93`, `:99`, `:101` | Misma semántica que el contrato D planar. |

`StageApp` **no** tiene `screen()` ni `present()`. La regla de convivencia es un arranque por unidad de juego y un sustrato por escena: `run_game` para escenas planares con `Screen`, `run_stage_game` para escenarios con `StageSurface`; no se mezclan en la misma escena. El juego de referencia es [228_parallax_stage](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp), que declara dos `BackgroundLayer` (fondo con `parallax_shift = 1` y primer plano 1:1) y aporta su motor DPF con el hook opcional `stage_begin_dpf`. Ese hook es un escape de la capa de motores: si no existe, `ScrollStageHost` materializa la primera capa sobre `BitmapStage`/`FlatScrollLayer`.

## 6. Assets tipados por nombre

`app.assets()` devuelve `eng::GameAssets` (`game_api_types.hpp:518`), un observador ligero del manifiesto generado del juego. El juego nunca ve bloques, reservas, leases ni punteros a datos.

| Consulta | Retorno | Declaración | Comportamiento si no existe |
|---|---|---|---|
| `tileset(nombre)` | `Tilemap` | `game_api_types.hpp:526` | Tilemap vacío (`valid() == false`). |
| `sprite(nombre)` | `Sprite` | `game_api_types.hpp:532` | Sprite inválido. |
| `music(nombre)` | `Music { present }` | `game_api_types.hpp:538` | `valid() == false`. |
| `sample(nombre)` | `Sample { present, byte_count }` | `game_api_types.hpp:546` | `valid() == false`, `size() == 0`. |
| `palette(nombre)` | `Palette` | `game_api_types.hpp:550` | Paleta negra. |
| `bitmap(nombre)` | `Bitmap` | `game_api_types.hpp:556` | Bitmap inválido. |

`GameAssets::has(nombre)` (`game_api_types.hpp:540`) comprueba existencia; `bind` y `add_bitmap` son adaptadores de engine y tests históricos, no contrato D. Los assets se declaran en el manifiesto generado; `700_arkanoid` pide `logo`, `texts`, `digits`, `paddle`, `ball`, `brick` y `theme` por nombre, sin datos incrustados en la lógica.

## 7. Entrada

`eng::Input` (`game_api_types.hpp:302`) es el estado lógico del frame; el backend lo rellena antes de `update` y el juego solo lo lee.

| Campo / método | Significado |
|---|---|
| `pad0`, `pad1` | Dos puertos de joystick/CD32 con `up/down/left/right`, `fire`, `fire2`, `play`, `yellow`, `green`, `reverse`, `forward`. |
| `mouse.dx`, `mouse.dy` | Delta lógico en píxeles desde el frame anterior. |
| `mouse.left_button`, `mouse.right_button` | Estado de los botones del ratón. |
| `keys.pending`, `keys.held` | Último scancode Amiga pulsado (0..0x7f; 0 = ninguno) y tecla mantenida en el frame. |
| `key(scancode)` | `true` si ese scancode es el pendiente del frame. |
| `key(Key)`, `key_pressed(Key)` | Teclas comunes `eng::Key` (`Return=0x44`, `Escape=0x45`, `Up/Down/Left/Right=0x4C..0x4F`, `F1..F10=0x50..0x59`, `Space=0x40`, etc.; códigos AHRM posicionales), además de dígitos y letras (`Digit1..Digit0=0x01..0x0A`, `Q..P=0x10..0x19`, `A..L=0x20..0x28`, `Z..M=0x31..0x37`). |
| `key_pressed(scancode)` | `true` solo en el flanco de pulsación de la tecla (no se repite al mantenerla). |
| `key_held(scancode)` | `true` mientras la tecla sigue mantenida (`keys.held`). |
| `eng::KeyRepeat` | Máquina de estados opcional para menús: `update(app.input())` devuelve `true` en la pulsación inicial y tras `delay_frames` cada `period_frames` mientras `key_held` siga activa. |
| `buttons()` | Máscara compacta: bit 0 izquierdo, bit 1 derecho. |
| `pad0_pressed()`, `pad0_released()`, `pad1_pressed()`, `pad1_released()` | `eng::PadEdges` con un `bool` por dirección/botón del pad y `any()`; solo `true` en el frame del flanco. |
| `mouse_left_pressed()`, `mouse_left_released()`, `mouse_right_pressed()`, `mouse_right_released()` | Flancos de los botones del ratón. |
| `any_pressed()` | `true` si hubo alguna pulsación nueva en pads, ratón o teclado; ideal para «pulsa fuego para continuar». |
| `begin_frame()` | El `App` lo llama al inicio de cada frame antes de sondear la entrada; un host/test que rellene `Input` a mano debe llamarlo entre frames para activar los flancos. |

No se sondean registros de hardware ni se instala la IRQ en el juego: la entrada por frame es responsabilidad del host (`GameApiHost`/`ScrollStageHost`) y del backend. El juego distingue estado mantenido (`pad0.fire`, `key(Key::Escape)`) de evento (`pad0_pressed().fire`, `key_pressed(Key::Escape)`, `any_pressed()`), sin mantener su propia copia del frame anterior.

## 8. Audio por nombre

El juego nunca crea canales, elige chip de audio ni toca un módulo. En Amiga, `run_game`/`run_stage_game` inicializan `AudioMode::Game`: música Protracker/P61 en AUD1–AUD3 y mezclador software de SFX en AUD0.

| Intención | API | Declaración | Detalle |
|---|---|---|---|
| Registrar un SFX | `app.define_sfx("nombre", options)` | `game.hpp:558` | Asocia el sample del manifiesto a una política D (`SfxOptions`: `priority`, `max_instances`, `cooldown_frames`, `duck_music`); sin opciones usa la política por defecto. Llamar en `init`. |
| Disparar un SFX | `app.play_sfx("nombre", prioridad)` | `game.hpp:582` | Devuelve el canal asignado (≥ 0) o `-1` si el asset no existe, no hay voz o la política lo rechaza. |
| Arrancar música | `app.play_music("nombre")` | `game.hpp:471` | Idempotente con el mismo módulo; cambia de tema si es otro. |
| Parar música | `app.stop_music()` | `game.hpp:487` | No falla si no sonaba nada. |
| Consultar música | `app.music_playing()` | `game.hpp:496` | `true` si hay música activa según el backend (host simula el estado). |
| Volúmenes | `app.set_master_volume(v)`, `set_music_volume(v)`, `set_sfx_volume(v)` | `game.hpp:511`, `:522`, `:533` | Escala 0..64 (se satura a 64); no expone `AudioSystem` ni canales. |
| Inicializar audio | `app.audio_init()`, `app.audio_init(config)` | `game.hpp:441`, `game.hpp:453` | Lo hace el host antes de `init`; `AudioMode::MusicOnly` evita el mezclador y su IRQ. |
| Consultar handles | `app.assets().music(nombre)`, `sample(nombre)` | `game_api_types.hpp:538`, `:546` | Validez del asset; para sonar se usan las llamadas por nombre. |

La política concreta del audio de juego (`GameAudio`) aplica cooldown, instancias, prioridad y ducking; el `App` poda el estado por frame y avanza la música en VBlank. El `main` de `700_arkanoid` registra `bounce`, `brick`, `powerup_sfx` y `gameover` en `init` y reproduce `theme` desde la escena de título. El perfil de audio y el reloj de música se detallan en [GAME_AUDIO.md](../../../engine/architecture/GAME_AUDIO.md) y [AUDIO_MIXER.md](../../../engine/architecture/AUDIO_MIXER.md).

### 8.1 Guardado por slots

| Intención | API | Declaración | Detalle |
|---|---|---|---|
| Abrir el almacén | `app.save()` | `game.hpp:556` | Devuelve `eng::SaveStore&` ligado al backend; en host es memoria simulada y en Amiga son ficheros `dh1:save_<nombre>.sav`. |
| Escribir un slot | `save.write("slot", span)` | `game_api_types.hpp:681` | Payload opaco de hasta 512 bytes con cabecera `ESV1` y checksum; sustituye el slot completo. |
| Leer un slot | `save.read("slot", span)` | `game_api_types.hpp:651` | Devuelve `SaveResult { status, bytes }`; no copia nada si está corrupto o no cabe. |
| Borrar un slot | `save.erase("slot")` | `game_api_types.hpp:706` | `true` si el backend acepta el borrado. |
| Entender errores | `SaveStatus` | `game_api_types.hpp:609` | `Missing`, `IoError`, `Corrupt`, `TooLarge`, `Invalid`; ninguna operación lanza ni reserva memoria. |

El nombre admite `[A-Za-z0-9_-]` con 1..20 caracteres. En Amiga las escrituras se acumulan en una caché RAM y `flush_saves()` las persiste al volver al SO con un fichero temporal y rename; las lecturas de slots no cacheados se hacen en `prestart` con AmigaDOS vivo. Cobertura host: `tests/host/contract/555_save_store`.

## 9. Efectos, presupuesto y depuración

| Intención | API | Declaración | Nota |
|---|---|---|---|
| Fondo con degradado | `GameDisplay::gradients` + `eng::BackgroundGradient` | `display.hpp:56`, `engine/include/eng/graphics/palette.hpp:155` | El core elige la técnica (paleta por línea, bandas, CPU); el juego declara paradas. |
| Efecto de paleta por frame | `app.set_frame_effects(fx)` | `game.hpp:1216` | `FrameEffects` (`palette.hpp:189`): fase de fondo y barras de paleta; restauración automática al dejar de pedirlo. |
| Destello de paleta | `app.pulse_palette(first, count, peak_color, frames)` | `game.hpp:1195` | Pico temporal de un rango de colores. |
| Scroll fino planar | `app.set_fine_scroll(pixels)` | `game.hpp:1174` | Retardo de 0..15 px aplicado en el VBlank siguiente. |
| Consultar capacidades | `app.effect_caps()` | `game.hpp:1241` | `EffectCaps` (`palette.hpp:199`) para resolver o degradar efectos. |
| Consultar presupuesto | `app.frame_budget()` | `game.hpp:610` | Devuelve `FrameBudgetReport` (`game.hpp:104`) con `within_budget()` y `over_budget_flags()`. |
| Acceso a servicio de hardware agrupado | `app.device()` | `game.hpp:1154` | Escape de engine para demos; no es la vía normal del juego D. |
| Puntero de hardware | `app.cursor()` | `game.hpp:279` | Válido tras `start()` si `GameDisplay::hardware_cursor` está activo. |
| Overlay de host | `app.debug()` y `GameDisplay::name/number/version_*` | `game.hpp:587`, `display.hpp:77` | El host compone nombre, número, versión, frame y fps. |

El HUD de juego se puede pintar con sprites pre-renderizados y `screen.sprite` (vía de `700_arkanoid`) o con el HUD incremental del engine (`eng::hud::HudTextRow`, `HudStrip`), que pertenece a la capa de motores y se documenta en [HUD_SYSTEM.md](../../../engine/architecture/HUD_SYSTEM.md).

## 10. Qué queda fuera del contrato D

| No usar en la lógica del juego | Por qué | Dónde vive |
|---|---|---|
| Registros (`BPLCON0`, `DMACON`, `COLOR00`, `COP1LC`), Copper, Blitter, punteros de bitplane | Es hardware; el juego declara intención | Backend y motores |
| `AmigaBackend`, `MemoryManager`, `ScenePlan`, `FramePlan`, `copper::Scheduler` | Son costuras internas o de demo | [Capa 2](02_capa_runtime_y_hosts.md) y [capa 3](03_capa_motores_y_planificacion.md) |
| `Screen` dentro de `run_stage_game`, o `StageSurface` dentro de `run_game` | Mezcla dos dueños de display y dos ciclos de presentación | [display-hosts.md](../../../engine/architecture/display-hosts.md) |
| `SpriteScene`/`CompositeScene` | API directa legacy que no está en `api.hpp` | [Referencia api](../04_referencia/api/README.md) |
| Asignación dinámica, excepciones, RTTI, punteros crudos | Prohibido en el engine y en el juego | [CODING_STYLE.md](../../../engine/architecture/CODING_STYLE.md) |

## 11. Ejemplos reales del contrato

| Juego / demo | Qué demuestra | Código |
|---|---|---|
| `700_arkanoid` | Contrato D completo: `run_game`, `GameDisplay` con 5 planos/paleta/degradado, escenas (`Title`/`Play`/`Over`), `Scene`, sprites con `screen.sprite`, `Actor`/`SpriteLayer` disponibles en el contrato, entrada ratón/pad, audio por nombre, `FrameEffects`, HUD por sprites. | [main.cpp](../../../../games/700_arkanoid/src/main.cpp), [play_scene.inc](../../../../games/700_arkanoid/src/play_scene.inc) |
| `228_parallax_stage` | `run_stage_game`, dos `BackgroundLayer` con parallax, `StageSurface`, hook `stage_begin_dpf` con `TilemapWorld`. | [main.cpp](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp) |
| `227_platform_nav_level` | `BitmapStage` + `SpriteDirectorPass` + `HudTextRow` sobre escenario. | [demos/features](../../../../demos/features) |
| `500_caverna` | `TilemapWorld` DPF + assets por manifiesto + audio de juego. | [games/500_caverna](../../../../games/500_caverna) |

Para construir un juego desde cero con este contrato, seguir el [Tutorial 03 — Primer juego con el contrato D](../01_tutoriales/03_primer_juego_contrato_d.md); para un escenario con scroll, el [Tutorial 04 — Escenario de scroll y parallax](../01_tutoriales/04_escenario_scroll_parallax.md). Volver a [niveles de abstracción](README.md) o al [índice del manual](../README.md).
