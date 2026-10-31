// HOST-510: proyección iso, inversa, picking de rombo y clave de profundidad.

#include <eng/map/iso.hpp>

#include <cstdio>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

template <class S>
bool check_scalar() {
	eng::map::IsoProjection<S> iso {};
	iso.origin_x = S{100};
	iso.origin_y = S{50};
	iso.half_width = S{16};
	iso.half_height = S{8};
	iso.elevation_step = S{4};

	S sx{}, sy{};
	iso.project(S{0}, S{0}, S{0}, sx, sy);
	if (!check(sx == S{100} && sy == S{50}, "origen (0,0)")) return false;
	iso.project(S{1}, S{0}, S{0}, sx, sy);
	if (!check(sx == S{116} && sy == S{58}, "(1,0)")) return false;
	iso.project(S{0}, S{1}, S{0}, sx, sy);
	if (!check(sx == S{84} && sy == S{58}, "(0,1)")) return false;
	iso.project(S{1}, S{1}, S{1}, sx, sy);
	if (!check(sx == S{100} && sy == S{62}, "(1,1) con elevación")) return false;

	S u{}, v{};
	if (!check(iso.unproject(S{116}, S{58}, S{0}, u, v), "inversa disponible")) return false;
	if (!check(u == S{1} && v == S{0}, "inversa (1,0)")) return false;
	if (!check(iso.pick_diamond(S{116}, S{58}, S{0}, u, v), "picking centro (1,0)")) return false;
	if (!check(u == S{1} && v == S{0}, "celda del centro")) return false;
	if (!check(iso.pick_diamond(S{100}, S{50}, S{0}, u, v) && u == S{0} && v == S{0},
		   "picking centro (0,0)")) return false;
	return true;
}

} // namespace

int main() {
	bool ok = true;
	ok &= check_scalar<eng::s32>();
	ok &= check_scalar<float>();

	eng::map::IsoDepthKey back {5, 0u, 9u};
	eng::map::IsoDepthKey front {6, 0u, 1u};
	eng::map::IsoDepthKey overlay {6, 1u, 0u};
	ok &= check(back < front, "profundidad u+v");
	ok &= check(front < overlay, "sublayer desempata");
	ok &= check(!(overlay < front), "orden antisimétrico");

	if (!ok) {
		std::printf("HOST-510 FALLO\n");
		return 1;
	}
	std::printf("HOST-510 OK: proyección iso, inversa, picking y profundidad.\n");
	return 0;
}
