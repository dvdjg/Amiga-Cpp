// HOST-514: colliders poligonales externos y broadphase por AABB.

#include <eng/level.hpp>
#include <eng/map/polygon_collision.hpp>

#include <cstdio>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	const eng::s16 square[] = {10, 10, 20, 10, 20, 20, 10, 20};
	const eng::map::CollisionPolygonView polygon {
		{eng::Span<const eng::s16> {square, 8u}}, 1u, 0u};
	eng::map::PolygonGrid grid;
	grid.build({&polygon, 1u});
	bool ok = check(grid.ready(), "rejilla poligonal lista");
	ok &= check(grid.solid_at({&polygon, 1u}, 15, 15), "punto dentro del cuadrado");
	ok &= check(!grid.solid_at({&polygon, 1u}, 25, 15), "punto fuera del cuadrado");
	ok &= check(grid.solid_at({&polygon, 1u}, 11, 19), "punto interior cerca del borde");

	const eng::s16 far[] = {5000, 5000, 5020, 5000, 5010, 5020};
	const eng::map::CollisionPolygonView far_polygon {
		{eng::Span<const eng::s16> {far, 6u}}, 1u, 0u};
	grid.build({&far_polygon, 1u});
	ok &= check(grid.solid_at({&far_polygon, 1u}, 5010, 5005), "polígono > 4096 px");

	eng::Level level;
	level.bind_polygons({&polygon, 1u});
	ok &= check(level.stats().polygons == 1u, "LevelStats.polygons");
	ok &= check(!level.rect_free(12, 12, 4u, 4u), "rect_free detecta el polígono");
	ok &= check(level.rect_free(30, 30, 4u, 4u), "rect_free deja libre fuera");

	eng::util::Array<eng::map::CollisionPolygonView, 257> too_many {};
	grid.build({too_many.data(), too_many.size()});
	ok &= check(!grid.ready(), "capacidad poligonal excedida");

	if (!ok) {
		std::printf("HOST-514 FALLO\n");
		return 1;
	}
	std::printf("HOST-514 OK: polígonos, AABB y rect_free.\n");
	return 0;
}
