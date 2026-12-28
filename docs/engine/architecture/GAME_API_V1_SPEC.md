# Especificaci?n de la API de juego 2D v1 (nivel D) - v1.1 aditiva sobre v1.0

**Versión:** v1.0 (congelada el 2026-12-28; base v0.1 de R0) · **Owner:** H0 (contrato e integración) · **Ámbito:** juegos 2D para Amiga 500/OCS sobre el engine C++ de este repositorio.
**Extension v1.1 (aditiva, 2026-12-28):** agrega `eng::Projectiles` / `eng::Projectile` (pool fijo de disparos) y extiende `Screen::bitmap` con `source_y` y copia de subrectangulos (`destination.h <= source.height`), sin cambiar firmas v1.0 existentes.

Este documento fija la **superficie inicial de Developer API (nivel D)** del `ROADMAP_API_JUGADOR_V1.md` §3.2: firmas exactas, semántica, errores, política de audio, reglas de assets y ejemplos compilables. Es el contrato que consumen los juegos (empezando por `games/700_arkanoid`) y el límite de lo que el juego puede nombrar: cualquier símbolo nuevo entra por `out/coordination/api_v1/GAPS.md` y solo se incorpora tras una decisión `ACCEPTED` en `DECISIONS.md`.

El juego incluye **solo** `#include <eng/api/game_api.hpp>` (más cabeceras estándar de C/C++ y cabeceras locales del propio juego si las necesita) y escribe `main()` con `eng::run_game(game, display)`. Los niveles internos del engine (servicios S y plataforma/chipset P) pueden cambiar sin tocar el juego; D puede usar S/P por debajo, pero S/P nunca aparecen en las firmas D ni en el código del juego.

## 1. Alcance de v1.0

### 1.1 Qué entra en v1.0

- Ciclo de vida: `eng::App` (pila de escenas, pantalla, entrada, audio, assets, publicación y contador de frames), `eng::GameDisplay` (geometría y paleta como datos), `eng::Scene` (`enter`/`exit`/`update`/`render`) y el arranque `eng::run_game(game, display)`.
- Dibujo de juego: `eng::Screen` con `fill_box`, `clear_box`, `frame`, `line`, `circle`, `pixel`, `text`, `text_words`, `sprite`, `bobs` y `present`.
- Sprites y animación: `eng::Sprite`, `eng::Anim`, `eng::Actor` y `eng::SpriteLayer`.
- Mundo, tiles, cámara y colisión: `eng::Tilemap`, `eng::World`, `eng::Camera`, `eng::Collision` y `eng::Box`.
- Entrada: `eng::Input` con dos pads (`pad0`, `pad1`), ratón (`mouse.dx`/`dy`/botones) y teclado por scancode (`key`, flancos y `eng::KeyRepeat`).
- Audio: música por escena y SFX por nombre mediante `app.play_music(nombre)`, `app.stop_music()`, `app.define_sfx(nombre)` y `app.play_sfx(nombre)`; el engine elige formato y perfil de audio.
- Guardado: `app.save()` (`eng::SaveStore`) con slots pequeños por nombre lógico, checksum y persistencia gestionada por el backend.
- Assets tipados por nombre desde el manifiesto generado: `tileset`, `sprite`, `music`, `sample`, `palette`, `bitmap` vía `app.assets()`.
- Utilidades mínimas de juego: `eng::util::Random`, `eng::util::lerp` y `eng::util::clamp`.

### 1.2 Qué queda fuera de v1.0

- Render 3D, mallas, materiales y física 3D.
- Música OctaMED/AHX (v1.0 usa P61 y Protracker, los formatos del camino de juego A500; ver §8.1).
- Multijugador, red, enlace de dos máquinas y herramientas dentro del juego (editores, visores de depuración, consolas).
- Pipelines Tiled dinámicos en runtime (los tiles se cocinan al manifiesto antes de compilar).
- Guardado de datos de tamaño arbitrario, perfiles persistentes complejos, GUI de widgets y menús de sistema.
- Cualquier verbo o tipo que no esté listado en esta especificación; el juego de referencia `700_arkanoid` es el juez de lo que necesita v1.0.

## 2. Convenciones del contrato

- **Unidades:** todas las coordenadas de pantalla y de mundo son píxeles enteros de 16 bits con signo (`s16`) salvo donde se indique `s32` (radios/centros de círculo y algunas posiciones de texto por palabras); los tamaños son `u16`; los índices de paleta son `u8` (0..2^planos−1); los colores de `GameDisplay::palette` son palabras RGB444 `0x0RGB` (12 bits, un nibble por canal); los índices de tile son `u16`.
- **Espacios de coordenadas:** las coordenadas de `eng::Screen` son de **pantalla** (origen arriba-izquierda, X derecha, Y abajo). Las de `eng::Camera` son de **mundo** (origen arriba-izquierda del mapa, en píxeles). `Actor::x`/`y` son de pantalla. `Box` usa `x`/`y` como esquina superior izquierda y `w`/`h` como tamaño; los bordes derecho e inferior son inclusivos (`x + w − 1`, `y + h − 1`).
- **Orden de dibujo:** el juego dibuja en su `render` en el orden en que llama a los verbos; dentro del frame, las primitivas inmediatas (`frame`, `line`, `circle`, `pixel`, `text`) y las diferidas (`fill_box`, `clear_box`, `sprite`, `bobs`) se ejecutan en el orden de encolado que fija el motor y se publican al llamar `present` (§4). Los actores de un `SpriteLayer` se dibujan en orden de inserción (`add`), de atrás hacia delante.
- **Cuándo se pinta:** `update` modifica el estado lógico y no dibuja; `render` describe el frame y llama `app.present()` (o `screen.present()`) al terminar; `present` materializa y publica el frame completo antes del siguiente `update`. Una escena que no dibuja en un frame puede llamar igualmente `present` para publicar el estado anterior.
- **Errores:** sin excepciones, sin RTTI y sin heap en gameplay. Lo que puede fallar por presupuesto o por destino devuelve `bool` (`false` = rechazado o sin efecto) o un valor vacío (`valid() == false`, `count() == 0`, paleta negra); los *setters* de valor dentro de rango no fallan. La tabla de errores está en §11.
- **Nombres prohibidos en nivel D:** los tipos y espacios internos de §3.3 del roadmap (`Copper`, `Blitter`, `DMACON`, `BPLCON*`, `FramePlan`, `MemoryManager`, `Block<`, `LevelPresenter`, `XlimitedScene`, `PagedLevelView`, `ScrollLayer`, `Debug`, `Surface`, `Rasterizer`), los espacios `eng::amiga`, `eng::playfield`, `eng::copper` y `eng::graphics`, los nombres por resolución/geometría (`320`, `256`, `640`, `Xlimited`, `TileScroll320`, `*_A500`) y `__asm__`/`INCBIN`. La geometría es siempre dato (`GameDisplay::width`, `height`, `color_depth`; `Tilemap::cols`/`rows`; `Camera`).

## 3. Arranque y ciclo de vida

### 3.1 Arranque mínimo

```cpp
#include <eng/api/game_api.hpp>

struct MyGame {
    void init(auto& app);    // opcional: empuja la escena inicial y prepara estado
    void update(auto& app);  // opcional: solo se usa si la pila de escenas está vacía
    void render(auto& app);  // opcional: solo se usa si la pila de escenas está vacía
};

int main() {
    eng::GameDisplay display {};
    display.color_depth = 4u;
    display.palette.color[1] = 0x00fu; // azul RGB444
    display.palette.color[2] = 0xfffu; // blanco
    display.name = "MI JUEGO";
    display.number = 700u;
    display.version_major = 1u;
    display.version_minor = 0u;
    MyGame game {};
    return eng::run_game(game, display);
}
```

```cpp
template <class Demo>
int eng::run_game(Demo& game, const eng::GameDisplay& display);
```

- **Firma:** `eng::run_game(game, display)` recibe la instancia del juego (la posee `main`, debe sobrevivir a la llamada) y la descripción del display; devuelve el código de salida de `main`.
- **Semántica:** prepara memoria y display con el perfil de juego del engine, inicializa el audio con el perfil recomendado (§8.1) antes de `game.init`, ejecuta `init` una vez, conduce el bucle `update → render` a 50 Hz (un frame por VBlank PAL) y, en Amiga, marca el estado listo del runner tras `init`. Si el juego empuja escenas en `init`, la escena superior conduce `update`/`render` y los ganchos del `Game` no se llaman mientras haya escena en la pila.
- **Audio de arranque (DEC-009, revisado en R2):** en Amiga `run_game` arranca el audio con `eng::audio::audio_config_for(AudioMode::Game)` (música P61/Protracker en AUD1..AUD3 + mixer SW de SFX en AUD0) antes de `game.init`; `define_sfx`/`play_sfx` siguen en la superficie D y disparan SFX reales cuando el mixer está listo (canal `>= 0`). El juego no cambia sus llamadas.
- **Layout del display (DEC-010):** el juego declara solo geometría/planos/paleta; en Amiga `run_game` resuelve el display con `PlaneLayout::Interleaved` para que los sprites cookie-cut de la API D (`InterleavedPair`) se bliteen en un solo job sobre bitplanes intercalados. El juego no nombra el layout.
- **Registro del manifiesto (DEC-011):** el pipeline puede generar una unidad de bootstrap (`assets.manifest.cpp` con `--boot-cpp`) que define el gancho débil `eng_game_register_assets(void*)`; `run_game` lo invoca antes de `game.init` con el registro de assets del backend. El juego sigue sin incluir el manifiesto ni `INCBIN`.
- **Host/contrato:** en compilación de host (`!ENG_AMIGA`) `run_game` usa un backend mínimo simulado y ejecuta un número acotado de frames (12) para que los ejemplos de contrato terminen solos y comprueben su estado; no sustituye la validación en A500 real (píxeles, audio y fps se validan en emulador en R1/R2).
- **Errores:** un fallo de arranque en Amiga lo registra el bootstrap de plataforma en el estado del runner y devuelve el control sin lanzar; en host `run_game` devuelve 0.

### 3.2 `eng::GameDisplay`

```cpp
struct eng::GameDisplay {
    eng::u16 width;         // ancho visible en píxeles (dato; por defecto el del perfil del engine)
    eng::u16 height;        // alto visible en píxeles
    eng::u8  color_depth;   // planos de color (4..5 en el juego de referencia; 1..8 en el motor)
    eng::Palette32 palette; // 32 palabras RGB444 0x0RGB (color[i] = registro de paleta i)
    bool hardware_cursor;   // true = cursor de ratón por hardware (opcional)
    const char* name;       // identidad del juego para el overlay de host ("" = sin nombre)
    eng::u16 number;        // número de juego/demo (0 = sin número)
    eng::u16 version_major; // versión mayor mostrada en el overlay (def. 1)
    eng::u16 version_minor; // versión menor mostrada en el overlay (def. 0)
    eng::Span<const eng::BackgroundGradient> gradients; // efectos de fondo portables (opcional)
};
```

- **Semántica:** `GameDisplay` es **datos** de geometría, paleta e identidad; no contiene plantillas por píxel ni nombres por resolución. El juego lo rellena de forma imperativa en `main` (como el ejemplo de §3.1) o en `init` con `app.set_display(...)` antes de dibujar. `name`/`number`/`version_major`/`version_minor` alimentan el overlay de depuración del host (nombre + número + versión + frames + fps) sin que el juego nombre tipos de depuración.
- **Campos D:** `width`, `height`, `color_depth`, `palette`, `hardware_cursor`, `name`, `number`, `version_major`, `version_minor`, `gradients`. `gradients` declara **efectos de fondo portables** (`eng::BackgroundGradient`: degradado vertical del color de fondo/índice 0 con paradas `colors` entre `top` y `bottom`; `bottom == 0` = alto del display). El juego no conoce chips, registros ni técnicas: el **core** decide cómo materializarlo en cada máquina (en Amiga, cambios de paleta por línea en la lista de display; en Atari ST/Mega Drive, la técnica que corresponda al backend). El perfil de límites, la disposición de buffers, `intents` (escape interno de demos de bajo nivel) y el presupuesto de bus siguen siendo escape de niveles S/P fuera de v1.0 y no los usa el juego D.
- **Efectos dinámicos:** los `gradients` de `GameDisplay` son estáticos tras `start()`; los parches por frame (barras animadas, scroll fino variable/parallax) se declararán con intenciones portables de efecto por frame (GAP R2.2), nunca con tipos de chipset en D.
- **Errores:** una geometría fuera de los límites del perfil o una paleta incoherente hacen fallar el arranque en el bootstrap (estado de error del runner); el juego no comprueba manualmente el display.

### 3.3 `eng::App`

`eng::App` es el objeto de aplicación que el engine pasa a `init`/`update`/`render` y a las escenas. El juego lo recibe como `auto& app` y no nombra nunca su tipo con parámetros de plantilla.

```cpp
template <class SceneT>
[[nodiscard]] bool set_scene(SceneT& scene);   // vacía la pila (exit de cada escena) y empuja `scene` (enter); false si no cabe
template <class SceneT>
[[nodiscard]] bool push_scene(SceneT& scene);  // apila `scene` sobre la cima y llama enter; false si la pila está llena (capacidad fija 8)
bool pop_scene();                              // saca la escena superior y llama exit; false si la pila está vacía
eng::Screen screen();                          // contexto de dibujo del frame (válido hasta present)
eng::Input& input() noexcept;                  // entrada del frame (§7)
auto& audio();                                 // vista de audio del engine (contrato D en §8)
eng::GameAssets& assets() noexcept;            // assets tipados por nombre (§9)
eng::SaveStore& save() noexcept;               // almacén de guardado (§3.5)
void present();                                // publica el frame actual
eng::u32 frame() const noexcept;               // índice de frame (0 en el primer frame)
void request_stop() noexcept;                  // pide terminar el bucle al acabar el frame actual
[[nodiscard]] bool stop_requested() const noexcept; // true si ya se pidió la parada
[[nodiscard]] bool pulse_palette(eng::u8 first, eng::u8 count, eng::u16 peak_rgb444, eng::u8 frames); // efecto de paleta portable
[[nodiscard]] bool set_frame_effects(const eng::FrameEffects& fx) noexcept; // efectos portables por frame (fase de degradado)
```

- **`set_scene(scene)`:** la pila queda con una sola escena (`scene`) y se invocan `exit` de las escenas anteriores y `enter` de la nueva. Se usa en las transiciones título→juego→game over→título. Devuelve `false` si la escena no cabe en la capacidad fija; en ese caso la pila no se modifica parcialmente de forma insegura.
- **`push_scene(scene)` / `pop_scene()`:** permiten apilar estados (p. ej. pausa) y volver al anterior; `push_scene` llama `enter` inmediatamente y `pop_scene` llama `exit` de la escena sacada. La escena la posee el juego (estática, miembro del juego): la pila guarda referencias, no copia ni reserva memoria.
- **`screen()`:** devuelve un `eng::Screen` ligado al buffer/plan del frame; las operaciones de dibujo solo son válidas entre el inicio de `render` y `present`. Llamar `screen()` fuera de `render` o sin escena produce un `Screen` no válido cuyos verbos no tienen efecto y devuelven `false`/0.
- **`input()`:** devuelve la entrada del frame; el backend la rellena antes de `update` (mensajes de mini-SO o sondeo de plataforma integrado). El juego no llama a ningún sondeo.
- **`audio()` y verbos de audio:** `app.play_music`, `app.stop_music`, `app.define_sfx` y `app.play_sfx` son la vía canónica; `app.audio()` expone la vista de audio del engine para el escape de volumen si el juego lo necesita. El perfil y los formatos los decide el engine (§8).
- **`assets()`:** devuelve el adaptador `eng::GameAssets` ligado al manifiesto registrado por el bootstrap; resuelve nombres lógicos sin exponer bloques, leases ni reservas.
- **`present()`:** materializa el trabajo encolado del frame (incluidas las primitivas diferidas) y publica el frame completo; es el punto de commit antes del siguiente `update`. Llamar `present` dos veces en un frame es válido pero solo la última publicación es visible.
- **`frame()`:** contador monótono de frames completados desde el arranque (empieza en 0); base de animaciones, temporizadores y de la transición automática de los ejemplos de contrato.
- **`request_stop()` / `stop_requested()`:** piden una salida ordenada del bucle (`run_game`/`run_stage_game`): el frame actual termina (incluido `render`), no se inician más frames, `App::run` retorna, se restaura el sistema en Amiga y `flush_saves()` persiste los slots de `app.save()`. `stop_requested()` permite consultar si ya se solicitó. En `StageApp` se exponen los mismos dos métodos.
- **`pulse_palette(first, count, peak_rgb444, frames)`:** efecto de paleta **portable** para flash/fade de un rango de índices; el core lo aplica con el mecanismo de cada máquina (en Amiga escribe `COLORxx` en VBlank; en otros backends su registro/CRAM/paleta). Fuerza decreciente desde `peak_rgb444` y restaura el color base de `GameDisplay::palette` al acabar; no consume heap ni añade trabajo de blitter. `false` si el rango o `frames` es inválido. El juego pide el efecto sin conocer chipset.
- **`set_frame_effects(FrameEffects)`:** efectos portables **por frame**; `FrameEffects::background_phase` desplaza las paradas de `GameDisplay::gradients` (color cycling por banda). Se aplica en el VBlank siguiente: en Amiga el core parchea la palabra de dato de los MOVEs de color ya materializados (sin reemitir la copperlist); en un backend sin parcheo se recalcula la paleta o se omite sin error. El juego no conoce la técnica. `FrameEffects` incluye además `PaletteBar bars[2]`/`bar_count` (rotación de rangos de paleta base) y `PaletteTint tint` (tinte por rango); al cambiar de instantánea el core restaura los rangos tocados. `App::effect_caps()` devuelve `EffectCaps` portables (`palette_patch`, `palette_scanline`, `hardware_scroll`, `framebuffer`) y `resolve_effect_support(caps, kind)` clasifica la intención como `Exact`/`Approximate`/`None`.

### 3.4 `eng::Scene`

```cpp
struct eng::Scene {
    void enter(auto& app);   // opcional; al entrar en la escena
    void exit(auto& app);    // opcional; al salir de la escena
    void update(auto& app);  // lógica del frame (no dibuja)
    void render(auto& app);  // dibuja sobre app.screen() y llama app.present()
};
```

- **Semántica:** una escena implementa los ganchos que necesite con la forma `void hook(auto& app)` (sin nombrar el tipo del `App`). Heredar de `eng::Scene` aporta los ganchos vacíos por defecto; no es obligatorio (el despacho es estático, sin tabla virtual ni heap). `enter` prepara la escena (música con `app.play_music("...")`, estado), `exit` la cierra (p. ej. `app.stop_music()`), `update` lee entrada y avanza la simulación y `render` dibuja y publica.
- **Orden por frame:** `update` de la escena superior → trabajo del motor → `render` de la escena superior → `present`. Mientras haya una escena en la pila, los ganchos `update`/`render` del `Game` no se llaman; el `Game` es el *composition root* que empuja la primera escena en su `init`.
- **Errores:** si una escena no define un gancho, el engine lo omite (`requires`); `enter`/`exit`/`update`/`render` no devuelven error. Un fallo de lógica se resuelve dentro de la escena (estado propio) o cambiando de escena con `set_scene`.

Ejemplo compilable completo: `tests/contract/api_v1/lifecycle.cpp` (título→juego→game over con texto, puntuación y vidas).

### 3.5 Guardado (`eng::SaveStore`, `eng/api/save.hpp`)

```cpp
enum class eng::SaveStatus : eng::u8 { Ok, Missing, IoError, Corrupt, TooLarge, Invalid };
struct eng::SaveResult { eng::SaveStatus status; eng::u32 bytes; bool ok() const noexcept; };

class eng::SaveStore {
public:
    static constexpr eng::usize kMaxName = 20u;      // nombre lógico máximo
    static constexpr eng::u32 kMaxBytes = 512u;      // payload máximo por slot
    bool valid() const noexcept;
    eng::SaveResult read(eng::util::StringView name, eng::Span<eng::u8> dst) const noexcept;
    eng::SaveResult write(eng::util::StringView name, eng::Span<const eng::u8> src) noexcept;
    bool erase(eng::util::StringView name) noexcept;
};
```

- **Semántica:** `app.save()` devuelve el almacén ligado al backend (válido tras el arranque; en host es memoria simulada y en Amiga son ficheros `dh1:save_<nombre>.sav`). El nombre admite `[A-Za-z0-9_-]` con longitud 1..`kMaxName`; el payload es opaco para el engine y se guarda con cabecera `ESV1` + longitud + checksum FNV-1a. `write` sustituye el slot completo, `read` entrega el payload solo si cabecera y checksum coinciden, y `erase` borra el slot. En Amiga las escrituras y borrados se acumulan en una caché RAM durante el juego y se persisten al volver al SO (`flush_saves()`): no se llama a AmigaDOS con el sistema tomado; la escritura usa fichero temporal y sustitución por rename para no dejar un slot a medias. Las lecturas de slots aún no cargados deben hacerse en `prestart` (DOS vivo) o tras una escritura previa. En `run_stage_game`, `StageApp` también expone `save()`, `request_stop()` y `stop_requested()`; `ScrollStageHost::prestart` reenvía `prestart(auto& app)` al juego antes del takeover. Un `request_stop()` seguido de la salida del bucle ejecuta `flush_saves()` con AmigaDOS restaurado.
- **Errores:** `Missing` si el slot no existe, `Corrupt` si la cabecera o el checksum no cuadran (no se copia nada a `dst`), `TooLarge` si el payload supera `kMaxBytes` o el destino de lectura, `Invalid` si el nombre no cumple el formato y `IoError` si el backend no tiene almacenamiento o falla la E/S. Ninguna operación lanza ni reserva memoria.

Ejemplo y cobertura host: `tests/host/contract/555_save_store`.

## 4. Dibujo de juego (`eng::Screen`)

```cpp
class eng::Screen {
public:
    bool valid() const noexcept;
    eng::Box bounds() const noexcept;

    void present() const noexcept;

    bool fill_box(eng::Box b, eng::u8 color);
    bool clear_box(eng::Box b);
    bool frame(eng::Box b, eng::u8 color);
    bool line(eng::s16 x0, eng::s16 y0, eng::s16 x1, eng::s16 y1, eng::u8 color);
    bool circle(eng::s32 cx, eng::s32 cy, eng::s32 radius, eng::u8 color);
    bool fill_polygon(eng::util::Span<const eng::s16> xs, eng::util::Span<const eng::s16> ys, eng::u8 color);
    bool polygon(eng::util::Span<const eng::s16> xs, eng::util::Span<const eng::s16> ys, eng::u8 color);
    bool pixel(eng::s16 x, eng::s16 y, eng::u8 color);
    bool text(eng::s16 x, eng::s16 y, const char* s, eng::u8 color);
    bool text_words(eng::s32 x, eng::s32 y, const char* s, eng::u8 color);
    bool sprite(const eng::Sprite& spr, eng::s16 x, eng::s16 y, eng::u8 frame = 0u);
    eng::u16 bobs(const eng::SpriteLayer& layer, eng::u8 fine_scroll = 0u);
};
```

- **`valid()` / `bounds()`:** `valid()` indica si el contexto está ligado a una escena viva; `bounds()` es el rectángulo visible/clip en píxeles de pantalla (`Box`). Fuera de una escena `valid()` es `false` y todas las primitivas devuelven `false`/0 sin efecto ni fallo.
- **`fill_box(b, color)`:** rellena el rectángulo `b` con el índice de paleta `color` **encolado en el plan del frame** (se materializa en `present`), respetando los bordes no alineados a palabra y recortando al clip. No restaura fondo: para un objeto móvil sobre fondo estático usa `sprite`/`SpriteLayer` o repinta la zona. Devuelve `false` si no hay plan o el destino/rectángulo no vale.
- **`clear_box(b)`:** borra el rectángulo `b` al índice 0, encolado en el plan del frame en orden con los sprites; es la forma de limpiar una banda antes de dibujar. Devuelve `false` si no hay plan o el rectángulo no cabe.
- **`frame(b, color)`:** dibuja el marco de 1 px de `b` (cuatro lados) con `color`; devuelve `false` si alguna parte no cabía en el clip.
- **`line(x0, y0, x1, y1, color)`:** segmento de 1 px entre ambos extremos con `color`; recorta al clip; devuelve `false` si queda fuera.
- **`circle(cx, cy, radius, color)`:** contorno de círculo de 1 px centrado en `(cx, cy)` con radio `radius` en píxeles (`>= 0`) y color `color`; recorta al clip; devuelve `false` si el radio es negativo o no hay contexto.
- **`fill_polygon(xs, ys, color)`:** rellena el interior de un polígono simple de 3..255 vértices (`xs`/`ys` con la misma longitud) con `color`, recortado al clip; en Amiga usa la ruta de relleno por plano/Blitter del destino (`PolygonFillSink`) o scanline CPU si no hay sink; el juego no elige la técnica. Devuelve `false` si las longitudes no coinciden, el número de vértices es inválido o no hay contexto.
- **`polygon(xs, ys, color)`:** dibuja el contorno de 1 px del mismo polígono cerrando el último vértice con el primero; devuelve `false` si hay vértices inválidos o algún segmento queda fuera del clip.
- **`pixel(x, y, color)`:** píxel suelto recortado al clip; devuelve `false` si el punto queda fuera.
- **`text(x, y, s, color)`:** texto ASCII/Latin-1 con la fuente del engine, esquina superior izquierda en `(x, y)` píxeles; recorta al clip; devuelve `false` si no cabe. `s` es una cadena terminada en NUL no nula.
- **`text_words(x, y, s, color)`:** texto por palabras (dos glifos de 8 px por palabra de 16 px), vía barata del HUD; `x` debe estar alineada a 16 píxeles y la línea de 8 filas debe caber en el clip; devuelve `false` si no se cumple.
- **`sprite(spr, x, y, frame)`:** dibuja el sprite `spr` (obtenido de `app.assets().sprite("...")`) en la posición de pantalla `(x, y)` (esquina superior izquierda del frame) con el índice `frame` (0 = primero). Si el sprite no cabe entero en el clip o no hay plan, devuelve `false`; no recorta sprites parcialmente. La representación (objeto de bitmap o sprite de hardware) la decide el engine.
- **`bobs(layer, fine_scroll)`:** dibuja todos los actores visibles de una `SpriteLayer` en orden de inserción usando `sprite`; `fine_scroll` se reserva para el ajuste fino de campo (0 en v1.0). Devuelve el número de actores dibujados (0 sin escena).
- **`present()`:** publica el frame actual delegando en el publicador del `App` (`app.present()`); es equivalente a `app.present()` y no hace nada si el `Screen` no está ligado.
- **Errores y clip:** todas las primitivas recortan contra `bounds()`; las que devuelven `bool` usan `false` para “fuera de clip/no cabe/sin contexto”, nunca lanzan ni reservan memoria. Las primitivas inmediatas (`frame`, `line`, `circle`, `pixel`, `text`) se resuelven en el contexto de dibujo; las diferidas (`fill_box`, `clear_box`, `sprite`, `bobs`) se ejecutan al publicar (`present`).
- **`bitmap(source, dst, source_x = 0, source_shift = 0, source_y = 0)` (v1.1):** copia una ventana de un `Bitmap` asset (`app.assets().bitmap("nombre")`) al plan del frame. `dst.x` y `dst.w` deben ser multiplos de 16; `source_x` multiplo de 16; `source_shift` 0..15 (desplazamiento fino con palabra de guarda en el asset); `source_y + dst.h <= source.height` y `dst.h <= source.height`; en Amiga interleaved se emite un solo blit para todos los planos cuando `dst.h * planes <= 1023`. Devuelve `false` si la geometria, layout o planos no encajan. Sirve para fondo estatico y para restaurar regiones pequenas bajo objetos moviles.
- **Extensiones internas:** las firmas del motor aceptan parámetros opcionales de operación de rasterizado y expuestos `Screen::fill`/`clear`/`bitmap` que no forman parte del contrato D v0.1; el juego no los usa.

Ejemplo compilable de todos los verbos: `tests/contract/api_v1/drawing.cpp`.

## 5. Sprites y animación

```cpp
using eng::Sprite = eng::graphics::Sprite; // valor opaco: ancho/alto/planos/frames y validez
struct eng::Anim {
    eng::Span<const eng::u8> frames;    // índices de frame de la hoja (en orden)
    eng::Span<const eng::u8> durations; // duración en frames de juego de cada frame
    bool loop = true;
    eng::u32 elapsed = 0u;
    eng::u8 index = 0u;
    bool done = false;
    bool valid() const noexcept;
    eng::u8 frame() const noexcept;
    bool finished() const noexcept;
    void update() noexcept;             // avanza un frame de juego
    void reset() noexcept;
    static eng::Box bounds_at(eng::s16 x, eng::s16 y, eng::u16 w, eng::u16 h) noexcept;
};
struct eng::Actor {
    eng::Sprite sprite {};
    eng::s16 x = 0;
    eng::s16 y = 0;
    eng::u8 frame = 0u;
    bool visible = true;
};
class eng::SpriteLayer {
public:
    static constexpr eng::u16 kCapacity = 32u;
    [[nodiscard]] bool add(const eng::Actor& actor) noexcept;
    void clear() noexcept;
    [[nodiscard]] bool move(eng::u16 index, eng::s16 x, eng::s16 y) noexcept;
    [[nodiscard]] bool set_frame(eng::u16 index, eng::u8 frame) noexcept;
    [[nodiscard]] bool set_visible(eng::u16 index, bool visible) noexcept;
    [[nodiscard]] eng::u16 count() const noexcept;
    [[nodiscard]] eng::Ref<eng::Actor> at(eng::u16 index) noexcept;
    [[nodiscard]] eng::u16 draw(eng::Screen& screen) const noexcept;
};
```

- **`eng::Sprite`:** se obtiene de `app.assets().sprite("nombre")`; expone `width()`/`height()` en píxeles, `planes()`, `frames()` y `valid()`. La geometría y los frames viajan con el asset; el juego no construye hojas ni conoce planos, máscaras ni módulos. `sprite.valid() == false` si el nombre no existe o el asset está vacío; `Screen::sprite` lo rechaza y devuelve `false`.
- **`eng::Anim`:** secuencia de frames con duración en frames de juego por frame; el juego la avanza una vez por `update` (`anim.update()`) y dibuja con `screen.sprite(spr, x, y, anim.frame())` o dentro de un `Actor` (`actor.frame = anim.frame()`). No posee memoria: `frames`/`durations` son vistas del juego (a menudo `constexpr`). `valid()` es `false` si `frames` está vacío; con `loop == false`, al terminar `finished()` pasa a `true` y `frame()` queda en el último.
- **`eng::Actor`:** descripción mínima de un sprite en pantalla: sprite, posición `(x, y)` en píxeles (esquina superior izquierda del frame), índice de frame y visibilidad. `sprite` inválido o `visible == false` = no se dibuja pero conserva el slot.
- **`eng::SpriteLayer`:** lista fija de `Actor` (sin heap, capacidad 32) con orden de dibujo por inserción. `add` devuelve `false` si está llena; `move`/`set_frame`/`set_visible` devuelven `false` si el índice es `>= count()`; `at(idx)` devuelve un `Ref<Actor>` anulable; `draw(screen)` dibuja mediante `Screen::sprite` y devuelve cuántos actores se pintaron. `screen.bobs(layer)` es el verbo de dibujo preferido en `render`.
- **Errores:** no hay excepciones; los rechazos son `false` o valores vacíos. La animación no asigna ni copia sus tablas.

Ejemplo compilable: `tests/contract/api_v1/drawing.cpp`.

## 6. Mundo, tiles, cámara y colisión

```cpp
struct eng::Box {
    eng::s16 x = 0, y = 0;
    eng::u16 w = 0, h = 0;
    bool empty() const noexcept;
    eng::s16 right() const noexcept;
    eng::s16 bottom() const noexcept;
    bool contains(eng::s16 px, eng::s16 py) const noexcept;
};
struct eng::Collision {
    enum class Axis : eng::u8 { None = 0, X = 1, Y = 2 };
    struct Resolution { Axis axis; eng::s32 dx; eng::s32 dy; bool hit() const noexcept; };
    static constexpr bool overlaps(eng::Box a, eng::Box b) noexcept;
    static constexpr eng::Box intersect(eng::Box a, eng::Box b) noexcept;
    static constexpr bool contains(eng::Box box, eng::s16 x, eng::s16 y) noexcept;
    static constexpr eng::u16 overlap_x(eng::Box a, eng::Box b) noexcept; // píxeles de solape horizontal
    static constexpr eng::u16 overlap_y(eng::Box a, eng::Box b) noexcept; // píxeles de solape vertical
    static constexpr Resolution resolve(eng::Box moving, eng::Box solid,
                                        Axis prefer = Axis::None) noexcept; // separación mínima
};
class eng::Tilemap {
public:
    constexpr Tilemap() = default;
    constexpr bool valid() const noexcept;
    constexpr eng::u16 cols() const noexcept;
    constexpr eng::u16 rows() const noexcept;
    constexpr eng::u16 tile_at(eng::u16 col, eng::u16 row) const noexcept;
};
class eng::Camera {
public:
    void reset(eng::Box world, eng::u16 viewport_w, eng::u16 viewport_h) noexcept;
    void reset_ring(eng::u16 period_x, eng::u16 period_y, eng::u16 viewport_w, eng::u16 viewport_h) noexcept;
    void move_by(eng::s16 dx, eng::s16 dy) noexcept;
    void set_position(eng::u16 x, eng::u16 y) noexcept;
    void center_on(eng::u16 x, eng::u16 y) noexcept;
    eng::u16 scroll_x() const noexcept;
    eng::u16 scroll_y() const noexcept;
    void set_scroll_x(eng::u16 x) noexcept;
    void set_scroll_y(eng::u16 y) noexcept;
};
class eng::World {
public:
    [[nodiscard]] bool set_tilemap(const eng::Tilemap& map) noexcept;
    [[nodiscard]] const eng::Tilemap& tilemap() const noexcept;
    [[nodiscard]] eng::Camera& camera() noexcept;
    [[nodiscard]] const eng::Camera& camera() const noexcept;
};
```

- **`eng::Box`:** rectángulo de píxeles; `right()`/`bottom()` son inclusivos (`x + w − 1`, `y + h − 1`); `empty()` es `w == 0 || h == 0`; `contains(px, py)` incluye los bordes.
- **`eng::Collision`:** reglas puras de colisión de juego sobre `Box` en píxeles: `overlaps(a, b)` es `true` si comparten al menos un píxel (cajas vacías no solapan), `intersect(a, b)` devuelve la intersección (vacía si no se tocan) y `contains(box, x, y)` es la pertenencia de punto. `overlap_x`/`overlap_y` devuelven los píxeles de solape en cada eje (0 si no se tocan o solo comparten borde). `resolve(moving, solid, prefer)` devuelve el vector mínimo que saca `moving` de `solid` (`axis`, `dx`, `dy`; `hit() == false` sin solape): el signo lleva `moving` al lado más cercano según los centros, `prefer = Axis::X`/`Y` fuerza el eje cuando ambos solapan y en empate sin preferencia elige `Y`. No usa estado ni memoria y es `constexpr`.
- **`eng::Tilemap`:** vista no propietaria de un tilemap del manifiesto (`app.assets().tileset("nombre")`): banco de tiles, celdas y paleta. `valid()` exige banco, celdas y dimensiones; `cols()`/`rows()` son el número de celdas del mapa; `tile_at(col, row)` devuelve el id de tile con ajuste toroidal y 0 si el mapa está vacío. El índice es de celda (no píxel).
- **`eng::Camera`:** ventana al mundo en píxeles. `reset(world, w, h)` la deja acotada al rectángulo `world` y recorta al moverla; `reset_ring(px, py, w, h)` la deja toroidal y envuelve en los ejes con período distinto de 0; `move_by(dx, dy)` desplaza por delta; `set_position(x, y)` fija la esquina superior izquierda visible; `center_on(x, y)` centra en un punto de mundo; `scroll_x()`/`scroll_y()` leen la posición y `set_scroll_x`/`set_scroll_y` la fijan por eje. La posición que consume el engine al materializar el mundo/capas es esta.
- **`eng::World`:** agrupa un `Tilemap` (vista no propietaria) y una `Camera` para una escena de mapa. `set_tilemap(map)` liga el mapa y devuelve `map.valid()`; `tilemap()` lee la vista; `camera()` da acceso mutable (mover la vista en `update`) o constante. El juego no ve motores de scroll, anillos ni presenters: declara el tilemap y la cámara.
- **Errores:** `Box`/`Collision` no fallan; `Tilemap` vacío devuelve `valid() == false`, `cols() == rows() == 0` y `tile_at` = 0; `World::set_tilemap` devuelve `false` con un tilemap vacío; `Camera` recorta o envuelve y nunca falla.

Ejemplo compilable: `tests/contract/api_v1/world_scene.cpp`.

## 6.1 Proyectiles de juego (`eng::Projectiles`, v1.1)

```cpp
using eng::Projectile = eng::scene::Projectile<eng::s16>; // x,y,vx,vy,life,owner,kind
using eng::Projectiles = eng::scene::ProjectilePool<eng::s16, 32u>;
// spawn(x, y, vx, vy, life, owner = 0, kind = 0) -> slot o Projectiles::kNoSlot
// step() -> #expirados; release(slot); active(slot); at(slot); active_count(); clear(); capacity()
```

- **Semantica:** pool fijo sin heap (capacidad 32). `spawn` reserva el siguiente slot libre y devuelve su indice o `Projectiles::kNoSlot` si esta lleno o `life == 0`; `step()` avanza todos los activos (`x += vx`, `y += vy`), descuenta `life` y libera los que llegan a 0; `release(slot)` retira uno; `active(slot)` consulta si vive; `at(slot)` lee el proyectil (fuera de rango devuelve el slot 0); `active_count()` y `capacity()` dan el estado del pool. El juego dibuja los activos con `Screen::sprite` o `SpriteLayer` y decide colisiones con `Collision::overlaps`/`resolve`; el engine no impone sprites, gravedad ni da?o. Error: sin excepciones; slots llenos devuelven `kNoSlot`.

Ejemplo: `tests/contract/api_v1/projectiles.cpp`.

### 6.2 StageTilemap: mundo DPF D de escenario (v1.2, corte inicial 500/206)

```cpp
struct eng::StageTilemap {
    eng::Tilemap background;  // PF1: mapa de fondo (16x16, 3 planos en el corte)
    eng::Tilemap foreground;  // PF2: mapa de terreno/primer plano (indice 0 transparente)
    eng::Palette palette;     // paleta RGB444 de ambos playfields
    eng::u16 view_w, view_h;  // ventana visible (corte: 320x208)
    eng::u16 tile_w, tile_h;  // tile (corte: 16x16)
    eng::u8 planes;           // planos por playfield (corte: 3; DPF 3+3)
    eng::u16 ring_height;     // anillo Y (corte: 240 = view_h + 2*tile_h)
    eng::u16 tileset_count;   // tiles por banco (1..128)
    eng::u16 background_empty_tile, foreground_empty_tile;
    eng::s32 scroll_x, scroll_y; // camara en pixeles de mundo (>=0)
    constexpr bool valid() const noexcept;
};
// StageApp::set_tilemap(StageTilemap&) -> bool
```

- **Semantica:** el juego D de escenario declara dos `Tilemap` obtenidos de `app.assets().tileset("...")(`, una `Palette` de `app.assets().palette("...")`, la geometria fija del corte y la camara; llama `app.set_tilemap(map)` en `init`. El host `run_stage_game`/ `ScrollStageHost` construye un `TilemapWorld` DPF 3+3 propiedad del `App` (bancos D convertidos a bloques interleaved, callbacks de fila sobre `TilemapView::bank`), mueve la camara con `scroll_x`/`scroll_y` en `update` y compone/parchea la copperlist (scroll hardware/anillo, sin copias de pantalla completa ni jobs de juego por frame). No se mezcla con `add_background_layer`/`Screen` en la misma escena.
- **Limites del corte (v1.2):** ventana 320x208, tile 16x16, 3 planos por campo, anillo 240, mapas de hasta 256x32 celdas y hasta 128 tiles; `valid()` rechaza geometrias fuera de rango y `set_tilemap` devuelve `false`. Es la base para migrar el mundo/tilemap de `500_caverna`; los actores/HUD/audio de 500 siguen pendientes de su adaptador D.
- **Evidencia:** `games/703_caverna_stage` (corte D-only con assets de 500; staging 14..19 vaciado en el asset de 500) pasa `tools/check/game-quality-gate.sh` (60 s, 6/6, live capture, motion/VLM) y `api-contract`; `Tilemap::view()` es el acceso interno para adaptadores del host.

### 6.3 Actores sprite HW de escenario (v1.2)

```cpp
bool StageApp::add_sprite(eng::u8 slot, const eng::Bitmap& sheet, eng::s16 x, eng::s16 y) noexcept;
bool StageApp::move_sprite(eng::u8 slot, eng::s16 x, eng::s16 y) noexcept;
bool StageApp::remove_sprite(eng::u8 slot) noexcept;
```

- **Semantica:** `slot` 0..15; `sheet` es un `Bitmap` asset 16x16x2 interleaved (16 filas por frame, DAT/DATB; color 0 transparente; `height` multiplo de 16 = numero de frames, sin animacion automatica en este corte). `x/y` son coordenadas de pantalla (tipicamente mundo - `scroll_x/scroll_y`). En `init` las altas quedan pendientes hasta que el host materializa `TilemapWorld`; en `update` se crean/mueven/retiran con `SpriteDirector` (`SpritePolicy::Sprite`, canales HW). Maximo 16 slots, 24 actores y 20 visuales en el mundo; al retirar un actor el visual queda reservado. El juego no ve `SpriteDirector`, `Visual` ni Copper.
- **Evidencia:** `games/703_caverna_stage` usa 9 sprites HW (jugador + 8 enemigos) con bitmaps 16x16x2 generados desde `caverna_art`; gate 60 s **49,92 fps, 6/6, dispersion 0,66**, motion/VLM OK.

## 7. Entrada (`eng::Input`)

```cpp
struct eng::Input {
    eng::input::PadState pad0;    // joy/CD32 puerto 1: up/down/left/right/fire/fire2/play/yellow/green/reverse/forward
    eng::input::PadState pad1;    // joy/CD32 puerto 2 (misma forma)
    eng::input::MouseState mouse; // dx/dy (px lógicos desde el frame anterior), left_button, right_button
    eng::input::KeyState keys;    // pending: último scancode Amiga 0x00..0x7F pulsado; held: tecla mantenida este frame

    void begin_frame() noexcept;                    // el motor lo llama antes de sondear la entrada del frame
    bool key(eng::u8 scancode) const noexcept;      // true si el scancode es la tecla pendiente del frame
    bool key(eng::Key k) const noexcept;            // teclas comunes: Key::Return, Key::Escape, cursores, F1..F10, letras...
    bool key_pressed(eng::u8 scancode) const noexcept; // flanco de make: pulsada ahora y no en el frame anterior
    bool key_pressed(eng::Key k) const noexcept;
    bool key_held(eng::u8 scancode) const noexcept; // true si el scancode sigue mantenido este frame
    eng::u8 buttons() const noexcept;               // bit 0 = botón izquierdo, bit 1 = botón derecho
    eng::PadEdges pad0_pressed() const noexcept;    // flancos de pulsación del pad 0 (miembros bool + any())
    eng::PadEdges pad0_released() const noexcept;   // flancos de liberación del pad 0
    eng::PadEdges pad1_pressed() const noexcept;    // ídem pad 1
    eng::PadEdges pad1_released() const noexcept;
    bool mouse_left_pressed() const noexcept;       // clic izquierdo recién pulsado / liberado
    bool mouse_left_released() const noexcept;
    bool mouse_right_pressed() const noexcept;      // clic derecho recién pulsado / liberado
    bool mouse_right_released() const noexcept;
    bool any_pressed() const noexcept;              // alguna pulsación nueva (pads, ratón o teclado)
};
```

- **Semántica:** `app.input()` devuelve el estado lógico del frame; el backend lo actualiza antes de `update` (sin que el juego sondee registros ni llame a `poll_input`). `pad0`/`pad1` son estados de pad/joystick normalizados (un joystick de un botón usa `fire`); `mouse.dx`/`dy` son el desplazamiento relativo del ratón en píxeles lógicos desde el frame anterior y `left_button`/`right_button` el estado de los botones; `keys.pending` es el último scancode de teclado Amiga pulsado en el frame, `keys.held` la tecla mantenida y `key`/`key_held` los consultan (p. ej. `0x44` = Return, `0x45` = Escape). `buttons()` resume los botones del ratón en una máscara. `eng::Key` (en `game_api_types.hpp`) da los códigos posicionales AHRM (`Space=0x40`, `Return=0x44`, `Escape=0x45`, cursores `0x4C..0x4F`, `F1..F10=0x50..0x59`), además de dígitos y letras (`Digit1..Digit0=0x01..0x0A`, filas `Q..P=0x10..0x19`, `A..L=0x20..0x28`, `Z..M=0x31..0x37`): son posicionales, no ASCII. `eng::KeyRepeat` (mismos códigos) es una máquina de estados opcional para menús: se actualiza una vez por frame con `update(app.input())` y devuelve `true` en la pulsación inicial y cada `period_frames` tras `delay_frames` mientras `keys.held` siga siendo la tecla; cambiar de tecla reinicia la espera y sin tecla se resetea. `App` llama a `begin_frame()` al inicio de cada frame antes de sondear la entrada; los métodos `*_pressed()`/`*_released()`/`any_pressed()` son flancos de un frame (mantener un botón no repite `pressed`; soltar dispara `released`) y no asignan memoria. Un host/test que rellene `Input` a mano debe llamar a `begin_frame()` entre frames para activar los flancos.
- **Errores:** sin entrada, todos los campos quedan a `false`/0; `key`/`key_pressed`/`key_held` devuelven `false`; no falla ni bloquea.

## 8. Audio

```cpp
bool eng::App::play_music(eng::util::StringView name);      // arranca (o cambia a) la música de asset `name`; false si no existe/no hay audio
void eng::App::stop_music();                               // detiene la música actual; no falla
bool eng::App::music_playing();                            // true si hay música sonando según el backend
bool eng::App::define_sfx(eng::util::StringView name, eng::SfxOptions options = {}); // registra política D; false si no existe/sin banco
eng::s32 eng::App::play_sfx(eng::util::StringView name);   // dispara el SFX `name`; canal >= 0, o -1 si se rechaza
void eng::App::set_master_volume(eng::u8 volume);          // 0..64 (se satura); música + SFX
void eng::App::set_music_volume(eng::u8 volume);           // 0..64 (se satura)
void eng::App::set_sfx_volume(eng::u8 volume);             // 0..64 (se satura)
```

`eng::SfxOptions { u8 priority; u8 max_instances; u16 cooldown_frames; bool duck_music; }` (en `game_api_types.hpp`) es la política de disparo D; sustituye a `eng::audio::SfxSpec` en la llamada del juego. `music_playing()` permite a menús/ajustes consultar el estado sin ver el reproductor; los volúmenes se expresan en la escala 0..64 del engine y se saturan a 64.

- **Semántica:** la música se pide **por escena** en `enter` (`app.play_music("theme")`) y se silencia en `exit` o al entrar en una escena sin música (`app.stop_music()`); una nueva llamada a `play_music` sustituye la música anterior. `define_sfx("bounce")` se llama en `init`/`enter` antes de disparar y registra la muestra del manifiesto con la política D por defecto (prioridad, instancias, cooldown y ducking del perfil de juego) o la indicada en `SfxOptions`; `play_sfx("bounce")` aplica esa política y devuelve un canal `>= 0` si el motor aceptó el disparo o `-1` si no había voz/muestra/audio. `eng::util::StringView` admite literales `"nombre"` y vistas `(ptr, tamaño)`; el nombre debe ser estable (literal o tabla del juego).
- **Perfil de audio (DEC-009, revisado en R2):** el engine elige y arranca el perfil en `run_game` antes de `game.init`; el perfil vigente es `AudioMode::Game` (música P61/Protracker en AUD1..AUD3 y mezclador SW de SFX en AUD0), construido con `eng::audio::audio_config_for(AudioMode::Game)`. El juego no llama a `audio_init`, no elige canales, no nombra `AudioMode`, `SfxMixer`, `P61Player` ni tipos de muestra/definición, ni escribe registros de Paula. La detección de formato del módulo y el buffer de reproducción son del engine. `define_sfx` registra la política en el banco y `play_sfx` devuelve el canal asignado (`>= 0`) cuando el mixer está listo.
- **Errores:** `play_music`/`define_sfx` devuelven `false` si el nombre no existe, la muestra está vacía o el backend no tiene audio; `play_sfx` devuelve `-1` si el banco/motor rechaza el disparo (sin audio, sin voz libre, cooldown o límite de instancias); `stop_music` no falla. Ninguna llamada lanza ni reserva memoria en el bucle de juego.

### 8.1 Política de audio de v1.0

- **Perfil vigente (DEC-009, R2):** `AudioMode::Game` (música P61/Protracker en AUD1..AUD3 + mezclador SW de SFX en AUD0), construido con `eng::audio::audio_config_for(AudioMode::Game)` (fija modo **y** máscaras `mixer_hw_mask=0x01`, `music_hw_mask=0x0E`; un `AudioConfig` con solo `mode` cambiado es inválido y lo rechaza `valid_audio_config`). Con las optimizaciones de R1 y `clear_box` con máscaras, 700_arkanoid sostiene 50 Hz con el mixer activo (49,66 fps de mediana, 6/6 ventanas, dispersión 0,48 en 60 s). `AudioMode::MusicOnly` (4 canales para música, sin mixer ni IRQ) sigue siendo un perfil interno válido para demos que no usan SFX.
- **Formatos soportados:** P61 y Protracker (.mod) para música; muestras PCM 8 bits con signo preprocesadas para SFX, declaradas en el manifiesto como `kind: "music"` y `kind: "sample"`. OctaMED y AHX quedan fuera de v1.0 (sin fallback silencioso: `play_music` los rechaza).
- **SFX:** `define_sfx(nombre)` registra política y muestra en el banco de `GameAudio`; `play_sfx(nombre)` resuelve el nombre con una sola búsqueda (sin doble lookup `has`+`play`) y devuelve el canal asignado (`>= 0`) o `-1` si no hay voz, muestra o el perfil no tiene mixer. En 700_arkanoid las cuatro muestras (`bounce`, `brick`, `powerup_sfx`, `gameover`) están definidas y `play_sfx` devuelve canal válido con `AudioMode::Game`.
- **Volumen y ducking:** con el perfil `Game`, el engine aplica ducking de música mientras suena un SFX declarado con `duck_music`; el juego puede ajustar volumen solo si usa el escape documentado de `app.audio()` (fuera del camino normal de v1.0).
- **Coste y validación:** el coste del perfil se mide en WinUAE con la sonda de ticks del engine; el juego no gestiona interrupciones ni canales. La validación de música (y SFX cuando estén activos) con `READY` se registra en `games/700_arkanoid/VALIDATION.md`.

## 9. Assets

```cpp
class eng::GameAssets {
public:
    eng::Tilemap tileset(eng::util::StringView name) const noexcept; // kind: "tilemap"
    eng::Sprite  sprite(eng::util::StringView name) const noexcept;  // kind: "sprite"
    eng::Music   music(eng::util::StringView name) const noexcept;   // kind: "music" (handle válido)
    eng::Sample  sample(eng::util::StringView name) const noexcept;  // kind: "sample" (handle válido)
    eng::Palette palette(eng::util::StringView name) const noexcept; // kind: "palette" (32 colores RGB444)
    eng::Bitmap  bitmap(eng::util::StringView name) const noexcept;  // kind: "bitmap" (validez/geometría)
};
```

- **Semántica:** `app.assets()` devuelve el adaptador de assets tipados por nombre ligado al manifiesto generado que registra el bootstrap/engine antes de `init`. El nombre es el del manifiesto (p. ej. `"level1"`, `"paddle"`, `"theme"`, `"bounce"`, `"pal"`, `"title_logo"`). `tileset` devuelve un `Tilemap` válido si existe; `sprite` un `Sprite` cocinado con geometría/frames; `music`/`sample` handles con `valid()` para consultar existencia (el sonido se pide por nombre en §8); `palette` una paleta de 32 colores (`eng::Palette`, negra si no existe); `bitmap` un handle con `valid()`, `width()`, `height()` y `planes()`.
- **Reglas del manifiesto:** el manifiesto (`games/<juego>/src/assets.manifest.json` y su cabecera generada) declara nombre, tipo y geometría de cada asset; el pipeline de assets lo cocina a datos de runtime (tiles, mapas, paletas, BOBs, módulos, muestras). El código de juego **no** incluye `INCBIN`, no asigna memoria (`AllocMem`/heap) ni nombra bloques, leases o reservas; la carga y la propiedad de los datos son del bootstrap/engine. Una consulta a un nombre inexistente devuelve un valor vacío (`valid() == false` o paleta negra) sin fallar.
- **Unidad de bootstrap generada (DEC-011):** `node tools/assets/gen-manifest.mjs <manifest.json> --boot-cpp` emite además `assets.manifest.cpp` (`// GENERADO`, fuera de la lógica D), que define `extern "C" bool eng_game_register_assets(void*)` y registra el manifiesto en el `eng::Assets` del backend. `run_game` declara ese gancho débil (`__attribute__((weak))`) y lo llama antes de `game.init`; si el juego no lo aporta, se omite. La unidad generada la omite el checker `api-contract` por política (DEC-007) y `assets.manifest.hpp` sigue siendo el único INCBIN del pipeline.
- **Errores:** no hay excepciones; nombre inexistente o manifiesto no registrado = valor vacío; el juego decide si es un error de lógica (p. ej. comprobar `valid()` en `init`).

## 10. Utilidades de juego

```cpp
class eng::util::Random {
public:
    constexpr Random() noexcept;                 // semilla por defecto (secuencia fija)
    explicit constexpr Random(eng::u32 seed) noexcept;
    constexpr eng::u32 next() noexcept;          // uniforme 32 bits
    constexpr eng::u32 next_mod(eng::u32 n) noexcept; // uniforme en [0, n); n == 0 -> 0
    constexpr eng::s32 range(eng::s32 lo, eng::s32 hi) noexcept; // uniforme en [lo, hi] (hi <= lo -> lo)
};

template <class T>
constexpr T eng::util::lerp(T a, T b, eng::u16 t_256) noexcept; // a + (b-a)*t/256, t en [0,256] (se satura)

template <class T>
constexpr const T& eng::util::clamp(const T& v, const T& lo, const T& hi) noexcept; // recorta a [lo, hi]
```

- **`Random`:** generador pseudoaleatorio determinista (xoroshiro64++, estado 2×32 bits, sin estado global ni división en `next_mod`); dos instancias con la misma semilla producen la misma secuencia en host y en 68000. `range(lo, hi)` incluye ambos extremos y devuelve `lo` si `hi <= lo`.
- **`lerp`:** interpolación lineal entera para posiciones/colores de juego (`T` entero: `s16`/`u16`/`s32`/`u32`); `t_256` es el peso en 1/256 (0 = `a`, 256 = `b`; valores mayores se saturan a 256); sin coma flotante ni libcalls.
- **`clamp`:** recorta un valor al intervalo `[lo, hi]` (contrato `lo <= hi`); es la función del engine reexportada por el contrato, sin copia para tipos escalares.
- **Errores:** ninguna de las tres falla ni lanza; `Random` nunca devuelve valores fuera del rango pedido y `lerp`/`clamp` solo dependen de sus argumentos.

Ejemplo compilable de las tres: `tests/contract/api_v1/input_audio_assets_util.cpp`.

## 11. Errores del contrato

| Situación | Respuesta D | Quién la detecta |
|---|---|---|
| Escena que no cabe en la pila (capacidad fija 8) | `push_scene`/`set_scene` devuelven `false`; la pila no queda corrupta | Juego (`if (!app.push_scene(...))`) |
| `pop_scene` con pila vacía | `false`; sin efecto | Juego |
| Primitiva de dibujo fuera de clip o sin escena | `false` (o 0 actores en `bobs`); sin efecto | Juego (opcional) |
| Sprite/frame inválido o fuera de pantalla | `Screen::sprite` devuelve `false`; no se pinta | Juego (opcional) |
| `SpriteLayer` llena (> 32 actores) | `add` devuelve `false`; conserva los existentes | Juego |
| Índice de actor fuera de rango | `move`/`set_frame`/`set_visible` devuelven `false`; `at` devuelve `Ref` inválido | Juego |
| Tilemap vacío / asset inexistente | `valid() == false`; `tile_at` = 0; paleta negra | Juego (comprobar en `init`) |
| `World::set_tilemap` con tilemap vacío | devuelve `false`; el mundo queda sin tilemap | Juego |
| Nombre de música/SFX inexistente o sin audio | `play_music`/`define_sfx` devuelven `false`; `play_sfx` devuelve `-1` | Juego (opcional) |
| Slot de guardado inexistente o sin almacenamiento | `read` devuelve `SaveStatus::Missing`/`IoError`; `erase` devuelve `false` | Juego (opcional) |
| Guardado corrupto, demasiado grande o nombre inválido | `read`/`write` devuelven `Corrupt`/`TooLarge`/`Invalid`; `read` no copia datos | Juego (opcional) |
| Display fuera de límites o sin memoria | El bootstrap registra fallo de arranque en el runner y no entra al bucle | Bootstrap/runner |
| Nombre de asset repetido o manifiesto no registrado | El registro falla en el bootstrap; las consultas D devuelven vacío | Bootstrap/engine |

Ninguna función del contrato D lanza excepciones, usa RTTI ni reserva memoria dinámica durante el juego; los fallos se expresan siempre con `bool`, valores vacíos o códigos de canal negativos.

## 12. Implementación por debajo (S/P) sin filtrar tipos internos

El contrato D se implementa con las piezas existentes del engine y adaptadores mínimos en `engine/include/eng/api/` (cabeceras públicas D) y, cuando haga falta, en niveles internos S/P (no visibles para el juego):

| Símbolo D | Implementación actual por debajo | Notas |
|---|---|---|
| `eng::App` / `eng::Scene` | `App<Backend, Game>` del engine con pila de escenas por thunks y despacho estático; `run_game` lo instancia con el backend de plataforma (Amiga) o el backend mínimo de contrato (host) | El juego usa `auto&`; no nombra `Backend`, `Game`, `Engine` ni `GameContext` |
| `eng::GameDisplay` / `run_game` | `GameDisplay` del engine; en Amiga `run_demo` configura memoria/display, toma el control del sistema y corre el bucle con espera de VBlank validada para juegos (`VblankWait::Active`); en host `App::run` con backend simulado | `run_game` fuerza `PlaneLayout::Interleaved` en Amiga (DEC-010), arranca audio `Game` (DEC-009), registra el manifiesto si hay gancho débil (DEC-011) y marca listo antes de `init` |
| `eng::Screen` | Objeto `Screen` del engine sobre el destino de dibujo de la escena y el plan del frame; `present` delega en `App::present()` mediante el publicador inyectado | `fill_box`/`clear_box`/`sprite`/`bobs` se encolan; `line`/`frame`/`circle`/`pixel`/`text` se resuelven en el contexto |
| `eng::Sprite` / `eng::Anim` / `eng::Actor` / `eng::SpriteLayer` | `graphics::Sprite` y `graphics::Anim` existentes; `SpriteLayer` fija de actores que dibuja con `Screen::sprite` | La representación hardware/BOB la decide el motor |
| `eng::Tilemap` / `eng::World` / `eng::Camera` / `eng::Collision` / `eng::Box` | `playfield::TilemapView` envuelto en `Tilemap`; `scene::Camera2D` envuelto en `Camera`; `World` agrupa tilemap+cámara; `Box`/`overlaps`/`intersect` del engine | El materializador de mundo/capas del planner se conecta por debajo sin cambiar el contrato |
| `eng::Input` | Deriva de `input::InputAggregator` (pads, ratón y teclado por scancode) y añade `key`/`buttons`/flancos, `key_held` y `eng::KeyRepeat` | El backend rellena el estado antes de `update`; `KeyboardState::held` publica la tecla mantenida |
| `eng::SaveStore` / `app.save()` | Adaptador D con cabecera `ESV1` y checksum sobre `save_read`/`save_write`/`save_erase` del backend; host en memoria y Amiga en caché RAM con `flush_saves()` al volver al SO | En Amiga los ficheros son `dh1:save_<nombre>.sav`; el `prestart` lee con DOS vivo y la escritura usa temporal + rename |
| Audio D (`play_music`/`stop_music`/`define_sfx`/`play_sfx`) | `App` reenvía al audio de juego del backend (`GameAudio`/`SampleBank` sobre el sistema de audio) con assets por nombre; perfil de juego elegido por el engine (`Game` desde R2, DEC-009); `play_sfx` resuelve el nombre una sola vez con `bank().find_id` | El juego no ve perfiles, canales, mezclador ni reproductor; SFX audibles con canal `>= 0` |
| `eng::GameAssets` | Adaptador D que resuelve por nombre contra el registro de assets de dominio del backend (o el registro legacy si existe) y construye `Tilemap`/`Sprite`/`Palette`/`Bitmap`/handles | El registro lo hace la unidad de bootstrap generada (`--boot-cpp` + gancho débil `eng_game_register_assets`, DEC-011) |
| `eng::util::Random`/`lerp`/`clamp` | `Xoroshiro64pp` del engine, interpolación entera y `util::clamp` existente | Sin heap ni libcalls en el camino de juego |

La cabecera `game_api.hpp` no contiene ninguno de los tokens prohibidos de §3.3 (tampoco en comentarios); las cabeceras D nuevas evitan filtrar tipos internos en las firmas del juego. Cualquier hueco de implementación (p. ej. registro automático del manifiesto o materialización del `World` por el planner) se anota en `out/coordination/api_v1/GAPS.md` y se resuelve en S/P sin cambiar las firmas D.

## 13. Verificación y ejemplos compilables

Los ejemplos de contrato viven en `tests/contract/api_v1/` y **solo** incluyen `<eng/api/game_api.hpp>` (más `<cstdio>` para su salida):

- `lifecycle.cpp`: ciclo completo título→juego→game over con texto, puntuación, vidas, `enter`/`exit`, `set_scene` y música/SFX por nombre.
- `drawing.cpp`: todos los verbos de `Screen` más `Sprite`, `Anim`, `Actor` y `SpriteLayer`.
- `input_audio_assets_util.cpp`: entrada (`Input`), audio por nombre, assets tipados por nombre y utilidades (`Random`, `lerp`, `clamp`).
- `world_scene.cpp`: `Tilemap`, `World`, `Camera`, `Collision` y `Box`.
- `projectiles.cpp` (v1.1): `eng::Projectiles` (spawn, step, release, capacidad y rechazo al llenarse).

Compilación y ejecución de host (valida tipos y ciclo de vida contra el engine actual):

```text
node tests/contract/api_v1/run.mjs
[api_v1] PASS: drawing.cpp -> OK: contrato v0.1 dibujo (todos los verbos de Screen + sprites/anim).
[api_v1] PASS: input_audio_assets_util.cpp -> OK: contrato v1.0 input/audio/assets/util/save/collision validados.
[api_v1] PASS: lifecycle.cpp -> OK: contrato v0.1 ciclo de vida (titulo -> juego -> game over).
[api_v1] PASS: world_scene.cpp -> OK: contrato v0.1 mundo/camara/colision validados.
[api_v1] PASS: projectiles.cpp -> OK: contrato v1.1 proyectiles validados.
[api_v1] OK: 5 ejemplo(s) de contrato compilan y ejecutan (host).
```

El comando del script es `g++ -std=gnu++23 -Iengine/include -Wall -Wextra -Werror=narrowing -fno-rtti -O0 <ejemplo>.cpp -o <bin>` con el `g++` de host del entorno (`CXX` permite otro compilador). El gate de contrato se ejecuta con `node tools/check/api-contract.mjs` y falla si un juego incluye cabeceras prohibidas, usa símbolos prohibidos de §3.3, emplea `__asm__`/`INCBIN`, o si `game_api.hpp` menciona un símbolo prohibido o aparece una cabecera pública nueva fuera de `engine/include/eng/api/`; su modo `--self-test` demuestra que los detectores cazan violaciones y `--json` sirve a H2 para `tests/host/contract`. Salida del check: 0 limpio, 1 con violaciones, 2 error de uso. Presupuesto de tamaño del ejecutable `A500_release` para el juego de referencia: `<= 550 000` bytes (gate de `analyze-size.sh`, ratificado en `DECISIONS.md`).

## 14. Congelación y cambios

v1.0 queda **congelada**: los juegos de referencia y los hilos H1–H7 no editan este contrato ni `game_api.hpp` sin pasar por `out/coordination/api_v1/GAPS.md`. Un hueco debe justificarse con código del juego de referencia (o de un consumidor real) e incluir firma, semántica, error y ejemplo compilable; el owner H0 responde `ACCEPTED`/`REJECTED`/`DEFERRED` en `DECISIONS.md` y, si se acepta, actualiza esta especificación, `game_api.hpp` y los ejemplos/tests en la misma pasada. Los cambios incompatibles solo pueden entrar en una v2.0 con decisión explícita.


**v1.1 (aditiva):** agrega `eng::Projectiles` y `Screen::bitmap` con `source_y`/subrectangulo; v1.0 sigue siendo el nucleo congelado y los cambios son solo adiciones compatibles.

**v1.2 (aditiva):** agrega `StageTilemap` y `StageApp::set_tilemap` para el mundo DPF D de escenario (corte 320x208, DPF 3+3) y el acceso interno `Tilemap::view()`; compatible con v1.0/v1.1.
