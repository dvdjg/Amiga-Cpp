#pragma once

/// \file player_state.hpp
/// **Estado reutilizable de jugador**: `TimedUpgrade` (nivel temporal o permanente,
/// p. ej. velocidad/disparo/escudo) y `ScoreBoard` (puntuación + récord local).
/// Sin heap, sin entrada/salida y sin conocer el género que los usa.

#include <eng/core/types/types.hpp>

namespace eng::scene {

/// Mejora con nivel máximo y duración opcional en ticks.
/// \tparam MaxLevel nivel máximo (`1..255`); \tparam DurationTicks ticks que dura la mejora
///         (0 = permanente hasta `clear`).
template <eng::u8 MaxLevel, eng::u32 DurationTicks = 0u>
class TimedUpgrade {
	static_assert(MaxLevel > 0u, "TimedUpgrade: MaxLevel debe ser > 0");

public:
	/// Aplica la mejora en `level` (recortado a `MaxLevel`) y recarga la duración.
	/// \param level nivel solicitado (0 = sin mejora); \return nivel efectivo.
	eng::u8 activate(eng::u8 level = 1u) noexcept {
		if (level > MaxLevel) level = MaxLevel;
		m_level = level;
		m_remaining = level == 0u ? 0u : DurationTicks;
		return m_level;
	}

	/// Sube un nivel (hasta `MaxLevel`) y recarga la duración.
	/// \return nivel efectivo tras la subida.
	eng::u8 level_up() noexcept {
		const eng::u8 next = m_level < MaxLevel ? m_level + 1u : MaxLevel;
		return activate(next);
	}

	/// Avanza la duración en un tick; si expira devuelve el nivel a 0.
	/// \return `true` si la mejora sigue activa tras el tick.
	bool step() noexcept {
		if (DurationTicks == 0u || m_level == 0u) return m_level != 0u;
		if (m_remaining > 0u) --m_remaining;
		if (m_remaining == 0u) m_level = 0u;
		return m_level != 0u;
	}

	/// Quita la mejora inmediatamente.
	void clear() noexcept { m_level = 0u; m_remaining = 0u; }
	[[nodiscard]] constexpr eng::u8 level() const noexcept { return m_level; }
	[[nodiscard]] constexpr eng::u32 remaining() const noexcept { return m_remaining; }
	[[nodiscard]] constexpr bool active() const noexcept { return m_level != 0u; }
	[[nodiscard]] static constexpr eng::u8 max_level() noexcept { return MaxLevel; }

private:
	eng::u8 m_level = 0u;     ///< nivel actual (0 = inactivo)
	eng::u32 m_remaining = 0u; ///< ticks restantes si DurationTicks > 0
};

/// Puntuación de partida y récord local (sin persistencia; el juego decide guardarlo).
class ScoreBoard {
public:
	/// Suma puntos a la partida actual.
	/// \param points puntos a sumar (se acumulan sin signo); \return nueva puntuación.
	eng::u32 add(eng::u32 points) noexcept {
		m_score += points;
		return m_score;
	}

	/// Reinicia la puntuación actual sin tocar el récord.
	void reset() noexcept { m_score = 0u; }

	/// Fija el récord si la puntuación actual es mayor; reinicia la partida.
	/// \return nuevo récord.
	eng::u32 commit() noexcept {
		if (m_score > m_high) m_high = m_score;
		m_score = 0u;
		return m_high;
	}

	/// Carga un récord externo (p. ej. leído de fichero) si es mayor que el actual.
	/// \param high récord candidato; \return récord efectivo.
	eng::u32 load_high(eng::u32 high) noexcept {
		if (high > m_high) m_high = high;
		return m_high;
	}

	[[nodiscard]] constexpr eng::u32 score() const noexcept { return m_score; }
	[[nodiscard]] constexpr eng::u32 high() const noexcept { return m_high; }

private:
	eng::u32 m_score = 0u; ///< puntos de la partida en curso
	eng::u32 m_high = 0u;  ///< récord local
};

} // namespace eng::scene
