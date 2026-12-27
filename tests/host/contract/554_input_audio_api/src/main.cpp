// ============================================================================
// Test HOST-554: flancos de entrada, teclas comunes y opciones D de audio
// ============================================================================
//
// Cubre la ampliación del contrato D:
//   - Input::begin_frame + pad/mouse/key pressed/released/any_pressed;
//   - eng::Key (scancodes comunes AHRM);
//   - eng::SfxOptions en App::define_sfx, App::music_playing y volúmenes 0..64.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/contract/554_input_audio_api

#include <eng/api/game_api.hpp>

#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		++failures;
		std::printf("FAIL: %s\n", what);
	}
}

// Códigos comunes de la tabla AHRM "RAW Keycodes 40-5F hex".
static_assert(static_cast<eng::u8>(eng::Key::Space) == 0x40u, "Space = 0x40");
static_assert(static_cast<eng::u8>(eng::Key::Return) == 0x44u, "Return = 0x44");
static_assert(static_cast<eng::u8>(eng::Key::Escape) == 0x45u, "Escape = 0x45");
static_assert(static_cast<eng::u8>(eng::Key::Up) == 0x4cu, "Up = 0x4c");
static_assert(static_cast<eng::u8>(eng::Key::Left) == 0x4fu, "Left = 0x4f");
static_assert(static_cast<eng::u8>(eng::Key::F1) == 0x50u, "F1 = 0x50");
static_assert(static_cast<eng::u8>(eng::Key::F10) == 0x59u, "F10 = 0x59");
static_assert(static_cast<eng::u8>(eng::Key::Digit1) == 0x01u, "Digit1 = 0x01");
static_assert(static_cast<eng::u8>(eng::Key::Digit0) == 0x0au, "Digit0 = 0x0a");
static_assert(static_cast<eng::u8>(eng::Key::Q) == 0x10u, "Q = 0x10");
static_assert(static_cast<eng::u8>(eng::Key::A) == 0x20u, "A = 0x20");
static_assert(static_cast<eng::u8>(eng::Key::Z) == 0x31u, "Z = 0x31");
static_assert(static_cast<eng::u8>(eng::Key::M) == 0x37u, "M = 0x37");

void test_key_repeat() {
	eng::Input in {};
	eng::KeyRepeat rep {};
	rep.delay_frames = 3u;
	rep.period_frames = 2u;
	in.keys.pending = static_cast<eng::u8>(eng::Key::Down);
	in.keys.held = static_cast<eng::u8>(eng::Key::Down);
	check(in.key_held(eng::Key::Down), "key_held(Down)");
	check(rep.update(in), "repetición: pulsación inicial");
	in.keys.pending = 0u;
	check(!rep.update(in), "repetición: espera 1");
	check(!rep.update(in), "repetición: espera 2");
	check(rep.update(in), "repetición: primer tick tras delay");
	check(!rep.update(in), "repetición: periodo 1");
	check(rep.update(in), "repetición: segundo tick");
	in.keys.held = 0u;
	check(!rep.update(in), "repetición: al soltar no hay evento");
	check(!in.key_held(eng::Key::Down), "key_held false al soltar");
}

void test_input_edges() {
	eng::Input in {};
	// Frame 1: snapshot en reposo y llega fuego + clic + Escape.
	in.begin_frame();
	in.pad0.fire = true;
	in.pad0.left = true;
	in.mouse.left_button = true;
	in.keys.pending = static_cast<eng::u8>(eng::Key::Escape);
	check(in.pad0_pressed().fire, "fuego recién pulsado");
	check(in.pad0_pressed().left, "izquierda recién pulsada");
	check(in.pad0_pressed().any(), "algún flanco del pad 0");
	check(!in.pad0_pressed().fire2, "fire2 no pulsado");
	check(!in.pad0_released().fire, "fuego no liberado");
	check(in.mouse_left_pressed(), "clic izquierdo recién pulsado");
	check(!in.mouse_left_released(), "clic izquierdo no liberado");
	check(in.key(eng::Key::Escape), "key(Key::Escape)");
	check(in.key_pressed(eng::Key::Escape), "Escape recién pulsado");
	check(!in.key_pressed(0x44u), "Return no pulsado");
	check(in.any_pressed(), "any_pressed con entrada nueva");

	// Frame 2: se mantiene todo; no debe repetir flancos de pulsación.
	in.begin_frame();
	in.pad0.fire = true;
	in.pad0.left = true;
	in.mouse.left_button = true;
	in.keys.pending = static_cast<eng::u8>(eng::Key::Escape);
	check(!in.pad0_pressed().fire, "fuego mantenido no repite flanco");
	check(!in.key_pressed(eng::Key::Escape), "Escape mantenido no repite flanco");
	check(!in.mouse_left_pressed(), "clic mantenido no repite flanco");
	check(!in.any_pressed(), "sin entrada nueva no hay any_pressed");

	// Frame 3: se suelta fuego/clic/tecla y se pulsa fire2.
	in.begin_frame();
	in.pad0.fire = false;
	in.pad0.left = true;
	in.pad0.fire2 = true;
	in.mouse.left_button = false;
	in.keys.pending = 0u;
	check(in.pad0_released().fire, "fuego liberado");
	check(in.pad0_pressed().fire2, "fire2 recién pulsado");
	check(in.mouse_left_released(), "clic izquierdo liberado");
	check(in.pad0_released().any(), "algún flanco de liberación");
	check(!in.key_pressed(eng::Key::Escape), "Escape sin pulsar");

	// Pad 1 independiente del pad 0.
	in.begin_frame();
	in.pad1.right = true;
	check(in.pad1_pressed().right, "pad 1 derecha recién pulsada");
	check(!in.pad0_pressed().right, "pad 0 no recibe el flanco del pad 1");
}

struct AudioProbe {
	bool init_ok = false;
	bool playing_after_play = false;
	bool playing_after_stop = true;
	bool sfx_registered = false;
	eng::u8 master = 0u;
	eng::u8 music = 0u;
	eng::u8 sfx = 0u;

	void init(auto& app) {
		sfx_registered = app.define_sfx("boom", eng::SfxOptions {
			.priority = 3u, .max_instances = 1u, .cooldown_frames = 4u, .duck_music = true});
		init_ok = app.play_music("theme");
		playing_after_play = app.music_playing();
		app.set_master_volume(200u); // se satura a 64
		app.set_music_volume(30u);
		app.set_sfx_volume(48u);
		auto& audio = app.game_audio();
		master = audio.master_volume;
		music = audio.music_volume;
		sfx = audio.sfx_volume;
		app.stop_music();
		playing_after_stop = app.music_playing();
	}
};

} // namespace

int main() {
	test_input_edges();
	test_key_repeat();
	AudioProbe probe {};
	eng::GameDisplay display {};
	eng::run_game(probe, display);
	check(probe.init_ok, "play_music en host");
	check(probe.playing_after_play, "music_playing true tras play_music");
	check(probe.sfx_registered, "define_sfx con SfxOptions");
	check(probe.master == 64u, "volumen maestro saturado a 64");
	check(probe.music == 30u, "volumen de música");
	check(probe.sfx == 48u, "volumen de SFX");
	check(!probe.playing_after_stop, "music_playing false tras stop_music");
	if (failures == 0) {
		std::printf("OK: flancos de entrada, Key, SfxOptions, music_playing y volúmenes\n");
	}
	return failures == 0 ? 0 : 1;
}
