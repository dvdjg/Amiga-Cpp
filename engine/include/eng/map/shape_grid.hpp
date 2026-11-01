#pragma once

/// \file shape_grid.hpp
/// **Broadphase fija de shapes rectangulares** para consultas de colisión:
/// reparte las shapes en 32×32 bloques de 128×128 px mediante un hash de
/// módulo potencia de dos. No reserva memoria; `Level` la construye una vez.
///
/// La consulta es O(1) en la rejilla y recorre solo las shapes del bloque.
/// El hash evita el caso patológico de mapas mayores de 4096 px, donde una
/// rejilla recortada acumularía todas las shapes en el borde.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/map/collision.hpp>

namespace eng::map {

class ShapeGrid {
public:
	static constexpr u16 kMaxShapes = 128u;
	static constexpr u32 kDim = 16u;
	static constexpr u32 kBlockShift = 7u; ///< 128 px por bloque.
	static constexpr u8 kEmpty = 0xffu;

	[[nodiscard]] constexpr u16 capacity() const noexcept { return kMaxShapes; }

	void reset() noexcept {
		for (auto& head : m_heads) head = kEmpty;
		for (u16 i = 0u; i < kMaxShapes; ++i) m_next[i] = kEmpty;
		m_ready = false;
	}

	/// Construye la rejilla si el número de shapes cabe.
	/// \param shapes registros rectangulares ya ordenados; no se poseen.
	void build(Span<const CollisionShapeView> shapes) noexcept {
		reset();
		if (shapes.size() > kMaxShapes) return;
		m_ready = true;
		for (u16 i = 0u; i < shapes.size(); ++i) {
			const CollisionShapeView shape = shapes[i];
			if (shape.material == 0u || shape.w == 0u || shape.h == 0u) continue;
			const s32 x0 = block_of(shape.x);
			const s32 y0 = block_of(shape.y);
			const s32 x1 = block_of(s32(shape.x) + s32(shape.w) - 1);
			const s32 y1 = block_of(s32(shape.y) + s32(shape.h) - 1);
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

	[[nodiscard]] bool solid_at(Span<const CollisionShapeView> shapes,
				    s32 x, s32 y) const noexcept {
		if (!m_ready || x < 0 || y < 0) return false;
		const u32 bx = (u32(x) >> kBlockShift) & (kDim - 1u);
		const u32 by = (u32(y) >> kBlockShift) & (kDim - 1u);
		u8 index = m_heads[by * kDim + bx];
		while (index != kEmpty) {
			if (index < shapes.size()) {
				const CollisionShapeView shape = shapes[index];
				if (shape.material != 0u && x >= shape.x &&
				    x < s32(shape.x) + s32(shape.w) && y >= shape.y &&
				    y < s32(shape.y) + s32(shape.h)) return true;
			}
			index = m_next[index];
		}
		return false;
	}

	[[nodiscard]] constexpr bool ready() const noexcept { return m_ready; }

private:
	[[nodiscard]] static constexpr s32 block_of(s32 value) noexcept {
		return value < 0 ? 0 : s32(u32(value) >> kBlockShift);
	}

	eng::util::Array<u8, kDim * kDim> m_heads {};
	eng::util::Array<u8, kMaxShapes> m_next {};
	bool m_ready = false;
};

} // namespace eng::map
