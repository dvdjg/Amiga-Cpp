// HOST-508: máscara 1bpp de sombra y jobs LogicBlit.
//
// No necesita backend: valida que una máscara keep cubre el destino y que
// `ShadowMaskLayer::paint` encola un job por plano con el minterm sustractivo.

#include <eng/level.hpp>
#include <eng/map/shadow_layer.hpp>

#include <cstdio>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	eng::u8 plane_bytes[32 * 16 / 8 * 2] {};
	eng::u8 mask_bytes[32 * 16 / 8] {};
	for (eng::u16 i = 0u; i < sizeof(mask_bytes); ++i) mask_bytes[i] = 0xffu;
	const eng::ChipView<eng::PlaneTag> planes =
		eng::as_chip(eng::PlaneViewBytes {plane_bytes, sizeof(plane_bytes)});
	const eng::ChipView<eng::MaskTag> mask =
		eng::as_chip(eng::MaskBytes {mask_bytes, sizeof(mask_bytes)});

	eng::graphics::BobTarget target {};
	target.planes = planes;
	target.width = 32u;
	target.height = 16u;
	target.row_bytes = 4u;
	target.plane_count = 2u;
	target.layout = eng::graphics::PlaneLayout::Planar;

	const eng::map::ShadowMaskView view {mask, 32u, 16u, 4u};
	bool ok = check(view.valid(), "máscara válida");
	eng::graphics::FramePlan plan;
	ok &= check(eng::map::ShadowMaskLayer::paint(plan, target, view), "aplicar máscara");
	ok &= check(plan.blit_job_count() == 2u, "un job por plano");
	for (eng::u8 i = 0u; i < plan.blit_job_count(); ++i) {
		const eng::graphics::BlitJob& job = plan.blit_job(i);
		ok &= check(job.minterm == 0xc0u && job.bitplane_count == 1u,
			    "minterm sustractivo");
	}

	// La ruta CPU debe limpiar los planos dentro de la sombra (keep=0).
	eng::u8 cpu_planes[32 * 16 / 8 * 2] {};
	for (eng::u16 i = 0u; i < sizeof(cpu_planes); ++i) cpu_planes[i] = 0xffu;
	eng::u8 cpu_mask[32 * 16 / 8] {};
	const eng::ChipView<eng::PlaneTag> cpu_planes_chip =
		eng::as_chip(eng::PlaneViewBytes {cpu_planes, sizeof(cpu_planes)});
	const eng::ChipView<eng::MaskTag> cpu_mask_chip =
		eng::as_chip(eng::MaskBytes {cpu_mask, sizeof(cpu_mask)});
	eng::graphics::BobTarget cpu_target = target;
	cpu_target.planes = cpu_planes_chip;
	ok &= check(eng::map::ShadowMaskLayer::paint_cpu(
			    cpu_target, eng::map::ShadowMaskView {cpu_mask_chip, 32u, 16u, 4u}),
		    "aplicar sombra por CPU");
	ok &= check(cpu_planes[0] == 0u && cpu_planes[16u] == 0u, "planos limpiados");

	const eng::map::ShadowMaskView wrong {mask, 16u, 16u, 2u};
	eng::graphics::FramePlan bad_plan;
	ok &= check(!eng::map::ShadowMaskLayer::paint(bad_plan, target, wrong),
		    "rechaza tamaño distinto");
	eng::graphics::FramePlan shifted_plan;
	ok &= check(!eng::map::ShadowMaskLayer::paint(shifted_plan, target, view, 4, 0),
		    "rechaza src_x no alineado (usar paint_cpu)");

	eng::Level level;
	level.bind_shadow(view, 0, 0, eng::map::ShadowMaskRoute::Cpu);
	const eng::LevelStats& stats = level.stats();
	ok &= check(stats.shadow_route == eng::map::ShadowMaskRoute::Cpu &&
			    stats.shadow_width == 32u && stats.shadow_height == 16u &&
			    stats.shadow_bytes == 64u,
		    "telemetría de sombra en LevelStats");

	if (!ok) {
		std::printf("HOST-508 FALLO\n");
		return 1;
	}
	std::printf("HOST-508 OK: sombra bitplane y jobs LogicBlit.\n");
	return 0;
}
