#pragma once

/// \file tile_nav.hpp
/// Adaptador de navegacion sobre `map::TileCollisionView`: convierte la mascara de
/// colision en una rejilla transitable para `util::astar`/`reconstruct_path`, con
/// margen de agente en celdas (`agent_w` x `agent_h`). El resultado es una secuencia
/// de celdas (indices `Index`); el juego las convierte a pixeles de mundo y las sigue
/// con `KinematicBody`/`move_kinematic_axes`.
///
/// `W` debe ser potencia de dos y `W*H` debe caber en el indice con signo de `Index`
/// (mismas exigencias que `eng::util::pathfinding`); las celdas fuera del mapa no son
/// transitables. No posee el mapa ni reserva memoria: `came_from`, `g_score`, `closed`
/// y `out_path` los aporta el llamador.

#include <eng/ai/navigation/flow_field.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/pathfinding.hpp>
#include <eng/map/collision.hpp>

namespace eng::playfield {

/// Rejilla de navegación de gameplay sobre `map::TileCollisionView` (`W x H` celdas).
/// \tparam W ancho de la rejilla en celdas: **potencia de dos** (`static_assert`) para que el
///         índice sea `(ty << log2(W)) | tx`; el mapa enlazado puede ser más estrecho.
/// \tparam H alto de la rejilla en celdas; `W*H` debe caber en `Index` con signo.
/// \tparam Index tipo de índice de celda (por defecto `u16`; debe poder representar `W*H`).
/// \tparam Cost tipo de coste de `ai::compute_flow_field`/A* (por defecto `u16`; `Cost` grande
///         reserva valores altos para celdas no transitables).
template <eng::u16 W, eng::u16 H, class Index = eng::u16, class Cost = eng::u16>
struct TileNavGrid {
	static_assert(eng::util::has_single_bit(W), "TileNavGrid: W potencia de dos");
	static_assert(static_cast<eng::u32>(W) * H <= eng::util::signed_max<Index>,
		      "TileNavGrid: W*H debe caber en Index con signo");

	eng::map::TileCollisionView tiles {}; ///< máscara de colisión enlazada (no propietaria)
	eng::u8 agent_w = 1u; ///< ancho del agente en celdas (>=1)
	eng::u8 agent_h = 1u; ///< alto del agente en celdas (>=1)

	/// ¿La rejilla está utilizable? `tiles` válido, agente no vacío y el mapa enlazado no
	/// excede `W x H`.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return tiles.valid() && agent_w != 0u && agent_h != 0u &&
		       tiles.width() <= W && tiles.height() <= H;
	}

	/// `true` si la celda `(tx,ty)` y todo el rectangulo `agent_w x agent_h` que
	/// empezaria en ella caben en el mapa y no tocan ninguna celda solida.
	[[nodiscard]] constexpr bool cell_clear(eng::s32 tx, eng::s32 ty) const noexcept {
		if (!valid() || tx < 0 || ty < 0) return false;
		if (tx + agent_w > tiles.width() || ty + agent_h > tiles.height()) return false;
		for (eng::u8 dy = 0u; dy < agent_h; ++dy) {
			for (eng::u8 dx = 0u; dx < agent_w; ++dx) {
				if (tiles.solid_at(tx + dx, ty + dy)) return false;
			}
		}
		return true;
	}

	/// Indice de rejilla de una celda; `false` si `(tx,ty)` cae fuera de `W x H`.
	[[nodiscard]] constexpr bool index_of(eng::s32 tx, eng::s32 ty, Index& out) const noexcept {
		if (tx < 0 || ty < 0 || tx >= static_cast<eng::s32>(W) ||
		    ty >= static_cast<eng::s32>(H)) {
			return false;
		}
		constexpr eng::u16 kLog = static_cast<eng::u16>(eng::util::detail::log2_pow2(W));
		out = static_cast<Index>((static_cast<eng::u32>(ty) << kLog) | static_cast<eng::u32>(tx));
		return true;
	}

	/// ¿La celda con índice `idx` es transitable para el agente? Convierte el índice a
	/// `(tx, ty)` (máscara/desplazamiento, sin división) y aplica `cell_clear`.
	/// \param idx índice de celda en la rejilla lógica `W x H`.
	/// \return `true` si el rectángulo `agent_w x agent_h` cabe sin tocar sólidos.
	[[nodiscard]] constexpr bool walkable(Index idx) const noexcept {
		constexpr eng::u32 kMask = W - 1u;
		constexpr eng::u32 kLog = static_cast<eng::u32>(eng::util::detail::log2_pow2(W));
		const eng::s32 tx = static_cast<eng::s32>(static_cast<eng::u32>(idx) & kMask);
		const eng::s32 ty = static_cast<eng::s32>(static_cast<eng::u32>(idx) >> kLog);
		return cell_clear(tx, ty);
	}

	/// Busca ruta A* de `(sx,sy)` a `(gx,gy)` en celdas y la reconstruye en `out_path`
	/// (de salida a meta). `out_path` recibe indices `Index`; `came_from`/`g_score`/
	/// `closed` deben cubrir `W*H`. Devuelve el numero de celdas o 0 si no hay ruta.
	[[nodiscard]] constexpr eng::usize find_path(eng::s32 sx, eng::s32 sy, eng::s32 gx,
						     eng::s32 gy,
						     eng::Span<eng::util::make_signed_t<Index>> came_from,
						     eng::Span<Cost> g_score,
						     eng::Span<eng::u8> closed,
						     eng::Span<Index> out_path) const noexcept {
		Index start = 0;
		Index goal = 0;
		if (!index_of(sx, sy, start) || !index_of(gx, gy, goal)) return 0u;
		if (!walkable(start) || !walkable(goal)) return 0u;
		const auto walk = [this](Index i) { return walkable(i); };
		const auto cost = [](Index, Index) { return static_cast<Cost>(1u); };
		if (!eng::util::astar<W, H, Index, Cost>(start, goal, walk, cost, came_from,
							 g_score, closed)) {
			return 0u;
		}
		return eng::util::reconstruct_path<W, H, Index>(came_from, start, goal, out_path);
	}

	/// Coordenadas de celda de un indice (para convertir el camino a pixeles de mundo).
	[[nodiscard]] static constexpr eng::s32 cell_x(Index idx) noexcept {
		return static_cast<eng::s32>(static_cast<eng::u32>(idx) & (W - 1u));
	}
	[[nodiscard]] static constexpr eng::s32 cell_y(Index idx) noexcept {
		constexpr eng::u32 kLog = static_cast<eng::u32>(eng::util::detail::log2_pow2(W));
		return static_cast<eng::s32>(static_cast<eng::u32>(idx) >> kLog);
	}

	/// Centro en pixeles de mundo de la celda `idx` (para seguir caminos con una caja
	/// de agente colocada en la esquina superior izquierda de la celda).
	static constexpr void cell_center(Index idx, eng::u16 tile_w, eng::u16 tile_h,
					 eng::s16& out_x, eng::s16& out_y) noexcept {
		out_x = static_cast<eng::s16>(cell_x(idx) * tile_w + tile_w / 2u);
		out_y = static_cast<eng::s16>(cell_y(idx) * tile_h + tile_h / 2u);
	}

	/// Indice de la celda que contiene el pixel de mundo `(px,py)`.
	[[nodiscard]] constexpr bool index_at_pixel(eng::s32 px, eng::s32 py, eng::u16 tile_w,
						    eng::u16 tile_h, Index& out) const noexcept {
		if (tile_w == 0u || tile_h == 0u || px < 0 || py < 0) return false;
		return index_of(px / tile_w, py / tile_h, out);
	}

	/// Siguiente celda objetivo segun un campo de flujo (`build_flow`) desde `current`,
	/// expresada como esquina superior izquierda en pixeles de mundo. `false` si ya es
	/// meta o la direccion es `None`.
	[[nodiscard]] constexpr bool flow_target(Index current,
						 eng::Span<const eng::u8> direction,
						 eng::u16 tile_w, eng::u16 tile_h,
						 eng::s16& out_x, eng::s16& out_y) const noexcept {
		Index next = 0;
		if (!eng::ai::flow_next<W, Index>(direction, current, next) || !walkable(next)) {
			return false;
		}
		out_x = static_cast<eng::s16>(cell_x(next) * tile_w);
		out_y = static_cast<eng::s16>(cell_y(next) * tile_h);
		return true;
	}

	/// Construye un campo de flujo hacia `(goal_tx,goal_ty)` reutilizando
	/// `ai::compute_flow_field`: cada celda transitable cuesta 1 y las no transitables
	/// quedan bloqueadas. Varios agentes pueden seguirlo con `ai::flow_next`.
	[[nodiscard]] constexpr bool build_flow(eng::s32 goal_tx, eng::s32 goal_ty,
						eng::Span<Cost> integration,
						eng::Span<eng::u8> direction) const noexcept {
		Index goal = 0;
		if (!index_of(goal_tx, goal_ty, goal) || !walkable(goal)) return false;
		const Index goals[1] {goal};
		const auto terrain = [this](Index idx) {
			return walkable(idx) ? static_cast<Cost>(1u) : static_cast<Cost>(~Cost {0});
		};
		return eng::ai::compute_flow_field<W, H, Index, Cost>(
			eng::Span<const Index> {goals, 1u}, terrain, integration, direction);
	}
};

} // namespace eng::playfield
