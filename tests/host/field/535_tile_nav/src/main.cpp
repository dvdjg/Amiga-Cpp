// HOST-535: adaptador de navegacion por tiles (TileNavGrid) sobre TileCollisionView.
#include <cstdio>

#include <eng/field/tile_nav.hpp>
#include <eng/map/tile_flags.hpp>

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

constexpr eng::u16 W = 8u;
constexpr eng::u16 H = 8u;
constexpr eng::usize N = W * H;

bool path_adjacent(const eng::u16* path, eng::usize n) {
	for (eng::usize i = 1u; i < n; ++i) {
		const int ax = path[i - 1u] % W;
		const int ay = path[i - 1u] / W;
		const int bx = path[i] % W;
		const int by = path[i] / W;
		if ((ax - bx) * (ax - bx) + (ay - by) * (ay - by) != 1) return false;
	}
	return true;
}

} // namespace

int main() {
	std::printf("== HOST-535 tile_nav ==\n");
	eng::u8 cells[N] {};
	for (int y = 0; y <= 5; ++y) cells[y * W + 4] = 1u;
	eng::map::TileCollisionView view {};
	view.bind(eng::Span<const eng::u8> {cells, N}, W, H);

	eng::playfield::TileNavGrid<W, H> grid {};
	grid.tiles = view;
	grid.agent_w = 1u;
	grid.agent_h = 1u;
	check(grid.valid(), "nav: grid valido");
	check(grid.walkable(0u) && !grid.walkable(4u), "nav: transitable y muro");
	eng::u16 bad = 0u;
	check(!grid.index_of(-1, 0, bad) && !grid.index_of(8, 0, bad) &&
		      grid.index_of(7, 7, bad) && bad == 63u,
	      "nav: index_of y limites");

	static eng::s16 came_from[N] {};
	static eng::u16 g_score[N] {};
	static eng::u8 closed[N] {};
	static eng::u16 path[N] {};
	const eng::usize len = grid.find_path(
		0, 0, 7, 7, eng::Span<eng::s16> {came_from, N},
		eng::Span<eng::u16> {g_score, N}, eng::Span<eng::u8> {closed, N},
		eng::Span<eng::u16> {path, N});
	check(len >= 15u, "nav: A* rodea el muro");
	check(len != 0u && path[0] == 0u && path[len - 1u] == 63u &&
		      path_adjacent(path, len),
	      "nav: extremos y adyacencia del camino");
	check(grid.find_path(0, 0, 4, 0, eng::Span<eng::s16> {came_from, N},
			     eng::Span<eng::u16> {g_score, N}, eng::Span<eng::u8> {closed, N},
			     eng::Span<eng::u16> {path, N}) == 0u,
	      "nav: meta solida sin ruta");

	// Margen de agente 2x2: una celda pegada al muro deja de ser transitable.
	grid.agent_w = 2u;
	grid.agent_h = 2u;
	check(!grid.cell_clear(3, 0) && grid.cell_clear(2, 0) && !grid.cell_clear(7, 7),
	      "nav: margen 2x2 comprueba el bloque completo");
	const eng::usize wide_len = grid.find_path(
		0, 0, 6, 6, eng::Span<eng::s16> {came_from, N},
		eng::Span<eng::u16> {g_score, N}, eng::Span<eng::u8> {closed, N},
		eng::Span<eng::u16> {path, N});
	check(wide_len != 0u, "nav: ruta con agente 2x2 por el hueco inferior");
	bool all_clear = wide_len != 0u;
	for (eng::usize i = 0u; i < wide_len; ++i) {
		if (!grid.cell_clear(path[i] % W, path[i] / W)) all_clear = false;
	}
	check(all_clear, "nav: todas las celdas de la ruta respetan el margen");

	// Campo de flujo hacia la misma meta con el margen 2x2 activo.
	static eng::u16 flow_cost[N] {};
	static eng::u8 flow_dir[N] {};
	check(grid.build_flow(6, 6, eng::Span<eng::u16> {flow_cost, N},
			      eng::Span<eng::u8> {flow_dir, N}),
	      "nav: build_flow hacia meta transitable");
	constexpr eng::u16 kFlowGoal = 6u * W + 6u;
	eng::u16 cur = 0u;
	eng::u16 next = 0u;
	bool flow_ok = true;
	for (eng::u16 step = 0u; step < N; ++step) {
		if (cur == kFlowGoal) break;
		if (!eng::ai::flow_next<W, eng::u16>(eng::Span<const eng::u8> {flow_dir, N}, cur, next) ||
		    next >= N || flow_cost[next] >= flow_cost[cur]) {
			flow_ok = false;
			break;
		}
		cur = next;
	}
	check(flow_ok && cur == kFlowGoal, "nav: flow_next lleva al objetivo decreciendo coste");
	check(!grid.build_flow(4, 0, eng::Span<eng::u16> {flow_cost, N},
			       eng::Span<eng::u8> {flow_dir, N}),
	      "nav: build_flow rechaza meta bloqueada");

	// Flags semanticos de tile: solid/one-way/ladder/hazard no se mezclan con la ruta.
	eng::u8 flags[16] {};
	flags[0] = static_cast<eng::u8>(eng::map::TileFlag::Solid) |
		   static_cast<eng::u8>(eng::map::TileFlag::Hazard);
	flags[1] = static_cast<eng::u8>(eng::map::TileFlag::OneWay);
	flags[2] = static_cast<eng::u8>(eng::map::TileFlag::Ladder);
	eng::map::TileFlagView fv {};
	fv.bind(eng::Span<const eng::u8> {flags, 16u}, 4u, 4u);
	check(fv.valid() && fv.has(0, 0, eng::map::TileFlag::Solid) &&
		      fv.has(0, 0, eng::map::TileFlag::Hazard) &&
		      !fv.has(0, 0, eng::map::TileFlag::OneWay),
	      "flags: solid y hazard combinados");
	check(fv.has(1, 0, eng::map::TileFlag::OneWay) &&
		      fv.has(2, 0, eng::map::TileFlag::Ladder) &&
		      !fv.has(3, 0, eng::map::TileFlag::Solid),
	      "flags: consultas por bit");
	check(!fv.has(-1, 0, eng::map::TileFlag::Solid) && fv.flags_at(4, 0) == 0u,
	      "flags: fuera de rango es 0");

	if (g_fail == 0) {
		std::printf("HOST-535 OK: TileNavGrid (A*, margen de agente y limites).\n");
		return 0;
	}
	std::printf("HOST-535 FALLO: %d comprobacion(es)\n", g_fail);
	return 1;
}
