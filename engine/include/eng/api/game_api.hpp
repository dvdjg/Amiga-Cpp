#pragma once

/// \file game_api.hpp
/// **Contrato D de juego 2D v0.1 (congelado)**: el único `#include` de un juego del engine.
/// Reúne el vocabulario de dominio que el juego puede nombrar —ciclo de vida (`eng::App`,
/// `eng::GameDisplay`, `eng::Scene`), dibujo (`eng::Screen`), sprites y animación (`eng::Sprite`,
/// `eng::Anim`, `eng::Actor`, `eng::SpriteLayer`), mundo/tiles/cámara (`eng::Tilemap`,
/// `eng::World`, `eng::Camera`, `eng::Collision`, `eng::Box`), entrada (`eng::Input`), audio por
/// nombre en la aplicación (`play_music`/`stop_music`/`define_sfx`/`play_sfx`), assets tipados
/// por nombre (`app.assets()`) y utilidades mínimas (`eng::util::Random`, `lerp`, `clamp`)—
/// además del arranque mínimo `eng::run_game(game, display)`.
///
/// Las firmas exactas, unidades, orden de dibujo, errores y política de audio viven en
/// `docs/engine/architecture/GAME_API_V1_SPEC.md`. El juego NO incluye cabeceras internas del
/// engine, no nombra tipos de plataforma ni de composición, y no usa ensamblador ni datos
/// incrustados: el manifiesto generado se registra en el bootstrap/engine.
///
/// ```cpp
/// #include <eng/api/game_api.hpp>
///
/// struct Title : eng::Scene {
///     void enter(auto& app) { (void)app.play_music("theme"); }
///     void update(auto& app) { if (app.input().pad0.fire) app.pop_scene(); }
///     void render(auto& app) {
///         auto s = app.screen();
///         (void)s.text(16, 16, "PULSA FUEGO", 1u);
///         app.present();
///     }
/// };
///
/// struct MyGame {
///     Title title {};
///     void init(auto& app) { (void)app.push_scene(title); }
/// };
///
/// int main() {
///     eng::GameDisplay display {};
///     display.color_depth = 4u;
///     MyGame game {};
///     return eng::run_game(game, display);
/// }
/// ```
///
/// La implementación por debajo (niveles de servicios y plataforma) puede cambiar sin tocar el
/// juego; el contrato v0.1 solo crece por RFC del owner en
/// `out/coordination/api_v1/DECISIONS.md` y huecos justificados en `GAPS.md`.

#include <eng/api/game_api_types.hpp>
#include <eng/api/display.hpp>
#include <eng/api/screen.hpp>
#include <eng/api/game.hpp>
#include <eng/api/game_api_runtime.hpp>
#include <eng/api/game_stage_runtime.hpp>
