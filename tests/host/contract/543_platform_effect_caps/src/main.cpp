// ============================================================================
// Test HOST-543: perfiles de capacidades de efectos por máquina (F8).
// ============================================================================
//
// Valida los perfiles portables de Atari ST, Mega Drive y Neo Geo sobre el resolvedor de
// intenciones del contrato D (`EffectCaps`/`resolve_effect_support`/`resolve_background_layer`):
//  - cada máquina declara sus capacidades (paleta por frame/línea, scroll HW, framebuffer);
//  - el resolvedor elige la misma estrategia portable que pediría un juego en Amiga;
//  - Sin framebuffer (Mega Drive/Neo Geo) una capa parallax sin plano libre queda en `None`
//    (nunca se finge una copia CPU que la máquina no puede hacer);
//  - Atari ST (sin DPF) usa `HardwareFineScroll` para 1:1 y `CpuBlit` aproximado para parallax.
//
// Ejecución:
//   bash tools/run-host-tests.sh tests/host/contract/543_platform_effect_caps
#include <cstdio>

#include <eng/api/game_api.hpp>
#include <eng/platform/atari_st/effect_caps.hpp>
#include <eng/platform/megadrive/effect_caps.hpp>
#include <eng/platform/neogeo/effect_caps.hpp>

namespace {

int failures = 0;
void check(bool ok, const char* msg) {
	if (!ok) {
		++failures;
		std::printf("  [FAIL] %s\n", msg);
	}
}

alignas(16) eng::u8 g_buf[336u * 16u * 2u] {};

eng::graphics::ChipBitmapView<eng::PlaneTag> make_view() {
	eng::ChipView<eng::PlaneTag> chip {
		eng::Address<eng::MemoryKind::Chip>::from_storage(g_buf), sizeof(g_buf)};
	return eng::graphics::planar_bitmap_view(chip, 336u, 16u, 2u,
						 eng::graphics::PlaneLayout::Interleaved);
}

eng::BackgroundLayer make_layer(eng::u8 parallax_shift) {
	eng::BackgroundLayer l {};
	l.bitmap = eng::Bitmap {make_view()};
	l.view_w = 320u;
	l.view_h = 16u;
	l.y = 0;
	l.parallax_shift = parallax_shift;
	l.scroll_x = 40;
	return l;
}

} // namespace

// --- Perfiles declarados -----------------------------------------------------------------
static_assert(eng::platform::atarist::kEffectCaps.palette_patch &&
	      !eng::platform::atarist::kEffectCaps.palette_scanline &&
	      eng::platform::atarist::kEffectCaps.hardware_scroll &&
	      eng::platform::atarist::kEffectCaps.framebuffer,
	      "Atari ST: paleta por frame, scroll Shifter y framebuffer; sin Copper/scanline");
static_assert(eng::platform::megadrive::kEffectCaps.palette_patch &&
	      eng::platform::megadrive::kEffectCaps.palette_scanline &&
	      eng::platform::megadrive::kEffectCaps.hardware_scroll &&
	      !eng::platform::megadrive::kEffectCaps.framebuffer,
	      "Mega Drive: paleta por línea y scroll VDP; sin framebuffer");
static_assert(eng::platform::neogeo::kEffectCaps.palette_patch &&
	      eng::platform::neogeo::kEffectCaps.palette_scanline &&
	      eng::platform::neogeo::kEffectCaps.hardware_scroll &&
	      !eng::platform::neogeo::kEffectCaps.framebuffer,
	      "Neo Geo: paleta por línea y scroll LSPC; sin framebuffer");

// --- Soporte de efectos por máquina ------------------------------------------------------
static_assert(eng::resolve_effect_support(eng::platform::atarist::kEffectCaps,
					  eng::EffectKind::PaletteEffect) ==
		      eng::EffectSupport::Exact,
	      "ST: pulso de paleta exacto (VBlank)");
static_assert(eng::resolve_effect_support(eng::platform::atarist::kEffectCaps,
					  eng::EffectKind::PaletteScanline) ==
		      eng::EffectSupport::Approximate,
	      "ST: degradado por línea aproximado (bandas CPU, sin Copper)");
static_assert(eng::resolve_effect_support(eng::platform::megadrive::kEffectCaps,
					  eng::EffectKind::PaletteScanline) ==
		      eng::EffectSupport::Exact,
	      "Mega Drive: paleta por línea exacta (CRAM/HBlank)");
static_assert(eng::resolve_effect_support(eng::platform::neogeo::kEffectCaps,
					  eng::EffectKind::BackgroundScroll) ==
		      eng::EffectSupport::Exact,
	      "Neo Geo: scroll de capa exacto");

// --- Resolución de BackgroundLayer por máquina -------------------------------------------
static_assert([] {
	const eng::BackgroundLayer layer {};
	return eng::platform::atarist::resolve(layer).strategy == eng::BackgroundStrategy::None &&
	       eng::platform::megadrive::resolve(layer).strategy == eng::BackgroundStrategy::None &&
	       eng::platform::neogeo::resolve(layer).strategy == eng::BackgroundStrategy::None;
}(), "capa invalida -> None en las tres maquinas");

int main() {
	const eng::BackgroundLayer one_to_one = make_layer(0u);
	const eng::BackgroundLayer parallax = make_layer(1u);
	check(one_to_one.valid() && parallax.valid(), "capas de prueba validas");

	// Atari ST: sin DPF; 1:1 -> scroll Shifter; parallax -> copia CPU aproximada.
	const auto st_1to1 = eng::platform::atarist::resolve(one_to_one);
	check(st_1to1.strategy == eng::BackgroundStrategy::HardwareFineScroll &&
		      !st_1to1.approximated,
	      "ST 1:1 -> HardwareFineScroll exacto");
	const auto st_par = eng::platform::atarist::resolve(parallax);
	check(st_par.strategy == eng::BackgroundStrategy::CpuBlit && st_par.approximated,
	      "ST parallax -> CpuBlit aproximado (framebuffer)");

	// Mega Drive: plano B libre -> SplitPlayfield; sin plano libre 1:1 -> fine scroll; parallax
	// sin plano libre -> None (no hay framebuffer para CpuBlit).
	const auto md_split = eng::platform::megadrive::resolve(parallax);
	check(md_split.strategy == eng::BackgroundStrategy::SplitPlayfield && !md_split.approximated,
	      "Mega Drive con plano libre -> SplitPlayfield");
	const auto md_fine = eng::platform::megadrive::resolve(one_to_one, 0u);
	check(md_fine.strategy == eng::BackgroundStrategy::HardwareFineScroll,
	      "Mega Drive sin plano libre 1:1 -> HardwareFineScroll");
	const auto md_none = eng::platform::megadrive::resolve(parallax, 0u);
	check(md_none.strategy == eng::BackgroundStrategy::None && md_none.approximated,
	      "Mega Drive sin plano libre parallax -> None (no CpuBlit)");

	// Neo Geo: fix layer como capa propia; sin layer libre 1:1 -> fine scroll; parallax -> None.
	const auto ng_split = eng::platform::neogeo::resolve(parallax);
	check(ng_split.strategy == eng::BackgroundStrategy::SplitPlayfield,
	      "Neo Geo con fix layer libre -> SplitPlayfield");
	const auto ng_fine = eng::platform::neogeo::resolve(one_to_one, 0u);
	check(ng_fine.strategy == eng::BackgroundStrategy::HardwareFineScroll,
	      "Neo Geo sin layer libre 1:1 -> HardwareFineScroll");
	const auto ng_none = eng::platform::neogeo::resolve(parallax, 0u);
	check(ng_none.strategy == eng::BackgroundStrategy::None,
	      "Neo Geo sin layer libre parallax -> None");

	if (failures == 0) {
		std::printf("OK: perfiles de efectos Atari ST/Mega Drive/Neo Geo validados.\n");
		return 0;
	}
	std::printf("FAIL: %d comprobaciones\n", failures);
	return 1;
}
