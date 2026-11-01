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
#include <eng/map/polygon_collision.hpp>

namespace eng::map {

inline constexpr u32 kGameplayChunkVersion = 1u;
inline constexpr u32 kGameplayChunkVersionV2 = 2u;
inline constexpr u32 kGameplayChunkVersionV3 = 3u;
inline constexpr u32 kGameplayHeaderSize = 40u;
inline constexpr u32 kGameplayHeaderSizeV2 = 48u;
inline constexpr u32 kGameplayHeaderSizeV3 = 56u;
inline constexpr u32 kPolygonChunkVersion = 1u;
inline constexpr u32 kPolygonHeaderSize = 16u;
inline constexpr u32 kPolygonRecordSize = 8u;
inline constexpr u32 kGameplayLogicSize = 16u;
inline constexpr u32 kGameplayShapeSize = 10u;
inline constexpr u32 kObjectChunkVersion = 1u;
inline constexpr u32 kObjectHeaderSize = 40u;
inline constexpr u32 kObjectRecordSize = 16u;
inline constexpr u32 kObjectImageSize = 16u;
inline constexpr u32 kObjectAnimationSize = 12u;

class MapObjectTableView;

/// Vista no propietaria del chunk `EGMP`.
class MapGameplayView {
public:
	constexpr MapGameplayView() noexcept = default;
	/// \param bytes chunk completo, incluida la cabecera; debe sobrevivir a la vista.
	constexpr explicit MapGameplayView(Span<const u8> bytes) noexcept : m_bytes(bytes) {}

	/// `true` si magic/versión/offsets caen dentro del span.
	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_bytes.size() < 6u) return false;
		if (m_bytes[0] != 'E' || m_bytes[1] != 'G' || m_bytes[2] != 'M' || m_bytes[3] != 'P') return false;
		const u16 version = read16(4u);
		if (version != kGameplayChunkVersion && version != kGameplayChunkVersionV2 &&
		    version != kGameplayChunkVersionV3) return false;
		const u32 header = version == kGameplayChunkVersionV3 ? kGameplayHeaderSizeV3 :
			(version == kGameplayChunkVersionV2 ? kGameplayHeaderSizeV2 : kGameplayHeaderSize);
		if (m_bytes.size() < header) return false;
		const u32 logic_at = read32(20u);
		const u32 cells_at = read32(24u);
		const u32 shapes_at = read32(28u);
		if (!has(logic_at, u32(logic_count()) * kGameplayLogicSize)) return false;
		if (!has(cells_at, u32(collision_width()) * collision_height())) return false;
		if (!has(shapes_at, u32(shape_count()) * kGameplayShapeSize)) return false;
		const u32 objects_at = read32(32u);
		const u32 objects_bytes = read32(36u);
		if (objects_at != 0u || objects_bytes != 0u) {
			if (!has(objects_at, objects_bytes) || objects_bytes < kObjectHeaderSize) return false;
			if (m_bytes[objects_at] != 'E' || m_bytes[objects_at + 1u] != 'O' ||
			    m_bytes[objects_at + 2u] != 'B' || m_bytes[objects_at + 3u] != 'J') return false;
		}
		const u32 polygons_at = version == kGameplayChunkVersionV3 ? read32(48u) : 0u;
		const u32 polygons_bytes = version == kGameplayChunkVersionV3 ? read32(52u) : 0u;
		if (polygons_at != 0u || polygons_bytes != 0u) {
			if (!has(polygons_at, polygons_bytes) || polygons_bytes < kPolygonHeaderSize) return false;
			if (m_bytes[polygons_at] != 'E' || m_bytes[polygons_at + 1u] != 'P' ||
			    m_bytes[polygons_at + 2u] != 'O' || m_bytes[polygons_at + 3u] != 'L') return false;
		}
		return true;
	}

	[[nodiscard]] constexpr u16 logic_count() const noexcept { return read16(6u); }
	[[nodiscard]] constexpr u16 collision_width() const noexcept { return read16(8u); }
	[[nodiscard]] constexpr u16 collision_height() const noexcept { return read16(10u); }
	[[nodiscard]] constexpr u16 shape_count() const noexcept { return read16(12u); }
	[[nodiscard]] constexpr u16 wrap_x() const noexcept { return read16(14u); }
	[[nodiscard]] constexpr u16 wrap_y() const noexcept { return read16(16u); }
	[[nodiscard]] constexpr u16 shadow_width() const noexcept {
		return version() >= kGameplayChunkVersionV2 ? read16(40u) : 0u;
	}
	[[nodiscard]] constexpr u16 shadow_height() const noexcept {
		return version() >= kGameplayChunkVersionV2 ? read16(42u) : 0u;
	}
	[[nodiscard]] constexpr u16 shadow_row_bytes() const noexcept {
		return version() >= kGameplayChunkVersionV2 ? read16(44u) : 0u;
	}
	[[nodiscard]] constexpr u16 page_tiles() const noexcept {
		return version() >= kGameplayChunkVersionV2 ? read16(46u) : 0u;
	}
	[[nodiscard]] constexpr u16 version() const noexcept { return read16(4u); }

	/// Chunk `EOBJ` opcional embebido en `EGMP`; vacío si no hay arte/metadatos.
	[[nodiscard]] constexpr Span<const u8> object_chunk() const noexcept {
		if (m_bytes.size() < kGameplayHeaderSize) return {};
		const u32 at = read32(32u);
		const u32 bytes = read32(36u);
		if (at == 0u || bytes < kObjectHeaderSize || !has(at, bytes)) return {};
		return m_bytes.subspan(at, bytes);
	}

	/// Chunk EPOL opcional de polígonos embebido en EGMP v3.
	[[nodiscard]] constexpr Span<const u8> polygon_chunk() const noexcept {
		if (version() != kGameplayChunkVersionV3 || m_bytes.size() < kGameplayHeaderSizeV3) return {};
		const u32 at = read32(48u);
		const u32 bytes = read32(52u);
		if (at == 0u || bytes < kPolygonHeaderSize || !has(at, bytes)) return {};
		return m_bytes.subspan(at, bytes);
	}

	/// Objeto lógico index, por valor (campos BE).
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

/// Vista no propietaria del chunk `EOBJ`: metadatos de objetos de mapa y de sus
/// imágenes/animaciones. El arte sigue en `object_sheet.bin`/`object_masks.bin`.
class MapObjectTableView {
public:
	constexpr MapObjectTableView() noexcept = default;
	/// \param bytes chunk completo, incluida la cabecera; debe sobrevivir a la vista.
	constexpr explicit MapObjectTableView(Span<const u8> bytes) noexcept : m_bytes(bytes) {}

	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_bytes.size() < kObjectHeaderSize) return false;
		if (m_bytes[0] != 'E' || m_bytes[1] != 'O' || m_bytes[2] != 'B' || m_bytes[3] != 'J') return false;
		if (read16(4u) != kObjectChunkVersion) return false;
		const u32 objects_at = read32(16u);
		const u32 images_at = read32(20u);
		const u32 animations_at = read32(24u);
		const u32 pairs_at = read32(28u);
		if (!has(objects_at, u32(object_count()) * kObjectRecordSize)) return false;
		if (!has(images_at, u32(image_count()) * kObjectImageSize)) return false;
		if (!has(animations_at, u32(animation_count()) * kObjectAnimationSize)) return false;
		if (!has(pairs_at, u32(image_count()) * 4u)) return false;
		return true;
	}

	[[nodiscard]] constexpr u16 object_count() const noexcept { return read16(6u); }
	[[nodiscard]] constexpr u16 image_count() const noexcept { return read16(8u); }
	[[nodiscard]] constexpr u16 animation_count() const noexcept { return read16(10u); }
	[[nodiscard]] constexpr u16 foreground_count() const noexcept { return read16(12u); }

	[[nodiscard]] constexpr MapObjectView object(u16 index) const noexcept {
		const u32 at = read32(16u) + u32(index) * kObjectRecordSize;
		MapObjectView out {};
		out.x = static_cast<s16>(read16(at + 0u));
		out.y = static_cast<s16>(read16(at + 2u));
		out.foot_y = static_cast<s16>(read16(at + 4u));
		out.w = read16(at + 6u);
		out.h = read16(at + 8u);
		out.id = read16(at + 10u);
		out.image = read16(at + 12u);
		out.kind = static_cast<MapObjectKind>(m_bytes[at + 14u]);
		out.sort = static_cast<MapObjectSort>(m_bytes[at + 15u]);
		return out;
	}

	[[nodiscard]] constexpr MapObjectImageView image(u16 index) const noexcept {
		const u32 at = read32(20u) + u32(index) * kObjectImageSize;
		MapObjectImageView out {};
		out.sheet_word_offset = read32(at + 0u);
		out.mask_word_offset = read32(at + 4u);
		out.width = read16(at + 8u);
		out.height = read16(at + 10u);
		out.row_words = read16(at + 12u);
		out.reserved = read16(at + 14u);
		return out;
	}

	[[nodiscard]] constexpr MapObjectAnimationView animation(u16 index) const noexcept {
		const u32 at = read32(24u) + u32(index) * kObjectAnimationSize;
		MapObjectAnimationView out {};
		out.frame_stride_words = read16(at + 0u);
		out.frame_count = m_bytes[at + 2u];
		out.reserved = m_bytes[at + 3u];
		for (u8 i = 0u; i < kMapObjectMaxFrames; ++i) out.durations[i] = m_bytes[at + 4u + i];
		return out;
	}

	[[nodiscard]] constexpr u32 pair_word_offset(u16 index) const noexcept {
		return read32(read32(28u) + u32(index) * 4u);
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

class MapPolygonTableView {
public:
	constexpr MapPolygonTableView() noexcept = default;
	constexpr explicit MapPolygonTableView(Span<const u8> bytes) noexcept : m_bytes(bytes) {}

	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_bytes.size() < kPolygonHeaderSize) return false;
		if (m_bytes[0] != 'E' || m_bytes[1] != 'P' || m_bytes[2] != 'O' || m_bytes[3] != 'L') return false;
		if (read16(4u) != kPolygonChunkVersion) return false;
		const u32 vertices_at = kPolygonHeaderSize + u32(polygon_count()) * kPolygonRecordSize;
		if (!has(vertices_at, u32(vertex_count()) * 2u)) return false;
		for (u16 i = 0u; i < polygon_count(); ++i) {
			const u32 at = kPolygonHeaderSize + u32(i) * kPolygonRecordSize;
			const u32 offset = read32(at);
			const u16 count = read16(at + 4u);
			if (count < 6u || offset > vertex_count() || count > vertex_count() - offset) return false;
			if ((offset + count) & 1u) return false;
		}
		return true;
	}

	[[nodiscard]] constexpr u16 polygon_count() const noexcept { return read16(6u); }
	[[nodiscard]] constexpr u16 vertex_count() const noexcept { return read16(8u); }
	[[nodiscard]] constexpr u16 polygon_vertex_offset(u16 index) const noexcept {
		return static_cast<u16>(read32(kPolygonHeaderSize + u32(index) * kPolygonRecordSize));
	}
	[[nodiscard]] constexpr u16 polygon_vertex_count(u16 index) const noexcept {
		return read16(kPolygonHeaderSize + u32(index) * kPolygonRecordSize + 4u);
	}
	[[nodiscard]] constexpr s16 vertex(u16 index) const noexcept {
		const u32 at = kPolygonHeaderSize + u32(polygon_count()) * kPolygonRecordSize + u32(index) * 2u;
		return static_cast<s16>(read16(at));
	}

	[[nodiscard]] CollisionPolygonView polygon(u16 index) const noexcept {
		const u32 at = kPolygonHeaderSize + u32(index) * kPolygonRecordSize;
		const u32 offset = read32(at);
		const u16 count = read16(at + 4u);
		const u32 vertices_at = kPolygonHeaderSize + u32(polygon_count()) * kPolygonRecordSize;
		CollisionPolygonView out {};
		out.points = Span<const s16> {
			reinterpret_cast<const s16*>(m_bytes.data() + vertices_at + offset * 2u), count};
		out.material = m_bytes[at + 6u];
		return out;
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
