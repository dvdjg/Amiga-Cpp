// ============================================================================
// Test HOST-556: Collision::overlap_x/y y resolve (AABB, vector mínimo)
// ============================================================================
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/contract/556_collision_resolve

#include <eng/api/game_api.hpp>

#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		++failures;
		std::printf("FAIL: %s\n", what);
	}
}

constexpr eng::Box B(eng::s16 x, eng::s16 y, eng::u16 w, eng::u16 h) { return eng::Box {x, y, w, h}; }

constexpr bool separated(const eng::Box& a, const eng::Box& b) {
	return !eng::Collision::overlaps(a, b);
}

} // namespace

int main() {
	using C = eng::Collision;

	// Sin solape / borde compartido.
	check(!C::overlaps(B(0, 0, 10, 10), B(10, 0, 10, 10)), "borde x no solapa");
	check(C::overlap_x(B(0, 0, 10, 10), B(10, 0, 10, 10)) == 0u, "overlap_x borde = 0");
	check(!C::resolve(B(0, 0, 10, 10), B(20, 0, 10, 10)).hit(), "sin solape no hay resolución");

	// 1 px de solape horizontal: aleja hacia la izquierda.
	{
		const eng::Box a = B(0, 0, 11, 10);
		const eng::Box b = B(10, 0, 10, 10);
		check(C::overlap_x(a, b) == 1u, "solape x de 1 px");
		check(C::overlap_y(a, b) == 10u, "solape y de 10 px");
		const auto r = C::resolve(a, b);
		check(r.hit() && r.axis == C::Axis::X && r.dx == -1 && r.dy == 0, "1 px a la izquierda -> dx=-1");
		check(separated(B(static_cast<eng::s16>(a.x + r.dx), a.y, a.w, a.h), b), "tras resolver no solapa");
	}

	// Solape vertical mínimo: jugador apoyado en suelo, cae desde arriba -> empuja hacia arriba.
	{
		const eng::Box player = B(20, 8, 8, 8); // x 20..27, y 8..15
		const eng::Box floor = B(0, 15, 40, 4); // y 15..18
		const auto r = C::resolve(player, floor);
		check(r.hit() && r.axis == C::Axis::Y && r.dx == 0 && r.dy == -1, "suelo: empuja arriba dy=-1");
		check(separated(B(player.x, static_cast<eng::s16>(player.y + r.dy), player.w, player.h), floor),
		      "tras separar del suelo no solapa");
	}

	// Solape horizontal predominantemente a la derecha: empuja a la derecha.
	{
		const eng::Box a = B(10, 10, 8, 8);
		const eng::Box b = B(0, 10, 12, 8); // b x 0..11, a x 10..17 -> a está a la derecha de b
		const auto r = C::resolve(a, b, C::Axis::X);
		check(r.hit() && r.axis == C::Axis::X && r.dx == 2 && r.dy == 0, "preferir X empuja a la derecha +2");
		check(separated(B(static_cast<eng::s16>(a.x + r.dx), a.y, a.w, a.h), b), "preferir X separa");
	}

	// Preferencia Y fuerza vertical aunque el solape X sea menor.
	{
		const eng::Box a = B(0, 0, 10, 10);
		const eng::Box b = B(9, 2, 10, 10); // ox=1, oy=8
		const auto r = C::resolve(a, b, C::Axis::Y);
		check(r.hit() && r.axis == C::Axis::Y && r.dy == -8, "preferir Y usa oy=8 con dy=-8");
	}

	// Empate de solapes sin preferencia: Y.
	{
		const eng::Box a = B(0, 0, 10, 10);
		const eng::Box b = B(8, 8, 10, 10); // ox=2, oy=2
		const auto r = C::resolve(a, b);
		check(r.hit() && r.axis == C::Axis::Y && r.dy == -2, "empate -> Y y arriba");
	}

	// Caja pequeña totalmente dentro de una grande: sale por el lado más cercano.
	{
		const eng::Box inner = B(3, 1, 2, 2);
		const eng::Box outer = B(0, 0, 20, 20);
		const auto r = C::resolve(inner, outer);
		check(r.hit(), "contenida tiene resolución");
		const eng::Box moved = B(static_cast<eng::s16>(inner.x + r.dx), static_cast<eng::s16>(inner.y + r.dy),
					 inner.w, inner.h);
		check(!C::overlaps(moved, outer), "contenida queda fuera tras resolver");
	}

	// Solo se tocan por esquina (borde exclusivo): no solapan.
	check(!C::overlaps(B(0, 0, 10, 10), B(10, 10, 10, 10)), "cajas tocándose por esquina no solapan");

	if (failures == 0) {
		std::printf("OK: Collision overlap_x/y y resolve (AABB) en límites\n");
	}
	return failures == 0 ? 0 : 1;
}
