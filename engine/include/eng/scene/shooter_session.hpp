#pragma once

/// \file shooter_session.hpp
/// **Sesión de shooter reutilizable** (`eng::scene::ShooterSession`): compone los
/// ladrillos G2.1 (`ProjectilePool`, `ShotPattern`/`ShotRequestQueue`,
/// `WaveDirector`, `TimedUpgrade` y `ScoreBoard`) en un estado sin render, HUD ni
/// audio. La demo solo aporta entrada, dibujo, HUD y SFX.

#include <eng/core/types/span.hpp>
#include <eng/scene/player_state.hpp>
#include <eng/scene/projectile_pool.hpp>
#include <eng/scene/shot_pattern.hpp>
#include <eng/scene/wave_director.hpp>

namespace eng::scene {

/// Estado de una partida de shooter horizontal/vertical con proyectiles y oleadas.
/// \tparam S escalar de posición/velocidad; \tparam MaxShots proyectiles simultáneos;
/// \tparam MaxWaves oleadas en la tabla; \tparam MaxRequests peticiones de disparo en cola.
template <class S, eng::u16 MaxShots, eng::u16 MaxWaves, eng::u16 MaxRequests = 8u>
struct ShooterSession {
	ProjectilePool<S, MaxShots> shots {};   ///< proyectiles activos
	WaveDirector<MaxWaves> waves {};        ///< oleadas por tick
	ShotRequestQueue<MaxRequests> requests {}; ///< peticiones de disparo (request_emit)
	TimedUpgrade<3u, 600u> speed_up {};      ///< mejora de velocidad (temporal)
	TimedUpgrade<3u, 600u> weapon_up {};     ///< mejora de disparo (temporal)
	TimedUpgrade<2u, 300u> shield_up {};     ///< escudo (temporal)
	ScoreBoard score {};                     ///< puntuación y récord local

	/// Configura la tabla de oleadas; \param table tabla no propietaria; \return si cabe.
	[[nodiscard]] bool configure_waves(eng::Span<const WaveDef> table) noexcept {
		return waves.configure(table);
	}

	/// Encola un disparo; \param request petición; \return `true` si se encoló.
	[[nodiscard]] bool request_emit(const ShotRequest& request) noexcept {
		return requests.request_emit(request);
	}

	/// Emite peticiones encoladas mientras el pool tenga hueco; \return nº emitidas.
	eng::u16 flush_requests() noexcept { return requests.flush(shots); }

	/// Avanza un tick de simulación: proyectiles, mejoras y oleadas.
	/// \tparam Emit invocable `emit(const WaveSpawn&)` para spawns de oleada.
	/// \param tick tick actual; \param emit callback de oleada.
	/// \return número de eventos de oleada emitidos.
	template <class Emit>
	eng::u16 step(eng::u32 tick, Emit&& emit) noexcept {
		(void)shots.step();
		(void)speed_up.step();
		(void)weapon_up.step();
		(void)shield_up.step();
		return waves.advance(tick, emit);
	}

	/// Registra un impacto que retira un proyectil y suma puntos.
	/// \param slot slot del proyectil; \param points puntos a sumar; \return `true` si impactó.
	bool hit_projectile(eng::u16 slot, eng::u32 points) noexcept {
		if (!shots.release(slot)) return false;
		(void)score.add(points);
		return true;
	}

	/// Termina la partida actual fijando el récord si procede.
	/// \return récord local resultante.
	eng::u32 finish_run() noexcept { return score.commit(); }
};

} // namespace eng::scene
