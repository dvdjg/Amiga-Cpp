// ============================================================================
// Test HOST-551: cabeceras de audio Amiga compilables en host (ENG_AMIGA off)
// ============================================================================
//
// Comprueba que `eng/api/audio.hpp` y sus cabeceras internas compilan en un TU
// host de 64 bits: el ASM m68k (mixer, P61, Protracker, OctaMED) queda dentro
// de `#if defined(ENG_AMIGA)` y en host las clases exponen un fallback sin
// hardware (SfxMixer no listo, reproductores devuelven false).
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/audio/551_audio_headers_host

#include <cstdio>

#include <eng/api/audio.hpp>
#include <eng/audio/asm_codec.hpp>
#include <eng/audio/audio_system.hpp>
#include <eng/audio/game_audio.hpp>
#include <eng/audio/music_player.hpp>
#include <eng/audio/sfx_mixer.hpp>

int main() {
	int fail = 0;
	const auto check = [&](bool ok, const char* msg) {
		if (!ok) {
			std::printf("FALLO: %s\n", msg);
			++fail;
		}
	};

	// Mezclador Amiga: en host no hay Paula/mixer ASM, pero la API compila y
	// rechaza el arranque sin tocar memoria ni símbolos externos.
	eng::audio::SfxMixer mixer;
	check(!mixer.ready(), "SfxMixer no debe estar listo en host");
	check(mixer.total_channels() == 0u, "SfxMixer total_channels en host");
	check(mixer.sample_min_size() == 4u, "SfxMixer sample_min_size en host");
	check(mixer.counter() == 0u, "SfxMixer counter en host");
	const eng::u8 sample_bytes[4] = {0u, 1u, 2u, 3u};
	const eng::audio::SfxSample sample {eng::Span<const eng::u8> {sample_bytes, 4u}};
	check(mixer.play(sample, 0, eng::audio::LoopMode::Once) == -1, "SfxMixer::play en host");
	check(mixer.play_on(eng::audio::MixCh0, sample, 0, eng::audio::LoopMode::Once) == -1, "SfxMixer::play_on en host");
	check(!mixer.is_playing(0), "SfxMixer::is_playing en host");
	check(!mixer.channel_active(0u), "SfxMixer::channel_active en host");
	mixer.set_master_volume(32u);
	mixer.stop(0);
	mixer.reset_counter();
	mixer.shutdown();

	// Reproductores ASM: `play` siempre false en host, incluso con módulo no vacío.
	const eng::u8 module_bytes[4] = {'P', '6', '1', 'A'};
	const eng::audio::MusicModule module {eng::Span<const eng::u8> {module_bytes, 4u}};
	eng::audio::P61Player p61;
	check(!p61.play(module), "P61Player::play en host");
	check(!p61.is_playing(), "P61Player no debe quedar reproduciendo en host");
	check(p61.position() == 0u, "P61Player::position en host");
	check(!p61.ended(), "P61Player::ended en host");
	p61.set_master_volume(32u);
	p61.set_position(1u);
	p61.update();
	p61.stop();

	eng::audio::PtPlayer pt;
	check(!pt.play(module), "PtPlayer::play en host");
	check(!pt.is_playing(), "PtPlayer no debe quedar reproduciendo en host");
	check(pt.position() == 0u, "PtPlayer::position en host");
	check(pt.period() == 0u, "PtPlayer::period en host");
	check(pt.channel_period(0u) == 0u, "PtPlayer::channel_period en host");
	pt.set_master_volume(32u);
	pt.set_channel_mask(0x0eu);
	pt.stop();

	eng::audio::OctaMedPlayer med;
	check(!med.play(module), "OctaMedPlayer::play en host");
	check(!med.playing(), "OctaMedPlayer no debe quedar reproduciendo en host");
	med.stop();
	med.update();

	// Sistema y capa de juego: se instancian y destruyen sin mixer ni IRQ.
	eng::audio::AudioSystem system;
	check(system.mode() == eng::audio::AudioMode::Game, "AudioSystem::mode por defecto");
	eng::audio::GameAudio game_audio;
	check(!game_audio.attached(), "GameAudio sin enlazar por defecto");
	game_audio.attach(system);
	check(game_audio.attached(), "GameAudio::attach");

	check(eng::audio::detect_music_format(module.data) == eng::audio::MusicFormat::P61,
	      "detect_music_format P61");

	if (fail == 0) {
		std::printf("OK: cabeceras de audio compilan en host y degradan sin hardware\n");
	}
	return fail == 0 ? 0 : 1;
}
