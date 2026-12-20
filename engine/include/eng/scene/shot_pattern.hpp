#pragma once

/// \file shot_pattern.hpp
/// **Patrones de disparo por tabla** (`eng::scene::ShotPattern`) sobre
/// `ProjectilePool`: single, spread 3/5, ring 8/16 y espiral de dos direcciones.
/// Las direcciones viven en una tabla Q8 de 16 ángulos (22,5° por paso) para no
/// ejecutar trigonometría ni divisiones en runtime; el escalar `S` solo convierte
/// las componentes con `scalar_traits<S>::from_int`.

#include <eng/core/math/linalg.hpp>
#include <eng/core/types/types.hpp>
#include <eng/scene/projectile_pool.hpp>

namespace eng::scene {

/// Patrón de emisión de proyectiles.
enum class ShotPattern : eng::u8 {
	Single = 0,  ///< un disparo en `angle_index`
	Spread3 = 1, ///< abanico de 3 (offsets -1, 0, +1)
	Spread5 = 2, ///< abanico de 5 (offsets -2..+2)
	Ring8 = 3,   ///< 8 direcciones alternas (cada 45°)
	Ring16 = 4,  ///< 16 direcciones (cada 22,5°)
	Spiral = 5,  ///< dos disparos opuestos (angle y angle+8); el llamador rota angle_index
};

/// Componentes X en Q8 (256 = 1.0) para 16 direcciones desde +X en sentido antihorario.
inline constexpr eng::s16 kShotDirX[16] = {256, 237, 181, 98, 0, -98, -181, -237,
					   -256, -237, -181, -98, 0, 98, 181, 237};
/// Componentes Y en Q8 correspondientes a `kShotDirX`.
inline constexpr eng::s16 kShotDirY[16] = {0, 98, 181, 237, 256, 237, 181, 98,
					   0, -98, -181, -237, -256, -237, -181, -98};

/// Emite un patrón sobre un `ProjectilePool`.
/// \tparam S escalar de posición/velocidad; \tparam Capacity capacidad del pool.
/// \param pool pool destino; \param pattern patrón; \param x,y origen; \param speed velocidad entera
///        (Q8 se convierte con `(dir_q8 * speed) / 256`, truncando hacia cero); \param life ticks; \param owner bando;
/// \param kind perfil; \param angle_index dirección base 0..15 (0 = +X).
/// \return número de proyectiles creados (puede ser menor que el patrón si el pool se llena).
template <class S, eng::u16 Capacity>
eng::u16 emit_pattern(ProjectilePool<S, Capacity>& pool, ShotPattern pattern, S x, S y,
		      eng::s16 speed, eng::u16 life, eng::u8 owner = 0u, eng::u8 kind = 0u,
		      eng::u8 angle_index = 0u) noexcept {
	using T = eng::math::scalar_traits<S>;
	const eng::u8 base = angle_index & 15u;
	eng::u16 created = 0u;
	const auto fire = [&](eng::u8 offset) -> bool {
		const eng::u8 idx = (base + offset) & 15u;
		const int vx_q8 = (kShotDirX[idx] * speed) / 256;
		const int vy_q8 = (kShotDirY[idx] * speed) / 256;
		if (pool.spawn(x, y, T::from_int(vx_q8), T::from_int(vy_q8), life, owner, kind) ==
		    ProjectilePool<S, Capacity>::kNoSlot) {
			return false;
		}
		++created;
		return true;
	};
	switch (pattern) {
	case ShotPattern::Single:
		(void)fire(0u);
		break;
	case ShotPattern::Spread3:
		for (eng::s16 o = -1; o <= 1; ++o) {
			if (!fire(o)) break;
		}
		break;
	case ShotPattern::Spread5:
		for (eng::s16 o = -2; o <= 2; ++o) {
			if (!fire(o)) break;
		}
		break;
	case ShotPattern::Ring8:
		for (eng::u8 i = 0u; i < 16u; i += 2u) {
			if (!fire(i)) break;
		}
		break;
	case ShotPattern::Ring16:
		for (eng::u8 i = 0u; i < 16u; ++i) {
			if (!fire(i)) break;
		}
		break;
	case ShotPattern::Spiral:
		(void)fire(0u);
		if (created != 0u) (void)fire(8u);
		break;
	}
	return created;
}

/// Índice 0..15 de la dirección Q8 más cercana a `(dx, dy)` (producto escalar máximo;
/// sin atan2 ni división). Un vector nulo devuelve 0 (+X).
/// \tparam S escalar de las componentes; \param dx,dy vector objetivo.
/// \return índice de dirección para `emit_pattern`.
template <class S>
[[nodiscard]] eng::u8 shot_aim_index(S dx, S dy) noexcept {
	using T = eng::math::scalar_traits<S>;
	const int x = T::to_int(dx);
	const int y = T::to_int(dy);
	if (x == 0 && y == 0) return 0u;
	eng::s32 best_dot = -2147483647;
	eng::u8 best = 0u;
	for (eng::u8 i = 0u; i < 16u; ++i) {
		const eng::s32 dot = kShotDirX[i] * x + kShotDirY[i] * y;
		if (dot > best_dot) { best_dot = dot; best = i; }
	}
	return best;
}

/// Emite un patrón apuntando desde `(x, y)` hacia `(tx, ty)`.
/// \tparam S escalar; \tparam Capacity capacidad del pool.
/// \param pool destino; \param pattern patrón; \param x,y origen; \param tx,ty objetivo;
/// \param speed velocidad; \param life ticks; \param owner bando; \param kind perfil.
/// \return proyectiles creados.
template <class S, eng::u16 Capacity>
eng::u16 emit_aimed(ProjectilePool<S, Capacity>& pool, ShotPattern pattern, S x, S y,
		    S tx, S ty, eng::s16 speed, eng::u16 life, eng::u8 owner = 0u,
		    eng::u8 kind = 0u) noexcept {
	return emit_pattern(pool, pattern, x, y, speed, life, owner, kind,
			    shot_aim_index(tx - x, ty - y));
}

/// Número de proyectiles que genera un patrón completo.
[[nodiscard]] constexpr eng::u16 shot_pattern_count(ShotPattern pattern) noexcept {
	switch (pattern) {
	case ShotPattern::Single: return 1u;
	case ShotPattern::Spread3: return 3u;
	case ShotPattern::Spread5: return 5u;
	case ShotPattern::Ring8: return 8u;
	case ShotPattern::Ring16: return 16u;
	case ShotPattern::Spiral: return 2u;
	}
	return 0u;
}

/// Petición de disparo encolable (coordenadas/velocidad en enteros de mundo).
struct ShotRequest {
	ShotPattern pattern = ShotPattern::Single; ///< patrón a emitir
	eng::s16 x = 0;       ///< origen X
	eng::s16 y = 0;       ///< origen Y
	eng::s16 speed = 0;   ///< velocidad entera
	eng::u16 life = 0u;   ///< ticks de vida
	eng::u8 owner = 0u;   ///< bando
	eng::u8 kind = 0u;    ///< perfil de arte/daño
	eng::u8 angle_index = 0u; ///< dirección base 0..15
};

/// Cola fija de peticiones de disparo (`request_emit`) que se vacía en orden
/// cuando el `ProjectilePool` tiene hueco para el patrón completo.
/// \tparam MaxRequests capacidad de la cola (> 0).
template <eng::u16 MaxRequests>
class ShotRequestQueue {
	static_assert(MaxRequests > 0u, "ShotRequestQueue: MaxRequests debe ser > 0");

public:
	/// Encola una petición; `false` si la cola está llena.
	/// \param request petición a emitir más tarde; \return `true` si se encoló.
	[[nodiscard]] bool request_emit(const ShotRequest& request) noexcept {
		if (m_count >= MaxRequests) return false;
		m_items[m_count++] = request;
		return true;
	}

	/// Vacía peticiones mientras el pool admita el patrón completo del frente.
	/// \tparam S escalar del pool; \tparam Capacity capacidad del pool.
	/// \param pool pool destino; \return peticiones emitidas.
	template <class S, eng::u16 Capacity>
	eng::u16 flush(ProjectilePool<S, Capacity>& pool) noexcept {
		eng::u16 emitted = 0u;
		while (emitted < m_count) {
			const ShotRequest& req = m_items[emitted];
			const eng::u16 need = shot_pattern_count(req.pattern);
			if (need == 0u || pool.active_count() + need > Capacity) break;
			using T = eng::math::scalar_traits<S>;
			(void)emit_pattern(pool, req.pattern, T::from_int(req.x), T::from_int(req.y),
					   req.speed, req.life, req.owner, req.kind, req.angle_index);
			++emitted;
		}
		if (emitted != 0u) {
			for (eng::u16 i = emitted; i < m_count; ++i) m_items[i - emitted] = m_items[i];
			m_count = m_count - emitted;
		}
		return emitted;
	}

	/// Descarta todas las peticiones pendientes.
	void clear() noexcept {
		m_count = 0u;
		for (eng::u16 i = 0u; i < MaxRequests; ++i) m_items[i] = ShotRequest {};
	}
	/// Peticiones pendientes en la cola.
	[[nodiscard]] eng::u16 pending() const noexcept { return m_count; }
	/// Capacidad máxima de la cola.
	[[nodiscard]] static constexpr eng::u16 capacity() noexcept { return MaxRequests; }
	/// Petición pendiente en `index` (lectura para HUD/debug; fuera de rango devuelve la 0).
	[[nodiscard]] const ShotRequest& at(eng::u16 index) const noexcept {
		return m_items[index < m_count ? index : 0u];
	}

private:
	ShotRequest m_items[MaxRequests] {}; ///< cola FIFO
	eng::u16 m_count = 0u;                ///< peticiones pendientes
};

} // namespace eng::scene
