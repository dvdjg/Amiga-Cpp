// HOST-519: un MapSprite puede entrar/salir parcialmente por el borde visible.

#include <cstdio>

#include <eng/graphics/map_sprite.hpp>

namespace {

using eng::graphics::MapSpriteView;
using eng::graphics::place_map_sprite;

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	MapSpriteView view {};
	view.viewport_x = 0;
	view.viewport_y = 0;
	view.map_width = 640u;
	view.display_height = 288u;
	view.viewport_w = 320u;
	view.viewport_h = 208u;
	view.target_width = 640u;
	view.target_height = 288u;
	view.ring_height = 288u;

	const auto full = place_map_sprite(100, 80, 32u, 32u, view);
	if (!check(full.visible, "sprite completo visible")) return 1;
	if (!check(full.target_fits, "sprite completo cabe en destino")) return 1;

	const auto right_entry = place_map_sprite(310, 80, 32u, 32u, view);
	if (!check(right_entry.visible, "sprite parcial derecho visible")) return 1;
	if (!check(right_entry.target_fits, "sprite parcial derecho cabe en destino")) return 1;

	const auto out_right = place_map_sprite(337, 80, 32u, 32u, view);
	if (!check(!out_right.visible, "sprite fuera por la derecha no visible")) return 1;

	const auto bottom_entry = place_map_sprite(100, 200, 32u, 32u, view);
	if (!check(bottom_entry.visible, "sprite parcial inferior visible")) return 1;

	const auto out_bottom = place_map_sprite(100, 208, 32u, 32u, view);
	if (!check(!out_bottom.visible, "sprite fuera por abajo no visible")) return 1;

	std::printf("HOST-519 OK: MapSprite visible con solape parcial.\n");
	return 0;
}
