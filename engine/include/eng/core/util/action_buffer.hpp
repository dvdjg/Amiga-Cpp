#pragma once

/// \file action_buffer.hpp
/// **Buffer de acciones pulsadas** (`eng::util::ActionBuffer`): recuerda durante
/// unos frames una acción discreta (salto, ataque, dash, confirmar...) para que
/// el juego la consuma cuando la condición lo permita. Es una utilidad de
/// entrada/tiempo reutilizable por cualquier género; no conoce botones, actores
/// ni reglas.
///
/// ```cpp
/// eng::util::ActionBuffer<4> actions;
/// if (jump_pressed) actions.press(kJump, 4u);
/// if (grounded && actions.consume(kJump)) { ... }
/// actions.tick(); // una vez por frame de juego
/// ```

#include <eng/core/types/types.hpp>

namespace eng::util {

/// Ranuras de acción con caducidad en frames de juego.
/// \tparam MaxActions capacidad de acciones simultáneas (1..255); los ids de
///         acción del juego deben estar en `0..MaxActions-1`.
template <eng::u8 MaxActions = 16u>
class ActionBuffer {
	static_assert(MaxActions > 0u, "ActionBuffer: MaxActions debe ser > 0");

public:
	/// Capacidad de acciones registrables.
	[[nodiscard]] static constexpr eng::u8 capacity() noexcept { return MaxActions; }

	/// Registra una pulsación de `action` que caduca tras `frames` ticks.
	/// \param action id de acción del juego (`0..MaxActions-1`); fuera de rango se ignora.
	/// \param frames duración en frames de juego (>=1); 0 no registra nada.
	void press(eng::u8 action, eng::u8 frames) noexcept {
		if (action < MaxActions && frames != 0u) m_remaining[action] = frames;
	}

	/// Avanza un frame de juego: decrementa las acciones pendientes.
	void tick() noexcept {
		for (eng::u8 i = 0u; i < MaxActions; ++i) {
			if (m_remaining[i] > 0u) --m_remaining[i];
		}
	}

	/// ¿Sigue viva la acción `action`?
	/// \param action id de acción del juego.
	/// \return `true` si queda algún frame de gracia.
	[[nodiscard]] bool available(eng::u8 action) const noexcept {
		return action < MaxActions && m_remaining[action] != 0u;
	}

	/// Consume la acción `action` si está disponible.
	/// \param action id de acción del juego.
	/// \return `true` si había una pulsación pendiente (y la agota).
	bool consume(eng::u8 action) noexcept {
		if (!available(action)) return false;
		m_remaining[action] = 0u;
		return true;
	}

	/// Descarta todas las acciones pendientes.
	void clear() noexcept {
		for (eng::u8 i = 0u; i < MaxActions; ++i) m_remaining[i] = 0u;
	}

private:
	eng::u8 m_remaining[MaxActions] {}; ///< frames restantes por acción (0 = vacía)
};

} // namespace eng::util
