// HOST-518: metadatos genéricos de objetos animados fusionados.

#include <eng/field/animated_object.hpp>

#include <cstdio>

namespace {

int g_fail = 0;

bool check(bool condition, const char* what) {
	if (!condition) {
		std::printf("FALLO: %s\n", what);
		++g_fail;
	}
	return condition;
}

eng::playfield::TileAnimationGroupView group(eng::u16 first_cell, eng::u16 w,
					     eng::u16 h, eng::u8 frames,
					     eng::u8 flags) {
	eng::playfield::TileAnimationGroupView g {};
	g.first_cell = first_cell;
	g.cell_count = 1u;
	g.pixel_width = w;
	g.pixel_height = h;
	g.frame_count = frames;
	g.flags = flags;
	return g;
}

} // namespace

int main() {
	eng::playfield::TileAnimationCellView cells[4] {};
	for (eng::u16 i = 0u; i < 4u; ++i) {
		cells[i].x = static_cast<eng::u16>(i);
		cells[i].y = 0u;
	}
	eng::playfield::TileAnimationGroupView groups[5] {
		group(0u, 32u, 32u, 4u, 0u),
		group(1u, 16u, 16u, 2u, 0u),
		group(2u, 48u, 16u, 2u, eng::playfield::kTileAnimationFlagMasked),
		group(3u, 16u, 32u, 3u, eng::playfield::kTileAnimationFlagMasked),
		group(99u, 32u, 32u, 2u, 0u),
	};
	eng::playfield::AnimatedObjectView objects[4] {};
	const eng::u16 count = eng::playfield::collect_animated_objects<4>(
		{groups, 5u}, {cells, 4u}, 16u, {objects, 4u});
	check(count == 3u, "tres objetos fusionados");
	check(objects[0].group == 0u && objects[0].pixel_width == 32u &&
	      objects[0].pixel_height == 32u, "objeto 32x32");
	check(objects[1].group == 2u && objects[1].pixel_width == 48u &&
	      objects[1].pixel_height == 16u, "objeto 48x16");
	check(objects[2].group == 3u && objects[2].pixel_height == 32u &&
	      objects[2].mode == eng::playfield::AnimatedObjectMode::MaskedBob,
	      "objeto enmascarado de altura 32");
	check(objects[0].mode == eng::playfield::AnimatedObjectMode::OpaqueBob,
	      "objeto opaco");

	eng::playfield::AnimatedObjectView truncated[2] {};
	const eng::u16 truncated_count = eng::playfield::collect_animated_objects<2>(
		{groups, 5u}, {cells, 4u}, 16u, {truncated, 2u});
	check(truncated_count == 2u, "truncado a la capacidad");

	if (g_fail == 0) {
		std::printf("HOST-518 OK: objetos animados genéricos y truncado.\n");
		return 0;
	}
	return 1;
}
