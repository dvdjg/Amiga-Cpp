#pragma once

/// \file tile_animation.hpp
/// **Animación de tiles cocinada** para capas vivas de un campo X-Limited.
///
/// El cooker emite grupos (frames contiguos en un banco planar + máscaras 1bpp),
/// mapas dispersos de celdas (`group + 1`, 0 = vacío) y duraciones en ticks de
/// juego. El runtime no parsea Tiled ni cuantiza: resuelve `frame(group, tick)` y
/// emite un blit enmascarado por segmento con todos los planos en el mismo destino
/// físico que el bloque base. Los frames se empaquetan planar sin guarda porque las
/// celdas están alineadas a tile; no hay subpíxel horizontal.
///
/// `XLimitedPlayfield::patch_animations` redibuja solo celdas visibles de grupos
/// que cambiaron de frame, por capas (primer plano primero) y con cursor
/// round-robin, con un tope de jobs para no desbordar el FramePlan.
/// El bake omite las celdas de capas vivas; la composición inicial pinta su
/// frame actual y el parche restaura el bloque base de la capa antes del overlay.
#include <eng/core/types/domains.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/bob.hpp>

#include <eng/graphics/frame_plan.hpp>
#include <eng/core/data/byte_order.hpp>
#include <eng/core/util/array.hpp>

namespace eng::playfield {

inline constexpr u8 kTileAnimationMaxFrames = 8u;
inline constexpr u8 kTileAnimationMaxGroups = 255u;
inline constexpr u8 kTileAnimationMaxLayers = 8u;
inline constexpr u16 kTileAnimationMaxCells = 256u;
inline constexpr u8 kTileAnimationFlagMasked = 1u;
/// La máscara es la misma en todos los frames del grupo. El cookie-cut sobre el
/// frame anterior conserva el fondo de los píxeles transparentes (ya lo eran
/// antes), así que repintar la celda no necesita `save-under` ni `restore`.
inline constexpr u8 kTileAnimationFlagStableMask = 2u;
/// Con `StableMask`, el bake emite **una sola máscara** para todos los frames y
/// `mask_offset` apunta a ella; el runtime no avanza `mask_stride` por frame.
/// Evita duplicar la máscara en el banco (p. ej. agua: 4 copias → 1).
inline constexpr u8 kTileAnimationFlagSharedMask = 4u;
/// Los frames del grupo van interleaved `[fila][plano] = [imagen w][máscara w]`
/// (máscara expandida por plano). El runtime los dibuja con **un solo blit**
/// sobre un `BobTarget` interleaved (`make_interleaved_masked_bob`); sobre un
/// destino planar `draw_group` los rechaza (no hay recorrido válido en un blit).
inline constexpr u8 kTileAnimationFlagInterleaved = 8u;
/// Buckets del anillo de vencimientos de `set_tick`: 256 cubre cualquier
/// duración `u8` (1..255) y se indexa con el byte bajo del tick.
inline constexpr u16 kTileAnimationBuckets = 256u;

/// Un grupo de animación: frames contiguos en `sheet`/`mask` y duración por
/// frame en ticks de juego (50 Hz). `frame_count` <= `kTileAnimationMaxFrames`.
struct TileAnimationGroupView {
	u16 first_frame = 0u;
	u8 frame_count = 0u;
	/// `kTileAnimationFlagMasked` = algún frame tiene transparencia;
	/// `kTileAnimationFlagStableMask` = todos los frames comparten máscara;
	/// `kTileAnimationFlagSharedMask` = el banco guarda una sola máscara;
	/// `kTileAnimationFlagInterleaved` = los frames incluyen la máscara expandida
	/// por plano (`[fila][plano] = imagen+máscara`) para un blit único.
	u8 flags = 0u;
	u16 first_cell = 0u;
	u16 cell_count = 0u;
	u8 durations[kTileAnimationMaxFrames] {};
	// Grupos de un solo sprite (fusión de celdas contiguas): tamaño del frame en
	// píxeles (0 = lado del tile del animador), y layout de sus frames en la hoja.
	// Si `frame_stride`/`mask_stride` son 0, el grupo usa el stride global y
	// `first_frame`; si no, `sheet_offset`/`mask_offset` son el byte del primer
	// frame y el stride es el de este grupo (frames más grandes que un tile).
	u16 pixel_width = 0u;  ///< ancho del grupo en px (0 = tile del animador)
	u16 pixel_height = 0u; ///< alto del grupo en px (0 = tile del animador)
	u32 sheet_offset = 0u; ///< byte del primer frame en `sheet` (si `frame_stride` != 0)
	u32 frame_stride = 0u; ///< bytes entre frames del grupo (0 = stride global)
	u32 mask_offset = 0u;  ///< byte de la primera máscara (con `SharedMask`, la única)
	u32 mask_stride = 0u;  ///< bytes entre máscaras del grupo (0 = stride global; ignorado con `SharedMask`)
	/// Bit `f` = el frame `f` es **opaco** (su máscara es toda 1). En un frame
	/// opaco se dibuja con copia y no hace falta restaurar el fondo de la celda:
	/// el frame cubre la celda entera. 0 si el bake no lo declaró (conservador).
	u8 opaque_mask = 0u;
	/// Desfase en ticks de juego respecto al reloj global (0 = sin desfase).
	/// El cooker lo deriva de la posición de la primera celda del grupo para que
	/// celdas de una misma capa (agua, flores) no cambien de frame a la vez. El
	/// periodo del grupo no cambia: `frame(tick)` equivale a evaluar el ciclo en
	/// `tick + phase`; un juego puede dejarlo a 0 para sincronizar una animación.
	u8 phase = 0u;
	/// Prioridad de la animación (0..255). El cooker la toma del cook-plan
	/// (`animations.priorities`) y el parche ordena los grupos con frame nuevo
	/// de mayor a menor: primero foreground/personajes, después decoración y al
	/// final fondo. El valor 64 (`Decor`) es el defecto conservador; 0 es fondo y
	/// 128 foreground. No cambia el arte ni la cadencia, solo qué grupos caben
	/// cuando el presupuesto de jobs se agota.
	u8 priority = 64u;
};

/// Celda animada dispersa: coordenada de mapa y capa (índice en `layers`).
struct TileAnimationCellView {
	u16 x = 0u;
	u16 y = 0u;
	u8 layer = 0u;
	u8 pad = 0u;
};

/// Capa de overlay animada: celdas `group + 1` (0 = vacío). `wrap_x/y` en
/// celdas; 0 = borde acotado (se usa clamp al dibujar).
struct TileAnimationLayerView {
	const u16* cells = nullptr; ///< mapa nativo; null si `cells_be` es la fuente.
	u16 width = 0u;
	u16 height = 0u;
	u16 wrap_x = 0u;
	u16 wrap_y = 0u;
	/// Mapa BE del bundle (`width*height*2`); si no está vacío tiene prioridad.
	eng::Span<const eng::u8> cells_be {};
};

/// Resultado de un parche de animación, para telemetría y diagnóstico de carga.
///
/// El parche recorre los grupos, descarta los que no cambian o no tocan en este
/// turno y puede dejar grupos pendientes si no caben en el `FramePlan`. Estos
/// contadores permiten distinguir trabajo útil de barrido redundante sin
/// instrumentar el interior del motor:
///
/// - `groups_scanned`: grupos visitados por el bucle.
/// - `groups_patched`: grupos con al menos una celda visible repintada.
/// - `groups_deferred`: grupos que tocaban pero no cupieron en el plan.
/// - `cells_patched`: celdas visibles repintadas.
/// - `cells_culled`: celdas descartadas por quedar fuera de la ventana (también las que no caben en el save-under).
/// - `base_restores`: celdas cuyo fondo real se restauró con save-under (no se repinta el bake); `base_restores_by_layer` lo desglosa.
struct TilePatchStats {
	u16 groups_scanned = 0u;
	u16 groups_patched = 0u;
	u16 groups_deferred = 0u;
	u16 cells_patched = 0u;
	u16 visible_rebuilds = 0u; ///< reconstrucciones completas de la tabla visible
	u16 candidates = 0u;       ///< grupos candidatos construidos en el pase
	u16 groups_emitted = 0u;   ///< grupos que llegaron a dibujar al menos una celda
	u16 cells_culled = 0u;
	u16 base_restores = 0u;
	u16 cells_patched_by_layer[kTileAnimationMaxLayers] {};
	u16 base_restores_by_layer[kTileAnimationMaxLayers] {};
};

/// Reloj y dibujo de las animaciones cocinadas. No posee los bancos ni los mapas.
class TileAnimator {
public:
	constexpr TileAnimator() noexcept = default;

	/// Configura el animador para `planes` planos y tiles cuadrados de `tile`
	/// píxeles. `tile` debe ser múltiplo de 16 (una palabra Amiga por fila);
	/// `planes` puede ser 1..6 y no se fija a los 6 de la demo 207. El ancho
	/// de frame, máscara y plano se valida en `configured()`.
	/// \param groups grupos de animación (frames/duración/celdas).
	/// \param layers capas de overlay (mapas de celdas).
	/// \param cells celdas animadas dispersas (mapa/capa).
	/// \param sheet banco planar de frames en **Chip** (`ChipView<PatternTag>`).
	/// \param masks banco 1bpp de máscaras en **Chip** (`ChipView<MaskTag>`).
	/// \param frame_stride bytes entre frames consecutivos de `sheet`.
	/// \param mask_stride bytes entre máscaras consecutivas de `masks`.
	/// \param planes planos por frame (1..6).
	/// \param tile lado del tile en píxeles (múltiplo de 16).
	void configure(eng::Span<const TileAnimationGroupView> groups,
		       eng::Span<const TileAnimationLayerView> layers,
		       eng::Span<const TileAnimationCellView> cells,
		       eng::ChipView<eng::PatternTag> sheet,
		       eng::ChipView<eng::MaskTag> masks,
		       u16 frame_stride, u16 mask_stride,
		       u8 planes, u16 tile = 16u) noexcept {
		m_groups = groups;
		m_layers = layers;
		m_cells = cells;
		m_sheet = sheet;
		m_masks = masks;
		m_frame_stride = frame_stride;
		m_mask_stride = mask_stride;
		m_planes = planes;
		m_tile = tile;
		for (u8 i = 0u; i < kTileAnimationMaxGroups; ++i) {
			m_frame[i] = 0u;
			m_changed[i] = 0u;
			m_changed_listed[i] = 0u;
			m_group_layer[i] = 0u;
		}
		m_changed_groups_count = 0u;
		for (u8 i = 0u; i < kTileAnimationMaxLayers; ++i) m_layer_enabled[i] = 1u;
		for (u16 g = 0u; g < groups.size() && g < kTileAnimationMaxGroups; ++g) {
			const TileAnimationGroupView& grp = groups[g];
			m_group_layer[g] = (cells.empty() || grp.first_cell >= cells.size())
				? 0u : cells[grp.first_cell].layer;
		}
		const eng::usize group_n = groups.size() > kTileAnimationMaxGroups
			? kTileAnimationMaxGroups : groups.size();
		for (u16 i = 0u; i < group_n; ++i) m_priority_order[i] = i;
		// Orden estable por prioridad descendente (una vez por configuración):
		// el parche recorre primero foreground/personajes y deja al fondo para
		// el final del presupuesto. Inserción con pocos grupos (≤255).
		for (u16 i = 1u; i < group_n; ++i) {
			const u16 item = m_priority_order[i];
			const u8 item_priority = groups[item].priority;
			u16 j = i;
			while (j > 0u && groups[m_priority_order[j - 1u]].priority < item_priority) {
				m_priority_order[j] = m_priority_order[j - 1u];
				--j;
			}
			m_priority_order[j] = item;
		}
		clear_schedule();
		m_tick = 0u;
		m_primed = false;
	}

	/// Configura el animador desde las tablas BE de un `MapBundle` v2. Copia
	/// grupos/capas/celdas a almacenamiento interno; los mapas de celdas BE y
	/// los bancos Chip permanecen como vistas no propietarias.
	/// \tparam Asset vista con `valid()`, `group_count()`, `layer_count()`,
	///         `cell_count()`, `group(i)`, `layer(i)`, `cell(i)`, `frame_stride()`,
	///         `mask_stride()`, `planes()` y `tile()`.
	/// \param asset tablas de animación; debe sobrevivir al animador.
	/// \param sheet banco planar de frames en Chip.
	/// \param masks banco de máscaras en Chip.
	/// \return `true` si las tablas caben y `configured()` valida el resultado.
	template <class Asset>
	bool configure_asset(const Asset& asset,
			     eng::ChipView<eng::PatternTag> sheet,
			     eng::ChipView<eng::MaskTag> masks) noexcept {
		if (!asset.valid() || asset.group_count() > kTileAnimationMaxGroups ||
		    asset.layer_count() > kTileAnimationMaxLayers ||
		    asset.cell_count() > kTileAnimationMaxCells ||
		    asset.frame_stride() > 0xffffu || asset.mask_stride() > 0xffffu) {
			return false;
		}
		for (u16 i = 0u; i < asset.group_count(); ++i) m_group_storage[i] = asset.group(i);
		for (u16 i = 0u; i < asset.layer_count(); ++i) m_layer_storage[i] = asset.layer(i);
		for (u16 i = 0u; i < asset.cell_count(); ++i) m_cell_storage[i] = asset.cell(i);
		configure(eng::Span<const TileAnimationGroupView> {m_group_storage.data(), asset.group_count()},
			  eng::Span<const TileAnimationLayerView> {m_layer_storage.data(), asset.layer_count()},
			  eng::Span<const TileAnimationCellView> {m_cell_storage.data(), asset.cell_count()},
			  sheet, masks, u16(asset.frame_stride()),
			  u16(asset.mask_stride()), asset.planes(), asset.tile());
		return configured();
	}

	[[nodiscard]] constexpr bool configured() const noexcept {
		if (m_groups.empty() || m_layers.empty() || m_sheet.empty() ||
		    m_masks.empty() || m_frame_stride == 0u || m_planes == 0u ||
		    m_tile < 16u || (m_tile & 15u) != 0u) {
			return false;
		}
		// Cada fila de un plano ocupa palabras completas; el frame apila
		// `m_planes` planos de `m_tile` filas y la máscara tiene una fila por
		// fila de tile. Un grupo fusionado puede ser mayor: se valida con su
		// tamaño y su layout propios. Validarlo aquí evita leer fuera del bake.
		const u16 tile_words = static_cast<u16>((m_tile + 15u) / 16u);
		const u32 tile_plane_stride = static_cast<u32>(tile_words) * 2u * m_tile;
		if (m_frame_stride < tile_plane_stride * m_planes ||
		    m_mask_stride < static_cast<u32>(tile_words) * 2u * m_tile ||
		    m_sheet.size() < m_frame_stride || m_masks.size() < m_mask_stride) {
			return false;
		}
		for (const TileAnimationGroupView& grp : m_groups) {
			const u16 gw = grp.pixel_width != 0u ? grp.pixel_width : m_tile;
			const u16 gh = grp.pixel_height != 0u ? grp.pixel_height : m_tile;
			if (gw < 16u || (gw & 15u) != 0u || gh == 0u) return false;
			const u16 words = static_cast<u16>(gw / 16u);
			const u32 row_bytes = static_cast<u32>(words) * 2u;
			// Los frames interleaved guardan imagen+máscara por fila-plano: el
			// doble de bytes que el planar. El banco de máscaras (planar) sigue
			// validándose aparte porque el bake lo emite para los flags y el
			// consumidor planar.
			const u32 frame_bytes = ((grp.flags & kTileAnimationFlagInterleaved) != 0u)
				? row_bytes * gh * m_planes * 2u : row_bytes * gh * m_planes;
			const u32 mask_bytes = row_bytes * gh;
			const u32 frame_stride = grp.frame_stride != 0u ? grp.frame_stride : m_frame_stride;
			const u32 mask_stride = grp.mask_stride != 0u ? grp.mask_stride : m_mask_stride;
			if (frame_stride < frame_bytes || mask_stride < mask_bytes) return false;
			if (grp.frame_stride != 0u && grp.frame_count != 0u) {
				const u32 last = grp.sheet_offset +
					static_cast<u32>(grp.frame_count - 1u) * frame_stride;
				if (last + frame_bytes > m_sheet.size()) return false;
			}
			if (grp.mask_stride != 0u && grp.frame_count != 0u) {
				// Con máscara compartida solo existe la del primer frame.
				const u32 last_frame = (grp.flags & kTileAnimationFlagSharedMask) != 0u
					? 0u : static_cast<u32>(grp.frame_count - 1u);
				const u32 last = grp.mask_offset + last_frame * mask_stride;
				if (last + mask_bytes > m_masks.size()) return false;
			}
		}
		return true;
	}
	/// Número de planos del frame. El dibujo agrupa todos los planos en un único
	/// job por segmento (`bitplane_count = plane_count`); el valor valida la
	/// hoja planar y la máscara del bake.
	[[nodiscard]] constexpr u8 plane_count() const noexcept { return m_planes; }
	/// Lado del tile en píxeles; debe ser múltiplo de 16 para que los frames
	/// planares queden alineados a palabra.
	[[nodiscard]] constexpr u16 tile() const noexcept { return m_tile; }
	/// Ancho efectivo del grupo `group` en píxeles (tile si no declara tamaño).
	[[nodiscard]] constexpr u16 group_pixel_width(u16 group) const noexcept {
		return group < m_groups.size() && m_groups[group].pixel_width != 0u
			? m_groups[group].pixel_width : m_tile;
	}
	/// Alto efectivo del grupo `group` en píxeles (tile si no declara tamaño).
	[[nodiscard]] constexpr u16 group_pixel_height(u16 group) const noexcept {
		return group < m_groups.size() && m_groups[group].pixel_height != 0u
			? m_groups[group].pixel_height : m_tile;
	}
	[[nodiscard]] constexpr u16 group_count() const noexcept {
		return static_cast<u16>(m_groups.size());
	}
	/// Prioridad del grupo (0 fondo, 64 decoración, 128 foreground).
	[[nodiscard]] constexpr u8 group_priority(u16 group) const noexcept {
		return group < m_groups.size() ? m_groups[group].priority : 0u;
	}
	/// Grupos ordenados por prioridad descendente, listos para que el parche
	/// elija primero lo importante cuando el FramePlan se llena.
	[[nodiscard]] constexpr Span<const u16> priority_order() const noexcept {
		return eng::Span<const u16> {m_priority_order, group_count()};
	}
	/// Grupos configurados, para consumidores genéricos que necesitan
	/// `collect_animated_objects` sin conocer el almacenamiento interno.
	[[nodiscard]] constexpr Span<const TileAnimationGroupView> groups() const noexcept {
		return m_groups;
	}
	[[nodiscard]] constexpr u16 layer_count() const noexcept {
		return static_cast<u16>(m_layers.size());
	}
	[[nodiscard]] constexpr const TileAnimationLayerView& layer(u16 index) const noexcept {
		return m_layers[index];
	}
	[[nodiscard]] constexpr const TileAnimationGroupView& group(u16 index) const noexcept {
		return m_groups[index];
	}
	/// Capa (índice de `layers`) a la que pertenece un grupo: la de su primera
	/// celda. El parche ordena por capa para que un objeto compuesto (varios
	/// grupos de una celda, p. ej. la fogata) se actualice antes de que las
	/// capas de tiles consuman el presupuesto del `FramePlan`.
	/// **¿El grupo es opaco en todos sus frames?** El cooker marca
	/// kTileAnimationFlagMasked solo si alguna máscara tiene bits a 0; un grupo
	/// opaco no necesita cookie-cut ni save-under para cubrir su celda.
	[[nodiscard]] constexpr bool group_opaque(u16 index) const noexcept {
		return index < m_groups.size() && (m_groups[index].flags & kTileAnimationFlagMasked) == 0u;
	}
	/// **¿El frame `frame` del grupo es opaco?** Usa `opaque_mask` del bake; si
	/// el grupo no está enmascarado, todos sus frames lo son. Un frame opaco
	/// cubre su celda con `CopyRect` y no requiere restore previo.
	[[nodiscard]] constexpr bool frame_opaque(u16 group, u8 frame) const noexcept {
		if (group >= m_groups.size()) return false;
		const TileAnimationGroupView& grp = m_groups[group];
		if ((grp.flags & kTileAnimationFlagMasked) == 0u) return true;
		if (frame >= grp.frame_count) frame = 0u;
		return (grp.opaque_mask & (1u << frame)) != 0u;
	}
	/// **¿La máscara no cambia entre frames?** (kTileAnimationFlagStableMask).
	/// Un grupo enmascarado con silueta constante se puede repintar con un solo
	/// cookie-cut: los píxeles transparentes ya contienen el fondo, así que no
	/// hay que restaurar nada y el save-under sobra. Es una propiedad del arte,
	/// no de la capa (agua y flores la cumplen o no según sus frames).
	[[nodiscard]] constexpr bool group_stable_mask(u16 index) const noexcept {
		return index < m_groups.size() &&
		       (m_groups[index].flags & kTileAnimationFlagStableMask) != 0u;
	}
	[[nodiscard]] constexpr u8 group_layer(u16 index) const noexcept {
		return index < m_groups.size() ? m_group_layer[index] : 0u;
	}
	[[nodiscard]] constexpr const TileAnimationCellView& cell(u16 index) const noexcept {
		return m_cells[index];
	}
	/// Grupo que posee la celda `index` (0xffff si la celda/layer no existe).
	/// Se resuelve con el mapa de capas del bake, no con un campo duplicado.
	[[nodiscard]] u16 group_for_cell(u16 index) const noexcept {
		if (index >= m_cells.size()) return 0xffffu;
		const TileAnimationCellView& c = m_cells[index];
		if (c.layer >= m_layers.size()) return 0xffffu;
		const u16 group_plus_one = cell_group(m_layers[c.layer], c.x, c.y);
		return group_plus_one == 0u ? 0xffffu : static_cast<u16>(group_plus_one - 1u);
	}
	[[nodiscard]] constexpr u8 frame_of(u16 group) const noexcept {
		return group < m_groups.size() ? m_frame[group] : 0u;
	}
	[[nodiscard]] constexpr bool any_changed() const noexcept { return m_any_changed; }
	[[nodiscard]] constexpr u16 changed_count() const noexcept { return m_changed_count; }
	/// Grupos que cambiaron desde el último `clear_group`/`clear_changes`, en
	/// orden de cambio. Puede contener entradas ya limpiadas (se comprueba con
	/// `group_changed`); el parche evita barrer todos los grupos cada frame.
	[[nodiscard]] constexpr Span<const u16> changed_groups() const noexcept {
		return eng::Span<const u16> {m_changed_groups, m_changed_groups_count};
	}
	[[nodiscard]] constexpr bool group_changed(u16 group) const noexcept {
		return group < m_groups.size() && m_changed[group] != 0u;
	}
	void clear_group(u16 g) const noexcept {
		if (g >= kTileAnimationMaxGroups || m_changed[g] == 0u) return;
		m_changed[g] = 0u;
		m_changed_listed[g] = 0u;
		// `m_changed_count` lo mantiene `set_tick`; recalcularlo aquí recorriendo
		// todos los grupos convertía el parche en O(grupos²) por frame.
		if (m_changed_count != 0u) --m_changed_count;
		if (m_changed_count == 0u) m_any_changed = false;
	}
	void clear_changes() const noexcept {
		m_any_changed = false;
		m_changed_count = 0u;
		m_changed_groups_count = 0u;
		for (u8 i = 0u; i < m_groups.size() && i < kTileAnimationMaxGroups; ++i) {
			m_changed[i] = 0u;
			m_changed_listed[i] = 0u;
		}
	}
	/// Fija el tick absoluto de juego y recalcula el frame de cada grupo.
	/// En el camino por frame solo se visitan los grupos cuyo cambio vence en
	/// este tick: un anillo de 256 buckets (`m_head`/`m_link`) indexado por el
	/// byte bajo del tick. Las duraciones son `u8` (1..255), así que la espera
	/// máxima cabe en el anillo; un salto de reloj reconstruye el anillo.
	void set_tick(u32 tick) noexcept {
		if (m_primed && tick == m_tick) return;
		if (!m_primed) {
			clear_schedule();
			for (u16 g = 0u; g < m_groups.size() && g < kTileAnimationMaxGroups; ++g) {
				const TileAnimationGroupView& grp = m_groups[g];
				if (grp.frame_count == 0u) {
					m_frame[g] = 0u;
					continue;
				}
				u32 period = 0u;
				for (u8 f = 0u; f < grp.frame_count; ++f) {
					period += grp.durations[f] != 0u ? grp.durations[f] : 1u;
				}
				u32 local = period != 0u ? (tick + grp.phase) % period : 0u;
				u8 frame = 0u;
				while (frame + 1u < grp.frame_count) {
					const u8 d = grp.durations[frame] != 0u ? grp.durations[frame] : 1u;
					if (local < d) break;
					local -= d;
					++frame;
				}
				m_frame[g] = frame;
				if (grp.frame_count > 1u) {
					const u16 d = grp.durations[frame] != 0u ? grp.durations[frame] : 1u;
					const u32 delay = d > local ? d - local : 1u;
					schedule(g, static_cast<u8>(tick + delay));
				}
			}
			m_primed = true;
			m_tick = tick;
			m_any_changed = false;
			m_changed_count = 0u;
			m_changed_groups_count = 0u;
			return;
		}
		if (tick == m_tick + 1u) {
			const u8 bucket = static_cast<u8>(tick);
			u16 node = m_head[bucket];
			m_head[bucket] = 0u;
			while (node != 0u) {
				const u16 g = node - 1u;
				node = m_link[g];
				const TileAnimationGroupView& grp = m_groups[g];
				m_frame[g] = m_frame[g] + 1u;
				if (m_frame[g] >= grp.frame_count) m_frame[g] = 0u;
				mark_changed(g);
				const u16 d = grp.durations[m_frame[g]] != 0u ? grp.durations[m_frame[g]] : 1u;
				schedule(g, static_cast<u8>(tick + d));
			}
			m_tick = tick;
			return;
		}
		// Salto de reloj (reset/carga): reconstruye frames y anillo.
		clear_changes();
		clear_schedule();
		for (u16 g = 0u; g < m_groups.size() && g < kTileAnimationMaxGroups; ++g) {
			const TileAnimationGroupView& grp = m_groups[g];
			if (grp.frame_count == 0u) continue;
			u32 period = 0u;
			for (u8 f = 0u; f < grp.frame_count; ++f) period += grp.durations[f] != 0u ? grp.durations[f] : 1u;
			u32 local = period != 0u ? (tick + grp.phase) % period : 0u;
			u8 frame = 0u;
			while (frame + 1u < grp.frame_count) {
				const u8 d = grp.durations[frame] != 0u ? grp.durations[frame] : 1u;
				if (local < d) break;
				local -= d;
				++frame;
			}
			if (frame != m_frame[g]) mark_changed(g);
			m_frame[g] = frame;
			if (grp.frame_count > 1u) {
				const u16 d = grp.durations[frame] != 0u ? grp.durations[frame] : 1u;
				const u32 delay = d > local ? d - local : 1u;
				schedule(g, static_cast<u8>(tick + delay));
			}
		}
		m_tick = tick;
	}
	[[nodiscard]] constexpr u32 tick() const noexcept { return m_tick; }
	/// Origen del anillo en pantalla; anota la caja de los BOBs para el ejecutor beam-safe.
	void set_display_offset(u16 offset) noexcept { m_display_offset = offset; }

	void set_layer_animation_enabled(u8 layer, bool enabled) noexcept {

		if (layer < kTileAnimationMaxLayers) m_layer_enabled[layer] = enabled ? 1u : 0u;

	}

	[[nodiscard]] constexpr bool layer_animation_enabled(u8 layer) const noexcept {

		return layer < kTileAnimationMaxLayers && m_layer_enabled[layer] != 0u;

	}
	[[nodiscard]] constexpr u16 cell_count() const noexcept { return static_cast<u16>(m_cells.size()); }
	/// Celdas configuradas, expuestas para el colector genérico de objetos.
	[[nodiscard]] constexpr Span<const TileAnimationCellView> cells() const noexcept {
		return m_cells;
	}

	/// Filtro de diagnóstico: si `cell` está en rango, solo se pinta/parchea
	/// esa celda. `0xffff` desactiva el filtro.
	void set_test_cell(u16 cell) noexcept { m_test_cell = cell; }
	[[nodiscard]] constexpr bool test_cell_allowed(u16 cell) const noexcept {
		return m_test_cell == 0xffffu || cell == m_test_cell;
	}

	/// Dibuja todas las capas para la celda de mapa `(mapx,mapy)` en el destino
	/// físico `(x, ring_y)` (x en píxeles, y en filas del anillo).
	/// \param plan plan del frame donde se encolan los blits.
	/// \param target bitmap destino (anillo/interleaved).
	/// \param ring_height alto del anillo en filas (0 no se usa aquí).
	/// \param x columna de mundo en píxeles (destino físico).
	/// \param ring_y fila del anillo del borde superior (px).
	/// \param mapx columna lógica del mapa (índice de celda).
	/// \param mapy fila lógica del mapa (índice de celda).
	/// \return `false` si un grupo no se pudo encolar.
	[[nodiscard]] bool draw_block(graphics::FramePlan& plan, const graphics::BobTarget& target,
				      u16 ring_height, u16 x, u16 ring_y,
				      u16 mapx, u16 mapy) const noexcept {
		for (u16 l = 0u; l < m_layers.size(); ++l) {
			const u16 group = cell_group(m_layers[l], mapx, mapy);
			if (group == 0u) continue;
			if (!draw_group(plan, target, ring_height, x, ring_y,
					static_cast<u16>(group - 1u))) return false;
		}
		return true;
	}
	/// Dibuja un grupo concreto (usado por el parche de animación).
	/// \param plan plan del frame donde se encolan los blits.
	/// \param target bitmap destino (anillo/interleaved).
	/// \param ring_height alto del anillo en filas; parte el tile en la costura.
	/// \param x columna de mundo en píxeles (destino físico; múltiplo de 16).
	/// \param ring_y fila del anillo del borde superior (px).
	/// \param group índice de grupo en el bake (0..group_count()-1).
	/// \param opaque `true` = copia opaca (sin máscara); `false` = cookie-cut.
	/// \return `false` si el grupo/asset/frame no es válido o el plan rechaza el job.
	[[nodiscard]] bool draw_group(graphics::FramePlan& plan, const graphics::BobTarget& target,
				      u16 ring_height, u16 x, u16 ring_y, u16 group, bool opaque = false) const noexcept {
		if (group >= m_groups.size() || m_sheet.empty() || m_masks.empty()) return false;
		if (!layer_animation_enabled(m_group_layer[group])) return true;
		const TileAnimationGroupView& grp = m_groups[group];
		if (grp.frame_count == 0u) return false;
		const u8 frame = m_frame[group] < grp.frame_count ? m_frame[group] : 0u; // frame actual del grupo
		const u16 frame_index = static_cast<u16>(grp.first_frame + frame); // índice en sheet/masks
		if (m_frame_stride == 0u || m_mask_stride == 0u) return false;
		const u16 planes = m_planes; // planos del overlay (1..6)
		const u16 gw = grp.pixel_width != 0u ? grp.pixel_width : m_tile;  // ancho del grupo (px)
		const u16 gh = grp.pixel_height != 0u ? grp.pixel_height : m_tile; // alto del grupo (px)
		const u16 words_per_row = static_cast<u16>(gw / 16u); // palabras/pintura por fila
		const u16 source_row_bytes = static_cast<u16>(words_per_row * 2u); // bytes por fila de un plano
		const u32 source_plane_stride = static_cast<u32>(source_row_bytes) * gh; // bytes entre planos
		if (planes == 0u || gw < 16u || (gw & 15u) != 0u || gh == 0u ||
		    ring_height == 0u) {
			return false;
		}
		const u32 frame_stride = grp.frame_stride != 0u ? grp.frame_stride : m_frame_stride;
		const u32 mask_stride = grp.mask_stride != 0u ? grp.mask_stride : m_mask_stride;
		const u32 frame_base = grp.frame_stride != 0u
			? grp.sheet_offset + static_cast<u32>(frame) * frame_stride
			: static_cast<u32>(frame_index) * m_frame_stride;
		// Silueta fija: el bake guarda UNA máscara y todos los frames la
		// comparten; no se avanza por frame.
		const u32 mask_base = (grp.flags & kTileAnimationFlagSharedMask) != 0u
			? grp.mask_offset
			: (grp.mask_stride != 0u
				? grp.mask_offset + static_cast<u32>(frame) * mask_stride
				: static_cast<u32>(frame_index) * m_mask_stride);
		u16 first_row = 0u;   // primera fila del frame en este segmento
		u16 remaining = gh;   // filas que faltan por dibujar
		s16 ry = static_cast<s16>(ring_y); // línea del anillo del segmento
		while (remaining > 0u) {
			const u16 seg = static_cast<u16>(u32(ry) + remaining > ring_height
				? ring_height - static_cast<u16>(ry) : remaining); // filas hasta la costura o el final
			// Offsets en bytes (sin aritmética de punteros): frame + fila del
			// segmento; `BlitPtr` los aplica sobre la vista Chip del sheet/máscara.
			const u32 sheet_off = frame_base + u32(first_row) * source_row_bytes;
			const u32 mask_off = mask_base + u32(first_row) * source_row_bytes;
			const u32 dest_off = u32(ry) * planes * target.row_bytes + (x >> 3u);
			const graphics::BlitPtr source_ptr {m_sheet, static_cast<s32>(sheet_off)};
			const graphics::BlitPtr mask_ptr {m_masks, static_cast<s32>(mask_off)};
			const graphics::BlitPtr dest_ptr {target.planes, static_cast<s32>(dest_off)};
			if ((grp.flags & kTileAnimationFlagInterleaved) != 0u) {
				// Frame interleaved: imagen y máscara contiguas por fila-plano.
				// Un solo blit recorre `seg × planos` filas; exige destino
				// interleaved (el paso físico de fila es `row_bytes`).
				if (!target.interleaved()) return false;
				const u16 pair_bytes = source_row_bytes * 2u;
				const u32 src_off = frame_base + first_row * planes * pair_bytes;
				const graphics::BlitPtr src {m_sheet, static_cast<s32>(src_off)};
				graphics::BlitJob& job = plan.begin_blit_job(
					graphics::BlitJobKind::MaskedBobCookieCut);
				graphics::make_interleaved_masked_bob(job, src, dest_ptr, gw, seg,
					static_cast<u8>(planes), target.row_bytes, 0u);
				mark_bob_screen(job, ry, first_row, seg, ring_height, target.height);
				if (!plan.commit_blit_job()) return false;
				remaining = u16(remaining - seg);
				first_row = u16(first_row + seg);
				ry = 0;
				continue;
			}
			// UN trabajo por segmento con `bitplane_count = planes`: el backend
			// recorre los planos con `source_plane_stride_bytes` (hoja planar) y
			// `destination_plane_stride_bytes` (paso entre planos del anillo).
			// Emitir un job por plano multiplicaba por 6 el coste de CPU del
			// parche (validación/copias del FramePlan) sin cambiar el Blitter.
			const bool use_opaque = opaque || group_opaque(group);
			graphics::BlitJob& job = plan.begin_blit_job(use_opaque
				? graphics::BlitJobKind::CopyRect
				: graphics::BlitJobKind::MaskedBobCookieCut);
			job.source = source_ptr;
			job.mask = use_opaque ? graphics::BlitPtr {} : mask_ptr;
			job.destination = dest_ptr;
			job.words_per_row = words_per_row;
			job.height = seg;
			job.source_modulo_bytes = 0;
			const u32 target_row_step = target.interleaved()
				? static_cast<u32>(target.row_bytes) * target.plane_count
				: target.row_bytes;
			job.destination_modulo_bytes = eng::graphics::mod16(
				static_cast<s32>(target_row_step) - static_cast<s32>(words_per_row) * 2);
			job.bitplane_count = static_cast<u8>(planes);
			job.source_shift = 0u;
			job.source_plane_stride_bytes = source_plane_stride;
			job.destination_plane_stride_bytes = target.plane_pointer_step();
			job.minterm = use_opaque ? 0x00f0u : 0x00cau;
			job.interleaved = false;
			job.source_words_per_row = 0u;
			job.descending = false;
			mark_bob_screen(job, ry, first_row, seg, ring_height, target.height);
			if (!plan.commit_blit_job()) return false;
			remaining = u16(remaining - seg);
			first_row = u16(first_row + seg);
			ry = 0;
		}
		return true;
	}

	/// Dibuja solo la capa `layer_index` de una celda (para `TileLayerStack`).
	[[nodiscard]] bool draw_layer_block(graphics::FramePlan& plan,
					    const graphics::BobTarget& target,
					    u16 ring_height, u16 x, u16 ring_y,
					    u16 mapx, u16 mapy, u16 layer_index,
					    bool opaque = false) const noexcept {
		if (layer_index >= m_layers.size()) return false;
		const u16 group = cell_group(m_layers[layer_index], mapx, mapy);
		if (group == 0u) return true;
		return draw_group(plan, target, ring_height, x, ring_y,
				  static_cast<u16>(group - 1u), opaque);
	}

	/// Grupo de una celda (`0` = vacío), con wrap o clamp según la capa.
	[[nodiscard]] static u16 cell_group(const TileAnimationLayerView& layer,
					    s32 x, s32 y) noexcept {
		if ((layer.cells == nullptr && layer.cells_be.empty()) || layer.width == 0u || layer.height == 0u) return 0u;
		if (layer.wrap_x != 0u) {
			const s32 w = static_cast<s32>(layer.wrap_x);
			while (x >= w) x -= w;
			while (x < 0) x += w;
		} else if (x < 0 || x >= static_cast<s32>(layer.width)) return 0u;
		if (layer.wrap_y != 0u) {
			const s32 h = static_cast<s32>(layer.wrap_y);
			while (y >= h) y -= h;
			while (y < 0) y += h;
		} else if (y < 0 || y >= static_cast<s32>(layer.height)) return 0u;
		const u32 at = (u32(y) * layer.width + u32(x)) * 2u;
		if (!layer.cells_be.empty()) {
			if (at + 2u > layer.cells_be.size()) return 0u;
			return u16((u16(layer.cells_be[at]) << 8u) | layer.cells_be[at + 1u]);
		}
		return layer.cells[static_cast<u32>(y) * layer.width + static_cast<u32>(x)];
	}

private:
	/// Anota un grupo como cambiado y lo añade a la lista compacta. La lista
	/// puede tener entradas ya limpiadas; el consumidor comprueba
	/// `group_changed` y así no barre los 255 grupos en cada frame.
	void mark_changed(u16 g) noexcept {
		if (g >= kTileAnimationMaxGroups || m_changed[g] != 0u) return;
		m_changed[g] = 1u;
		m_changed_listed[g] = 1u;
		m_any_changed = true;
		++m_changed_count;
		if (m_changed_groups_count >= kTileAnimationMaxGroups) {
			u16 n = 0u;
			for (u16 i = 0u; i < m_changed_groups_count; ++i) {
				const u16 item = m_changed_groups[i];
				if (item < kTileAnimationMaxGroups && m_changed[item] != 0u &&
				    m_changed_listed[item] != 0u) {
					m_changed_groups[n++] = item;
				}
			}
			m_changed_groups_count = n;
		}
		if (m_changed_groups_count < kTileAnimationMaxGroups) {
			m_changed_groups[m_changed_groups_count++] = g;
		}
	}
	/// Inserta `group` en el bucket de vencimiento `bucket` (byte bajo del tick).
	void schedule(u16 group, u8 bucket) noexcept {
		m_link[group] = m_head[bucket];
		m_head[bucket] = group + 1u;
	}
	void clear_schedule() noexcept {
		for (u16 b = 0u; b < kTileAnimationBuckets; ++b) m_head[b] = 0u;
	}
	/// Anota la caja de pantalla de un segmento de BOB del anillo. `ring_y` es la
	/// linea del anillo; `m_display_offset` la convierte a pantalla con wrap.
	void mark_bob_screen(graphics::BlitJob& job, u16 ring_y, u16 first_row, u16 rows,
			     u16 ring_height, u16 target_height) const noexcept {
		s32 y = static_cast<s32>(ring_y) - static_cast<s32>(m_display_offset);
		if (y < 0) y += ring_height;
		y += first_row;
		job.bob = true;
		job.bob_top = y < target_height ? static_cast<u16>(y) : target_height;
		const s32 bottom = y + rows;
		job.bob_bottom = bottom < target_height ? static_cast<u16>(bottom) : target_height;
	}
	eng::util::Array<TileAnimationGroupView, kTileAnimationMaxGroups> m_group_storage {};
	eng::util::Array<TileAnimationCellView, kTileAnimationMaxCells> m_cell_storage {};
	eng::util::Array<TileAnimationLayerView, kTileAnimationMaxLayers> m_layer_storage {};
	eng::Span<const TileAnimationGroupView> m_groups {};
	eng::Span<const TileAnimationLayerView> m_layers {};
	eng::Span<const TileAnimationCellView> m_cells {};
	eng::ChipView<eng::PatternTag> m_sheet {}; // banco planar de frames (Chip)
	eng::ChipView<eng::MaskTag> m_masks {};    // banco 1bpp de máscaras (Chip)
	u16 m_frame_stride = 0u;
	u16 m_mask_stride = 0u;
	u16 m_display_offset = 0u; ///< origen del anillo en pantalla (caja de los BOBs)
	u8 m_planes = 0u;
	u16 m_tile = 16u;
	u32 m_tick = 0u;
	bool m_primed = false;
	u8 m_frame[kTileAnimationMaxGroups] {};
	mutable u8 m_changed[kTileAnimationMaxGroups] {};
	mutable bool m_any_changed = false;
	mutable u16 m_changed_count = 0u;
	u16 m_changed_groups[kTileAnimationMaxGroups] {};
	mutable u16 m_changed_groups_count = 0u;
	mutable u8 m_changed_listed[kTileAnimationMaxGroups] {};
	u8 m_group_layer[kTileAnimationMaxGroups] {};
	u16 m_priority_order[kTileAnimationMaxGroups] {};
	u8 m_layer_enabled[kTileAnimationMaxLayers] {};
	u16 m_head[kTileAnimationBuckets] {}; // grupo+1 por bucket de vencimiento
	u16 m_link[kTileAnimationMaxGroups] {}; // siguiente grupo del mismo bucket
	u16 m_test_cell = 0xffffu;
};

} // namespace eng::playfield
