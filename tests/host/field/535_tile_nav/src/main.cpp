// HOST-535: adaptador de navegacion por tiles (TileNavGrid) sobre TileCollisionView.
#include <cstdio>

#include <eng/field/tile_nav.hpp>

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

	if (g_fail == 0) {
		std::printf("HOST-535 OK: TileNavGrid (A*, margen de agente y limites).\n");
		return 0;
	}
	std::printf("HOST-535 FALLO: %d comprobacion(es)\n", g_fail);
	return 1;
}
