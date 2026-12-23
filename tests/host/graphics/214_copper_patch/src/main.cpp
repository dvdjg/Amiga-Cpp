// Test host de `eng::copper::PatchHandle`: un MOVE parcheable de la copperlist al que la
// app escribe por frame con precisión quirúrgica (sin offsets cableados).
//
// Ejecución:
//   bash tools/run-host-tests.sh tests/host/graphics/214_copper_patch

#include <cstdio>

#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/memory/arena.hpp>
#include <eng/memory/memory_manager.hpp>

using namespace eng;

namespace {

alignas(16) u8 g_chip[16 * 1024];

MemorySystem make_memory() {
	MemorySystem mem;
	mem.chip = eng::ChipArena {g_chip, sizeof(g_chip), MemoryKind::Chip};
	return mem;
}

MemoryManager make_manager() {
	MemoryManager mem;
	mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u);
	return mem;
}

int failures = 0;
void check(bool ok, const char* msg) {
	if (!ok) {
		std::printf("  [FAIL] %s\n", msg);
		++failures;
	}
}

} // namespace

int main() {
	MemorySystem mem = make_memory();
	Block<CopperTag> block = mem.chip.allocate_block<CopperTag>(2048u, 16);
	// `Plan`/`DoubleBuffer` tambien admite `MemoryBlock`; aqui se usa el bloque tipado.
	copper::Scheduler sched {block};

	copper::PatchHandle h = sched.patchable(copper::Register::COLOR00, 0x0123u);
	check(h.valid(), "patchable devuelve un handle valido");

	u16* words = reinterpret_cast<u16*>(block.view.data());
	check(words[h.slot.data_word()] == 0x0123u, "el MOVE inicial esta en la lista");

	h.set(0x0abcu);
	check(words[h.slot.data_word()] == 0x0abcu, "set() parchea el word de valor");

	// Un handle invalido (por defecto) no hace nada.
	const copper::PatchHandle none {};
	none.set(0xffffu);
	check(!none.valid(), "un handle por defecto es invalido");

	// Fuera de rango: `patch_data` valida y no escribe basura.
	h.set(0x0defu);
	check(words[h.slot.data_word()] == 0x0defu, "set() repetido sigue escribiendo el valor");

	// DT-032: un handle del Plan no puede escribir el bloque que el Copper está ejecutando.
	{
		MemoryManager pmem = make_manager();
		copper::Plan plan;
		copper::PlanConfig cfg {};
		cfg.copper_bytes = 1024u;
		check(plan.begin(pmem, cfg), "Plan.begin reserva el doble buffer");
		plan.begin_frame();
		const copper::PatchHandle ph =
			plan.scheduler().patchable(copper::Register::COLOR00, 0x0111u);
		check(ph.valid(), "Plan emite un PatchHandle en el bloque trasero");
		check(plan.end_frame(), "end_frame emite la lista");
		// Tras end_frame el bloque que recibió la emisión es el activo.
		check(plan.active_words()[ph.slot.data_word()] == 0x0111u,
		      "el dato inicial está en el bloque activo");
		const u16 before = plan.active_words()[ph.slot.data_word()];
		ph.set(0x0222u);
		check(plan.active_words()[ph.slot.data_word()] == before,
		      "set() fuera del ciclo no corrompe el bloque activo");
		check(plan.scheduler().active_patch_rejects() >= 1u,
		      "el rechazo del bloque activo se contabiliza");
		// En el frame siguiente el emisor apunta al inactivo: reemite la estructura y el
		// mismo slot ya escribe sobre el bloque inactivo.
		plan.begin_frame();
		plan.scheduler().move(copper::Register::COLOR00, 0x0111u);
		ph.set(0x0333u);
		check(plan.inactive_words()[ph.slot.data_word()] == 0x0333u,
		      "set() dentro del ciclo escribe el bloque inactivo");
		check(plan.end_frame() && plan.active_words()[ph.slot.data_word()] == 0x0333u,
		      "el parche del inactivo se publica tras el flip");
	}

	if (failures == 0) {
		std::printf("OK: copper::PatchHandle (MOVE parcheable por frame).\n");
		return 0;
	}
	std::printf("FAIL: %d comprobacion(es) fallaron\n", failures);
	return 1;
}
