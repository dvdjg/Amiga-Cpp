// HOST-524: cuerpo de plataformas reutilizable (saltos, gravedad, coyote y buffer).
#include <eng/scene/platformer.hpp>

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
using eng::scene::PlatformerBody;
using eng::scene::PlatformerStepResult;
using eng::scene::PlatformerTuning;

// Suelo simple: cualquier caja cuyo borde inferior supere 64 choca; y cajas fuera del mapa.
bool floor_only(eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
	if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
	return y + static_cast<eng::s32>(h) > 64;
}

void test_fall_and_land() {
	PlatformerTuning tuning {};
	PlatformerBody body {};
	body.x = 8;
	body.y = 40;
	bool landed = false;
	for (int i = 0; i < 30; ++i) {
		const PlatformerStepResult r = eng::scene::step_platformer(body, tuning, 0, false, floor_only);
		if (r.landed) landed = true;
	}
	check(landed, "caída: evento landed");
	check(body.y == 48, "caída: descansa sobre el suelo (y=48)");
	check(body.on_ground && body.vy == 0, "caída: on_ground y vy=0");
	const PlatformerStepResult rest =
		eng::scene::step_platformer(body, tuning, 0, false, floor_only);
	check(!rest.landed && body.on_ground && body.y == 48, "reposo: no vuelve a aterrizar");
}

void test_wall_and_walk() {
	PlatformerBody body {};
	body.x = 54;
	body.y = 48;
	body.on_ground = true;
	auto wall = [](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		if (x < 0 || x + static_cast<eng::s32>(w) > 96) return true;
		if (y + static_cast<eng::s32>(h) > 64) return true;
		return x + static_cast<eng::s32>(w) > 64;
	};
	const PlatformerTuning tuning {};
	const PlatformerStepResult r =
		eng::scene::step_platformer(body, tuning, 8, false, wall);
	check(r.hit_wall, "pared: bloquea el avance");
	check(body.x == 54, "pared: conserva x");
	body.x = 10;
	const PlatformerStepResult walked =
		eng::scene::step_platformer(body, tuning, 8, false, wall);
	check(!walked.hit_wall && body.x == 12, "caminar: satura a max_walk=2");
	check(body.on_ground, "caminar: sigue en suelo");
}

void test_jump_coyote_and_buffer() {
	PlatformerBody body {};
	body.x = 8;
	body.y = 48;
	body.on_ground = true;
	const PlatformerTuning tuning {};
	check(eng::scene::step_platformer(body, tuning, 0, true, floor_only).jumped,
	      "salto: pulsación en suelo salta");
	check(body.vy < 0 && !body.on_ground, "salto: vy negativa y fuera del suelo");
	const s16 y_after_jump = body.y;
	(void)eng::scene::step_platformer(body, tuning, 0, false, floor_only);
	check(body.y < y_after_jump, "salto: sube en el frame siguiente");

	// Coyote: cuerpo apoyado en una plataforma que termina en x=32, se sale y salta.
	auto ledge = [](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
		return x < 32 && y + static_cast<eng::s32>(h) > 64;
	};
	PlatformerBody coyote {};
	coyote.x = 30;
	coyote.y = 48;
	coyote.on_ground = true;
	(void)eng::scene::step_platformer(coyote, tuning, 0, false, ledge); // fija coyote
	(void)eng::scene::step_platformer(coyote, tuning, 2, false, ledge); // camina al borde
	check(coyote.coyote > 0u, "coyote: conserva gracia al dejar el borde");
	check(eng::scene::step_platformer(coyote, tuning, 0, true, ledge).jumped,
	      "coyote: permite saltar tras dejar el suelo");

	// Buffer: pulsa salto en el aire antes de aterrizar; al tocar suelo salta.
	PlatformerBody buffered {};
	buffered.x = 8;
	buffered.y = 40; // en el aire; cae con vy=0
	buffered.on_ground = false;
	check(!eng::scene::step_platformer(buffered, tuning, 0, true, floor_only).jumped,
	      "buffer: no salta en el aire");
	bool jumped_after_land = false;
	for (int i = 0; i < 8; ++i) {
		if (eng::scene::step_platformer(buffered, tuning, 0, false, floor_only).jumped) {
			jumped_after_land = true;
			break;
		}
	}
	check(jumped_after_land, "buffer: salta al aterrizar");
	check(buffered.vy < 0, "buffer: queda con vy de salto");
}

void test_ceiling() {
	auto room = [](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		if (x < 0 || y < 0 || x + static_cast<eng::s32>(w) > 96) return true;
		if (y + static_cast<eng::s32>(h) > 64) return true;
		return y < 40;
	};
	PlatformerBody body {};
	body.x = 8;
	body.y = 48;
	body.on_ground = true;
	const PlatformerTuning tuning {};
	check(eng::scene::step_platformer(body, tuning, 0, true, room).jumped,
	      "techo: salto válido");
	s16 min_y = body.y;
	for (int i = 0; i < 20; ++i) {
		(void)eng::scene::step_platformer(body, tuning, 0, false, room);
		if (body.y < min_y) min_y = body.y;
	}
	check(min_y >= 40 && body.y <= 48, "techo: no atraviesa el techo");
	check(body.vy >= 0, "techo: no mantiene impulso hacia arriba");
}

} // namespace

int main() {
	test_fall_and_land();
	test_wall_and_walk();
	test_jump_coyote_and_buffer();
	test_ceiling();
	if (g_fail == 0) {
		std::printf("HOST-524 OK: PlatformerBody (caída, pared, salto, coyote, buffer y techo).\n");
		return 0;
	}
	std::printf("HOST-524 FALLO: %d comprobación(es)\n", g_fail);
	return 1;
}
