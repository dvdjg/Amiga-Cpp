// HOST-509: invalidación de la caché de props estáticos por cámara/ring.
//
// No dibuja BOBs: valida la política que decide cuándo hay que repintar y que
// `invalidate()` fuerza el siguiente pase.

#include <eng/map/static_object_layer.hpp>

#include <cstdio>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	eng::graphics::MapSpriteView view {};
	view.viewport_x = 200;
	view.viewport_y = 50;
	view.map_width = 640;
	view.display_height = 288;
	view.viewport_w = 320;
	view.viewport_h = 208;
	view.target_width = 352;
	view.target_height = 288;
	view.ring_height = 288;

	eng::map::StaticObjectLayer layer;
	bool ok = check(layer.redraw_needed(view), "caché inicial vacía");
	ok &= check(eng::map::StaticObjectLayer::same_view(view, view),
		    "misma cámara/ring");
	eng::graphics::MapSpriteView moved = view;
	moved.viewport_x += 16;
	ok &= check(!eng::map::StaticObjectLayer::same_view(view, moved),
		    "cambio de cámara invalida");
	moved = view;
	moved.target_width += 16;
	ok &= check(!eng::map::StaticObjectLayer::same_view(view, moved),
		    "cambio de destino invalida");
	moved = view;
	moved.ring_height += 16;
	ok &= check(!eng::map::StaticObjectLayer::same_view(view, moved),
		    "cambio de anillo invalida");

	layer.invalidate();
	ok &= check(layer.redraw_needed(view), "invalidate fuerza repintado");

	if (!ok) {
		std::printf("HOST-509 FALLO\n");
		return 1;
	}
	std::printf("HOST-509 OK: invalidación de props por cámara/ring.\n");
	return 0;
}
