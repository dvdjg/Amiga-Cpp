// 702 SCROLL STAGE - fondo con scroll hardware por contrato D de escenario.
//
// Unico include del engine: <eng/api/game_api.hpp>. Usa `eng::run_stage_game`,
// `eng::BackgroundLayer` y el bitmap `bg` (640x256x3): el host de escenario monta
// `BitmapStage`/`FlatScrollLayer` y mueve la camara por hardware (punteros/Copper),
// sin copias de pantalla completa por frame. No usa Screen planar ni tipos internos.

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::s16 kViewW = 320;
constexpr eng::s16 kViewH = 256;
constexpr eng::s32 kMaxScroll = 320; // 640 - 320

struct ScrollStageGame {
	eng::BackgroundLayer bg {};
	eng::s32 scroll_x = 0;
	eng::s16 dir = 1;
	eng::s16 speed = 1;

	void init(auto& app) {
		bg.bitmap = app.assets().bitmap("bg");
		bg.view_w = static_cast<eng::u16>(kViewW);
		bg.view_h = static_cast<eng::u16>(kViewH);
		bg.y = 0;
		bg.depth = 0u;
		bg.parallax_shift = 0u;
		bg.scroll_x = 0;
		if (bg.valid()) {
			(void)app.add_background_layer(bg);
		}
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		if (in.key_held(eng::Key::Up) || in.pad0.up || in.pad1.up) speed = 2;
		else if (in.key_held(eng::Key::Down) || in.pad0.down || in.pad1.down) speed = 1;
		if (in.key_held(eng::Key::Left) || in.pad0.left || in.pad1.left) dir = -1;
		else if (in.key_held(eng::Key::Right) || in.pad0.right || in.pad1.right) dir = 1;

		scroll_x += static_cast<eng::s32>(dir) * static_cast<eng::s32>(speed);
		if (scroll_x >= kMaxScroll) {
			scroll_x = kMaxScroll;
			dir = -1;
		} else if (scroll_x <= 0) {
			scroll_x = 0;
			dir = 1;
		}
		bg.scroll_x = scroll_x;
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = static_cast<eng::u16>(kViewW);
	display.height = static_cast<eng::u16>(kViewH);
	display.color_depth = 3u;
	display.palette.color[0] = 0x012u; // azul noche
	display.palette.color[1] = 0x8cfu; // cian claro
	display.palette.color[2] = 0x125u; // indigo
	display.palette.color[3] = 0xf72u; // naranja neon
	display.palette.color[4] = 0x63au; // violeta
	display.palette.color[5] = 0x0aau; // turquesa
	display.palette.color[6] = 0xfc8u; // amarillo suave
	display.palette.color[7] = 0x334u; // gris azulado
	display.name = "SCROLL STAGE";
	display.number = 702u;
	display.version_major = 1u;
	display.version_minor = 1u;
	ScrollStageGame game {};
	return eng::run_stage_game(game, display);
}
