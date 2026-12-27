// ============================================================================
// Test HOST-549: limite de reciclado de `ItemStore` (generacion u8)
// ============================================================================
//
// Valida `engine/include/eng/rpg/items.hpp`: cada hueco pasa por las
// generaciones 1..255 y, al reciclar la 256.ª vez, vuelve a 1 (limite documentado
// en `ItemHandle`/`ItemStore`/`RPG_LAYER.md`). Hasta 254 reciclados los handles
// viejos siguen caducados; al llegar al ciclo completo un handle de 255 vidas
// atras puede volver a coincidir (ABA), que es el motivo de no reciclar tanto un
// hueco con referencias vivas o de ampliar el handle/save.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/rpg/549_items_generation_limit

#include <cstdio>

#include <eng/rpg/items.hpp>

namespace {

using namespace eng::rpg;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

void test_generation_wrap() {
	ItemStore<1> store;
	ItemInstance inst {};
	inst.type = 1u;
	inst.qty = 1u;

	const ItemHandle h0 = store.spawn(inst);
	check(h0.valid() && h0.slot == 0u && h0.generation == 1u, "handle inicial gen 1");
	ItemHandle cur = h0;
	for (int i = 1; i < 255; ++i) {
		check(store.destroy(cur), "destroy antes del wrap");
		cur = store.spawn(inst);
		check(cur.valid() && cur.slot == 0u &&
			      cur.generation == static_cast<eng::u8>(i + 1),
		      "generacion incrementa 1..255");
		check(!store.get(h0).valid(), "handle de gen 1 caducado antes del wrap");
		check(store.get(cur).valid(), "handle actual vivo");
	}
	// cur.generation == 255 aqui. Un reciclado mas vuelve a 1 (documentado).
	check(store.destroy(cur), "destroy gen 255");
	cur = store.spawn(inst);
	check(cur.slot == 0u && cur.generation == 1u, "gen 255 -> 1 al reciclar");
	check(cur == h0, "handle de hace 255 vidas coincide (ABA documentado)");
	check(store.get(h0).valid() && store.get(cur).valid(), "ambos resuelven a la instancia nueva");
}

} // namespace

int main() {
	std::printf("RPG ItemStore limite de generacion:\n");
	test_generation_wrap();
	if (g_fail == 0u) {
		std::printf("OK: generaciones 1..255 y wrap documentado a gen 1\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
