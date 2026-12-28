// Ejemplo de contrato v0.1: entrada (`eng::Input`), audio por nombre (play_music/stop_music/
// define_sfx/play_sfx), assets tipados por nombre (tileset/sprite/music/sample/palette/bitmap) y
// utilidades mínimas (Random, lerp, clamp). Usa solo <eng/api/game_api.hpp>.
//
// Compilar/ejecutar: node tests/contract/api_v1/run.mjs

#include <cstdio>

#include <eng/api/game_api.hpp>

namespace {

/// Estado del ejemplo para comprobar la semántica en main tras el arranque de host.
struct ServiceState {
	bool music_started = false;
	bool music_stopped = false;
	bool sfx_defined = false;
	bool sfx_played = false;
	bool assets_checked = false;
	bool input_read = false;
	bool util_ok = false;
	bool save_ok = false;
	bool repeat_ok = false;
	bool collision_ok = false;
};

/// Escena de servicios: audio por escena y lectura de entrada/assets/utilidades.
struct ServiceScene : eng::Scene {
	ServiceState* state = nullptr;

	void enter(auto& app) {
		(void)app.define_sfx("bounce");
		state->sfx_defined = true;
		state->music_started = app.play_music("theme");
		auto& assets = app.assets();
		const eng::Tilemap map = assets.tileset("level1");
		const eng::Sprite spr = assets.sprite("paddle");
		const eng::Music mus = assets.music("theme");
		const eng::Sample smp = assets.sample("bounce");
		const eng::Palette pal = assets.palette("pal");
		const eng::Bitmap bmp = assets.bitmap("title_logo");
		(void)map.cols();
		(void)map.rows();
		(void)map.tile_at(0u, 0u);
		(void)spr.valid();
		(void)bmp.valid();
		(void)pal.get(eng::color_index(1u));
		state->assets_checked = mus.valid() && smp.valid();
		state->sfx_played = app.play_sfx("bounce") >= 0;
		// Guardado D v1.0: round-trip en el almacén simulado de host.
		const eng::u8 score[4] = {0x2au, 0x00u, 0x00u, 0x00u};
		eng::u8 back[4] {};
		auto& save = app.save();
		const bool wrote = save.write("score", eng::Span<const eng::u8> {score, 4u}).ok();
		const auto got = save.read("score", eng::Span<eng::u8> {back, 4u});
		state->save_ok = wrote && got.ok() && got.bytes == 4u && back[0] == 0x2au;
	}

	void update(auto& app) {
		auto& in = app.input();
		const bool move_left = in.pad0.left || in.pad1.left;
		const bool move_right = in.pad0.right || in.pad1.right;
		const bool fire = in.pad0.fire || in.pad1.fire2;
		const eng::s16 dx = in.mouse.dx;
		const eng::s16 dy = in.mouse.dy;
		const eng::u8 buttons = in.buttons();
		const bool return_key = in.key(0x45u);
		(void)move_left;
		(void)move_right;
		(void)fire;
		(void)dx;
		(void)dy;
		(void)buttons;
		(void)return_key;
		(void)in.key_held(0x4cu);
		state->input_read = true;

		// KeyRepeat v1.0: pulsación inicial con la tecla mantenida.
		eng::Input local {};
		local.keys.held = static_cast<eng::u8>(eng::Key::Down);
		eng::KeyRepeat repeat {};
		state->repeat_ok = repeat.update(local) && local.key_held(static_cast<eng::u8>(eng::Key::Down));

		// Collision::resolve v1.0: separación mínima en X.
		const auto hit = eng::Collision::resolve(eng::Box {0, 0, 10u, 10u},
							 eng::Box {5, 0, 10u, 10u});
		state->collision_ok = hit.hit() && hit.axis == eng::Collision::Axis::X &&
				      hit.dx == -5 && hit.dy == 0;

		eng::util::Random rng {12345u};
		const eng::u32 r = rng.next();
		const eng::u32 m = rng.next_mod(17u);
		const eng::s32 g = rng.range(0, 100);
		(void)r;
		(void)m;
		(void)g;
		const eng::s16 clamped = eng::util::clamp<eng::s16>(static_cast<eng::s16>(dx), 0, 32);
		const eng::s16 mid = eng::util::lerp<eng::s16>(0, 100, 128u);
		state->util_ok = (clamped >= 0 && clamped <= 32) && mid == 50;
		if (app.frame() == 6u) {
			(void)app.pop_scene();
		}
	}

	void exit(auto& app) {
		app.stop_music();
		state->music_stopped = true;
	}

	void render(auto& app) {
		auto s = app.screen();
		(void)s.text(8, 8, "SERVICIOS", 1u);
		app.present();
	}
};

/// Juego mínimo con una escena de servicios; al final de los frames la saca para probar exit.
struct ServiceGame {
	ServiceState state {};
	ServiceScene scene {};

	void init(auto& app) {
		scene.state = &state;
		(void)app.push_scene(scene);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.color_depth = 4u;
	display.palette.color[1] = 0xfffu;

	ServiceGame game {};
	const int rc = eng::run_game(game, display);
	if (rc != 0) {
		std::printf("FAIL: run_game devolvio %d\n", rc);
		return 1;
	}
	const ServiceState& st = game.state;
	if (!st.music_started || !st.sfx_defined || !st.sfx_played || !st.assets_checked ||
	    !st.input_read || !st.util_ok || !st.music_stopped || !st.save_ok ||
	    !st.repeat_ok || !st.collision_ok) {
		std::printf("FAIL: servicios incompletos (%d %d %d %d %d %d %d %d %d %d)\n",
			    st.music_started ? 1 : 0, st.sfx_defined ? 1 : 0,
			    st.sfx_played ? 1 : 0, st.assets_checked ? 1 : 0,
			    st.input_read ? 1 : 0, st.util_ok ? 1 : 0,
			    st.music_stopped ? 1 : 0, st.save_ok ? 1 : 0,
			    st.repeat_ok ? 1 : 0, st.collision_ok ? 1 : 0);
		return 1;
	}
	std::printf("OK: contrato v1.0 input/audio/assets/util/save/collision validados.\n");
	return 0;
}
