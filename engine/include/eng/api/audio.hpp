#pragma once

/// \file audio.hpp
/// **Fachada de audio**: assets de audio/música, banco de SFX por nombre y planificador de
/// sonido por intención. El backend de audio se obtiene de `App` (`app.audio()`); esta cabecera
/// no incluye el backend Amiga.
///
/// Es **Amiga-only** en la práctica: `api/assets.hpp` incluye el reproductor de módulos con asm
/// de Amiga y por eso no se incluye desde el paraguas `api.hpp` (que es host-compilable).
///
/// No define tipos nuevos: reexporta las fuentes canónicas.

#include <eng/api/assets.hpp>
#include <eng/audio/game_audio.hpp>
#include <eng/audio/sound_planner.hpp>
