// HOST-524: componentes reutilizables de movimiento y tiempo (KinematicBody,
// ActionBuffer, FrameTimer) + receta de plataformas compuesta en el consumidor.
#include <eng/core/util/action_buffer.hpp>
#include <eng/core/util/frame_timer.hpp>
#include <eng/field/tile_box_query.hpp>
#include <eng/scene/kinematic.hpp>
#include <eng/scene/moving_platform.hpp>

#include <cstdio>

namespace {

int g_fail = 0;

void check(bool condition, const char* what) {
	if (!condition) {
		std::printf("FALLO: %s\n", what);
		++g_fail;
	}
}

using eng::s16;
using eng::u16;
using eng::u8;
using eng::scene::KinematicBody;
using eng::scene::move_kinematic;

bool floor_only(eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
	if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
	return y + static_cast<eng::s32>(h) > 64;
}

void test_kinematic_generic() {
	// Movimiento libre diagonal (top-down / shooter): no hay gravedad ni suelo.
	KinematicBody free {.x = 10, .y = 10};
	free.vx = 2;
	free.vy = 2;
	const auto moved = move_kinematic(free, [](eng::s32, eng::s32, eng::u16, eng::u16) { return false; });
	check(moved.moved_x == 2 && moved.moved_y == 2 && free.x == 12 && free.y == 12,
	      "genérico: movimiento diagonal libre");
	check(moved.contacts == 0u, "genérico: sin contactos en campo abierto");

	// Pared a la derecha tras N px; el cuerpo frena exactamente al contacto.
	auto wall = [](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
		if (y + static_cast<eng::s32>(h) > 64) return true;
		return x + static_cast<eng::s32>(w) > 64;
	};
	KinematicBody body {.x = 40, .y = 48};
	body.vx = 10;
	const auto hit = move_kinematic(body, wall);
	check(body.x == 48 && hit.moved_x == 8, "genérico: frena en pared sin atravesarla");
	check(body.vx == 0 && eng::scene::has_contact(body.contacts, eng::scene::contact_right),
	      "genérico: velocidad X anulada y contacto derecho");
	check(eng::scene::probe_contact(body, eng::scene::contact_down, wall) &&
	      eng::scene::has_contact(body.contacts, eng::scene::contact_down),
	      "genérico: probe_contact sondea apoyo inferior");

	KinematicBody fall {.x = 8, .y = 40};
	fall.vy = 20;
	const auto landed = move_kinematic(fall, wall);
	check(fall.y == 48 && landed.moved_y == 8 && fall.vy == 0 &&
	      eng::scene::has_contact(fall.contacts, eng::scene::contact_down),
	      "genérico: cae y frena en el suelo");
}

void test_action_buffer_and_timer() {
	eng::util::ActionBuffer<3> actions;
	actions.press(1u, 2u);
	check(actions.available(1u), "action buffer: pulsación viva");
	actions.tick();
	check(actions.available(1u), "action buffer: segundo frame vivo");
	actions.tick();
	check(!actions.available(1u), "action buffer: caduca");
	actions.press(1u, 3u);
	actions.press(1u, 0u);
	check(actions.consume(1u) && !actions.available(1u), "action buffer: consume una vez");
	actions.press(7u, 2u);
	check(!actions.available(7u), "action buffer: ignora id fuera de capacidad");

	eng::util::FrameTimer timer;
	check(!timer.active(), "frame timer: inactivo");
	timer.start(2u);
	timer.tick();
	check(timer.active(), "frame timer: activo tras tick");
	check(timer.consume() && !timer.active(), "frame timer: consume");
}

struct SolidoPrueba {
	bool fixture_32 = false;
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept {
		return tx == (fixture_32 ? 1 : 2) || ty == 1;
	}
};

void test_tile_box_query() {
	using Q16 = eng::playfield::TileBoxQuery<SolidoPrueba, 16u, 16u>;
	constexpr Q16 q {.solid_tile = SolidoPrueba {}, .world_w = 64, .world_h = 64};
	check(!q(0, 0, 16, 16), "tile query: celda libre");
	check(q(32, 0, 8, 8), "tile query: sólido por X");
	check(q(0, 16, 8, 8), "tile query: sólido por Y");
	check(q(8, 0, 40, 8), "tile query: caja que cruza celdas");
	check(q(-1, 0, 8, 8) && q(57, 0, 8, 8), "tile query: límites del mundo sólidos");
	check(!q(56, 2, 8, 8), "tile query: borde interior libre");
	check(!q(0, 0, 0, 8), "tile query: caja vacía libre");
	using Q32 = eng::playfield::TileBoxQuery<SolidoPrueba, 32u, 32u>;
	constexpr Q32 q32 {.solid_tile = SolidoPrueba {.fixture_32 = true}, .world_w = 128, .world_h = 128};
	check(q32(32, 0, 8, 8) && !q32(0, 0, 8, 8), "tile query: tiles de 32 px");
}

/// Receta de juego: gravedad/salto/coyote/buffer se componen en el consumidor con
/// las tres piezas reutilizables; ninguna de ellas conoce "plataformas".
struct PlayerRecipe {
	KinematicBody body {.x = 8, .y = 40};
	eng::util::ActionBuffer<2> actions;
	eng::util::FrameTimer coyote;
	static constexpr eng::u8 kActionJump = 0u;
	static constexpr eng::s16 kGravity = 1;
	static constexpr eng::s16 kJump = -8;
	static constexpr eng::s16 kMaxFall = 8;
	static constexpr eng::u16 kCoyoteFrames = 4u;
	static constexpr eng::u16 kJumpBufferFrames = 4u;
	static constexpr eng::s16 kMaxWalk = 2;

	template <class Solid>
	bool step(s16 move_x, bool jump_pressed, const Solid& solid) {
		if (jump_pressed) actions.press(kActionJump, static_cast<eng::u8>(kJumpBufferFrames));
		const bool grounded = eng::scene::has_contact(body.contacts, eng::scene::contact_down);
		if (grounded) coyote.start(kCoyoteFrames); else coyote.tick();
		bool jumped = false;
		if (actions.available(kActionJump) && (grounded || coyote.active())) {
			if (actions.consume(kActionJump)) {
				body.vy = kJump;
				coyote.clear();
				body.contacts &= static_cast<eng::u8>(~eng::scene::contact_down);
				jumped = true;
			}
		}
		body.vx = move_x;
		if (body.vx > kMaxWalk) body.vx = kMaxWalk;
		if (body.vx < -kMaxWalk) body.vx = -kMaxWalk;
		body.vy += kGravity;
		if (body.vy > kMaxFall) body.vy = kMaxFall;
		(void)move_kinematic(body, solid);
		if (!jumped && actions.available(kActionJump) &&
		    eng::scene::has_contact(body.contacts, eng::scene::contact_down)) {
			(void)actions.consume(kActionJump);
			body.vy = kJump;
			body.contacts &= static_cast<eng::u8>(~eng::scene::contact_down);
			jumped = true;
		}
		actions.tick();
		return jumped;
	}
};

void test_platform_recipe() {
	PlayerRecipe player;
	// Cae y aterriza; luego salta con buffer/coyote usando las piezas genéricas.
	bool landed = false;
	for (int i = 0; i < 20; ++i) {
		(void)player.step(0, false, floor_only);
		if (eng::scene::has_contact(player.body.contacts, eng::scene::contact_down)) landed = true;
	}
	check(landed && player.body.y == 48, "receta: cae y aterriza");
	check(player.step(0, true, floor_only) && player.body.vy < 0,
	      "receta: salto desde suelo con ActionBuffer/FrameTimer");
	check(player.body.y < 48, "receta: asciende tras salto");
	// Buffer: pulsación en el aire; al caer y tocar suelo se consume en el siguiente paso.
	PlayerRecipe buffer;
	buffer.body.y = 40;
	check(!buffer.step(0, true, floor_only), "receta: buffer no salta en el aire");
	bool jumped = false;
	for (int i = 0; i < 10 && !jumped; ++i) jumped = buffer.step(0, false, floor_only);
	check(jumped, "receta: buffer de salto se consume al aterrizar");
	// Pared: el cuerpo frena y marca contacto derecho.
	PlayerRecipe wall;
	wall.body.x = 48;
	wall.body.y = 48;
	auto wall_query = [](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
		if (y + static_cast<eng::s32>(h) > 64) return true;
		return x + static_cast<eng::s32>(w) > 64;
	};
	(void)wall.step(2, false, wall_query);
	check(wall.body.x == 48, "receta: no atraviesa pared");
}

struct FloorTiles {
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept {
		if (tx < 0 || tx >= 4 || ty < 0 || ty >= 5) return true;
		return ty >= 4;
	}
};

struct OneWayTiles {
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept {
		return ty == 2 && tx >= 1 && tx <= 2;
	}
};

void test_one_way_platforms() {
	using SolidQ = eng::playfield::TileBoxQuery<FloorTiles, 16u, 16u>;
	using OneWayQ = eng::playfield::OneWayTileQuery<OneWayTiles, 16u, 16u>;
	constexpr SolidQ solid {.solid_tile = FloorTiles {}, .world_w = 64, .world_h = 80};
	constexpr OneWayQ one_way {.one_way = OneWayTiles {}, .world_w = 64, .world_h = 80};
	const auto solid_x = [&](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		return solid(x, y, w, h);
	};
	const auto solid_y = [&](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h, eng::s16 old_y) {
		return solid(x, y, w, h) || one_way(x, y, w, h, old_y);
	};

	// Cae desde arriba y aterriza sobre la plataforma semisolida (top y=32), no en el suelo.
	KinematicBody top {.x = 24, .y = 8};
	top.vy = 16;
	const auto landed = eng::scene::move_kinematic_axes(top, solid_x, solid_y);
	check(top.y == 16 && landed.moved_y == 8 && top.vy == 0 &&
		      eng::scene::has_contact(top.contacts, eng::scene::contact_down),
	      "one-way: aterriza sobre la plataforma desde arriba");

	// Saltar hacia arriba la atraviesa.
	KinematicBody jump {.x = 24, .y = 16};
	jump.vy = -8;
	const auto up = eng::scene::move_kinematic_axes(jump, solid_x, solid_y);
	check(jump.y == 8 && up.moved_y == -8 &&
		      !eng::scene::has_contact(jump.contacts, eng::scene::contact_up),
	      "one-way: subir la atraviesa");

	// Desde abajo se sube a traves de ella y luego se cae al suelo solido (y=48, top 64).
	KinematicBody below {.x = 24, .y = 48};
	below.vy = -8;
	(void)eng::scene::move_kinematic_axes(below, solid_x, solid_y);
	check(below.y == 40, "one-way: asciende desde abajo");
	below.vy = 12;
	(void)eng::scene::move_kinematic_axes(below, solid_x, solid_y);
	check(below.y == 48 && eng::scene::has_contact(below.contacts, eng::scene::contact_down),
	      "one-way: desde abajo cae hasta el suelo solido");

	// En horizontal la plataforma no bloquea: solid_x no consulta one-way.
	KinematicBody across {.x = 0, .y = 24};
	across.vx = 20;
	const auto side = eng::scene::move_kinematic_axes(across, solid_x, solid_y);
	check(across.x == 20 && side.moved_x == 20 && side.contacts == 0u,
	      "one-way: no bloquea el movimiento horizontal");
}

void test_moving_platform() {
	eng::scene::MovingPlatform p {.x = 0, .y = 48, .w = 32u, .h = 8u, .vx = 3,
				      .min_x = -4, .max_x = 8, .min_y = 48, .max_y = 48};
	const auto s1 = p.step();
	check(s1.dx == 3 && p.x == 3 && p.vx == 3, "plataforma: avance libre");
	const auto s2 = p.step();
	check(s2.dx == 3 && p.x == 6, "plataforma: segundo avance");
	const auto s3 = p.step();
	check(s3.dx == 2 && p.x == 8 && p.vx == -3, "plataforma: recorta y rebota en max_x");
	const auto s4 = p.step();
	check(s4.dx == -3 && p.x == 5, "plataforma: vuelve hacia la izquierda");
	check(eng::scene::platform_solid_at(p, 6, 48, 16, 16) &&
		      !eng::scene::platform_solid_at(p, 40, 48, 16, 16),
	      "plataforma: consulta solida AABB");
	// Jinete: el cuerpo apoyado recibe el desplazamiento real de la plataforma.
	KinematicBody rider {.x = 7, .y = 32};
	check(p.overlaps(rider.x, rider.y + rider.h, rider.w, 1u),
	      "plataforma: detecta apoyo encima");
	rider.x = static_cast<s16>(rider.x + s4.dx);
	check(rider.x == 4, "plataforma: arrastra al jinete con dx real");
}

} // namespace

int main() {
	test_kinematic_generic();
	test_action_buffer_and_timer();
	test_tile_box_query();
	test_platform_recipe();
	test_one_way_platforms();
	test_moving_platform();
	if (g_fail == 0) {
		std::printf("HOST-524 OK: KinematicBody, ActionBuffer, FrameTimer y receta de plataformas.\n");
		return 0;
	}
	std::printf("HOST-524 FALLO: %d comprobación(es)\n", g_fail);
	return 1;
}
