// HOST-508: máscara 1bpp de sombra y jobs LogicBlit.
//
// No necesita backend: valida que una máscara keep cubre el destino y que
// `ShadowMaskLayer::paint` encola un job por plano con el minterm sustractivo.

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

	const eng::map::ShadowMaskView wrong {mask, 16u, 16u, 2u};
	eng::graphics::FramePlan bad_plan;
	ok &= check(!eng::map::ShadowMaskLayer::paint(bad_plan, target, wrong),
		    "rechaza tamaño distinto");

	if (!ok) {
		std::printf("HOST-508 FALLO\n");
		return 1;
	}
	std::printf("HOST-508 OK: sombra bitplane y jobs LogicBlit.\n");
	return 0;
}
