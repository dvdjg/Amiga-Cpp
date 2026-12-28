// Ejemplo de contrato v0.1: todos los verbos de dibujo de `eng::Screen` (fill_box, clear_box,
// frame, line, circle, pixel, text, text_words, sprite, bobs, present) y los tipos de
// sprites/animación (`Sprite`, `Anim`, `Actor`, `SpriteLayer`). Usa solo <eng/api/game_api.hpp>.
//
// Compilar/ejecutar: node tests/contract/api_v1/run.mjs

#include <cstdio>

#include <eng/api/game_api.hpp>

namespace {

/// Escena de dibujo: ejercita cada verbo de `Screen` en un frame de `render`.
struct DrawScene : eng::Scene {
	static constexpr eng::u8 kFrames[] = {0u, 1u};
	static constexpr eng::u8 kDurations[] = {4u, 4u};
	eng::Anim anim {eng::Span<const eng::u8> {kFrames, 2u},
			eng::Span<const eng::u8> {kDurations, 2u}};
	eng::SpriteLayer layer {};
	eng::Sprite sprite {};

	void enter(auto& app) {
		sprite = app.assets().sprite("paddle");
		eng::Actor actor {};
		actor.sprite = sprite;
		actor.x = 144;
		actor.y = 224;
		actor.frame = 0u;
		actor.visible = true;
		(void)layer.add(actor);
		(void)layer.move(0u, 148, 224);
		(void)layer.set_frame(0u, 1u);
		(void)layer.set_visible(0u, true);
	}

	void update(auto&) { anim.update(); }

	void render(auto& app) {
		auto s = app.screen();
		(void)s.clear_box(eng::Box {0, 0, 320u, 256u});
		(void)s.fill_box(eng::Box {16, 16, 32u, 16u}, 1u);
		(void)s.frame(eng::Box {16, 40, 32u, 16u}, 2u);
		(void)s.line(0, 64, 64, 64, 3u);
		(void)s.circle(48, 96, 16, 4u);
		(void)s.pixel(4, 4, 5u);
		const eng::s16 px[] = {120, 150, 135};
		const eng::s16 py[] = {80, 84, 110};
		(void)s.fill_polygon(eng::Span<const eng::s16> {px, 3u},
				     eng::Span<const eng::s16> {py, 3u}, 1u);
		(void)s.polygon(eng::Span<const eng::s16> {px, 3u},
				eng::Span<const eng::s16> {py, 3u}, 2u);
		(void)s.text(8, 8, "SCORE 000000", 2u);
		(void)s.text_words(0u, 48u, "HUD 01", 2u);
		(void)s.sprite(sprite, 100, 120, anim.frame());
		(void)s.bobs(layer, 0u);
		s.present();
		app.present();
	}
};
constexpr eng::u8 DrawScene::kFrames[];
constexpr eng::u8 DrawScene::kDurations[];

/// Juego mínimo que empuja la escena de dibujo.
struct DrawGame {
	DrawScene scene {};

	void init(auto& app) { (void)app.push_scene(scene); }
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = 320u;
	display.height = 256u;
	display.color_depth = 4u;
	display.palette.color[1] = 0x00fu;
	display.palette.color[2] = 0xfffu;
	display.palette.color[3] = 0x0f0u;
	display.palette.color[4] = 0xf00u;
	display.palette.color[5] = 0xfffu;

	DrawGame game {};
	const int rc = eng::run_game(game, display);
	if (rc != 0) {
		std::printf("FAIL: run_game devolvio %d\n", rc);
		return 1;
	}
	if (game.scene.layer.count() != 1u || game.scene.anim.frame() > 1u) {
		std::printf("FAIL: estado de sprites/animacion inesperado\n");
		return 1;
	}
	std::printf("OK: contrato v1.0 dibujo (todos los verbos de Screen, polígonos, sprites/anim).\n");
	return 0;
}
