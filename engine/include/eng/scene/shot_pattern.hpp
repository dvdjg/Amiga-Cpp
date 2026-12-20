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

} // namespace eng::scene
