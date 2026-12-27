# Tutorial 05 — Audio, assets, HUD y efectos

Este tutorial reúne los servicios del contrato D que un juego usa en cuanto deja de ser un esqueleto: assets tipados por nombre, audio de juego, HUD, efectos de paleta/fondo, presupuesto y entrada. Todo se hace a través de `app` y sin nombrar `AudioSystem`, `SfxMixer`, `PtPlayer`, `HudStrip` ni registros. Los ejemplos reales están en [700_arkanoid/src/main.cpp](../../../../games/700_arkanoid/src/main.cpp) y [700_arkanoid/src/play_scene.inc](../../../../games/700_arkanoid/src/play_scene.inc).

## 1. Assets por nombre

El manifiesto generado del juego registra los recursos y `GameAssets` (`game_api_types.hpp:518`) los resuelve por nombre. El juego pide el handle una vez en `enter`/`init` y lo guarda como miembro de la escena o del juego.

```cpp
struct MiEscena : eng::Scene {
    eng::Sprite paddle {};
    eng::Sprite ball {};
    eng::Sprite digits {};
    eng::Sprite logo {};
    eng::Tilemap mapa {};

    void enter(auto& app) {
        paddle = app.assets().sprite("paddle");
        ball = app.assets().sprite("ball");
        digits = app.assets().sprite("digits");
        logo = app.assets().sprite("logo");
        mapa = app.assets().tileset("mapa");
        if (!paddle.valid()) {
            // El asset no existe en el manifiesto: degradar o reportar.
        }
    }
};
```

| Consulta | Devuelve | Si no existe |
|---|---|---|
| `app.assets().sprite("...")` | `eng::Sprite` | Handle inválido (`valid() == false`). |
| `app.assets().tileset("...")` | `eng::Tilemap` | Tilemap vacío. |
| `app.assets().bitmap("...")` | `eng::Bitmap` | Bitmap inválido. |
| `app.assets().palette("...")` | `eng::Palette` | Paleta negra. |
| `app.assets().music("...")` | `eng::Music` | `valid() == false`. |
| `app.assets().sample("...")` | `eng::Sample` | `valid() == false`, `size() == 0`. |

Los handles son observadores ligeros de memoria que posee el engine: no se liberan ni se copian datos grandes. `700_arkanoid` declara su manifiesto y pide `texts`, `digits`, `logo`, `paddle`, `ball`, `brick` y `theme`; el generador está en [gen-assets.mjs](../../../../games/700_arkanoid/assets/gen-assets.mjs).

## 2. Audio por nombre

El host ya inicializó el audio de juego (`AudioMode::Game`: música Protracker/P61 en AUD1–AUD3 y SFX en AUD0). El juego solo registra políticas y dispara nombres.

```cpp
struct MiJuego {
    void init(auto& app) {
        (void)app.define_sfx("bounce");
        (void)app.define_sfx("brick");
        (void)app.define_sfx("gameover");
    }
};

struct JuegoEscena : eng::Scene {
    // ... update/render del juego ... //
};

struct Titulo : eng::Scene {
    JuegoEscena* m_juego = nullptr;

    void enter(auto& app) {
        (void)app.play_music("theme");
    }

    void update(auto& app) {
        if (app.input().pad0.fire && m_juego != nullptr) {
            (void)app.play_sfx("bounce");
            app.stop_music();
            (void)app.set_scene(*m_juego);
        }
    }
};
```

| Llamada | Cuándo | Comportamiento |
|---|---|---|
| `app.define_sfx("nombre", options)` | `init`, antes de disparar | Registra el sample del manifiesto con una política `eng::SfxOptions` (`priority`, `max_instances`, `cooldown_frames`, `duck_music`); sin opciones usa la política por defecto. Devuelve `false` si no hay asset, muestra vacía o backend sin audio de juego. |
| `app.play_sfx("nombre", prioridad)` | `update` o transiciones | Devuelve el canal asignado (≥ 0) o `-1` si la política lo rechaza. En `700_arkanoid` se dispara al rebotar en pala (`play_scene.inc:248`), al romper ladrillo (`:202`) y al coger power-up (`:416`). |
| `app.play_music("nombre")` | `enter` de escena | Arranca el módulo; si ya suena el mismo no lo reinicia. `700_arkanoid` reproduce `theme` en título (`main.cpp:202`) y juego (`play_scene.inc:82`). |
| `app.stop_music()` | `exit` o cambio de escena | Silencia la música activa sin fallar si no había. |
| `app.music_playing()` | `update`/HUD/ajustes | `true` si hay música activa; permite no relanzar un tema que ya suena. |
| `app.set_master_volume(v)`, `set_music_volume(v)`, `set_sfx_volume(v)` | ajustes/opciones | Volumen 0..64 (saturado a 64); no expone canales ni mezclador. |

No reserves canales, no llames a `SfxMixer` ni a `P61Player` y no mezcles nombres de música con nombres de SFX: el banco los resuelve por tipo. El coste real del audio conduce a las reglas de [AUDIO_MIXER.md](../../../engine/architecture/AUDIO_MIXER.md) y [GAME_AUDIO.md](../../../engine/architecture/GAME_AUDIO.md).

## 3. HUD: sprites pre-renderizados o HUD incremental

El contrato D no impone una clase de HUD. La opción más barata para un HUD que cabe en pocos glifos es **sprites pre-renderizados**: cada número o etiqueta es un frame de un sprite y se pinta con `screen.sprite`. `700_arkanoid` usa `digits` (10 frames, 8 px de avance) y `texts`; su helper `draw_number6` está en [main.cpp](../../../../games/700_arkanoid/src/main.cpp) (junto a `draw_digit`).

```cpp
void draw_number6(eng::Screen& s, const eng::Sprite& digits, eng::s16 x, eng::s16 y,
                  eng::u32 value) {
    eng::u32 v = value > 999999u ? 999999u : value;
    eng::u8 d[6] {};
    for (eng::u8 i = 0u; i < 6u; ++i) {
        d[5u - i] = static_cast<eng::u8>(v % 10u);
        v /= 10u;
    }
    for (eng::u8 i = 0u; i < 6u; ++i) {
        const eng::s16 dx = static_cast<eng::s16>(x + static_cast<eng::s16>(i) * 8);
        (void)s.sprite(digits, dx, y, d[i]);
    }
}
```

Cuando el HUD cambia cada frame y no quieres emitir un blit por dígito, la capa de motores ofrece `eng::hud::HudTextRow` (`engine/include/eng/hud/strip.hpp:191`), que repinta solo las celdas de 16 px cuyo par de glifos cambió; `HudStrip` (`:101`) es la franja asociada. Esa vía es de capa 3 (la usa `227_platform_nav_level`), no del contrato D planar. Regla de coste: no hagas `clear()`+`apply()` completos por cada evento del juego; el HUD caliente va por delta. Ver [HUD_SYSTEM.md](../../../engine/architecture/HUD_SYSTEM.md).

## 4. Fondos y efectos declarativos

| Efecto | API | Ejemplo real |
|---|---|---|
| Degradado de fondo | `display.gradients = Span<const BackgroundGradient>{...}` (`display.hpp:56`); 32 bandas de paleta en `700_arkanoid`. | [main.cpp](../../../../games/700_arkanoid/src/main.cpp) `:48-58` |
| Fase del fondo y barras de paleta | `eng::FrameEffects fx; fx.background_phase = ...; fx.bars[0] = ...; app.set_frame_effects(fx);` | [main.cpp](../../../../games/700_arkanoid/src/main.cpp) `:212-217` (título) |
| Destello de paleta al romper | `app.pulse_palette(first, count, peak_color, frames)` | [play_scene.inc](../../../../games/700_arkanoid/src/play_scene.inc) `:209` |
| Scroll fino planar | `app.set_fine_scroll(pixels)` (`0..15`) | Demos de tile scroll; ver [screen.hpp](../../../../engine/include/eng/api/screen.hpp) y [game.hpp](../../../../engine/include/eng/api/game.hpp) `:1174` |

`FrameEffects` y `BackgroundGradient` se declaran en vocabulario de dominio; el core decide si los materializa con cambios de paleta por línea, bandas o CPU. No escribas registros de color ni Copper en el juego. Detalle de `FrameEffects` en `engine/include/eng/graphics/palette.hpp:189` y de la composición en [DISPLAY_COMPOSITION.md](../../../engine/architecture/DISPLAY_COMPOSITION.md).

## 5. Entrada, presupuesto y depuración

- **Entrada:** `const auto& in = app.input();` una vez por `update`. Usa estado mantenido (`in.pad0`, `in.mouse`, `in.key_held(eng::Key::Escape)`) para movimiento y flancos (`in.pad0_pressed().fire`, `in.mouse_left_pressed()`, `in.key_pressed(eng::Key::Return)`, `in.any_pressed()`) para disparar, pausar o confirmar menús sin repetir acciones al mantener pulsado; `eng::KeyRepeat` añade repetición opcional para menús. `700_arkanoid` combina pads, ratón, `Return` y modo automático en `play_scene.inc`; el HUD de depuración no se lee del juego.
- **Presupuesto:** `app.frame_budget()` (`game.hpp:610`) devuelve `FrameBudgetReport` (`game.hpp:104`) con `within_budget()` y `over_budget_flags()`. Úsalo para degradar calidad o desactivar adornos, no para medir fps dentro del juego; la mediana real se mide fuera con `tools/debug/measure-fps.mjs`.
- **Capacidades:** `app.effect_caps()` (`game.hpp:1241`) expone `EffectCaps` (`palette.hpp:199`). Un juego puede consultar si su frontend tiene scroll hardware o framebuffer antes de activar una variante; `resolve_background_layer` (`game_api_types.hpp:428`) ya aplica la política para capas.
- **Overlay de host:** declarar `display.name`, `number`, `version_major` y `version_minor` es suficiente; el host pinta nombre, número, versión, frame y fps sin consumir bitplanes del juego. No dibujes tú ese overlay.
- **Identidad y estado:** el arranque del contrato D marca `Ready` por ti; el runner usa el canal lateral y el estado de ejecución, no una variable que el juego deba mantener.

## 6. Lista de comprobación antes de publicar

1. El juego incluye solo `eng/api/game_api.hpp` y ningún header de backend o hardware.
2. Los assets se piden por nombre y los handles se guardan una vez; los inexistentes se degradan sin fallar.
3. Los SFX se registran en `init` y se disparan por nombre; la música se cambia en `enter`.
4. El HUD usa sprites o `HudTextRow`, nunca un `clear`+`apply` completo por evento.
5. `update` no dibuja y `render` llama a `present()` una vez.
6. El coste se mide con las herramientas oficiales y se registra en el `VALIDATION.md` de la demo.
7. La imagen y el movimiento se validan con captura secuencial y visión local; una captura estática no basta.

## 7. Siguiente

- [API completo de intenciones](../02_niveles/01_api_completo_de_intenciones.md).
- [Capa 3 — Motores y planificación](../02_niveles/03_capa_motores_y_planificacion.md) para saber qué hay debajo del audio y del HUD.
- [Cuándo bajar de capa](../02_niveles/05_cuando_bajar.md).
- Referencia de [audio](../04_referencia/audio/README.md) y [HUD](../04_referencia/hud/README.md).

Volver a [Tutoriales](README.md) · [índice del manual](../README.md).
