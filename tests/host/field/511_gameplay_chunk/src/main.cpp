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
	eng::u8 chunk[80] {};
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

	eng::map::MapGameplayView truncated {{chunk, 20u}};
	ok &= check(!truncated.valid(), "rechaza chunk truncado");

	if (!ok) {
		std::printf("HOST-511 FALLO\n");
		return 1;
	}
	std::printf("HOST-511 OK: chunk EGMP con objetos, colisión y shapes.\n");
	return 0;
}
