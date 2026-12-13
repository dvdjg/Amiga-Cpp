#pragma once

/// \file animation_asset.hpp
/// **Vista de las tablas de animación de tiles dentro de un `MapBundle` v2**
/// (`eng::map`): grupos, capas de celdas y lista dispersa de celdas animadas.
///
/// El chunk viaja en big-endian dentro del bundle y no posee los bancos de
/// frames ni de máscaras: esos son DMA Chip y los liga el llamador a
/// `eng::playfield::TileAnimator`. Esta separación mantiene las tablas pequeñas
/// en `.rodata` y el arte grande en Chip.
///
/// ```text
/// MapBundle v2
///   header.animation_offset ──► AnimationAssetView
///                                 ├─ group(i)  (frames/duración/stride)
///                                 ├─ layer(i)  (mapa de celdas BE)
///                                 └─ cell(i)   (celda dispersa)
/// ```
///
/// El chunk no usa heap ni punteros: todos los offsets son relativos al propio
/// chunk y se validan en `valid()`.

#include <eng/core/data/byte_order.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/tile_animation.hpp>

namespace eng::map {

inline constexpr u16 kAnimationChunkVersion = 1u;
inline constexpr u32 kAnimationChunkHeaderSize = 48u;
inline constexpr u32 kAnimationGroupSize = 40u;
inline constexpr u32 kAnimationLayerSize = 12u;
inline constexpr u32 kAnimationCellSize = 6u;

/// Vista validada de las tablas de animación de un bundle.
class AnimationAssetView {
public:
	constexpr AnimationAssetView() noexcept = default;
	/// \param bytes chunk completo; debe sobrevivir a la vista.
	constexpr explicit AnimationAssetView(Span<const u8> bytes) noexcept : m_data(bytes) {}

	/// `true` si el header y todos los arrays caen dentro del chunk.
	[[nodiscard]] constexpr bool valid() const noexcept {
		if (m_data.size() < kAnimationChunkHeaderSize) return false;
		if (m_data[0] != 'E' || m_data[1] != 'A' || m_data[2] != 'N' || m_data[3] != 'M') return false;
		if (eng::read_be16(m_data.data() + 4u) != kAnimationChunkVersion) return false;
		const u16 groups = group_count();
		const u16 layers = layer_count();
		const u16 cells = cell_count();
		const u32 groups_at = eng::read_be32(m_data.data() + 24u);
		const u32 layers_at = eng::read_be32(m_data.data() + 28u);
		const u32 cells_at = eng::read_be32(m_data.data() + 32u);
		const u32 layer_cells_bytes = eng::read_be32(m_data.data() + 36u);
		if (groups_at < kAnimationChunkHeaderSize ||
		    !has(groups_at, u32(groups) * kAnimationGroupSize)) return false;
		if (layers_at < kAnimationChunkHeaderSize ||
		    !has(layers_at, u32(layers) * kAnimationLayerSize)) return false;
		if (cells_at < kAnimationChunkHeaderSize ||
		    !has(cells_at, u32(cells) * kAnimationCellSize)) return false;
		const u32 layer_cells_at = cells_at + u32(cells) * kAnimationCellSize;
		if (layer_cells_at < kAnimationChunkHeaderSize ||
		    !has(layer_cells_at, layer_cells_bytes)) return false;
		if (planes() == 0u || planes() > 6u || tile() < 16u || (tile() & 15u) != 0u) return false;
		for (u16 i = 0u; i < layers; ++i) {
			const u32 at = layers_at + u32(i) * kAnimationLayerSize;
			const u32 offset = eng::read_be32(m_data.data() + at);
			const u16 width = eng::read_be16(m_data.data() + at + 4u);
			const u16 height = eng::read_be16(m_data.data() + at + 6u);
			if (width == 0u || height == 0u) return false;
			const u32 bytes = u32(width) * height * 2u;
			if (offset < layer_cells_at || !has(offset, bytes)) return false;
			if (offset + bytes > layer_cells_at + layer_cells_bytes) return false;
		}
		return true;
	}

	[[nodiscard]] constexpr u16 group_count() const noexcept { return eng::read_be16(m_data.data() + 6u); }
	[[nodiscard]] constexpr u16 layer_count() const noexcept { return eng::read_be16(m_data.data() + 8u); }
	[[nodiscard]] constexpr u16 cell_count() const noexcept { return eng::read_be16(m_data.data() + 10u); }
	[[nodiscard]] constexpr u32 frame_stride() const noexcept { return eng::read_be32(m_data.data() + 12u); }
	[[nodiscard]] constexpr u32 mask_stride() const noexcept { return eng::read_be32(m_data.data() + 16u); }
	[[nodiscard]] constexpr u16 tile() const noexcept { return eng::read_be16(m_data.data() + 20u); }
	[[nodiscard]] constexpr u8 planes() const noexcept { return m_data[22]; }
	[[nodiscard]] constexpr u32 frame_count() const noexcept { return eng::read_be32(m_data.data() + 40u); }

	/// Grupo `index`; requiere `index < group_count()` y `valid()`.
	[[nodiscard]] constexpr playfield::TileAnimationGroupView group(u16 index) const noexcept {
		playfield::TileAnimationGroupView out {};
		const u32 at = eng::read_be32(m_data.data() + 24u) + u32(index) * kAnimationGroupSize;
		out.first_frame = eng::read_be16(m_data.data() + at);
		out.frame_count = m_data[at + 2u];
		out.flags = m_data[at + 3u];
		out.first_cell = eng::read_be16(m_data.data() + at + 4u);
		out.cell_count = eng::read_be16(m_data.data() + at + 6u);
		for (u8 f = 0u; f < playfield::kTileAnimationMaxFrames; ++f) out.durations[f] = m_data[at + 8u + f];
		out.pixel_width = eng::read_be16(m_data.data() + at + 16u);
		out.pixel_height = eng::read_be16(m_data.data() + at + 18u);
		out.sheet_offset = eng::read_be32(m_data.data() + at + 20u);
		out.frame_stride = eng::read_be32(m_data.data() + at + 24u);
		out.mask_offset = eng::read_be32(m_data.data() + at + 28u);
		out.mask_stride = eng::read_be32(m_data.data() + at + 32u);
		out.opaque_mask = m_data[at + 36u];
		out.phase = m_data[at + 37u];
		out.priority = m_data[at + 38u];
		return out;
	}

	/// Capa `index`; su mapa de celdas es BE y se expone como `cells_be`.
	[[nodiscard]] constexpr playfield::TileAnimationLayerView layer(u16 index) const noexcept {
		playfield::TileAnimationLayerView out {};
		const u32 at = eng::read_be32(m_data.data() + 28u) + u32(index) * kAnimationLayerSize;
		out.width = eng::read_be16(m_data.data() + at + 4u);
		out.height = eng::read_be16(m_data.data() + at + 6u);
		out.wrap_x = eng::read_be16(m_data.data() + at + 8u);
		out.wrap_y = eng::read_be16(m_data.data() + at + 10u);
		const u32 offset = eng::read_be32(m_data.data() + at);
		out.cells_be = m_data.subspan(offset, u32(out.width) * out.height * 2u);
		return out;
	}

	/// Celda dispersa `index`; requiere `index < cell_count()` y `valid()`.
	[[nodiscard]] constexpr playfield::TileAnimationCellView cell(u16 index) const noexcept {
		const u32 at = eng::read_be32(m_data.data() + 32u) + u32(index) * kAnimationCellSize;
		return playfield::TileAnimationCellView {
			eng::read_be16(m_data.data() + at), eng::read_be16(m_data.data() + at + 2u),
			m_data[at + 4u], m_data[at + 5u]};
	}

private:
	/// ?El rango `[offset, offset+size)` cabe en el chunk?
	/// \param offset byte inicial relativo al chunk.
	/// \param size bytes requeridos.
	/// \return `true` si no desborda el span.
	[[nodiscard]] constexpr bool has(u32 offset, u32 size) const noexcept {
		return offset <= m_data.size() && size <= m_data.size() - offset;
	}

	Span<const u8> m_data {};
};

} // namespace eng::map
