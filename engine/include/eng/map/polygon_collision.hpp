#pragma once

/// \file polygon_collision.hpp
/// **Colliders poligonales externos** con broadphase AABB fija. El juego aporta
/// los vértices (pares `x,y` en píxeles de mundo) y el `Level` los consulta con
/// la misma rejilla hash de 128 px que las shapes rectangulares.
///
/// No es el cooker de polígonos de TSX: es el contrato runtime que permite
/// integrar esos polígonos sin meter un recorrido O(n) en cada muestra.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>

namespace eng::map {

/// Polígono de colisión no propietario. `points` son pares `(x,y)`.
struct CollisionPolygonView {
	Span<const s16> points {};
	u8 material = 1u;
	u8 reserved = 0u;

	[[nodiscard]] constexpr u16 vertex_count() const noexcept {
		return static_cast<u16>(points.size() / 2u);
	}
	[[nodiscard]] constexpr bool valid() const noexcept {
		return material != 0u && points.size() >= 6u && (points.size() & 1u) == 0u;
	}
};

/// Broadphase y test punto-en-polígono. Hasta 64 polígonos.
class PolygonGrid {
public:
	static constexpr u16 kMaxPolygons = 256u;
	static constexpr u32 kDim = 16u;
	static constexpr u32 kBlockShift = 7u;
	static constexpr u8 kEmpty = 0xffu;

	void reset() noexcept {
		for (auto& head : m_heads) head = kEmpty;
		for (u16 i = 0u; i < kMaxPolygons; ++i) m_next[i] = kEmpty;
		m_ready = false;
	}

	void build(Span<const CollisionPolygonView> polygons) noexcept {
		reset();
		if (polygons.size() > kMaxPolygons) return;
		m_ready = true;
		for (u16 i = 0u; i < polygons.size(); ++i) {
			const CollisionPolygonView polygon = polygons[i];
			if (!polygon.valid()) continue;
			s16 min_x = polygon.points[0];
			s16 min_y = polygon.points[1];
			s16 max_x = min_x;
			s16 max_y = min_y;
			for (u16 p = 2u; p < polygon.points.size(); p += 2u) {
				const s16 x = polygon.points[p];
				const s16 y = polygon.points[p + 1u];
				if (x < min_x) min_x = x;
				if (x > max_x) max_x = x;
				if (y < min_y) min_y = y;
				if (y > max_y) max_y = y;
			}
			if (max_x < 0 || max_y < 0) continue;
			const s32 x0 = raw_block(min_x);
			const s32 y0 = raw_block(min_y);
			const s32 x1 = raw_block(max_x);
			const s32 y1 = raw_block(max_y);
			for (s32 by = y0; by <= y1; ++by) {
				for (s32 bx = x0; bx <= x1; ++bx) {
					const u32 cell = (u32(by) & (kDim - 1u)) * kDim +
							 (u32(bx) & (kDim - 1u));
					m_next[i] = m_heads[cell];
					m_heads[cell] = static_cast<u8>(i);
				}
			}
		}
	}

	[[nodiscard]] bool solid_at(Span<const CollisionPolygonView> polygons,
				    s32 x, s32 y) const noexcept {
		if (!m_ready || x < 0 || y < 0) return false;
		const u32 bx = (u32(x) >> kBlockShift) & (kDim - 1u);
		const u32 by = (u32(y) >> kBlockShift) & (kDim - 1u);
		u8 index = m_heads[by * kDim + bx];
		while (index != kEmpty) {
			if (index < polygons.size()) {
				const CollisionPolygonView polygon = polygons[index];
				if (polygon.valid() && point_inside(polygon, x, y)) return true;
			}
			index = m_next[index];
		}
		return false;
	}

	[[nodiscard]] static bool point_inside(const CollisionPolygonView& polygon,
					      s32 x, s32 y) noexcept {
		const u16 count = polygon.vertex_count();
		if (count < 3u) return false;
		bool inside = false;
		u16 j = static_cast<u16>(count - 1u);
		for (u16 i = 0u; i < count; ++i) {
			const s32 xi = polygon.points[i * 2u];
			const s32 yi = polygon.points[i * 2u + 1u];
			const s32 xj = polygon.points[j * 2u];
			const s32 yj = polygon.points[j * 2u + 1u];
			if (((yi > y) != (yj > y)) &&
			    (x < xi + ((y - yi) * (xj - xi)) / (yj - yi))) {
				inside = !inside;
			}
			j = i;
		}
		return inside;
	}

	[[nodiscard]] constexpr bool ready() const noexcept { return m_ready; }

private:
	[[nodiscard]] static constexpr s32 raw_block(s16 value) noexcept {
		return value < 0 ? 0 : s32(u32(value) >> kBlockShift);
	}

	eng::util::Array<u8, kDim * kDim> m_heads {};
	eng::util::Array<u8, kMaxPolygons> m_next {};
	bool m_ready = false;
};

} // namespace eng::map
