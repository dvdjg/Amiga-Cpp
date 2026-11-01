// HOST-511: chunk EGMP de gameplay (objetos lógicos, colisión y shapes).

#include <eng/map/gameplay.hpp>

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

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	eng::u8 chunk[160] {};
	chunk[0] = 'E'; chunk[1] = 'G'; chunk[2] = 'M'; chunk[3] = 'P';
	put16(chunk, 4u, eng::map::kGameplayChunkVersion);
	put16(chunk, 6u, 1u);  // logic
	put16(chunk, 8u, 2u);  // width
	put16(chunk, 10u, 2u); // height
	put16(chunk, 12u, 1u); // shapes
	put16(chunk, 14u, 2u); // wrap_x
	put16(chunk, 16u, 2u); // wrap_y
	put32(chunk, 20u, 40u);
	put32(chunk, 24u, 56u);
	put32(chunk, 28u, 60u);
	// Objeto: x=4,y=5,w=8,h=6,id=77,layer=0,kind=Collider.
	put16(chunk, 40u, 4u);
	put16(chunk, 42u, 5u);
	put16(chunk, 44u, 8u);
	put16(chunk, 46u, 6u);
	put16(chunk, 48u, 77u);
	chunk[50u] = 0u;
	chunk[51u] = static_cast<eng::u8>(eng::map::MapObjectKind::Collider);
	chunk[52u] = 0u;
	// Celdas 2x2: [0,1;0,1].
	chunk[56u] = 0u; chunk[57u] = 1u; chunk[58u] = 0u; chunk[59u] = 1u;
	// Shape 0,0 2x2 material 1.
	put16(chunk, 60u, 0u);
	put16(chunk, 62u, 0u);
	put16(chunk, 64u, 2u);
	put16(chunk, 66u, 2u);
	chunk[68u] = 1u;
	// EOBJ embebido tras las shapes: metadatos de un objeto y su imagen.
	const eng::u32 objAt = 70u;
	chunk[objAt + 0u] = 'E'; chunk[objAt + 1u] = 'O';
	chunk[objAt + 2u] = 'B'; chunk[objAt + 3u] = 'J';
	put16(chunk, objAt + 4u, eng::map::kObjectChunkVersion);
	put16(chunk, objAt + 6u, 1u);  // objetos
	put16(chunk, objAt + 8u, 1u);  // imágenes
	put16(chunk, objAt + 10u, 1u); // animaciones
	put16(chunk, objAt + 12u, 1u); // foreground
	put32(chunk, objAt + 16u, 40u);
	put32(chunk, objAt + 20u, 56u);
	put32(chunk, objAt + 24u, 72u);
	put32(chunk, objAt + 28u, 84u);
	put32(chunk, objAt + 32u, 88u);
	// Objeto: x=10,y=20,pie=40,w=16,h=20,id=5,imagen=0,foreground/base.
	put16(chunk, objAt + 40u, 10u);
	put16(chunk, objAt + 42u, 20u);
	put16(chunk, objAt + 44u, 40u);
	put16(chunk, objAt + 46u, 16u);
	put16(chunk, objAt + 48u, 20u);
	put16(chunk, objAt + 50u, 5u);
	put16(chunk, objAt + 52u, 0u);
	chunk[objAt + 54u] = 0u;
	chunk[objAt + 55u] = 0u;
	// Imagen: sheet=2, mask=9, 16x20, row_words=2.
	put32(chunk, objAt + 56u, 2u);
	put32(chunk, objAt + 60u, 9u);
	put16(chunk, objAt + 64u, 16u);
	put16(chunk, objAt + 66u, 20u);
	put16(chunk, objAt + 68u, 2u);
	// Animación: stride=40, 1 frame, duración 2.
	put16(chunk, objAt + 72u, 40u);
	chunk[objAt + 74u] = 1u;
	chunk[objAt + 76u] = 2u;
	put32(chunk, objAt + 84u, 3u); // offset de pares
	put32(chunk, 32u, objAt);
	put32(chunk, 36u, 88u);

	const eng::map::MapGameplayView view {{chunk, sizeof(chunk)}};
	bool ok = check(view.valid(), "chunk válido");
	ok &= check(view.logic_count() == 1u && view.collision_width() == 2u &&
			    view.collision_height() == 2u && view.shape_count() == 1u,
		    "conteos");
	const eng::map::MapLogicObjectView logic = view.logic_object(0u);
	ok &= check(logic.id == 77u && logic.kind == eng::map::MapObjectKind::Collider,
		    "objeto lógico");
	const eng::map::TileCollisionView collision = view.collision();
	ok &= check(collision.solid_at(1, 0) && !collision.solid_at(0, 0),
		    "máscara de colisión");
	ok &= check(view.shape_solid_at(1, 1) && !view.shape_solid_at(3, 1),
		    "shape rectangular");
	const eng::map::CollisionShapeView shape = view.shape(0u);
	ok &= check(shape.w == 2u && shape.h == 2u && shape.material == 1u,
		    "shape empaquetada");
	const eng::map::MapObjectTableView table {view.object_chunk()};
	ok &= check(table.valid(), "EOBJ válido");
	ok &= check(table.object_count() == 1u && table.image_count() == 1u &&
		    table.animation_count() == 1u && table.foreground_count() == 1u,
		    "conteos EOBJ");
	const eng::map::MapObjectView object = table.object(0u);
	ok &= check(object.id == 5u && object.foot_y == 40 && object.image == 0u,
		    "objeto de arte");
	const eng::map::MapObjectImageView image = table.image(0u);
	ok &= check(image.sheet_word_offset == 2u && image.mask_word_offset == 9u &&
		    image.row_words == 2u, "imagen de objeto");
	const eng::map::MapObjectAnimationView animation = table.animation(0u);
	ok &= check(animation.frame_stride_words == 40u && animation.frame_count == 1u &&
		    animation.durations[0] == 2u, "animación de objeto");
	ok &= check(table.pair_word_offset(0u) == 3u, "offset de pares");

	eng::map::MapGameplayView truncated {{chunk, 20u}};
	ok &= check(!truncated.valid(), "rechaza chunk truncado");

	// EGMP v2: metadatos de sombra sin EOBJ ni shapes.
	eng::u8 shadow_chunk[48] {};
	shadow_chunk[0] = 'E'; shadow_chunk[1] = 'G'; shadow_chunk[2] = 'M'; shadow_chunk[3] = 'P';
	put16(shadow_chunk, 4u, eng::map::kGameplayChunkVersionV2);
	put16(shadow_chunk, 40u, 640u);
	put16(shadow_chunk, 42u, 640u);
	put16(shadow_chunk, 44u, 80u);
	put16(shadow_chunk, 46u, 128u);
	put32(shadow_chunk, 20u, 48u);
	put32(shadow_chunk, 24u, 48u);
	put32(shadow_chunk, 28u, 48u);
	const eng::map::MapGameplayView shadow_view {{shadow_chunk, sizeof(shadow_chunk)}};
	ok &= check(shadow_view.valid(), "EGMP v2 válido");
	ok &= check(shadow_view.shadow_width() == 640u &&
		    shadow_view.shadow_height() == 640u &&
		    shadow_view.shadow_row_bytes() == 80u && shadow_view.page_tiles() == 128u,
		    "metadatos de sombra/páginas v2");

	eng::u8 epol[40] {};
	epol[0] = 'E'; epol[1] = 'P'; epol[2] = 'O'; epol[3] = 'L';
	put16(epol, 4u, eng::map::kPolygonChunkVersion);
	put16(epol, 6u, 1u);
	put16(epol, 8u, 6u);
	put32(epol, 16u, 0u);
	put16(epol, 20u, 6u);
	epol[22u] = 1u;
	put16(epol, 24u, 10u); put16(epol, 26u, 10u);
	put16(epol, 28u, 20u); put16(epol, 30u, 10u);
	put16(epol, 32u, 15u); put16(epol, 34u, 20u);
	const eng::map::MapPolygonTableView polygon_table {{epol, sizeof(epol)}};
	ok &= check(polygon_table.valid() && polygon_table.polygon_count() == 1u,
		    "EPOL válido");
	eng::s16 triangle_points[6] {};
	for (eng::u16 p = 0u; p < 6u; ++p) triangle_points[p] = polygon_table.vertex(p);
	const eng::map::CollisionPolygonView triangle {
		{eng::Span<const eng::s16> {triangle_points, 6u}}, 1u, 0u};
	ok &= check(triangle.vertex_count() == 3u &&
		    eng::map::PolygonGrid::point_inside(triangle, 15, 13),
		    "triángulo EPOL");

	if (!ok) {
		std::printf("HOST-511 FALLO\n");
		return 1;
	}
	std::printf("HOST-511 OK: chunk EGMP con objetos, colisión, shapes, EOBJ y sombra.\n");
	return 0;
}
