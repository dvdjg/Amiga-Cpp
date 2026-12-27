# Tutorial 03 — Primer juego con el contrato D

Este tutorial pasa del `App` imperativo de los tutoriales 01 y 02 al **contrato D**: un juego 2D se escribe con `#include <eng/api/game_api.hpp>`, un `GameDisplay`, escenas y `eng::run_game`. Es el camino de `700_arkanoid` y el punto de partida recomendado para cualquier juego nuevo.

## 1. De `App` a `run_game`

| Tutorial 01/02 | Contrato D | Por qué |
|---|---|---|
| `main` instancia `AmigaBackend` y `App`. | `main` declara `GameDisplay` y llama a `eng::run_game(game, display)`. | El juego no nombra el backend ni la plataforma. |
| `app.set_display` + `app.start` + `app.run`. | El host del contrato hace el arranque por ti. | Menos `main`, menos errores de orden. |
| `struct Juego { init/update/render }` con `eng::App&`. | `init/update/render(auto& app)` o escenas `eng::Scene`. | El mismo código sirve para host/contrato y Amiga. |
| Dibujo con `app.screen()` + `app.present()`. | Igual, pero `Scene` es la unidad de estado. | Título, juego y game over se apilan sin banderas globales. |

## 2. Código completo

El fragmento siguiente es un juego mínimo con una escena, un sprite, entrada, SFX y música por nombre. Necesita un manifiesto con los assets `ball` (sprite), `bounce` (sample) y `theme` (música); la demo real que valida este patrón es [700_arkanoid](../../../../games/700_arkanoid/src/main.cpp), con sus assets generados en [gen-assets.mjs](../../../../games/700_arkanoid/assets/gen-assets.mjs).

```cpp
#include <eng/api/game_api.hpp>

struct Juego : eng::Scene {
    eng::Sprite ball {};
    eng::s16 x = 152;
    eng::s16 y = 120;
    eng::s16 vx = 1;
    eng::s16 vy = 1;

    void enter(auto& app) {
        ball = app.assets().sprite("ball");
        (void)app.play_music("theme");
    }

    void update(auto& app) {
        const auto& in = app.input();
        if (in.pad0.left) {
            --x;
        }
        if (in.pad0.right) {
            ++x;
        }
        if (in.pad0.fire || in.mouse.left_button) {
            (void)app.play_sfx("bounce");
        }
        if (x < 16 || x > 304) {
            vx = static_cast<eng::s16>(-vx);
            x = x < 16 ? static_cast<eng::s16>(16) : static_cast<eng::s16>(304);
        }
        if (y < 24 || y > 224) {
            vy = static_cast<eng::s16>(-vy);
            y = y < 24 ? static_cast<eng::s16>(24) : static_cast<eng::s16>(224);
        }
        x = static_cast<eng::s16>(x + vx);
        y = static_cast<eng::s16>(y + vy);
    }

    void render(auto& app) {
        auto s = app.screen();
        (void)s.clear(0u);
        if (ball.valid()) {
            (void)s.sprite(ball, x, y, 0u);
        }
        app.present();
    }
};

struct MiJuego {
    Juego juego {};

    void init(auto& app) {
        (void)app.define_sfx("bounce");
        (void)app.push_scene(juego);
    }
};

int main() {
    eng::GameDisplay display {};
    display.width = 320u;
    display.height = 256u;
    display.color_depth = 5u;
    display.name = "MI JUEGO";
    display.number = 900u;
    display.version_major = 1u;
    display.version_minor = 0u;
    MiJuego game {};
    return eng::run_game(game, display);
}
```

## 3. Qué hace cada pieza

| Línea o bloque | Intención | Referencia |
|---|---|---|
| `#include <eng/api/game_api.hpp>` | Único include del juego: reúne tipos D y el arranque. | [game_api.hpp](../../../../engine/include/eng/api/game_api.hpp) |
| `struct Juego : eng::Scene` | Escena con `enter`/`update`/`render`; `enter` prepara handles y música. | [game_api_types.hpp](../../../../engine/include/eng/api/game_api_types.hpp) `:50` |
| `app.assets().sprite("ball")` | Handle tipado por nombre; si el asset no existe queda inválido y no se dibuja. | `game_api_types.hpp:532` |
| `app.input()` | Estado lógico del frame: pads, ratón y teclado. | `game_api_types.hpp:302` |
| `app.play_sfx("bounce")` | Dispara un sample registrado con `define_sfx` en `init`. | `game.hpp:528` |
| `app.play_music("theme")` | Arranca la música del manifiesto; es idempotente con el mismo módulo. | `game.hpp:471` |
| `auto s = app.screen()` | Contexto de dibujo planar del frame. | `game.hpp:1296` |
| `s.clear`, `s.sprite`, `app.present()` | Limpia, dibuja el sprite y publica el frame. | `screen.hpp:77`, `:240`, `game.hpp:1329` |
| `app.push_scene(juego)` | Empuja la escena inicial; la escena debe sobrevivir al `run_game`. | `game.hpp:294` |
| `eng::run_game(game, display)` | Arranque completo del contrato D. | `game_api_runtime.hpp:386` |

`update` mueve el estado y **no dibuja**; `render` dibuja y **publica**. El `App` llama a ambas una vez por VBlank y el host registra el overlay de depuración con el nombre/número/versión declarados en `GameDisplay`.

## 4. Assets, entrada y audio en la práctica

- **Assets:** declara los nombres en el manifiesto generado; el juego los pide una vez en `enter`/`init` (`sprite`, `tileset`, `music`, `sample`, `palette`, `bitmap`). Los nombres inexistentes devuelven handles vacíos o paleta negra sin fallar. Ver [GameAssets](../../../../engine/include/eng/api/game_api_types.hpp) (`:518`).
- **Escenas:** para título → juego → game over, define tres `eng::Scene` y enlázalas con punteros a miembros (sin heap); `set_scene` cambia y `pop_scene` vuelve. `700_arkanoid` lo hace en [main.cpp](../../../../games/700_arkanoid/src/main.cpp) y [play_scene.inc](../../../../games/700_arkanoid/src/play_scene.inc).
- **Entrada:** lee `app.input()` una vez en `update`; usa estado mantenido (`in.pad0.left`, `in.key_held(0x20)`) para movimiento y flancos (`in.pad0_pressed().fire`, `in.any_pressed()`, `in.mouse_left_pressed()`, `in.key_pressed(eng::Key::Return)`) para disparar, pausar o confirmar menús. Para listas o campos mantenidos usa `eng::KeyRepeat` (`update(in)` devuelve la pulsación inicial y las repeticiones). No sondees registros ni instales IRQ. Los campos y scancodes están en [la referencia de intenciones](../02_niveles/01_api_completo_de_intenciones.md).
- **Guardado:** `app.save()` devuelve un `eng::SaveStore` con slots de hasta 512 bytes (`write`/`read`/`erase`); el backend decide la persistencia (host en memoria, Amiga en `dh1:save_<nombre>.sav`). Los errores son `SaveStatus` (`Missing`/`Corrupt`/`TooLarge`/`Invalid`/`IoError`) y no lanzan. En Amiga lee los slots no cacheados en `prestart` con DOS vivo.
- **Audio:** registra los SFX en `init` con `define_sfx` y reprodúcelos por nombre; `run_game` ya inicializa el perfil `AudioMode::Game`. No llames a `SfxMixer` ni a `P61Player`.
- **Efectos:** los fondos con degradado se declaran en `display.gradients` (`GameDisplay::gradients`, `display.hpp:56`) y los efectos por frame con `app.set_frame_effects` (`game.hpp:1216`), como en el título de `700_arkanoid`.

## 5. Compilar, ejecutar y validar

```bash
# Windows nativo + Git Bash; ver docs/build/BUILD_AND_RUN.md
bash ./tools/build/build-demo.sh games/900_mi_juego --debug --clean
bash ./tools/run/run-demo.sh games/900_mi_juego
bash ./tools/run/run-demo.sh games/900_mi_juego --release
```

El juego se coloca en `games/<NNN>_<nombre>/` con `src/` y su manifiesto de assets; el flujo de build/run/análisis es el mismo que para demos. Antes de dar por bueno el juego, valida con captura secuencial y visión local según [PROCEDIMIENTO_DEMOS_Y_JUEGOS.md](../../../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md), y registra el resultado en su `VALIDATION.md`.

## 6. Siguiente

- [Tutorial 04 — Escenario de scroll y parallax](04_escenario_scroll_parallax.md): `run_stage_game`, `BackgroundLayer` y `StageSurface`.
- [Tutorial 05 — Audio, assets, HUD y efectos](05_audio_assets_hud_efectos.md): catálogo práctico de servicios del contrato D.
- [API completo de intenciones](../02_niveles/01_api_completo_de_intenciones.md): referencia de toda la fachada.
- [Cuándo bajar de capa](../02_niveles/05_cuando_bajar.md): qué hacer cuando el contrato D no llega.

Volver a [Tutoriales](README.md) · [índice del manual](../README.md).
