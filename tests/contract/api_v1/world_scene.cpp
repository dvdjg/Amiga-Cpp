// Ejemplo de contrato v0.1: mundo/tiles/cámara (`Tilemap`, `World`, `Camera`) y colisión de
// cajas (`Collision`, `Box`). Usa solo <eng/api/game_api.hpp>.
//
// Compilar/ejecutar: node tests/contract/api_v1/run.mjs

#include <cstdio>

#include <eng/api/game_api.hpp>

namespace {

/// Juego mínimo que ejercita el vocabulario de mundo/cámara/colisión.
struct WorldGame {
	eng::World world {};
	eng::Camera camera {};
	bool ok = false;

	void init(auto& app) {
		const eng::Tilemap map = app.assets().tileset("level1");
		(void)world.set_tilemap(map);
		world.camera().reset(eng::Box {0, 0, 640u, 480u}, 320u, 240u);
		world.camera().move_by(16, 0);
		world.camera().center_on(160u, 120u);
		world.camera().set_position(32u, 16u);
		world.camera().set_scroll_x(48u);
		world.camera().set_scroll_y(24u);
		world.camera().reset_ring(640u, 0u, 320u, 240u);
		(void)world.camera().scroll_x();
		(void)world.camera().scroll_y();
		(void)world.tilemap().valid();

		camera.reset(eng::Box {0, 0, 320u, 256u}, 320u, 256u);
		camera.move_by(8, 0);

		const eng::Box a {10, 10, 20u, 20u};
		const eng::Box b {20, 20, 20u, 20u};
		const bool overlap = eng::Collision::overlaps(a, b);
		const eng::Box hit = eng::Collision::intersect(a, b);
		const bool inside = eng::Collision::contains(a, 10, 10);
		ok = overlap && !hit.empty() && inside && a.right() == 29;
	}

	void update(auto&) { camera.move_by(1, 0); }
	void render(auto&) {}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.color_depth = 4u;
	WorldGame game {};
	const int rc = eng::run_game(game, display);
	if (rc != 0 || !game.ok) {
		std::printf("FAIL: contrato de mundo/camara/colision (rc=%d ok=%d)\n", rc,
			    game.ok ? 1 : 0);
		return 1;
	}
	std::printf("OK: contrato v0.1 mundo/camara/colision validados.\n");
	return 0;
}
