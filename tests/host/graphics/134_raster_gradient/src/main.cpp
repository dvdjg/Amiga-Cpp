// ============================================================================
// Test HOST-134: degradado por banda (raster_gradient.hpp).
// ============================================================================
//
// Respalda `eng/graphics/effects/raster_gradient.hpp`: el muestreo de la lista de colores
// clave (lineal y cíclico, con `phase`), la geometría de las bandas (`top`) y las
// intenciones `PaletteLine` que produce (`first`/`count`/vista de color). Es lógica pura:
// no necesita `copper::Plan` ni hardware, así que se prueba en host.
//
//   CXX=<g++ del entorno> bash tools/run-host-tests.sh tests/host/graphics/134_raster_gradient

#include <cstdio>

#include <eng/api/effects.hpp>
#include <eng/graphics/effects/raster_gradient.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/memory/memory_manager.hpp>

namespace effects = eng::graphics::effects;

namespace {

int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

struct FakePlan {
	eng::u16 count = 0;
	const eng::graphics::CopperIntent* last = nullptr;
	void add(const eng::graphics::CopperIntent* intents, eng::u16 n) {
		count = n;
		last = intents;
	}
};

} // namespace

int main() {
	std::printf("== HOST-134 raster_gradient ==\n");

	// --- Degradado lineal: extremos fijos -----------------------------------
	{
		effects::RasterGradientEffect e;
		e.configure({0x2cu, 8u, 4u, 0u});
		e.set_cyclic(false);
		const eng::u16 keys[2] = {0x000u, 0xfffu};
		e.set_keys(keys);

		eng::graphics::CopperIntent out[effects::RasterGradientEffect::max_bands] {};
		const eng::u16 n = e.fill_intents(out);
		check(n == 4u, "lineal: 4 bandas");
		check(out[0].top == 0x2cu && out[1].top == 0x34u && out[3].top == 0x44u,
		      "lineal: top = first_line + b*band_height");
		check(out[0].kind == eng::graphics::CopperIntentKind::PaletteLine &&
			      out[0].count == 1u && out[0].first == 0u,
		      "lineal: PaletteLine, count=1, first=0");
		check(out[0].colors[0] == 0x000u, "lineal: banda 0 = primera clave");
		check(out[1].colors[0] == 0x555u, "lineal: banda 1 = 1/3");
		check(out[2].colors[0] == 0xaaau, "lineal: banda 2 = 2/3");
		check(out[3].colors[0] == 0xfffu, "lineal: banda 3 = ultima clave");
	}

	// --- Degradado ciclico con phase (color cycling por banda) ---------------
	{
		effects::RasterGradientEffect e;
		e.configure({0x2cu, 16u, 3u, 0u});
		e.set_cyclic(true);
		const eng::u16 keys[3] = {0x00fu, 0x0f0u, 0xf00u};
		e.set_keys(keys);

		eng::graphics::CopperIntent out[effects::RasterGradientEffect::max_bands] {};
		e.fill_intents(out);
		check(out[0].colors[0] == 0x00fu && out[1].colors[0] == 0x0f0u &&
			      out[2].colors[0] == 0xf00u,
		      "ciclico: bandas = claves en orden");

		e.set_phase(1u);
		e.fill_intents(out);
		check(out[0].colors[0] == 0x0f0u && out[1].colors[0] == 0xf00u &&
			      out[2].colors[0] == 0x00fu,
		      "ciclico: phase=1 rota las claves");
	}

	// --- first=1: la vista abarca first+1 y el color va en el indice 1 -------
	{
		effects::RasterGradientEffect e;
		e.configure({0x2cu, 1u, 2u, 1u});
		const eng::u16 keys[2] = {0x123u, 0x456u};
		e.set_keys(keys);
		eng::graphics::CopperIntent out[effects::RasterGradientEffect::max_bands] {};
		e.fill_intents(out);
		check(out[0].first == 1u && out[0].colors.size() == 2u, "first=1: vista de 2");
		check(out[0].colors[1] == 0x123u, "first=1: color en el indice 1");
	}

	// --- Limites: cap, sin claves, plan --------------------------------------
	{
		effects::RasterGradientEffect e;
		e.configure({0x2cu, 4u, 8u, 0u});
		const eng::u16 keys[2] = {0x000u, 0xfffu};
		e.set_keys(keys);
		eng::graphics::CopperIntent out[effects::RasterGradientEffect::max_bands] {};
		check(e.fill_intents({out, 3u}) == 3u, "cap: recorta al maximo pedido");

		effects::RasterGradientEffect empty;
		empty.configure({0x2cu, 4u, 8u, 0u});
		check(empty.fill_intents({out, 8u}) == 0u, "sin claves: 0 intenciones");

		FakePlan plan;
		e.apply_into(plan);
		check(plan.count == 8u && plan.last != nullptr, "apply_into: plan.add con 8");
	}

	// --- effects::Gradient (envoltorio de API, mismo contrato `Effect`) ------
	{
		eng::effects::Gradient g;
		const eng::u16 keys[2] = {0x000u, 0xfffu};
		check(g.attach({0x2cu, 8u, 4u, 0u}, keys),
		      "Gradient: attach con claves");
		FakePlan plan;
		g.apply_into(plan);
		check(plan.count == 4u && plan.last != nullptr, "Gradient: apply_into emite 4 intenciones");

		eng::effects::Gradient empty;
		check(!empty.attach({0x2cu, 8u, 4u, 0u}, eng::Span<const eng::u16> {}),
		      "Gradient: sin claves -> false");
	}

	// --- Animación por parcheo sobre un `copper::Plan` real (bind_slots/patch_into) ------
	// La lista se materializa UNA vez; por frame solo se reescriben las palabras de dato.
	{
		alignas(16) static eng::u8 chip[8u * 1024u];
		eng::MemoryManager mem;
		mem.configure(chip, sizeof(chip), nullptr, 0u, nullptr, 0u, 16u);
		eng::copper::Plan plan;
		check(plan.begin(mem, {4096u}), "slot: Plan::begin");

		effects::RasterGradientEffect e;
		e.configure({0x2cu, 1u, 3u, 0u});
		e.set_cyclic(true);
		const eng::u16 keys[3] = {0x00fu, 0x0f0u, 0xf00u};
		e.set_keys(keys);

		plan.begin_frame();
		e.apply_into(plan);
		plan.materialize();
		e.bind_slots(plan);
		check(plan.end_frame(), "slot: end_frame");

		const eng::u16* w = plan.active_words();
		e.set_phase(0u);
		e.patch_into(plan);
		check(w[plan.slot_word(0).data_word()] == 0x00fu && w[plan.slot_word(1).data_word()] == 0x0f0u &&
			      w[plan.slot_word(2).data_word()] == 0xf00u,
		      "slot: phase 0 colores = claves");

		// Al rotar la fase cambian SOLO las palabras de dato (no la estructura).
		e.set_phase(1u);
		e.patch_into(plan);
		check(w[plan.slot_word(0).data_word()] == 0x0f0u && w[plan.slot_word(1).data_word()] == 0xf00u &&
			      w[plan.slot_word(2).data_word()] == 0x00fu,
		      "slot: phase 1 rota los colores en su sitio");
	}

	// --- Resolución portable de efectos según capacidades del frontend ----------------
	{
		using eng::EffectCaps;
		using eng::EffectKind;
		using eng::EffectSupport;
		// Amiga/OCS: todas las capacidades.
		const EffectCaps amiga {true, true, true, true};
		check(eng::resolve_effect_support(amiga, EffectKind::PaletteEffect) == EffectSupport::Exact,
		      "caps Amiga: paleta por frame exacta");
		check(eng::resolve_effect_support(amiga, EffectKind::PaletteScanline) == EffectSupport::Exact,
		      "caps Amiga: paleta por línea exacta");
		check(eng::resolve_effect_support(amiga, EffectKind::BackgroundScroll) == EffectSupport::Exact,
		      "caps Amiga: scroll de fondo exacto");
		// Atari ST base: framebuffer + paleta por CPU, sin scroll HW ni paleta por línea.
		const EffectCaps st {true, false, false, true};
		check(eng::resolve_effect_support(st, EffectKind::PaletteEffect) == EffectSupport::Exact,
		      "caps ST: paleta por CPU exacta");
		check(eng::resolve_effect_support(st, EffectKind::PaletteScanline) == EffectSupport::Approximate,
		      "caps ST: gradiente aproximado por bandas/CPU");
		check(eng::resolve_effect_support(st, EffectKind::BackgroundScroll) == EffectSupport::Approximate,
		      "caps ST: scroll aproximado por CPU");
		// Backend sin framebuffer ni paleta por línea (p. ej. solo tiles): paleta por frame
		// puntual sí, gradiente y scroll no.
		const EffectCaps tiles {false, false, false, false};
		check(eng::resolve_effect_support(tiles, EffectKind::PaletteEffect) == EffectSupport::None,
		      "caps sin paleta: pulso omitido");
		check(eng::resolve_effect_support(tiles, EffectKind::BackgroundScroll) == EffectSupport::None,
		      "caps sin scroll/fb: scroll omitido");
		// Escalera de degradación de scroll: HW exacto > fb aproximado > omitido.
		const EffectCaps md {false, false, false, true};
		check(eng::resolve_effect_support(md, EffectKind::BackgroundScroll) == EffectSupport::Approximate,
		      "caps sin scroll HW: scroll por fb aproximado");
	}

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: raster_gradient validado.\n");
	return 0;
}
