#pragma once

/// \file sfx_spec.hpp
/// **Política de un SFX de juego** (`eng::audio::SfxSpec`): el vocabulario puro (sin hardware
/// ni dependencias Amiga) con el que un juego declara cómo se dispara un sonido por nombre en
/// la fachada (`App::define_sfx`). El backend la traduce a `SfxDef` dentro del `SampleBank`
/// de su `GameAudio`; `App::play_sfx(name)` aplica cooldown, límite de instancias y ducking.
///
/// Separado de `sfx_bank.hpp`/`game_audio.hpp` para que `eng/api/game.hpp` (host-compilable)
/// pueda mencionar el tipo sin arrastrar el mixer ni el reproductor de música de Amiga.

#include <eng/core/types/types.hpp>

namespace eng::audio {

/// Política de disparo de un SFX de juego.
struct SfxSpec {
	/// Prioridad frente a otras voces del mixer (mayor gana una voz ocupada). Rango 0..255;
	/// `SfxDef::priority` es `u8`.
	eng::u8 priority = 1u;
	/// Instancias simultáneas máximas del mismo sonido (0 = sin límite). `GameAudio` rechaza
	/// el disparo cuando el contador de voces activas del sonido ya la alcanza.
	eng::u8 max_instances = 2u;
	/// Frames mínimos entre disparos del mismo sonido (0 = sin cooldown). Se compara contra el
	/// `frame` del `App` en el momento de `play_sfx`.
	eng::u16 cooldown_frames = 0u;
	/// `true` = baja el volumen de la música mientras haya una instancia de este sonido sonando
	/// (ducking gestionado por `GameAudio::update`).
	bool duck_music = false;
};

} // namespace eng::audio
