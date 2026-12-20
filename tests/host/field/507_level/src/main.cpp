// HOST-507: MapBundle v2, catálogo y fachada eng::Level.
//
// Construye un bundle v2 pequeño en memoria para validar la cabecera, el
// catálogo VisualId -> tile del banco, los nombres de capa, la cámara, los
// objetos y la consulta de colisión sin depender de assets externos.

#include <eng/level.hpp>
#include <eng/field/paged_level_presenter.hpp>
#include <eng/map/paged_layer_view.hpp>
#include <eng/map/tile_page_slots.hpp>
#include <eng/map/tile_page_fence.hpp>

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

// Header 56 B + LayerDesc 32 + palette 8 + cells 8 + catalog 8 + names 6
// + chunk de animación EANM.
void make_bundle(eng::u8* data) {
	for (eng::u16 i = 0u; i < 256u; ++i) data[i] = 0u;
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
	put32(data, 32u, 232u);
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

	// Chunk EANM en 118: 1 grupo, 1 capa de 2x2, 1 celda, tabla de celdas BE.
	data[118] = 'E'; data[119] = 'A'; data[120] = 'N'; data[121] = 'M';
	put16(data, 122u, 1u);      // versión
	put16(data, 124u, 1u);      // grupos
	put16(data, 126u, 1u);      // capas
	put16(data, 128u, 1u);      // celdas
	put32(data, 130u, 64u);     // frame_stride
	put32(data, 134u, 32u);     // mask_stride
	put16(data, 138u, 16u);     // tile
	data[140] = 2u;            // planos
	put32(data, 142u, 48u);     // grupos offset relativo
	put32(data, 146u, 88u);     // capas offset relativo
	put32(data, 150u, 100u);    // celdas offset relativo
	put32(data, 154u, 8u);      // bytes de mapas de capa
	put32(data, 158u, 1u);      // frame_count
	// Grupo en 166.
	put16(data, 166u, 0u);
	data[168] = 1u;
	put16(data, 170u, 0u);
	put16(data, 172u, 1u);
	data[174] = 1u;
	// Capa en 206: offset 224, 2x2, wrap 2x2.
	put32(data, 206u, 106u);
	put16(data, 210u, 2u);
	put16(data, 212u, 2u);
	put16(data, 214u, 2u);
	put16(data, 216u, 2u);
	// Celda en 218.
	put16(data, 218u, 0u);
	put16(data, 220u, 0u);
	data[222] = 0u;
	// Mapa BE en 224: grupo 1 en (0,0).
	put16(data, 224u, 1u);
	put16(data, 226u, 0u);
	put16(data, 228u, 0u);
	put16(data, 230u, 0u);
	put32(data, 48u, 118u);
	put32(data, 52u, 114u);
}

// Reubica el bundle v2 como v3 dejando EGMP vacío (offsets 56/60).
void make_v3_bundle(eng::u8* out) {
	eng::u8 v2[256] {};
	make_bundle(v2);
	for (eng::u16 i = 0u; i < 56u; ++i) out[i] = v2[i];
	out[5] = 3u;
	put32(out, 56u, 0u);
	put32(out, 60u, 0u);
	for (eng::u16 i = 56u; i < 88u; ++i) out[i + 8u] = v2[i];
	for (eng::u16 i = 88u; i < 96u; ++i) out[i + 8u] = v2[i];
	for (eng::u16 i = 96u; i < 104u; ++i) out[i + 8u] = v2[i];
	for (eng::u16 i = 104u; i < 112u; ++i) out[i + 8u] = v2[i];
	for (eng::u16 i = 112u; i < 118u; ++i) out[i + 8u] = v2[i];
	for (eng::u16 i = 118u; i < 232u; ++i) out[i + 8u] = v2[i];
	put32(out, 24u, 64u);
	put32(out, 28u, 96u);
	put32(out, 36u, 112u);
	put32(out, 40u, 120u);
	put32(out, 48u, 126u);
	put32(out, 84u, 104u);
}

// v3 con un EGMP mínimo: un objeto lógico Collider id 77; el resto de tablas vacío.
void make_v3_logic_bundle(eng::u8* out) {
	eng::u8 v2[256] {};
	make_bundle(v2);
	for (eng::u16 i = 0u; i < 56u; ++i) out[i] = v2[i];
	out[5] = 3u;
	put32(out, 56u, 0u);
	put32(out, 60u, 0u);
	for (eng::u16 i = 56u; i < 232u; ++i) out[i + 8u] = v2[i];
	put32(out, 24u, 64u);
	put32(out, 28u, 96u);
	put32(out, 36u, 112u);
	put32(out, 40u, 120u);
	put32(out, 48u, 126u);
	put32(out, 84u, 104u);
	// EGMP tras el chunk EANM (240): cabecera v3 (56 B) + un registro lógico (16 B).
	put32(out, 56u, 240u);
	put32(out, 60u, 72u);
	out[240] = 'E'; out[241] = 'G'; out[242] = 'M'; out[243] = 'P';
	put16(out, 244u, 3u);   // versión
	put16(out, 246u, 1u);   // logic_count
	put16(out, 248u, 0u);   // collision_width
	put16(out, 250u, 0u);   // collision_height
	put16(out, 252u, 0u);   // shape_count
	put16(out, 254u, 0u);   // wrap_x
	put16(out, 256u, 0u);   // wrap_y
	put32(out, 240u + 20u, 56u); // logic_at (relativo al chunk)
	put32(out, 240u + 24u, 72u); // cells_at
	put32(out, 240u + 28u, 72u); // shapes_at
	put32(out, 240u + 32u, 0u);  // objects_at
	put32(out, 240u + 36u, 0u);  // objects_bytes
	put32(out, 240u + 48u, 0u);  // polygons_at
	put32(out, 240u + 52u, 0u);  // polygons_bytes
	put16(out, 240u + 56u + 0u, 4u);   // x
	put16(out, 240u + 56u + 2u, 5u);   // y
	put16(out, 240u + 56u + 4u, 8u);   // w
	put16(out, 240u + 56u + 6u, 6u);   // h
	put16(out, 240u + 56u + 8u, 77u);  // id
	out[240u + 56u + 10u] = 0u;        // layer
	out[240u + 56u + 11u] = static_cast<eng::u8>(eng::map::MapObjectKind::Collider);
	out[240u + 56u + 12u] = 0u;        // flags
	put16(out, 240u + 56u + 14u, 0u);  // reserved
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
	using eng::map::MapLogicObjectView;
	using eng::map::MapLogicObjectsView;
	using eng::map::MapObjectView;
	using eng::map::MapObjectsView;
	using eng::map::TileCollisionView;

	eng::u8 bundle[256] {};
	make_bundle(bundle);
	bool ok = true;

	Level level;
	ok &= check(level.open({bundle, sizeof(bundle)}, {320u, 256u, true, false}),
		    "open v2");
	ok &= check(level.valid() && level.error() == LevelError::None, "estado válido");
	ok &= check(level.asset().version() == 2u, "version v2");
	ok &= check(level.asset().visual_count() == 4u, "visual_count");
	ok &= check(level.find_layer("baked") == 0u, "find_layer v2");
	ok &= check(level.layer_count() == 1u, "layer_count");
	const eng::Span<const eng::u8> layer_name = level.layer_name(0u);
	ok &= check(layer_name.size() == 5u && layer_name[0] == 'b' && layer_name[4] == 'd', "layer_name");
	ok &= check(eng::kLevelApiVersion == 1u, "api version");
	ok &= check(level.find_layer("missing") == eng::map::kInvalidMapLayer, "capa ausente");
	eng::u8 v3_bundle[240] {};
	make_v3_bundle(v3_bundle);
	eng::Level v3_level;
	ok &= check(v3_level.open({v3_bundle, sizeof(v3_bundle)}), "bundle v3");
	ok &= check(v3_level.find_layer("baked") == 0u, "find_layer v3");
	eng::u8 logic_bundle[320] {};
	make_v3_logic_bundle(logic_bundle);
	eng::Level logic_level;
	ok &= check(logic_level.open({logic_bundle, sizeof(logic_bundle)}), "bundle v3 con EGMP lógico");
	ok &= check(logic_level.has_gameplay() && logic_level.stats().logic_objects == 1u,
		    "EGMP lógico decodificado en open");
	ok &= check(logic_level.logic_objects().count_of(eng::map::MapObjectKind::Collider) == 1u &&
		    logic_level.logic_objects().find(77u).valid(),
		    "logic_objects disponible sin bind manual");
	eng::Level wrapped;
	eng::LevelOpenOptions wrap_options {};
	wrap_options.viewport_w = 16u;
	wrap_options.viewport_h = 16u;
	wrap_options.camera_wrap_y = true;
	ok &= check(wrapped.open({bundle, sizeof(bundle)}, wrap_options), "open wrap y");
	wrapped.camera().move_by(-10, 0);
	ok &= check(wrapped.camera().x() == 0u, "wrap y no envuelve x");
	wrapped.camera().move_by(0, -10);
	ok &= check(wrapped.camera().y() == 22u, "wrap y envuelve y");
	eng::map::MapObjectView one_object {};
	eng::LevelOpenOptions partial_options {};
	partial_options.object_storage = {&one_object, 1u};
	eng::Level partial_level;
	ok &= check(!partial_level.open({bundle, sizeof(bundle)}, partial_options), "arena de objetos parcial");
	ok &= check(partial_level.error() == LevelError::InvalidOptions, "error de arena parcial");
	wrapped.close();
	eng::map::TilePageCache slot_cache;
	slot_cache.configure(4u, 1u);
	eng::map::TilePageSlots slots;
	slots.configure(4u, 2u);
	ok &= check(slots.assign(slot_cache, 0u) == 0u, "slot 0");
	ok &= check(slots.assign(slot_cache, 1u) == 1u, "slot 1");
	slot_cache.pin(0u);
	ok &= check(slots.assign(slot_cache, 2u) == 1u, "LRU evita pin");
	ok &= check(slots.slot_of(0u) == 0u && slots.slot_of(1u) == eng::map::TilePageSlots::kNoSlot && slots.slot_of(2u) == 1u, "slots tras eviction");
	ok &= check(!slot_cache.ready(1u) && slots.evictions() == 1u && slots.assignments() == 3u &&
		    slots.last_evicted() == 1u, "eviction LRU sincroniza la caché lógica");
	slot_cache.unpin(0u);
	eng::map::TilePageFence fence {slot_cache};
	ok &= check(fence.pin(0u) && fence.holds(0u), "fence pinea página");
	ok &= check(slots.assign(slot_cache, 3u) == 1u, "fence bloquea eviction");
	fence.release();
	ok &= check(!slot_cache.pinned(0u), "fence libera pin");
	eng::map::TilePageCache paged_cache;
	paged_cache.configure(4u, 1u);
	eng::map::TilePageSlots paged_slots;
	paged_slots.configure(4u, 1u);
	paged_cache.evict(2u);
	const eng::map::PagedLayerView paged {level.asset(), 0u, paged_cache, paged_slots, 0x777u};
	ok &= check(paged.tile_at(0, 0) == 0x777u, "página ausente usa placeholder");
	paged_cache.complete(2u);
	(void)paged_slots.assign(paged_cache, 2u);
	ok &= check(paged.tile_at(0, 0) == 0u, "página lista resuelve slot");
	ok &= check(!wrapped.valid(), "close de nivel");
	ok &= check(level.has_animations() && level.animation().group_count() == 1u,
		    "chunk de animación");
	ok &= check(level.animation().layer(0u).cells_be.size() == 8u,
		    "mapa de celdas BE");
	ok &= check(level.stats().animation_groups == 1u && level.stats().animation_layers == 1u,
		    "stats de animación");
	eng::u8 anim_sheet[64] {};
	eng::u8 anim_masks[32] {};
	eng::playfield::TileAnimator animator;
	ok &= check(level.configure_animator(animator,
			eng::as_chip(eng::Pattern {anim_sheet, sizeof(anim_sheet)}),
			eng::as_chip(eng::MaskBytes {anim_masks, sizeof(anim_masks)})),
		    "configure_animator desde bundle");
	ok &= check(animator.configured() && animator.group_count() == 1u,
		    "animator configurado");
	ok &= check(eng::playfield::TileAnimator::cell_group(animator.layer(0u), 0, 0) == 1u,
		    "celda animada BE");
	ok &= check(level.configure_layers_from_animator(animator),
		    "capas vivas automáticas del animador");
	ok &= check(level.live_layer_count() == 1u && !level.has_occluders(),
		    "bindings Overlay automáticos");
	ok &= check(level.configure_layers_from_animator(animator, 0xffu, 0x01u) &&
		    level.live_layer_count() == 1u && level.has_occluders(),
		    "bindings Occluder automáticos desde occluder_mask");
	ok &= check(level.configure_layers_from_animator(animator, 0xffu, 0u) && !level.has_occluders(),
		    "máscara 0 vuelve a overlays sin occluders");

	const auto base = level.base();
	ok &= check(base.width == 2u && base.height == 2u, "geometría base");
	ok &= check(base.mode == eng::map::LayerMode::Baked, "modo base");
	ok &= check(base.visual_id_at(0, 0) == 1u, "VisualId crudo");
	ok &= check(base.tile_at(0, 0) == 2u, "catálogo resuelve tile físico");
	ok &= check(base.tile_at(1, 0) == 1u, "catálogo resuelve tile 2");
	ok &= check(base.tile_at(2, 0) == 2u, "wrap x del TileMap");
	ok &= check(level.tile_at(0u, 1, 0) == 1u, "Level::tile_at");
	ok &= check(level.visual_id_at(0u, 1, 0) == 2u, "Level::visual_id_at");
	const eng::map::CollisionShapeView shapes[] = {{0, 0, 2u, 2u, 1u, 0u}};
	level.bind_shapes({shapes, 1u});
	ok &= check(level.solid_at(20, 20, 1, 1), "colisión por shape");
	ok &= check(!level.solid_at(20, 20, 9, 9), "shape fuera");
	ok &= check(!level.rect_free(0, 0, 2u, 2u, 1u), "rect bloqueado por shape");
	ok &= check(level.rect_free(20, 20, 2u, 2u, 1u), "rect libre");
	ok &= check(!level.sweep_free(-2, 0, 2, 0, 2u, 2u, 1u), "sweep bloqueado");
	ok &= check(level.sweep_free(-20, 20, 20, 20, 2u, 2u, 4u), "sweep libre");
	eng::s32 move_x = -4, move_y = 0;
	ok &= check(!level.move_rect(move_x, move_y, 8, 0, 2u, 2u, 1u), "move_rect bloquea X");
	ok &= check(move_x == -4 && move_y == 0, "move_rect conserva X");
	ok &= check(level.move_rect(move_x, move_y, 0, 8, 2u, 2u, 1u), "move_rect permite Y");
	ok &= check(move_y == 8, "move_rect desliza Y");
	const MapLogicObjectView logic_objects[] = {
		{4, 5, 8u, 6u, 77u, 0u, eng::map::MapObjectKind::Collider, 0u, 0u}};
	const MapLogicObjectsView logic_view {{logic_objects, 1u}};
	level.bind_logic_objects(logic_view);
	ok &= check(level.stats().logic_objects == 1u &&
		    level.logic_objects().count_of(eng::map::MapObjectKind::Collider) == 1u,
		    "objetos lógicos");
	ok &= check(level.logic_objects().find(77u).valid(), "búsqueda de objeto lógico");
	ok &= check(level.stats().layers == 1u && level.stats().visual_ids == 4u,
		    "stats de bundle");
	ok &= check(level.camera().viewport().width == 320u, "cámara/viewport");
	ok &= check(level.pages().page_count() == 1u, "páginas residentes");
	ok &= check(level.pin_page(0u) && level.pages().pinned(0u), "pin de página");
	level.unpin_page(0u);
	ok &= check(!level.pages().pinned(0u), "unpin de página");
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Ready, "página ready");
	ok &= check(level.pages().evict(0u), "evict página no pinneada");
	ok &= check(level.pages().request(0u), "request página");
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Pending, "página pending");
	level.pages().complete(0u);
	ok &= check(level.pages().state(0u) == eng::map::TilePageState::Ready, "página completa");
	ok &= check(level.pin_page(0u) && !level.pages().evict(0u), "pin bloquea evict");
	level.unpin_page(0u);
	ok &= check(level.pages().evict_lru() == 0u, "LRU elige la única página");

	eng::u8 solid[] = {0u, 1u, 1u, 0u};
	TileCollisionView collision;
	collision.bind({solid, 4u}, 2u, 2u, 2u, 0u);
	level.bind_collision(collision);
	ok &= check(level.solid_at(1, 0), "colisión sólida");
	ok &= check(level.material_at(1, 0) == 1u && level.material_at(0, 0) == 0u, "material_at");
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

	eng::u8 bad[256] {};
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
