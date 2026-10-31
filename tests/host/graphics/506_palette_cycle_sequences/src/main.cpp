// ============================================================================
// Test HOST-506: secuencias de paleta por indice (palette_cycle.hpp).
// ============================================================================
//
// Respalda `eng/graphics/effects/palette_cycle.hpp`: el modo historico de tramo
// circular y el modo nuevo `set_sequence`, en el que cada registro destino tiene
// su propia secuencia de indices fuente, velocidad y numero de pasos. No hay
// hardware: se comparan los colores resultantes y el parche que recibe el
// `FramePlan`.
//
//   CXX=<g++ del entorno> bash tools/run-host-tests.sh tests/host/graphics/506_palette_cycle_sequences

#include <cstdio>

#include <eng/graphics/effects/palette_cycle.hpp>
#include <eng/graphics/frame_plan.hpp>

namespace effects = eng::graphics::effects;

namespace {

int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

eng::Palette32 ramp() {
	eng::Palette32 p {};
	for (eng::u8 i = 0; i < 32u; ++i) {
		p.color[i] = static_cast<eng::u16>(0x100u + i);
	}
	return p;
}

} // namespace

int main() {
	std::printf("== HOST-506 palette_cycle_sequences ==\n");

	const eng::Palette32 source = ramp();
	eng::Palette32 destination {};

	// --- Modo historico: rotacion de un tramo contiguo ------------------------
	{
		effects::PaletteCycleEffect effect;
		effect.configure({2u, 4u, 1u});
		effect.bind_source(source);
		effect.update(0u);
		effect.apply(source, destination);
		check(destination.color[2] == source.color[2] &&
		      destination.color[5] == source.color[5],
		      "tramo: fase 0 no cambia el orden");

		effect.update(1u);
		effect.apply(source, destination);
		check(destination.color[2] == source.color[3] &&
		      destination.color[5] == source.color[2],
		      "tramo: fase 1 rota el rango");

		eng::graphics::FramePlan plan;
		effect.apply_into(plan);
		check(plan.palette_patch_count() == 1u, "tramo: un parche");
		const eng::graphics::PalettePatch& patch = plan.palette_patch(0u);
		check(patch.first == 2u && patch.count == 4u, "tramo: parche 2..5");
	}

	// --- Secuencias independientes por indice -------------------------------
	{
		effects::PaletteCycleEffect effect;
		effect.configure({2u, 4u, 1u});
		effect.bind_source(source);
		static constexpr eng::u8 kFire[] = {7u, 7u, 6u, 7u};
		static constexpr eng::u8 kFlower[] = {6u, 5u, 4u};
		check(effect.set_sequence(7u, kFire, 2u), "fuego: secuencia aceptada");
		check(effect.set_sequence(6u, kFlower, 1u), "flor: secuencia aceptada");
		check(effect.sequence_count() == 2u, "dos secuencias activas");

		effect.update(0u);
		effect.apply(source, destination);
		check(destination.color[7] == source.color[7] &&
		      destination.color[6] == source.color[6],
		      "secuencias: fase inicial");
		check(destination.color[2] == source.color[2],
		      "secuencias: el tramo circular queda desactivado");

		effect.update(2u);
		effect.apply(source, destination);
		check(destination.color[7] == source.color[7] &&
		      destination.color[6] == source.color[4],
		      "secuencias: velocidad independiente (frame 2)");

		effect.update(4u);
		effect.apply(source, destination);
		check(destination.color[7] == source.color[6] &&
		      destination.color[6] == source.color[5],
		      "secuencias: fuego/flor en frame 4");

		eng::graphics::FramePlan plan;
		effect.apply_into(plan);
		check(plan.palette_patch_count() == 1u, "secuencias: un parche");
		const eng::graphics::PalettePatch& patch = plan.palette_patch(0u);
		check(patch.first == 6u && patch.count == 2u,
		      "secuencias: parche del rango 6..7");
		check(patch.colors.data()[7] == source.color[6],
		      "secuencias: parche con la paleta runtime");
	}

	// --- Validacion, sustitucion y retorno al tramo --------------------------
	{
		effects::PaletteCycleEffect effect;
		static constexpr eng::u8 kOne[] = {3u};
		static constexpr eng::u8 kNine[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
		static constexpr eng::u8 kBadSource[] = {32u};
		check(!effect.set_sequence(32u, kOne), "destino 32 rechazado");
		check(!effect.set_sequence(1u, {}), "secuencia vacia rechazada");
		check(!effect.set_sequence(1u, kNine), "mas de 8 pasos rechazada");
		check(!effect.set_sequence(1u, kBadSource), "indice fuente 32 rechazado");
		check(effect.sequence_count() == 0u, "rechazos sin estado");

		effect.configure({2u, 4u, 1u});
		effect.bind_source(source);
		check(effect.set_sequence(7u, kOne, 0u), "speed 0 se corrige");
		effect.update(9u);
		effect.apply(source, destination);
		check(destination.color[7] == source.color[3], "speed 0 no divide por cero");

		static constexpr eng::u8 kReplacement[] = {4u, 5u};
		check(effect.set_sequence(7u, kReplacement, 1u), "sustituye el destino");
		check(effect.sequence_count() == 1u, "sustituir no duplica");
		effect.update(1u);
		effect.apply(source, destination);
		check(destination.color[7] == source.color[5], "sustitucion activa");

		effect.clear_sequences();
		check(effect.sequence_count() == 0u, "clear_sequences");
		effect.update(1u);
		effect.apply(source, destination);
		check(destination.color[2] == source.color[3],
		      "clear_sequences vuelve al tramo");
	}

	// --- Efecto sin fuente enlazada ------------------------------------------
	{
		effects::PaletteCycleEffect effect;
		effect.configure({0u, 32u, 1u});
		eng::graphics::FramePlan plan;
		effect.apply_into(plan);
		check(plan.palette_patch_count() == 0u, "sin bind_source no hay parche");
	}

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: palette_cycle_sequences validado.\n");
	return 0;
}
