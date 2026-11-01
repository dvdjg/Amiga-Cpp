// HOST-513: broadphase ShapeGrid con 128 shapes y coordenadas grandes.

#include <eng/map/shape_grid.hpp>

#include <cstdio>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	eng::util::Array<eng::map::CollisionShapeView, eng::map::ShapeGrid::kMaxShapes> shapes {};
	for (eng::u16 i = 0u; i < shapes.size(); ++i) {
		shapes[i].x = static_cast<eng::s16>((i % 16u) * 300u);
		shapes[i].y = static_cast<eng::s16>((i / 16u) * 300u);
		shapes[i].w = 8u;
		shapes[i].h = 8u;
		shapes[i].material = 1u;
	}
	eng::map::ShapeGrid grid;
	grid.build(eng::Span<const eng::map::CollisionShapeView> {shapes.data(), shapes.size()});
	bool ok = check(grid.ready(), "rejilla lista con 128 shapes");
	ok &= check(grid.solid_at({shapes.data(), shapes.size()}, 4, 4), "hit shape 0");
	ok &= check(grid.solid_at({shapes.data(), shapes.size()}, 304, 304), "hit shape 17");
	ok &= check(!grid.solid_at({shapes.data(), shapes.size()}, 10, 10), "miss hueco");
	ok &= check(!grid.solid_at({shapes.data(), shapes.size()}, -1, 4), "coordenada negativa");

	// El hash debe cubrir mapas > 4096 px sin perder shapes.
	eng::util::Array<eng::map::CollisionShapeView, 3> far {};
	far[0].x = 5000; far[0].y = 5000; far[0].w = 8u; far[0].h = 8u; far[0].material = 1u;
	far[1].x = 9000; far[1].y = 100;  far[1].w = 8u; far[1].h = 8u; far[1].material = 1u;
	far[2].x = 12000; far[2].y = 7000; far[2].w = 8u; far[2].h = 8u; far[2].material = 1u;
	grid.build({far.data(), far.size()});
	ok &= check(grid.solid_at({far.data(), far.size()}, 5002, 5002), "hit lejano 5000");
	ok &= check(grid.solid_at({far.data(), far.size()}, 9002, 102), "hit lejano 9000");
	ok &= check(grid.solid_at({far.data(), far.size()}, 12002, 7002), "hit lejano 12000");

	eng::util::Array<eng::map::CollisionShapeView, 129> too_many {};
	grid.build({too_many.data(), too_many.size()});
	ok &= check(!grid.ready(), "capacidad excedida -> fallback lineal");
	ok &= check(!grid.solid_at({too_many.data(), too_many.size()}, 0, 0),
		    "no hay falsos positivos al desbordar");

	if (!ok) {
		std::printf("HOST-513 FALLO\n");
		return 1;
	}
	std::printf("HOST-513 OK: ShapeGrid con 128 shapes y hash > 4096 px.\n");
	return 0;
}
