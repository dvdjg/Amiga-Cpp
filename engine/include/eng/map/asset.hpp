#pragma once

/// \file asset.hpp
/// **Vista de un `MapBundle` v1/v2/v3** (`eng::map`): valida y expone el mapa
/// cocinado big-endian sin poseer memoria ni parsear XML. v3 añade el chunk
/// `EGMP` de gameplay (objetos lógicos, colisión y shapes) y su chunk opcional
/// `EOBJ` (metadatos de objetos de arte, imágenes y animaciones) al v2 de contenido.
///
/// ```text
/// MapBundle (bytes, .rodata/INCBIN)
///   header (40/56 B) ──► MapAssetView
///   LayerDesc[]   ──► MapAssetView::Layer (cells span)
///   palette u16[] ──► palette_word()
///   cells u16[]   ──► LayerView (TileMap: width/height/wrap/empty/tile_at)
///                      │
///                      ▼
///                 XlimitedScene / ScrollEngine (sin conocer Tiled)
/// ```
///
/// El **banco de tiles** no viaja en el bundle: es un asset DMA aparte y el cooker
/// declara sus bytes en la cabecera. Esto permite tener el bundle en Fast/ROM y el
/// banco en Chip. En v2 las celdas guardan `VisualId` y un catálogo las traduce al tile físico; el blob de nombres de capa va al final. La versión 1 es **baked**: celdas = índice de banco; el catálogo
/// `TileRef`/páginas y las capas vivas se añadirán en versiones posteriores.

#include <eng/core/math/fast_div.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/tile_source.hpp>
#include <eng/map/gameplay.hpp>

namespace eng::map {

/// Modo de composición declarado por el cooker (los valores coinciden con el
/// `MapBundle` v1 y con `MapLayerMode` del documento de runtime).
enum class LayerMode : u8 {
	Baked = 0,
	Base = 1,
	Overlay = 2,
	Occluder = 3,
	Parallax = 4,
	CollisionOnly = 5,
};

inline constexpr u16 kMapBundleVersion = 1u;
inline constexpr u16 kMapBundleVersionV2 = 2u;
inline constexpr u16 kMapBundleVersionV3 = 3u;
inline constexpr u32 kMapBundleHeaderSize = 40u;
inline constexpr u32 kMapBundleHeaderSizeV2 = 56u;
inline constexpr u32 kMapBundleHeaderSizeV3 = 64u;
inline constexpr u32 kMapBundleGameplayOffset = 56u;
inline constexpr u32 kMapBundleGameplayBytes = 60u;
inline constexpr u32 kMapLayerDescSize = 32u;
inline constexpr u16 kInvalidMapLayer = 0xffffu;

[[nodiscard]] constexpr u16 read_be16(Span<const u8> bytes, u32 offset) noexcept {
	return static_cast<u16>((static_cast<u16>(bytes[offset]) << 8u) | bytes[offset + 1u]);
}
[[nodiscard]] constexpr u32 read_be32(Span<const u8> bytes, u32 offset) noexcept {
	return (static_cast<u32>(bytes[offset]) << 24u) | (static_cast<u32>(bytes[offset + 1u]) << 16u) |
	       (static_cast<u32>(bytes[offset + 2u]) << 8u) | static_cast<u32>(bytes[offset + 3u]);
}

/// Vista validada de un `MapBundle` v1/v2. No reserva memoria y no usa heap.
class MapAssetView {
public:
	/// Una capa del bundle: metadatos + vista de sus celdas `u16` BE.
	struct Layer {
		Span<const u8> cells {};
		u16 id = 0u;
		LayerMode mode = LayerMode::Baked;
		u16 width = 0u;
		u16 height = 0u;
		s16 origin_x = 0;
		s16 origin_y = 0;
		u32 name_offset = 0u; ///< offset dentro del blob de nombres v2; 0 en v1.
		u16 wrap_x = 0u;
		u16 wrap_y = 0u;
		u16 empty_tile = 0xffffu;

		/// Celda en coordenadas **ya resueltas** (`0 <= x < width`, `0 <= y < height`).
		[[nodiscard]] constexpr u16 cell(u16 x, u16 y) const noexcept {
			return read_be16(cells, (static_cast<u32>(y) * width + x) * 2u);
		}
	};

	constexpr MapAssetView() noexcept = default;
	/// \param bytes  bundle completo; debe sobrevivir a la vista.
	constexpr explicit MapAssetView(Span<const u8> bytes) noexcept : m_data(bytes) {}

	/// `true` si magic/version/tablas/celdas/paleta caen dentro del span.
	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_data.size() < kMapBundleHeaderSize) return false;
		if (m_data[0] != 'E' || m_data[1] != 'M' || m_data[2] != 'A' || m_data[3] != 'P') return false;
		const u16 version = read_be16(m_data, 4);
		if (version != kMapBundleVersion && version != kMapBundleVersionV2 && version != kMapBundleVersionV3) return false;
		const u32 header_size = version == kMapBundleVersionV3 ? kMapBundleHeaderSizeV3 :
			(version == kMapBundleVersionV2 ? kMapBundleHeaderSizeV2 : kMapBundleHeaderSize);
		if (m_data.size() < header_size) return false;
		const u32 layers_offset = read_be32(m_data, 24);
		const u32 palette_offset = read_be32(m_data, 28);
		if (layers_offset < header_size || !has(layers_offset, static_cast<u32>(layer_count()) * kMapLayerDescSize)) return false;
		if (!has(palette_offset, static_cast<u32>(palette_count()) * 2u)) return false;
		if (version == kMapBundleVersionV2 || version == kMapBundleVersionV3) {
			if (!has(read_be32(m_data, 36), static_cast<u32>(visual_count()) * 2u)) return false;
			if (!has(read_be32(m_data, 40), read_be32(m_data, 44))) return false;
			const u32 anim_at = read_be32(m_data, 48);
			const u32 anim_bytes = read_be32(m_data, 52);
			if (anim_at != 0u || anim_bytes != 0u) {
				if (!has(anim_at, anim_bytes) || anim_bytes < 4u) return false;
			}
		}
		if (version == kMapBundleVersionV3) {
			const u32 at = read_be32(m_data, kMapBundleGameplayOffset);
			const u32 bytes = read_be32(m_data, kMapBundleGameplayBytes);
			if (at != 0u || bytes != 0u) {
				if (!has(at, bytes) || bytes < kGameplayHeaderSize) return false;
			}
		}
		for (u16 i = 0u; i < layer_count(); ++i) {
			const u32 at = layers_offset + static_cast<u32>(i) * kMapLayerDescSize;
			if (!has(read_be32(m_data, at + 20u), read_be32(m_data, at + 24u))) return false;
		}
		return true;
	}

	[[nodiscard]] constexpr u16 version() const noexcept { return read_be16(m_data, 4); }
	/// Número de `VisualId` del catálogo (en v1 coincide con `tile_count`).
	[[nodiscard]] constexpr u16 visual_count() const noexcept {
		return (version() == kMapBundleVersionV2 || version() == kMapBundleVersionV3)
			? read_be16(m_data, 18) : tile_count();
	}
	[[nodiscard]] constexpr u16 flags() const noexcept { return read_be16(m_data, 6); }
	[[nodiscard]] constexpr u8 tile_width() const noexcept { return m_data[8]; }
	[[nodiscard]] constexpr u8 tile_height() const noexcept { return m_data[9]; }
	[[nodiscard]] constexpr u8 planes() const noexcept { return m_data[10]; }
	[[nodiscard]] constexpr u8 chunk_log2() const noexcept { return m_data[11]; }
	[[nodiscard]] constexpr u16 layer_count() const noexcept { return read_be16(m_data, 12); }
	[[nodiscard]] constexpr u16 palette_count() const noexcept { return read_be16(m_data, 14); }
	[[nodiscard]] constexpr u16 tile_count() const noexcept { return read_be16(m_data, 16); }
	/// Traduce un `VisualId` lógico al índice físico del banco. En v1 es identidad.
	/// \param visual id lógico de celda.
	/// \return tile físico; el mismo valor si está fuera del catálogo o es v1.
	[[nodiscard]] constexpr u16 resolve_visual(u16 visual) const noexcept {
		if ((version() != kMapBundleVersionV2 && version() != kMapBundleVersionV3) ||
		    visual >= visual_count()) return visual;
		return read_be16(m_data, read_be32(m_data, 36) + visual * 2u);
	}
	[[nodiscard]] constexpr u32 bank_bytes() const noexcept { return read_be32(m_data, 20); }
	/// Chunk opcional de tablas de animación; vacío en v1 o si no existe.
	[[nodiscard]] constexpr Span<const u8> animation_chunk() const noexcept {
		if (version() != kMapBundleVersionV2 && version() != kMapBundleVersionV3) return {};
		const u32 at = read_be32(m_data, 48);
		const u32 bytes = read_be32(m_data, 52);
		if (at == 0u || bytes == 0u || !has(at, bytes)) return {};
		return m_data.subspan(at, bytes);
	}
	/// Chunk opcional `EGMP` de gameplay; vacío en v1/v2 o si no existe.
	[[nodiscard]] constexpr Span<const u8> gameplay_chunk() const noexcept {
		if (version() != kMapBundleVersionV3) return {};
		const u32 at = read_be32(m_data, kMapBundleGameplayOffset);
		const u32 bytes = read_be32(m_data, kMapBundleGameplayBytes);
		if (at == 0u || bytes == 0u || !has(at, bytes)) return {};
		return m_data.subspan(at, bytes);
	}

	/// Paleta en palabras Amiga `0x0RGB` (BE en el bundle).
	[[nodiscard]] constexpr u16 palette_word(u16 index) const noexcept {
		return index < palette_count() ? read_be16(m_data, read_be32(m_data, 28) + index * 2u) : 0u;
	}

	/// Nombre estable de la capa en v2; vacío en v1 o si el offset no cae en el blob.
	/// Nombre estable de la capa en v2, como bytes UTF-8 sin terminador.
	/// \param index índice de capa (`0..layer_count-1`).
	/// \return subvista no propietaria; vacía en v1 o si el offset no cae en el blob.
	[[nodiscard]] constexpr Span<const u8> layer_name(u16 index) const noexcept {
		if (version() != kMapBundleVersionV2 && version() != kMapBundleVersionV3) return {};
		const Layer l = layer(index);
		const u32 names_offset = read_be32(m_data, 40);
		const u32 names_bytes = read_be32(m_data, 44);
		if (l.name_offset >= names_bytes) return {};
		const u32 start = names_offset + l.name_offset;
		usize length = 0u;
		while (l.name_offset + length < names_bytes && m_data[start + length] != '\0') ++length;
		return m_data.subspan(start, length);
	}

	/// Capa `index`; si el bundle no es válido o el índice no cabe, devuelve una capa vacía.
	[[nodiscard]] constexpr Layer layer(u16 index) const noexcept {
		if (m_data.size() < kMapBundleHeaderSize || index >= layer_count()) return {};
		const u32 layers_offset = read_be32(m_data, 24);
		if (layers_offset < kMapBundleHeaderSize ||
		    !has(layers_offset, (static_cast<u32>(index) + 1u) * kMapLayerDescSize)) return {};
		const u32 at = layers_offset + index * kMapLayerDescSize;
		const u32 cells_offset = read_be32(m_data, at + 20u);
		const u32 cells_bytes = read_be32(m_data, at + 24u);
		Layer out {};
		out.cells = m_data.subspan(cells_offset, cells_bytes);
		out.id = read_be16(m_data, at + 0u);
		out.mode = static_cast<LayerMode>(read_be16(m_data, at + 2u));
		out.width = read_be16(m_data, at + 4u);
		out.height = read_be16(m_data, at + 6u);
		out.origin_x = static_cast<s16>(read_be16(m_data, at + 8u));
		out.origin_y = static_cast<s16>(read_be16(m_data, at + 10u));
		out.name_offset = (version() == kMapBundleVersionV2 || version() == kMapBundleVersionV3)
			? read_be32(m_data, at + 28u) : 0u;
		out.wrap_x = read_be16(m_data, at + 12u);
		out.wrap_y = read_be16(m_data, at + 14u);
		out.empty_tile = read_be16(m_data, at + 16u);
		return out;
	}

private:
	[[nodiscard]] constexpr bool has(u32 offset, u32 size) const noexcept {
		return offset <= m_data.size() && size <= m_data.size() - offset;
	}

	Span<const u8> m_data {};
};

/// Adaptador de una capa del bundle al contrato `playfield::TileMap`. No posee el
/// `MapAssetView`: este debe sobrevivir a la vista.
class LayerView {
public:
	constexpr LayerView() noexcept = default;
	/// \param view   bundle validado que contiene la capa.
	/// \param index  índice de capa (`0..view.layer_count()-1`).
	constexpr LayerView(const MapAssetView& view, u16 index) noexcept : m_view(view), m_index(index) {
		if (!view.valid() || index >= view.layer_count()) return;
		const MapAssetView::Layer layer = view.layer(index);
		width = layer.width;
		height = layer.height;
		mode = layer.mode;
		wrap_x = layer.wrap_x;
		wrap_y = layer.wrap_y;
		edge_tile = 0u;
		empty_tile = layer.empty_tile;
	}

	/// `true` si la capa existe y el bundle es válido.
	[[nodiscard]] constexpr bool has_data() const noexcept {
		return m_view.valid() && m_view->valid() && m_index < m_view->layer_count();
	}
	/// `true` si `tile` es el centinela de vacío de esta capa.
	[[nodiscard]] constexpr bool is_empty(u16 tile) const noexcept { return tile == empty_tile; }
	/// Tile de la celda, con wrap toroidal; `edge_tile` si cae fuera de un eje acotado.
	[[nodiscard]] constexpr u16 visual_id_at(s32 x, s32 y) const noexcept {
		if (!has_data()) return empty_tile;
		if (wrap_x != 0u) x = eng::wrap_period(x, wrap_x);
		else if (x < 0 || x >= static_cast<s32>(width)) return edge_tile;
		if (wrap_y != 0u) y = eng::wrap_period(y, wrap_y);
		else if (y < 0 || y >= static_cast<s32>(height)) return edge_tile;
		return m_view->layer(m_index).cell(static_cast<u16>(x), static_cast<u16>(y));
	}
	[[nodiscard]] constexpr u16 tile_at(s32 x, s32 y) const noexcept {
		const u16 visual = visual_id_at(x, y);
		return visual == empty_tile ? empty_tile : m_view->resolve_visual(visual);
	}

	LayerMode mode = LayerMode::Baked;
	// Contrato `TileMap`.
	u16 width = 0u;
	u16 height = 0u;
	u16 wrap_x = 0u;
	u16 wrap_y = 0u;
	u16 edge_tile = 0u;
	u16 empty_tile = 0xffffu;

private:
	Ref<const MapAssetView> m_view {};
	u16 m_index = 0u;
};

static_assert(playfield::TileMap<LayerView>, "LayerView cumple TileMap");

} // namespace eng::map
