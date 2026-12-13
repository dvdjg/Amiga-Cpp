// ============================================================================
// Test HOST-523: animación determinista de actores a ticks de juego.
// ============================================================================

#include <cstdio>

#include <eng/graphics/animation.hpp>
#include <eng/scene/actor_sprite.hpp>
#include <eng/scene/actor_types.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

constexpr eng::graphics::Frame kFrames[2] = {
	{0u, 0u, 16u, 16u, 8u, 0u},
	{16u, 0u, 16u, 16u, 8u, 0u},
};
constexpr eng::graphics::Animation kAnimation {
	eng::Span<const eng::graphics::Frame> {kFrames, 2u}, true};
eng::u16 g_pixels[64] {};
} // namespace

int main() {
	std::printf("== HOST-523 animation timing ==\n");
	eng::scene::Actor actor {};
	actor.desc.visual.pixels = eng::Span<const eng::u16> {g_pixels, 64u};
	actor.desc.visual.w = 16u;
	actor.desc.visual.h = 16u;
	actor.desc.visual.bitplanes = 2u;
	actor.desc.visual.frame_count = 2u;
	actor.desc.visual.frame_stride = 64u;
	actor.desc.animation = &kAnimation;

	for (eng::u8 i = 0u; i < 7u; ++i) {
		check(!eng::scene::actor_tick(actor, 1u), "no cambia antes de 8 ticks");
	}
	check(eng::scene::actor_current_frame(actor).x == 0u, "frame 0 durante 7 ticks");
	check(eng::scene::actor_tick(actor, 1u), "cambia en el tick 8");
	check(eng::scene::actor_current_frame(actor).x == 16u, "frame 1 en tick 8");
	check(eng::scene::actor_frame_word_offset(actor) == 32u, "offset de frame 1");
	for (eng::u8 i = 0u; i < 8u; ++i) (void)eng::scene::actor_tick(actor, 1u);
	check(eng::scene::actor_current_frame(actor).x == 0u, "loop vuelve a frame 0");
	if (g_fail == 0) std::printf("OK: animación de actor determinista por ticks.\n");
	return g_fail == 0 ? 0 : 1;
}
