#pragma once

/// \file wave_director.hpp
/// **Director de oleadas por tabla** (`eng::scene::WaveDirector<MaxWaves>`): emite
/// eventos de spawn a partir de una tabla fija de oleadas con tick de inicio,
/// intervalo y número de elementos. Sin heap, sin callbacks dinámicos y genérico
/// respecto al consumidor (el `emit` decide qué entidad/patrón crear).
///
/// ```cpp
/// const eng::scene::WaveDef waves[] = {{30u, 20u, 5u, 0u, 1u}};
/// eng::scene::WaveDirector<8u> director;
/// director.configure(waves);
/// director.advance(tick, [&](const auto& e) { pool.spawn(...); });
/// ```

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>

namespace eng::scene {

/// Definición de una oleada: elementos en `start_tick + n * interval_ticks`.
struct WaveDef {
	eng::u32 start_tick = 0u;  ///< tick del primer elemento
	eng::u16 interval_ticks = 1u; ///< ticks entre elementos (0 se trata como 1)
	eng::u16 count = 0u;       ///< número de elementos a emitir
	eng::u8 pattern = 0u;      ///< índice de patrón que interpreta el consumidor
	eng::u8 kind = 0u;         ///< perfil/tipo de entidad para el consumidor
};

/// Evento de spawn emitido por `WaveDirector::advance`.
struct WaveSpawn {
	eng::u16 wave = 0u;  ///< índice de la oleada en la tabla configurada
	eng::u16 item = 0u;  ///< índice del elemento dentro de la oleada (`0..count-1`)
	eng::u8 pattern = 0u; ///< patrón declarado en la oleada
	eng::u8 kind = 0u;   ///< tipo/perfil declarado en la oleada
};

/// Director de oleadas de capacidad fija.
/// \tparam MaxWaves número máximo de oleadas (> 0).
template <eng::u16 MaxWaves>
class WaveDirector {
	static_assert(MaxWaves > 0u, "WaveDirector: MaxWaves debe ser > 0");

public:
	constexpr WaveDirector() noexcept = default;

	/// Configura la tabla de oleadas y reinicia el estado de emisión.
	/// \param waves tabla no propietaria que debe sobrevivir al director.
	/// \return `true` si cabe en `MaxWaves` y quedó configurada.
	[[nodiscard]] constexpr bool configure(eng::Span<const WaveDef> waves) noexcept {
		if (waves.size() > MaxWaves) return false;
		m_waves = waves;
		reset();
		return true;
	}

	/// Reinicia todos los contadores de emisión (no modifica la tabla).
	constexpr void reset() noexcept {
		m_next.fill(0u);
		m_emitted = 0u;
		m_last_tick = 0u;
		m_started = false;
	}

	/// Avanza la simulación hasta `tick`, llamando a `emit` por cada elemento
	/// cuyo instante `start_tick + item * interval_ticks` haya llegado y no se
	/// hubiera emitido antes. Los eventos se emiten en orden de tick ascendente
	/// dentro de cada oleada; si el llamador salta varios ticks se ponen al día.
	/// \tparam Emit invocable con `operator()(const WaveSpawn&)`; puede capturar por referencia.
	/// \param tick tick actual no decreciente (si retrocede se trata como reinicio de vuelta).
	/// \param emit invocable `emit(const WaveSpawn&)`; su valor de retorno se ignora.
	/// \return número de eventos emitidos en esta llamada.
	template <class Emit>
	eng::u16 advance(eng::u32 tick, Emit&& emit) noexcept {
		if (!m_waves.empty() && tick < m_last_tick) reset();
		m_last_tick = tick;
		eng::u16 emitted = 0u;
		for (eng::u16 w = 0u; w < m_waves.size(); ++w) {
			const WaveDef& def = m_waves[w];
			if (def.count == 0u) continue;
			const eng::u32 interval = def.interval_ticks == 0u ? 1u : def.interval_ticks;
			while (m_next[w] < def.count) {
				const eng::u32 next_item = m_next[w];
				const eng::u32 due = def.start_tick + next_item * interval;
				if (due > tick) break;
				const WaveSpawn event {w, m_next[w], def.pattern, def.kind};
				++m_next[w];
				++m_emitted;
				++emitted;
				emit(event);
			}
		}
		m_started = true;
		return emitted;
	}

	/// Número de oleadas de la tabla configurada.
	[[nodiscard]] constexpr eng::u16 wave_count() const noexcept {
		const eng::u16 count = m_waves.size();
		return count;
	}
	/// Total de eventos emitidos desde el último `reset`.
	[[nodiscard]] constexpr eng::u32 emitted() const noexcept { return m_emitted; }
	/// `true` si todas las oleadas han emitido todos sus elementos.
	[[nodiscard]] constexpr bool finished() const noexcept {
		if (m_waves.empty()) return true;
		for (eng::u16 w = 0u; w < m_waves.size(); ++w) {
			if (m_next[w] < m_waves[w].count) return false;
		}
		return true;
	}
	/// Elementos ya emitidos por la oleada `wave` (`0` si el índice no existe).
	[[nodiscard]] constexpr eng::u16 emitted_in_wave(eng::u16 wave) const noexcept {
		return wave < m_waves.size() ? m_next[wave] : 0u;
	}

private:
	eng::Span<const WaveDef> m_waves {};
	eng::util::Array<eng::u16, MaxWaves> m_next {}; ///< siguiente elemento por oleada
	eng::u32 m_emitted = 0u; ///< total de eventos emitidos
	eng::u32 m_last_tick = 0u; ///< último tick observado
	bool m_started = false; ///< reservado para diagnóstico/reset de vuelta
};

} // namespace eng::scene
