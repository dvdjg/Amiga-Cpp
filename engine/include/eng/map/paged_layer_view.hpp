#pragma once

/// \file paged_layer_view.hpp
/// **Vista de capa con páginas en slots**: traduce `VisualId` a tile físico y
/// después a `slot * page_tiles + tile_in_page`. Si la página no está lista o
/// no tiene slot, devuelve el placeholder y nunca bloquea E/S.

#include <eng/field/tile_source.hpp>
#include <eng/map/asset.hpp>
#include <eng/map/tile_page_slots.hpp>
#include <eng/map/tile_pages.hpp>
#include <eng/core/types/ptr.hpp>

namespace eng::map {

class PagedLayerView {
public:
	constexpr PagedLayerView() noexcept = default;
	/// \param asset bundle validado; se copia la vista (no los bytes).
	/// \param index capa del bundle.
	/// \param pages estados/pin de las páginas; debe sobrevivir a la vista.
	/// \param slots slots físicos; debe sobrevivir a la vista.
	/// \param placeholder tile devuelto mientras falta la página.
	constexpr PagedLayerView(const MapAssetView& asset, u16 index,
				 TilePageCache& pages, TilePageSlots& slots,
				 u16 placeholder = 0u) noexcept
		: m_asset(asset), m_index(index), m_pages(pages), m_slots(slots),
		  m_placeholder(placeholder) {
		const LayerView layer {asset, index};
		width = layer.width;
		height = layer.height;
		mode = layer.mode;
		wrap_x = layer.wrap_x;
		wrap_y = layer.wrap_y;
		empty_tile = layer.empty_tile;
		edge_tile = placeholder;
	}

	/// `true` si la vista, la caché y la tabla de slots son válidas.
	[[nodiscard]] constexpr bool has_data() const noexcept {
		return m_asset.valid() && m_pages.valid() && m_slots.valid() &&
		       m_index < m_asset.layer_count();
	}
	/// `VisualId` lógico de la celda.
	/// 	rue si 	ile es el centinela de vacío.
	[[nodiscard]] constexpr bool is_empty(u16 tile) const noexcept { return tile == empty_tile; }
	[[nodiscard]] constexpr u16 visual_id_at(s32 x, s32 y) const noexcept {
		return LayerView {m_asset, m_index}.visual_id_at(x, y);
	}
	/// Tile físico del slot o `placeholder` si falta la página/slot.
	/// No actualiza el sello LRU por lectura: el scroll consulta `tile_at` muchas veces por
	/// frame y la escritura repetida dominaba el coste en 68000. El dueño de la caché debe
	/// llamar a `TilePageSlots::touch(page)` al cambiar de ventana o pinear las visibles; el
	/// prefetcher ya marca `touch` al completar cada carga.
	[[nodiscard]] constexpr u16 tile_at(s32 x, s32 y) const noexcept {
		const u16 visual = visual_id_at(x, y);
		if (!has_data() || visual == empty_tile) return m_placeholder;
		const u16 tile = m_asset.resolve_visual(visual);
		const u16 page = m_pages->page_of(tile);
		if (page == TilePageCache::kMaxPages || !m_pages->ready(page)) return m_placeholder;
		const u16 slot = m_slots->slot_of(page);
		if (slot == TilePageSlots::kNoSlot) return m_placeholder;
		const u16 page_tiles = m_pages->page_tiles();
		const u16 tile_in_page = static_cast<u16>(tile % page_tiles);
		return static_cast<u16>(slot * page_tiles + tile_in_page);
	}

	LayerMode mode = LayerMode::Baked;
	u16 width = 0u;
	u16 height = 0u;
	u16 wrap_x = 0u;
	u16 wrap_y = 0u;
	u16 edge_tile = 0u;
	u16 empty_tile = 0xffffu;

private:
	MapAssetView m_asset {}; // vista de bytes, no propietaria
	u16 m_index = 0u;
	eng::Ref<TilePageCache> m_pages {};
	eng::Ref<TilePageSlots> m_slots {};
	u16 m_placeholder = 0u;
};

} // namespace eng::map
