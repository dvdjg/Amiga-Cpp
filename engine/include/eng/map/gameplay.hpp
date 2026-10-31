#pragma once

/// \file gameplay.hpp
/// **Vista del chunk `EGMP`** de un `MapBundle` v3: objetos lógicos tipados,
/// máscara de colisión por celda y shapes rectangulares, todo dentro del
/// bundle y sin assets externos.
///
/// El chunk es big-endian y se lee por valor; no reserva memoria. Las celdas de
/// colisión son bytes (un material por celda) y las shapes se interpretan con
/// `read_be16`, por lo que la vista funciona igual en el host little-endian y
/// en el 68000.
///
/// ```text
/// EGMP (40 B de cabecera)
///   logic_count, collision_w/h, shape_count, wrap_x/y
///   logic[]  (16 B: x,y,w,h,id,layer,kind,flags,reserved)
///   cells[]  (w*h u8)
///   shapes[] (10 B: x,y,w,h,material,reserved)
/// ```

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/map/collision.hpp>
#include <eng/map/objects.hpp>

namespace eng::map {

inline constexpr u32 kGameplayChunkVersion = 1u;
inline constexpr u32 kGameplayHeaderSize = 40u;
inline constexpr u32 kGameplayLogicSize = 16u;
inline constexpr u32 kGameplayShapeSize = 10u;

/// Vista no propietaria del chunk `EGMP`.
class MapGameplayView {
public:
	constexpr MapGameplayView() noexcept = default;
	/// \param bytes chunk completo, incluida la cabecera; debe sobrevivir a la vista.
	constexpr explicit MapGameplayView(Span<const u8> bytes) noexcept : m_bytes(bytes) {}

	/// `true` si magic/versión/offsets caen dentro del span.
	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_bytes.size() < kGameplayHeaderSize) return false;
		if (m_bytes[0] != 'E' || m_bytes[1] != 'G' || m_bytes[2] != 'M' || m_bytes[3] != 'P') return false;
		if (read16(4u) != kGameplayChunkVersion) return false;
		const u32 logic_at = read32(20u);
		const u32 cells_at = read32(24u);
		const u32 shapes_at = read32(28u);
		if (!has(logic_at, u32(logic_count()) * kGameplayLogicSize)) return false;
		if (!has(cells_at, u32(collision_width()) * collision_height())) return false;
		if (!has(shapes_at, u32(shape_count()) * kGameplayShapeSize)) return false;
		return true;
	}

	[[nodiscard]] constexpr u16 logic_count() const noexcept { return read16(6u); }
	[[nodiscard]] constexpr u16 collision_width() const noexcept { return read16(8u); }
	[[nodiscard]] constexpr u16 collision_height() const noexcept { return read16(10u); }
	[[nodiscard]] constexpr u16 shape_count() const noexcept { return read16(12u); }
	[[nodiscard]] constexpr u16 wrap_x() const noexcept { return read16(14u); }
	[[nodiscard]] constexpr u16 wrap_y() const noexcept { return read16(16u); }

	/// Objeto lógico `index`, por valor (campos BE).
	[[nodiscard]] constexpr MapLogicObjectView logic_object(u16 index) const noexcept {
		const u32 at = read32(20u) + u32(index) * kGameplayLogicSize;
		MapLogicObjectView out {};
		out.x = static_cast<s16>(read16(at + 0u));
		out.y = static_cast<s16>(read16(at + 2u));
		out.w = read16(at + 4u);
		out.h = read16(at + 6u);
		out.id = read16(at + 8u);
		out.layer = m_bytes[at + 10u];
		out.kind = static_cast<MapObjectKind>(m_bytes[at + 11u]);
		out.flags = m_bytes[at + 12u];
		out.reserved = read16(at + 14u);
		return out;
	}

	/// Máscara de colisión por celda (material 0 = libre).
	[[nodiscard]] constexpr TileCollisionView collision() const noexcept {
		TileCollisionView out {};
		const u32 at = read32(24u);
		out.bind(m_bytes.subspan(at, u32(collision_width()) * collision_height()),
			 collision_width(), collision_height(), wrap_x(), wrap_y());
		return out;
	}

	/// Shape rectangular `index`, por valor.
	[[nodiscard]] constexpr CollisionShapeView shape(u16 index) const noexcept {
		const u32 at = read32(28u) + u32(index) * kGameplayShapeSize;
		CollisionShapeView out {};
		out.x = static_cast<s16>(read16(at + 0u));
		out.y = static_cast<s16>(read16(at + 2u));
		out.w = read16(at + 4u);
		out.h = read16(at + 6u);
		out.material = m_bytes[at + 8u];
		out.reserved = m_bytes[at + 9u];
		return out;
	}

	/// `true` si un punto de mundo cae dentro de alguna shape con material != 0.
	[[nodiscard]] constexpr bool shape_solid_at(s32 x, s32 y) const noexcept {
		if (x < 0 || y < 0) return false;
		for (u16 i = 0u; i < shape_count(); ++i) {
			const CollisionShapeView s = shape(i);
			if (s.material == 0u) continue;
			if (x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h) return true;
		}
		return false;
	}

private:
	[[nodiscard]] constexpr bool has(u32 offset, u32 bytes) const noexcept {
		return offset <= m_bytes.size() && bytes <= m_bytes.size() - offset;
	}
	[[nodiscard]] constexpr u16 read16(u32 at) const noexcept {
		return static_cast<u16>((static_cast<u16>(m_bytes[at]) << 8u) | m_bytes[at + 1u]);
	}
	[[nodiscard]] constexpr u32 read32(u32 at) const noexcept {
		return (static_cast<u32>(m_bytes[at]) << 24u) |
		       (static_cast<u32>(m_bytes[at + 1u]) << 16u) |
		       (static_cast<u32>(m_bytes[at + 2u]) << 8u) |
		       static_cast<u32>(m_bytes[at + 3u]);
	}

	Span<const u8> m_bytes {};
};

} // namespace eng::map
