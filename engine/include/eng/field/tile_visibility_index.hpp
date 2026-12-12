#pragma once

/// \file tile_visibility_index.hpp
/// Índice espacial incremental de celdas de animación.
///
/// El índice agrupa las celdas por tile de mapa y mantiene, entre dos
/// actualizaciones de cámara, únicamente las celdas que caen dentro del
/// viewport. Cuando la cámara cruza un borde de tile solo se consultan los
/// buckets de la franja que entra o sale; el coste no depende del número total
/// de celdas animadas del mapa. Las posiciones de las celdas que siguen
/// visibles se refrescan porque `ring_y` depende del píxel de cámara.

#include <eng/core/data/sort.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/tile_animation.hpp>

namespace eng::playfield {

/// Cómo se interpreta una celda visible.
struct VisibilityCell {
	u16 cell = 0u;     ///< Índice en la tabla de celdas del animador.
	u16 target_x = 0u; ///< Columna de mundo del overlay (px).
	u16 ring_y = 0u;   ///< Fila del anillo del borde superior (px).
};

/// Índice de visibilidad con buckets espaciales y actualización incremental.
///
/// \tparam MaxCells capacidad máxima de celdas animadas; debe ser >= al número
///         de celdas que se pasan a `configure`.
/// \tparam MaxVisibleTiles capacidad de la lista de tiles visibles. Debe cubrir
///         `(viewport_w / tile_w + 2) * (viewport_h / tile_h + 2)`.
template <u16 MaxCells, u16 MaxVisibleTiles>
class TileVisibilityIndex {
public:
	/// Configuración geométrica del índice.
	struct Config {
		u16 map_tiles_w = 0u;  ///< Ancho del mapa en tiles.
		u16 map_tiles_h = 0u;  ///< Alto del mapa en tiles.
		u16 tile_w = 16u;      ///< Ancho de tile en píxeles.
		u16 tile_h = 16u;      ///< Alto de tile en píxeles.
		u16 viewport_w = 320u; ///< Ancho de la ventana visible en píxeles.
		u16 viewport_h = 208u; ///< Alto de la ventana visible en píxeles.
		u16 ring_height = 288u; ///< Alto del anillo de display en píxeles.
		u16 display_offset = 0u; ///< Fila de display del borde superior del anillo.
		u16 cell_y_offset = 16u; ///< Píxeles restados al calcular `ring_y`.
		bool wrap_x = false;      ///< El mapa envuelve horizontalmente.
		bool wrap_y = false;      ///< El mapa envuelve verticalmente.
	};

	/// Contadores acumulados para diagnóstico y gates de escalado.
	struct Stats {
		u32 updates = 0u;          ///< Llamadas a `update_camera`.
		u32 bucket_queries = 0u;   ///< Búsquedas de bucket (una por tile visible).
		u32 cells_added = 0u;      ///< Celdas que entraron en la ventana.
		u32 cells_removed = 0u;    ///< Celdas que salieron de la ventana.
		u32 visible_tiles = 0u;    ///< Tiles en la última ventana.
		u32 visible_cells = 0u;    ///< Celdas visibles en la última actualización.
		u32 bucket_cells = 0u;     ///< Entradas de bucket recorridas.
	};

	/// Construye el índice. La vista de celdas debe sobrevivir al índice.
	/// \param cells celdas del animador; se indexan por `(x, y)`.
	/// \param config geometría y política de wrap.
	/// \return `false` si la configuración es inválida o no caben las celdas.
	bool configure(Span<const TileAnimationCellView> cells,
		       const Config& config) noexcept {
		m_cells = cells;
		m_config = config;
		m_valid = false;
		m_entry_count = 0u;
		m_bucket_count = 0u;
		m_visible_count = 0u;
		m_old_key_count = 0u;
		m_tile_window_valid = false;
		m_stats = {};
		if (cells.size() > MaxCells || config.map_tiles_w == 0u ||
		    config.map_tiles_h == 0u || config.tile_w == 0u ||
		    config.tile_h == 0u || config.viewport_w == 0u ||
		    config.viewport_h == 0u || config.ring_height == 0u) {
			return false;
		}
		for (u16 i = 0u; i < cells.size(); ++i) {
			const TileAnimationCellView& cell = cells[i];
			if (cell.x >= config.map_tiles_w || cell.y >= config.map_tiles_h) {
				return false;
			}
			m_entries[m_entry_count++] = CellEntry {key_of(cell.x, cell.y), i};
			m_present[i] = 0u;
		}
		eng::quick_sort(eng::Span<CellEntry> {m_entries, m_entry_count},
				[](const CellEntry& a, const CellEntry& b) {
					return a.key <= b.key;
				});
		for (u16 i = 0u; i < m_entry_count; ++i) {
			if (m_bucket_count == 0u ||
			    m_buckets[m_bucket_count - 1u].key != m_entries[i].key) {
				m_buckets[m_bucket_count++] = Bucket {
					m_entries[i].key, i, 0u};
			}
			++m_buckets[m_bucket_count - 1u].count;
		}
		m_valid = true;
		return true;
	}

	/// Fuerza una reconstrucción completa para la cámara indicada.
	/// \param camx posición de cámara X en píxeles de mundo.
	/// \param camy posición de cámara Y en píxeles de mundo.
	void reset_camera(s32 camx, s32 camy) noexcept {
		m_old_key_count = 0u;
		m_tile_window_valid = false;
		m_visible_count = 0u;
		for (u16 i = 0u; i < m_cells.size(); ++i) m_present[i] = 0u;
		(void)update_camera(camx, camy);
	}

	/// Actualiza la ventana visible de forma incremental.
	/// \param camx posición de cámara X en píxeles de mundo.
	/// \param camy posición de cámara Y en píxeles de mundo.
	/// \return `true` si la ventana se actualizó; `false` si el índice no está
	///         configurado o la lista de tiles visibles desborda.
	bool update_camera(s32 camx, s32 camy) noexcept {
		if (!m_valid) return false;
		++m_stats.updates;
		s32 cx = normalize_camera(camx, static_cast<s32>(m_config.map_tiles_w) *
						 m_config.tile_w,
					  m_config.wrap_x);
		s32 cy = normalize_camera(camy, static_cast<s32>(m_config.map_tiles_h) *
						 m_config.tile_h,
					  m_config.wrap_y);
		const s32 first_x = cx / static_cast<s32>(m_config.tile_w);
		const s32 first_y = cy / static_cast<s32>(m_config.tile_h);
		const s32 tiles_x = (static_cast<s32>(m_config.viewport_w) +
				     static_cast<s32>(m_config.tile_w) - 1) /
				    static_cast<s32>(m_config.tile_w) + 1;
		const s32 tiles_y = (static_cast<s32>(m_config.viewport_h) +
				     static_cast<s32>(m_config.tile_h) - 1) /
				    static_cast<s32>(m_config.tile_h) + 1;
		if (tiles_x > MaxVisibleTiles || tiles_y > MaxVisibleTiles) return false;
		if (m_tile_window_valid && first_x == m_last_first_x &&
		    first_y == m_last_first_y) {
			compact_visible(cx, cy);
			m_stats.visible_tiles = m_last_visible_tiles;
			m_stats.visible_cells = m_visible_count;
			return true;
		}
		u16 xs[MaxVisibleTiles] {};
		u16 ys[MaxVisibleTiles] {};
		u16 nx = 0u;
		for (s32 dx = 0; dx < tiles_x && nx < MaxVisibleTiles; ++dx) {
			s32 tx = first_x + dx;
			if (m_config.wrap_x) {
				tx %= static_cast<s32>(m_config.map_tiles_w);
			} else if (tx < 0 || tx >= static_cast<s32>(m_config.map_tiles_w)) {
				continue;
			}
			xs[nx++] = static_cast<u16>(tx);
		}
		u16 ny = 0u;
		for (s32 dy = 0; dy < tiles_y && ny < MaxVisibleTiles; ++dy) {
			s32 ty = first_y + dy;
			if (m_config.wrap_y) {
				ty %= static_cast<s32>(m_config.map_tiles_h);
			} else if (ty < 0 || ty >= static_cast<s32>(m_config.map_tiles_h)) {
				continue;
			}
			ys[ny++] = static_cast<u16>(ty);
		}
		eng::stable_sort(eng::Span<u16> {xs, nx},
				 [](u16 a, u16 b) { return a < b; });
		eng::stable_sort(eng::Span<u16> {ys, ny},
				 [](u16 a, u16 b) { return a < b; });
		u16 unique_x = 0u;
		for (u16 i = 0u; i < nx; ++i) {
			if (unique_x == 0u || xs[i] != xs[unique_x - 1u]) xs[unique_x++] = xs[i];
		}
		u16 unique_y = 0u;
		for (u16 i = 0u; i < ny; ++i) {
			if (unique_y == 0u || ys[i] != ys[unique_y - 1u]) ys[unique_y++] = ys[i];
		}
		nx = unique_x;
		ny = unique_y;
		u16 new_count = 0u;
		for (u16 yi = 0u; yi < ny; ++yi) {
			for (u16 xi = 0u; xi < nx; ++xi) {
				if (new_count >= MaxVisibleTiles) return false;
				m_new_keys[new_count++] = key_of(xs[xi], ys[yi]);
			}
		}
		// Merge lineal: ambas listas están ordenadas y no hace falta buscar
		// cada clave en la otra.
		u16 old_i = 0u;
		u16 new_i = 0u;
		while (old_i < m_old_key_count || new_i < new_count) {
			if (new_i >= new_count ||
			    (old_i < m_old_key_count && m_old_keys[old_i] < m_new_keys[new_i])) {
				remove_bucket(m_old_keys[old_i++]);
			} else if (old_i >= m_old_key_count ||
				   m_new_keys[new_i] < m_old_keys[old_i]) {
				add_bucket(m_new_keys[new_i++]);
			} else {
				++old_i;
				++new_i;
			}
		}
		for (u16 i = 0u; i < new_count; ++i) m_old_keys[i] = m_new_keys[i];
		m_old_key_count = new_count;
		m_last_visible_tiles = new_count;
		m_tile_window_valid = true;
		m_last_first_x = first_x;
		m_last_first_y = first_y;
		compact_visible(cx, cy);
		m_stats.visible_tiles = new_count;
		m_stats.visible_cells = m_visible_count;
		return true;
	}

	/// Celdas visibles de la última actualización.
	[[nodiscard]] Span<const VisibilityCell> visible() const noexcept {
		return Span<const VisibilityCell> {m_visible, m_visible_count};
	}
	/// Número de celdas visibles.
	[[nodiscard]] u16 visible_count() const noexcept { return m_visible_count; }
	/// Actualiza la fila de display sin reconstruir los buckets.
	void set_display_offset(u16 offset) noexcept { m_config.display_offset = offset; }
	/// Contadores acumulados.
	[[nodiscard]] const Stats& stats() const noexcept { return m_stats; }
	/// Número de buckets creados (tiles con al menos una celda animada).
	[[nodiscard]] u16 bucket_count() const noexcept { return m_bucket_count; }
	/// `true` si la celda está en la ventana actual.
	[[nodiscard]] bool is_visible(u16 cell) const noexcept {
		return cell < m_cells.size() && m_present[cell] != 0u;
	}

private:
	struct CellEntry {
		u32 key = 0u;
		u16 cell = 0u;
	};
	struct Bucket {
		u32 key = 0u;
		u16 first = 0u;
		u16 count = 0u;
	};

	[[nodiscard]] u32 key_of(u16 x, u16 y) const noexcept {
		return static_cast<u32>(y) * m_config.map_tiles_w + x;
	}

	[[nodiscard]] static s32 normalize_camera(s32 value, s32 span,
						  bool wrap) noexcept {
		if (span <= 0) return 0;
		if (wrap) {
			value %= span;
			if (value < 0) value += span;
			return value;
		}
		return value < 0 ? 0 : value;
	}

	[[nodiscard]] static bool contains_sorted(const u32* keys, u16 count,
						  u32 key) noexcept {
		u16 lo = 0u;
		u16 hi = count;
		while (lo < hi) {
			const u16 mid = static_cast<u16>(lo + (hi - lo) / 2u);
			if (keys[mid] < key) {
				lo = static_cast<u16>(mid + 1u);
			} else {
				hi = mid;
			}
		}
		return lo < count && keys[lo] == key;
	}

	[[nodiscard]] eng::Ref<const Bucket> find_bucket(u32 key) noexcept {
		++m_stats.bucket_queries;
		u16 lo = 0u;
		u16 hi = m_bucket_count;
		while (lo < hi) {
			const u16 mid = static_cast<u16>(lo + (hi - lo) / 2u);
			if (m_buckets[mid].key < key) {
				lo = static_cast<u16>(mid + 1u);
			} else {
				hi = mid;
			}
		}
		return lo < m_bucket_count && m_buckets[lo].key == key
			? eng::Ref<const Bucket> {m_buckets[lo]} : nullptr;
	}

	void add_bucket(u32 key) noexcept {
		const eng::Ref<const Bucket> bucket = find_bucket(key);
		if (!bucket) return;
		for (u16 i = 0u; i < bucket->count; ++i) {
			++m_stats.bucket_cells;
			const u16 cell = m_entries[bucket->first + i].cell;
			if (m_present[cell] != 0u) continue;
			m_present[cell] = 1u;
			m_visible[m_visible_count++] = VisibilityCell {
				cell, static_cast<u16>(m_cells[cell].x * m_config.tile_w), 0u};
			++m_stats.cells_added;
		}
	}

	void remove_bucket(u32 key) noexcept {
		const eng::Ref<const Bucket> bucket = find_bucket(key);
		if (!bucket) return;
		for (u16 i = 0u; i < bucket->count; ++i) {
			++m_stats.bucket_cells;
			const u16 cell = m_entries[bucket->first + i].cell;
			if (m_present[cell] == 0u) continue;
			m_present[cell] = 0u;
			++m_stats.cells_removed;
		}
	}

	void compact_visible(s32 camx, s32 camy) noexcept {
		u16 out = 0u;
		for (u16 i = 0u; i < m_visible_count; ++i) {
			const u16 cell = m_visible[i].cell;
			if (m_present[cell] == 0u) continue;
			const TileAnimationCellView& c = m_cells[cell];
			s32 sy = static_cast<s32>(c.y) * m_config.tile_h - camy -
				 static_cast<s32>(m_config.cell_y_offset);
			if (m_config.wrap_y) {
				const s32 h = static_cast<s32>(m_config.map_tiles_h) *
					      m_config.tile_h;
				sy %= h;
				if (sy < 0) sy += h;
			}
			s32 ring_y = static_cast<s32>(m_config.display_offset) + sy;
			ring_y %= static_cast<s32>(m_config.ring_height);
			if (ring_y < 0) ring_y += static_cast<s32>(m_config.ring_height);
			m_visible[out++] = VisibilityCell {
				cell, static_cast<u16>(c.x * m_config.tile_w),
				static_cast<u16>(ring_y)};
		}
		m_visible_count = out;
		(void)camx;
	}

	Span<const TileAnimationCellView> m_cells {};
	Config m_config {};
	Stats m_stats {};
	CellEntry m_entries[MaxCells] {};
	Bucket m_buckets[MaxCells] {};
	VisibilityCell m_visible[MaxCells] {};
	u8 m_present[MaxCells] {};
	u32 m_old_keys[MaxVisibleTiles] {};
	u32 m_new_keys[MaxVisibleTiles] {};
	u16 m_entry_count = 0u;
	u16 m_bucket_count = 0u;
	u16 m_visible_count = 0u;
	u16 m_old_key_count = 0u;
	u16 m_last_visible_tiles = 0u;
	s32 m_last_first_x = 0;
	s32 m_last_first_y = 0;
	bool m_tile_window_valid = false;
	bool m_valid = false;
};

} // namespace eng::playfield
