// ============================================================================
// Test HOST-070: `copper::Plan` (orquestacion de copper a nivel de escena)
// ============================================================================
//
// Valida en host (sin Amiga) lo que el plan aporta sobre emitir copper a mano:
//
//   1) `begin`/`begin_frame` reservan el doble buffer y situan el emisor DETRAS.
//   2) `materialize` ORDENA las intenciones por scanline (el llamador puede
//      anadirlas en cualquier orden; el scheduler exige orden ascendente).
//   3) `end_frame` escribe SIEMPRE en el bloque trasero y voltea: la lista activa
//      del frame anterior no se toca (invariante anti-tearing).
//   4) `takeover`/`install` publican el bloque activo (swap de COP1LC).
//   5) El overflow de intenciones no publica una lista parcial (`end_frame` false).
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/graphics/070_copper_plan

#include <cstdio>
#include <cstring>

#include <eng/core/types/types.hpp>
#include <eng/graphics/copper/copper.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/copper/static_plan.hpp>
#include <eng/graphics/composition/stages.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/graphics/raster_intent.hpp>
#include <eng/memory/memory_manager.hpp>

namespace {

using eng::MemoryKind;
using eng::MemoryManager;
using eng::LinearArena;
using eng::u16;
using eng::u32;

struct MockBackend {
	eng::ChipView<eng::CopperTag> taken {};
	eng::ChipView<eng::CopperTag> installed {};
	unsigned installs = 0;
	void takeover_display(eng::ChipView<eng::CopperTag> words) { taken = words; }
	void install_copper_list(eng::ChipView<eng::CopperTag> words) {
		installed = words;
		++installs;
	}
};

alignas(16) eng::u8 g_chip[64 * 1024];

MemoryManager make_memory() {
	MemoryManager mem;
	mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u);
	return mem;
}

/// Numero de MOVEs a `reg` en la lista.
unsigned count_moves(const u16* words, u16 count, u16 reg) {
	unsigned n = 0;
	for (u16 i = 0; i + 1u < count; i += 2u) {
		const u16 w0 = words[i];
		if (w0 == 0xffffu) break;
		if ((w0 & 1u) != 0u) continue; // WAIT
		if (w0 == reg) ++n;
	}
	return n;
}

/// Lineas de los WAITs, en orden de aparicion.
unsigned wait_lines(const u16* words, u16 count, u16* out, unsigned max) {
	unsigned n = 0;
	for (u16 i = 0; i + 1u < count && n < max; i += 2u) {
		const u16 w0 = words[i];
		if (w0 == 0xffffu) break;
		if ((w0 & 1u) != 0u) out[n++] = static_cast<u16>(w0 >> 8u);
	}
	return n;
}

/// Valor del primer MOVE a `reg` (0xdead si no aparece).
u16 first_move_value(const u16* words, u16 count, u16 reg) {
	for (u16 i = 0; i + 1u < count; i += 2u) {
		const u16 w0 = words[i];
		if (w0 == 0xffffu) break;
		if ((w0 & 1u) != 0u) continue; // WAIT
		if (w0 == reg) return words[i + 1u];
	}
	return 0xdeadu;
}

/// Valores de los MOVEs a `reg`, en orden de aparicion.
unsigned move_values(const u16* words, u16 count, u16 reg, u16* out, unsigned max) {
	unsigned n = 0;
	for (u16 i = 0; i + 1u < count && n < max; i += 2u) {
		const u16 w0 = words[i];
		if (w0 == 0xffffu) break;
		if ((w0 & 1u) != 0u) continue; // WAIT
		if (w0 == reg) out[n++] = words[i + 1u];
	}
	return n;
}

/// Equivalencia semántica con referencia individual; el batch puede quitar WAITs repetidos de la misma línea.
bool same_after_duplicate_wait_collapse(const u16* reference, u16 reference_words,
					       const u16* batched, u16 batched_words) {
	u16 r = 0u;
	u16 b = 0u;
	bool have_previous_wait = false;
	u16 previous_wait = 0u;
	while (r + 1u < reference_words) {
		const u16 op = reference[r];
		const u16 data = reference[static_cast<u16>(r + 1u)];
		if (op == 0xffffu) break;
		const bool wait = (op & 1u) != 0u;
		if (wait && have_previous_wait && op == previous_wait) {
			r = static_cast<u16>(r + 2u);
			continue;
		}
		if (b + 1u >= batched_words || batched[b] != op || batched[static_cast<u16>(b + 1u)] != data) {
			return false;
		}
		if (wait) {
			have_previous_wait = true;
			previous_wait = op;
		}
		r = static_cast<u16>(r + 2u);
		b = static_cast<u16>(b + 2u);
	}
	return b + 1u < batched_words && batched[b] == 0xffffu;
}

eng::graphics::CopperIntent palette_intent(u16 line, const u16* color) {
	eng::graphics::CopperIntent it {};
	it.kind = eng::graphics::CopperIntentKind::PaletteLine;
	it.top = line;
	it.bottom = line;
	it.colors = eng::PaletteWords {color, 1};
	it.first = 0;
	it.count = 1;
	return it;
}

} // namespace

int main() {
	static const u16 kBase[4] = {0x000, 0x111, 0x222, 0x333};
	static const u16 kC1 = 0x0f0, kC2 = 0x00f, kC3 = 0xf00;

	MemoryManager mem = make_memory();
	eng::copper::Plan plan;
	if (!plan.begin(mem, {1024u})) {
		std::printf("[FAIL] Plan::begin fallo\n");
		return 1;
	}

	const u16 color_reg = static_cast<u16>(eng::copper::Register::COLOR00);

	// --- Frame 1: intenciones anadidas DESORDENADAS (100, 40, 70) ---------------
	plan.begin_frame();

	// --- Reserva de banda: deteccion de solape entre efectos --------------------
	if (!plan.reserve_band(40u, 120u, 0x0001u)) { std::printf("[FAIL] reserva 40..120\n"); return 1; }
	if (plan.reserve_band(100u, 140u, 0x0001u)) { std::printf("[FAIL] solape mismo reg no detectado\n"); return 1; }
	if (!plan.reserve_band(100u, 140u, 0x0002u)) { std::printf("[FAIL] mismo tramo, otro reg\n"); return 1; }
	if (!plan.reserve_band(200u, 220u, 0u)) { std::printf("[FAIL] tramo disjunto\n"); return 1; }
	if (plan.reserve_band(210u, 230u, 0u)) { std::printf("[FAIL] mask 0 no solapa\n"); return 1; }
	if (plan.band_count() != 3u) { std::printf("[FAIL] band_count != 3\n"); return 1; }

	// --- Coste declarado por efecto: avisa de quien agota el presupuesto ---------
	if (!plan.note_effect_cost({8u, 200u})) { std::printf("[FAIL] coste 1\n"); return 1; }
	if (!plan.note_effect_cost({8u, 200u})) { std::printf("[FAIL] coste 2\n"); return 1; }
	if (plan.over_budget_effect() != eng::copper::no_effect) { std::printf("[FAIL] sin culpable aun\n"); return 1; }
	if (plan.note_effect_cost({8u, 200u})) { std::printf("[FAIL] 600>512 deberia fallar\n"); return 1; }
	if (plan.over_budget_effect() != 2u) { std::printf("[FAIL] culpable != 2\n"); return 1; }
	if (plan.cost_words() != 600u) { std::printf("[FAIL] cost_words\n"); return 1; }
	plan.scheduler().emit_palette(eng::PaletteWords {kBase, 4});
	plan.add(palette_intent(100u, &kC1));
	plan.add(palette_intent(40u, &kC2));
	plan.add(palette_intent(70u, &kC3));
	plan.materialize();
	u16* written = plan.inactive_words();
	u16* previous_active = plan.active_words();
	if (!plan.end_frame()) {
		std::printf("[FAIL] end_frame() devolvio false sin overflow\n");
		return 1;
	}
	// 2) end_frame voltea: lo escrito pasa a ser el bloque activo.
	if (plan.active_words() != written || plan.active_words() == previous_active) {
		std::printf("[FAIL] end_frame no volteo el double buffer\n");
		return 1;
	}
	// 3) Orden por scanline: los WAITs de las 3 intenciones salen 40, 70, 100.
	{
		u16 lines[8] = {0};
		const unsigned n = wait_lines(plan.active_words(), plan.words(), lines, 8);
		if (n < 3u || lines[0] != 40u || lines[1] != 70u || lines[2] != 100u) {
			std::printf("[FAIL] orden por scanline: n=%u [%u,%u,%u]\n", n,
				    (unsigned)lines[0], (unsigned)lines[1], (unsigned)lines[2]);
			return 1;
		}
	}
	// MOVEs a COLOR00: 1 de la paleta base + 1 por cada intencion (3).
	if (count_moves(plan.active_words(), plan.words(), color_reg) != 4u) {
		std::printf("[FAIL] COLOR00: %u (esperado 4 = base + 3 intenciones) words=%u\n",
			    count_moves(plan.active_words(), plan.words(), color_reg), (unsigned)plan.words());
		return 1;
	}
	// El bloque que NO se escribio sigue vacio (nunca se toca el activo).
	if (count_moves(plan.inactive_words(), plan.words(), color_reg) != 0u) {
		std::printf("[FAIL] se escribio en el bloque activo (no hay doble buffer)\n");
		return 1;
	}

	// --- Publicacion del bloque activo ------------------------------------------
	{
		MockBackend backend;
		plan.takeover(backend);
		plan.commit(backend);
		if (backend.taken.data() != plan.active_view().data() ||
		    backend.installed.data() != plan.active_view().data()) {
			std::printf("[FAIL] takeover/commit no publican el bloque activo\n");
			return 1;
		}
	}

	// --- Frame 2: escribe en el OTRO bloque y conserva el anterior --------------
	{
		static const u16 kBase2[4] = {0x0aa, 0x0bb, 0x0cc, 0x0dd};
		u16* frame1_active = plan.active_words();
		plan.begin_frame();
		plan.scheduler().emit_palette(eng::PaletteWords {kBase2, 4});
		plan.add(palette_intent(60u, &kC1));
		plan.materialize();
		if (!plan.end_frame()) {
			std::printf("[FAIL] end_frame() frame 2\n");
			return 1;
		}
		if (plan.active_words() == frame1_active) {
			std::printf("[FAIL] el frame 2 no uso el bloque nuevo\n");
			return 1;
		}
		// El bloque del frame 1 (ahora inactivo) conserva SU paleta base (0x000); el
		// nuevo trae la del frame 2 (0x0aa): no se ha tocado la lista anterior.
		if (first_move_value(plan.inactive_words(), plan.words(), color_reg) != 0x000u ||
		    first_move_value(plan.active_words(), plan.words(), color_reg) != 0x0aau) {
			std::printf("[FAIL] listas mezcladas: inactivo=0x%03x activo=0x%03x\n",
				    (unsigned)first_move_value(plan.inactive_words(), plan.words(), color_reg),
				    (unsigned)first_move_value(plan.active_words(), plan.words(), color_reg));
			return 1;
		}
	}

	// --- Overflow: no se publica una lista parcial -------------------------------
	{
		plan.begin_frame();
		for (unsigned i = 0; i < eng::copper::Plan::max_intents + 4u; ++i) {
			plan.add(palette_intent(static_cast<u16>(40u + i), &kC1));
		}
		plan.materialize();
		const bool ended = plan.end_frame();
		if (ended || !plan.overflow()) {
			std::printf("[FAIL] el overflow no se detecto (end_frame=%d overflow=%d)\n",
				    (int)ended, (int)plan.overflow());
			return 1;
		}
	}

	// --- attach: el plan puede orquestar un DoubleBuffer EXTERNO ------------------
	{
		static const u16 kAttach[4] = {0x077, 0x0bb, 0x0cc, 0x0dd};
		eng::copper::DoubleBuffer external;
		if (!external.begin(mem, 512u)) {
			std::printf("[FAIL] DoubleBuffer externo\n");
			return 1;
		}
		eng::copper::Plan attached;
		attached.attach(external);
		attached.begin_frame();
		attached.scheduler().emit_palette(eng::PaletteWords {kAttach, 4});
		attached.add(palette_intent(80u, &kC1));
		attached.materialize();
		if (!attached.end_frame()) {
			std::printf("[FAIL] end_frame del plan enlazado\n");
			return 1;
		}
		// Ha escrito en el buffer EXTERNO (su bloque activo es el del externo).
		if (attached.active_words() != external.active_words() ||
		    first_move_value(attached.active_words(), attached.words(), color_reg) != 0x077u) {
			std::printf("[FAIL] el plan enlazado no escribio en el buffer externo\n");
			return 1;
		}
	}

	// --- orden con CRUCE de las 256 lineas (ventana PAL que empieza en 0x2c) ------
	{
		eng::copper::Plan wrap;
		if (!wrap.begin(mem, {1024u, eng::copper::kPalVisibleFirstLine})) {
			std::printf("[FAIL] Plan::begin con first_line\n");
			return 1;
		}
		wrap.begin_frame();
		wrap.scheduler().emit_palette(eng::PaletteWords {kBase, 4});
		// top=250 va ANTES que top=10 (el raster llega a 250 y luego envuelve hasta 10).
		wrap.add(palette_intent(10u, &kC1));
		wrap.add(palette_intent(250u, &kC2));
		wrap.materialize();
		if (!wrap.end_frame()) {
			std::printf("[FAIL] end_frame del plan con cruce\n");
			return 1;
		}
		u16 lines[4] = {0};
		const unsigned n = wait_lines(wrap.active_words(), wrap.words(), lines, 4);
		if (n < 2u || lines[0] != 250u || lines[1] != 10u) {
			std::printf("[FAIL] orden con cruce: n=%u [%u,%u] (esperado 250,10)\n", n,
				    (unsigned)lines[0], (unsigned)lines[1]);
			return 1;
		}
	}

	// --- conflictos en la MISMA linea: gana la de mayor (superficie, z) -----------
	{
		eng::copper::Plan prio;
		if (!prio.begin(mem, {1024u, 0x00u})) {
			std::printf("[FAIL] Plan::begin para prioridades\n");
			return 1;
		}
		// Dos colores para COLOR01; la vista de `colors` cubre hasta el indice `first`.
		static const u16 kLowP[2] = {0x000, 0x0aau};
		static const u16 kHighP[2] = {0x000, 0x0ccu};
		const u16 reg01 = static_cast<u16>(eng::copper::Register::COLOR00) + 2u; // COLOR01
		const auto conflict = [](const u16* two) {
			eng::graphics::CopperIntent it {};
			it.kind = eng::graphics::CopperIntentKind::PaletteLine;
			it.top = 100u;
			it.bottom = 100u;
			it.colors = eng::PaletteWords {two, 2u};
			it.first = 1u; // COLOR01
			it.count = 1u;
			return it;
		};
		eng::graphics::CopperIntent high = conflict(kHighP);
		eng::graphics::CopperIntent low = conflict(kLowP);
		// La base escribe solo COLOR00, para que los unicos MOVEs a COLOR01 sean los dos
		// en conflicto.
		static const u16 kBaseP[1] = {0x000};

		prio.begin_frame();
		prio.scheduler().emit_palette(eng::PaletteWords {kBaseP, 1u});
		// Se anaden en orden INVERSO a su prioridad: la de mayor z entra primero y aun
		// asi debe salir la ultima (la ultima escritura de la linea manda).
		prio.add_prioritized(&high, 1u, 0u, 20u);
		prio.add_prioritized(&low, 1u, 0u, 10u);
		prio.materialize();
		if (!prio.end_frame()) {
			std::printf("[FAIL] end_frame de prioridades\n");
			return 1;
		}
		u16 vals[4] = {0};
		const unsigned n = move_values(prio.active_words(), prio.words(), reg01, vals, 4);
		if (n != 2u || vals[0] != kLowP[1] || vals[1] != kHighP[1]) {
			std::printf("[FAIL] prioridad por z: n=%u [0x%x,0x%x] (esperado 0x%x,0x%x)\n", n,
				    (unsigned)vals[0], (unsigned)vals[1], (unsigned)kLowP[1],
				    (unsigned)kHighP[1]);
			return 1;
		}
		u16 emitted_lines[4] = {};
		const unsigned wait_count = wait_lines(prio.active_words(), prio.words(), emitted_lines, 4u);
		if (wait_count != 1u ||
		    prio.slot_count() != 2u || prio.slot_reg(0u) != 1u || prio.slot_reg(1u) != 1u ||
		    prio.active_words()[prio.slot_word(0u).data_word()] != kLowP[1] ||
		    prio.active_words()[prio.slot_word(1u).data_word()] != kHighP[1]) {
			std::printf("[FAIL] batch PaletteLine debe compartir WAIT y conservar slots parcheables\n");
			return 1;
		}
		// Referencia independiente: una llamada de emisión por intent, como la ruta previa.
		eng::copper::DoubleBuffer reference;
		if (!reference.begin(mem, 1024u)) return 1;
		eng::copper::Scheduler reference_scheduler {reference.inactive_block()};
		reference_scheduler.emit_palette(eng::PaletteWords {kBaseP, 1u});
		eng::graphics::CopperIntent reference_intents[2] {low, high};
		reference_scheduler.emit_copper_intents_fast(
			eng::Span<const eng::graphics::CopperIntent> {reference_intents, 1u});
		reference_scheduler.emit_copper_intents_fast(
			eng::Span<const eng::graphics::CopperIntent> {reference_intents + 1u, 1u});
		reference_scheduler.end();
		u16 reference_values[4] = {};
		const unsigned reference_color01 = move_values(reference_scheduler.data(),
							      reference_scheduler.words_used(), reg01,
							      reference_values, 4u);
		if (!reference_scheduler.ok() || reference_color01 != 2u ||
		    reference_values[0] != vals[0] || reference_values[1] != vals[1]) {
			std::printf("[FAIL] MOVE values del batch difieren de la referencia independiente ref=%x,%x batch=%x,%x n=%u\n",
				    reference_values[0], reference_values[1], vals[0], vals[1], reference_color01);
			return 1;
		}
		const bool collapsed_equal = same_after_duplicate_wait_collapse(
			reference_scheduler.data(), reference_scheduler.words_used(), prio.active_words(), prio.words());
		const unsigned reference_wait_count = wait_lines(
			reference_scheduler.data(), reference_scheduler.words_used(), emitted_lines, 4u);
		if (!collapsed_equal || reference_wait_count != 2u || wait_count != 1u) {
			std::printf("[FAIL] referencia individual vs batch difiere tras colapsar WAIT repetido\n");
			return 1;
		}
		// Reemitir otro frame y parchear los slots comprueba que cada handle apunta a SU MOVE.
		static const u16 kPatchLow = 0x055u, kPatchHigh = 0x0aau;
		prio.begin_frame();
		prio.scheduler().emit_palette(eng::PaletteWords {kBaseP, 1u});
		eng::graphics::CopperIntent patched_low = low;
		eng::graphics::CopperIntent patched_high = high;
		static u16 patch_low_words[2] = {0u, kPatchLow};
		static u16 patch_high_words[2] = {0u, kPatchHigh};
		patched_low.colors = eng::PaletteWords {patch_low_words, 2u};
		patched_high.colors = eng::PaletteWords {patch_high_words, 2u};
		prio.add_prioritized(&patched_high, 1u, 0u, 20u);
		prio.add_prioritized(&patched_low, 1u, 0u, 10u);
		prio.materialize();
		if (!prio.end_frame() || prio.slot_count() != 2u ||
		    prio.active_words()[prio.slot_word(0u).data_word()] != kPatchLow ||
		    prio.active_words()[prio.slot_word(1u).data_word()] != kPatchHigh) {
			std::printf("[FAIL] slots del batch no siguen los MOVE al reemitir frame\n");
			return 1;
		}

		// Misma z (empate): se conserva el orden de insercion (FIFO estable).
		prio.begin_frame();
		prio.scheduler().emit_palette(eng::PaletteWords {kBaseP, 1u});
		prio.add_prioritized(&high, 1u, 0u, 7u);
		prio.add_prioritized(&low, 1u, 0u, 7u);
		prio.materialize();
		if (!prio.end_frame()) {
			std::printf("[FAIL] end_frame del empate\n");
			return 1;
		}
		const unsigned n2 = move_values(prio.active_words(), prio.words(), reg01, vals, 4);
		if (n2 != 2u || vals[0] != kHighP[1] || vals[1] != kLowP[1]) {
			std::printf("[FAIL] empate conserva FIFO: [0x%x,0x%x]\n", (unsigned)vals[0],
				    (unsigned)vals[1]);
			return 1;
		}

		// La superficie manda sobre z: (superficie 1, z 1) gana a (superficie 0, z 250).
		prio.begin_frame();
		prio.scheduler().emit_palette(eng::PaletteWords {kBaseP, 1u});
		prio.add_prioritized(&high, 1u, 0u, 250u);
		prio.add_prioritized(&low, 1u, 1u, 1u);
		prio.materialize();
		if (!prio.end_frame()) {
			std::printf("[FAIL] end_frame de superficies\n");
			return 1;
		}
		const unsigned n3 = move_values(prio.active_words(), prio.words(), reg01, vals, 4);
		if (n3 != 2u || vals[0] != kHighP[1] || vals[1] != kLowP[1]) {
			std::printf("[FAIL] la superficie manda sobre z: [0x%x,0x%x]\n", (unsigned)vals[0],
				    (unsigned)vals[1]);
			return 1;
		}
	}

	// --- camino ESTATICO: el compilador constexpr coincide con el Plan dinamico ---------
	{
		// Escena MIXTA y GENERICA: rampa de paleta por linea + Priority + PaletteSpan +
		// cola de paleta. El compilador static_plan.hpp materializa cualquier
		// CopperIntentKind con la codificacion del scheduler, asi que la paridad es
		// palabra a palabra.
		static constexpr eng::u16 kPal8[8] = {0x111u, 0x222u, 0x333u, 0x444u,
						      0x555u, 0x666u, 0x777u, 0x888u};
		struct Scene {
			eng::graphics::CopperIntent v[38];
		};
		static constexpr Scene kScene = []() constexpr {
			Scene s {};
			eng::u16 n = 0;
			for (eng::u16 i = 0; i < 32u; ++i) {
				eng::graphics::CopperIntent it {};
				it.kind = eng::graphics::CopperIntentKind::PaletteLine;
				it.top = static_cast<eng::u16>(eng::copper::kPalVisibleFirstLine + i);
				it.bottom = it.top;
				it.colors = eng::PaletteWords {kPal8, 8u};
				it.first = static_cast<eng::u8>(i & 7u);
				it.count = 1u;
				s.v[n++] = it;
			}
			{
				eng::graphics::CopperIntent it {};
				it.kind = eng::graphics::CopperIntentKind::Priority;
				it.top = 0x50u;
				it.bottom = it.top;
				it.shift_x = 0x0040; // BPLCON2: sprites detras del playfield
				s.v[n++] = it;
			}
			{
				eng::graphics::CopperIntent it {};
				it.kind = eng::graphics::CopperIntentKind::PaletteSpan;
				it.top = 0x60u;
				it.bottom = it.top;
				it.hpos = 0x40u;
				it.colors = eng::PaletteWords {kPal8, 8u};
				it.first = 1u;
				it.count = 2u;
				s.v[n++] = it;
			}
			for (eng::u16 i = 0; i < 4u; ++i) {
				eng::graphics::CopperIntent it {};
				it.kind = eng::graphics::CopperIntentKind::PaletteLine;
				it.top = static_cast<eng::u16>(0x70u + i);
				it.bottom = it.top;
				it.colors = eng::PaletteWords {kPal8, 8u};
				it.first = static_cast<eng::u8>(5u + (i & 1u));
				it.count = 1u;
				s.v[n++] = it;
			}
			return s;
		}();
		static constexpr auto kList =
			eng::copper::compile_intents<8192u>(kScene.v, {40u, 4u, eng::copper::kPalVisibleFirstLine});

		// Gate EN COMPILACION del compilador.
		static_assert(kList.words[0] == eng::copper::wait_word(eng::copper::kPalVisibleFirstLine), "primer WAIT");
		static_assert(kList.words[1] == 0xff00u, "mascara del WAIT");
		static_assert(kList.words[2] == eng::copper::color_register(0u), "registro COLOR00");
		static_assert(kList.words[3] == kPal8[0], "valor de la primera linea");
		static_assert(kList.ok, "compilacion ok");
		static_assert(kList.value_word[0] == 3u && !kList.value_is_address[0], "ranura 0");

		// El Plan DINAMICO con la MISMA escena debe emitir la misma lista.
		static eng::u8 chip_static[32 * 1024];
		eng::MemoryManager mem2 {};
		mem2.configure(chip_static, sizeof(chip_static), nullptr, 0u, nullptr, 0u, 16u);
		eng::copper::Plan dyn;
		if (!dyn.begin(mem2, {8192u, eng::copper::kPalVisibleFirstLine})) {
			std::printf("[FAIL] Plan::begin del camino estatico\n");
			return 1;
		}
		const u32 plan_bytes = mem2.chip().used_bytes();
		eng::copper::PlanConfig impossible {};
		impossible.copper_bytes = 2u;
		if (dyn.begin(mem2, impossible) || dyn.ok() || mem2.chip().used_bytes() != 0u || plan_bytes == 0u) {
			std::printf("[FAIL] Plan::begin fallida no hizo rollback de la lista anterior\n");
			return 1;
		}
		if (!dyn.begin(mem2, {8192u, eng::copper::kPalVisibleFirstLine}) || !dyn.ok()) {
			std::printf("[FAIL] Plan no se recupera tras rollback\n");
			return 1;
		}
		dyn.begin_frame();
		for (eng::u16 i = 0; i < 38u; ++i) {
			dyn.add(kScene.v[i]);
		}
		dyn.materialize();
		if (!dyn.end_frame()) {
			std::printf("[FAIL] end_frame del camino estatico\n");
			return 1;
		}
		const eng::u16* const dw = dyn.active_words();
		if (dyn.words() < kList.word_count) {
			std::printf("[FAIL] lista dinamica mas corta (%u < %u)\n", (unsigned)dyn.words(),
				    (unsigned)kList.word_count);
			return 1;
		}
		for (eng::u16 i = 0; i < kList.word_count; ++i) {
			if (dw[i] != kList.words[i]) {
				std::printf("[FAIL] palabra %u: dinamico=0x%04x estatico=0x%04x\n",
					    (unsigned)i, (unsigned)dw[i], (unsigned)kList.words[i]);
				return 1;
			}
		}

		// Parche de una ranura (color de la linea 10 de la rampa) sin tocar el resto.
		auto list2 = kList;
		const eng::u16 slot10 = 10u; // 1 dato por linea en la rampa
		list2.patch(slot10, 0x0f0u);
		if (list2.words[list2.value_word[slot10]] != 0x0f0u ||
		    list2.words[list2.value_word[9]] != kPal8[9u & 7u]) {
			std::printf("[FAIL] patch de la lista compilada\n");
			return 1;
		}
	}

	// --- BackgroundGradient portable -> PaletteLine en el plan -------------------------
	{
		auto check = [](bool ok, const char* what) {
			if (!ok) std::printf("[FAIL] gradiente portable: %s\n", what);
			return ok;
		};
		static eng::u8 chip_grad[16 * 1024];
		eng::MemoryManager mg {};
		mg.configure(chip_grad, sizeof(chip_grad), nullptr, 0u, nullptr, 0u, 16u);
		eng::copper::Plan gp;
		if (!gp.begin(mg, {4096u, eng::copper::kPalVisibleFirstLine})) {
			std::printf("[FAIL] gradiente: Plan::begin\n");
			return 1;
		}
		const eng::u16 stops[4] = {0x100u, 0x200u, 0x300u, 0x400u};
		const eng::u16 base0 = 0x012u;
		eng::BackgroundGradient grad {};
		grad.top = 10u;
		grad.bottom = 0u; // = height (42)
		grad.colors = eng::PaletteWords {stops, 4u};
		const eng::BackgroundGradient grads[1] = {grad};
		gp.begin_frame();
		eng::graphics::composition::add_background_gradients(gp, eng::Span<const eng::BackgroundGradient> {grads, 1u}, 42u, &base0);
		gp.materialize();
		if (!gp.end_frame()) {
			std::printf("[FAIL] gradiente: end_frame\n");
			return 1;
		}
		eng::u16 vals[8] = {};
		const u16 creg = static_cast<u16>(eng::copper::Register::COLOR00);
		const unsigned n = move_values(gp.active_words(), gp.words(), creg, vals, 8u);
		if (!check(n == 4u && vals[0] == 0x100u && vals[1] == 0x200u && vals[2] == 0x300u && vals[3] == 0x400u, "4 PaletteLine con las paradas en orden")) return 1;

		// Binding de paradas para animar por frame (palabra de DATO del MOVE, sin reemitir).
		eng::graphics::composition::GradientBinding binding {};
		if (!check(eng::graphics::composition::bind_background_gradients(gp, eng::Span<const eng::BackgroundGradient> {grads, 1u}, 42u, binding), "binding de 4 paradas")) return 1;
		if (!check(binding.count == 4u && binding.groups == 1u && binding.color_count[0] == 4u &&
				   binding.slot[0].valid() && binding.slot[3].valid(), "binding: 4 slots y colores copiados")) return 1;
		gp.active_words()[binding.slot[0].data_word()] = 0x777u;
		const unsigned n_patch = move_values(gp.active_words(), gp.words(), creg, vals, 8u);
		if (!check(n_patch == 4u && vals[0] == 0x777u && vals[1] == 0x200u, "patch de una parada por MoveSlot")) return 1;

		// Degradado parcial: restaura el color base al final.
		eng::copper::Plan gp2;
		eng::MemoryManager mg2 {};
		static eng::u8 chip_grad2[16 * 1024];
		mg2.configure(chip_grad2, sizeof(chip_grad2), nullptr, 0u, nullptr, 0u, 16u);
		if (!gp2.begin(mg2, {4096u, eng::copper::kPalVisibleFirstLine})) {
			std::printf("[FAIL] gradiente parcial: Plan::begin\n");
			return 1;
		}
		eng::BackgroundGradient part {};
		part.top = 0u;
		part.bottom = 16u;
		part.colors = eng::PaletteWords {stops, 2u};
		const eng::BackgroundGradient parts[1] = {part};
		gp2.begin_frame();
		eng::graphics::composition::add_background_gradients(gp2, eng::Span<const eng::BackgroundGradient> {parts, 1u}, 32u, &base0);
		gp2.materialize();
		if (!gp2.end_frame()) {
			std::printf("[FAIL] gradiente parcial: end_frame\n");
			return 1;
		}
		const unsigned n2 = move_values(gp2.active_words(), gp2.words(), creg, vals, 8u);
		if (!check(n2 == 3u && vals[0] == 0x100u && vals[1] == 0x200u && vals[2] == base0, "parcial restaura color base a partir de bottom")) return 1;
	}

	std::printf("OK: copper::Plan (orden por scanline, prioridad, doble buffer, publicacion y overflow).\n");
	return 0;
}
