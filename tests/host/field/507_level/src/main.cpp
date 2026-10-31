// HOST-507: MapBundle v2, catálogo y fachada eng::Level.
//
// Construye un bundle v2 pequeño en memoria para validar la cabecera, el
// catálogo VisualId -> tile del banco, los nombres de capa, la cámara, los
// objetos y la consulta de colisión sin depender de assets externos.

#include <eng/level.hpp>

#include <cstdio>

namespace {

void put16(eng::u8* data, eng::u32 at, eng::u16 value) {
	data[at] = static_cast<eng::u8>(value >> 8u);
	data[at + 1u] = static_cast<eng::u8>(value & 0xffu);
}

void put32(eng::u8* data, eng::u32 at, eng::u32 value) {
	data[at] = static_cast<eng::u8>(value >> 24u);
	data[at + 1u] = static_cast<eng::u8>((value >> 16u) & 0xffu);
	data[at + 2u] = static_cast<eng::u8>((value >> 8u) & 0xffu);
	data[at + 3u] = static_cast<eng::u8>(value & 0xffu);
}

// Header 56 B + LayerDesc 32 + palette 8 + cells 8 + catalog 8 + names 6.
void make_bundle(eng::u8* data) {
	for (eng::u16 i = 0u; i < 128u; ++i) data[i] = 0u;
	data[0] = 'E'; data[1] = 'M'; data[2] = 'A'; data[3] = 'P';
	put16(data, 4u, 2u);
	data[8] = 16u;
	data[9] = 16u;
	data[10] = 2u;
	put16(data, 12u, 1u);
	put16(data, 14u, 4u);
	put16(data, 16u, 4u);
	put16(data, 18u, 4u);
	put32(data, 20u, 100u);
	put32(data, 24u, 56u);
	put32(data, 28u, 88u);
	put32(data, 32u, 118u);
	put32(data, 36u, 104u);
	put32(data, 40u, 112u);
	put32(data, 44u, 6u);

	put16(data, 56u, 7u);       // id
	put16(data, 58u, 0u);       // Baked
	put16(data, 60u, 2u);       // width
	put16(data, 62u, 2u);       // height
	put16(data, 64u, 0u);       // origin_x
	put16(data, 66u, 0u);       // origin_y
	put16(data, 68u, 2u);       // wrap_x
	put16(data, 70u, 0u);       // wrap_y
	put16(data, 72u, 0xffffu);  // empty
	put32(data, 76u, 96u);      // cells offset
	put32(data, 80u, 8u);       // cells bytes
	put32(data, 84u, 0u);       // name offset

	put16(data, 88u, 0x0000u);
	put16(data, 90u, 0x0f00u);
	put16(data, 92u, 0x00f0u);
	put16(data, 94u, 0x000fu);
	put16(data, 96u, 1u);
	put16(data, 98u, 2u);
	put16(data, 100u, 0u);
	put16(data, 102u, 3u);
	put16(data, 104u, 3u);      // catálogo: visual 0 -> tile 3
	put16(data, 106u, 2u);      // visual 1 -> tile 2
	put16(data, 108u, 1u);      // visual 2 -> tile 1
	put16(data, 110u, 0u);      // visual 3 -> tile 0
	data[112] = 'b'; data[113] = 'a'; data[114] = 'k';
	data[115] = 'e'; data[116] = 'd'; data[117] = 0u;
}

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

struct MockScene {
	template <class Backend, class Saver>
	bool draw_animation_stack(Backend&, eng::graphics::FramePlan&,
				  const eng::playfield::TileLayerStack&, Saver&) { return true; }
	template <class Backend>
	bool draw_animation_occluders(Backend&, eng::graphics::FramePlan&,
				      const eng::playfield::TileLayerStack&,
				      eng::Span<const eng::graphics::DirtyRect>) { return true; }
};
struct MockBackend {};
struct MockSaver {};

int main() {
	using eng::Level;
	using eng::LevelError;
	using eng::map::MapObjectView;
	using eng::map::MapObjectsView;
	using eng::map::TileCollisionView;

	eng::u8 bundle[128] {};
	make_bundle(bundle);
	bool ok = true;

	Level level;
	ok &= check(level.open({bundle, sizeof(bundle)}, {320u, 256u, true, false}),
		    "open v2");
	ok &= check(level.valid() && level.error() == LevelError::None, "estado válido");
	ok &= check(level.asset().version() == 2u, "version v2");
	ok &= check(level.asset().visual_count() == 4u, "visual_count");
	ok &= check(level.find_layer("baked") == 0u, "find_layer v2");
	ok &= check(level.find_layer("missing") == eng::map::kInvalidMapLayer, "capa ausente");

	const auto base = level.base();
	ok &= check(base.width == 2u && base.height == 2u, "geometría base");
	ok &= check(base.mode == eng::map::LayerMode::Baked, "modo base");
	ok &= check(base.visual_id_at(0, 0) == 1u, "VisualId crudo");
	ok &= check(base.tile_at(0, 0) == 2u, "catálogo resuelve tile físico");
	ok &= check(base.tile_at(1, 0) == 1u, "catálogo resuelve tile 2");
	ok &= check(base.tile_at(2, 0) == 2u, "wrap x del TileMap");
	const eng::map::CollisionShapeView shapes[] = {{0, 0, 2u, 2u, 1u, 0u}};
	level.bind_shapes({shapes, 1u});
	ok &= check(level.solid_at(20, 20, 1, 1), "colisi?n por shape");
	ok &= check(!level.solid_at(20, 20, 9, 9), "shape fuera");
	ok &= check(level.stats().layers == 1u && level.stats().visual_ids == 4u,
		    "stats de bundle");
	ok &= check(level.camera().viewport().width == 320u, "cámara/viewport");
	ok &= check(level.pages().page_count() == 1u, "p?ginas residentes");
	ok &= check(level.pin_page(0u) && level.pages().pinned(0u), "pin de p?gina");
	level.unpin_page(0u);
	ok &= check(!level.pages().pinned(0u), "unpin de p?gina");
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Ready, "p?gina ready");
	ok &= check(level.pages().evict(0u), "evict p?gina no pinneada");
	ok &= check(level.pages().request(0u), "request p?gina");
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Pending, "p?gina pending");
	level.pages().complete(0u);
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Ready, "p?gina completa");
	ok &= check(level.pin_page(0u) && !level.pages().evict(0u), "pin bloquea evict");
	level.unpin_page(0u);
	ok &= check(level.pages().evict_lru() == 0u, "LRU elige la ?nica p?gina");

	eng::u8 solid[] = {0u, 1u, 1u, 0u};
	TileCollisionView collision;
	collision.bind({solid, 4u}, 2u, 2u, 2u, 0u);
	level.bind_collision(collision);
	ok &= check(level.solid_at(1, 0), "colisión sólida");
	ok &= check(!level.solid_at(0, 0), "colisión libre");
	ok &= check(level.solid_at(-1, 0), "colisión wrap x");

	MapObjectView object {};
	object.id = 9u;
	object.w = 16u;
	object.h = 16u;
	const MapObjectView objects[] = {object};
	MapObjectsView object_view {{objects, 1u}, {}, 1u};
	ok &= check(object_view.valid(), "objetos válidos");
	level.bind_objects(object_view);
	ok &= check(level.has_objects() && level.stats().objects == 1u,
		    "objetos en Level");
	ok &= check(level.objects().count_of(eng::map::MapObjectKind::Foreground) == 1u,
		    "tipos de objeto");

	const eng::playfield::TileLayerBinding layers[] = {
		{0u, eng::playfield::TileLayerMode::Overlay, false, 0u},
		{1u, eng::playfield::TileLayerMode::Occluder, false, 0u},
	};
	level.configure_layers({layers, 2u});
	ok &= check(level.layer_stack().configured(), "pila de capas ligada");
	ok &= check(level.live_layer_count() == 2u, "capas vivas");
	ok &= check(level.has_occluders(), "occluder declarado");

	struct MockBackend {};
	struct MockSaver {};
	MockScene presenter;
	MockBackend mock_backend;
	MockSaver mock_saver;
	eng::graphics::FramePlan frame_plan;
	ok &= check(level.present_live_layers(mock_backend, presenter, frame_plan, mock_saver),
		    "present_live_layers");
	ok &= check(level.after_actors(presenter, mock_backend, frame_plan, {}),
		    "after_actors");

	eng::u8 bad[128] {};
	make_bundle(bad);
	bad[0] = 'X';
	Level invalid;
	ok &= check(!invalid.open({bad, sizeof(bad)}), "magic inválido");
	ok &= check(invalid.error() == LevelError::InvalidBundle, "error de magic");

	if (!ok) {
		std::printf("HOST-507 FALLO\n");
		return 1;
	}
	std::printf("HOST-507 OK: MapBundle v2, catálogo, Level y colisión validados.\n");
	return 0;
}
