#pragma once

/// \file frame_timer.hpp
/// **Temporizador de frames de juego** (`eng::util::FrameTimer`): cuenta atrás
/// entera reutilizable para ventanas de gracia (coyote time), enfriamientos,
/// invulnerabilidad, estados o transiciones. No conoce géneros ni actores.
///
/// ```cpp
/// eng::util::FrameTimer coyote;
/// if (grounded) coyote.start(4u); else coyote.tick();
/// if (coyote.active() && jump_pressed) coyote.clear();
/// ```

#include <eng/core/types/types.hpp>

namespace eng::util {

/// Cuenta atrás en frames de juego (0 = inactivo).
struct FrameTimer {
	eng::u16 remaining = 0u; ///< frames restantes; 0 = inactivo.

	/// Arranca el temporizador con `frames` ticks (0 = inactivo).
	/// \param frames duración en frames de juego.
	void start(eng::u16 frames) noexcept { remaining = frames; }

	/// Avanza un frame de juego.
	void tick() noexcept {
		if (remaining > 0u) --remaining;
	}

	/// ¿Queda tiempo activo?
	[[nodiscard]] bool active() const noexcept { return remaining > 0u; }

	/// Consume el tiempo activo (lo pone a 0).
	/// \return `true` si estaba activo.
	bool consume() noexcept {
		if (!active()) return false;
		remaining = 0u;
		return true;
	}

	/// Detiene el temporizador.
	void clear() noexcept { remaining = 0u; }
};

} // namespace eng::util
