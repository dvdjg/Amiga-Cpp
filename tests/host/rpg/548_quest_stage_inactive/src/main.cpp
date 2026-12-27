// ============================================================================
// Test HOST-548: `quest_stage` no subdesborda en quest inactiva/terminada
// ============================================================================
//
// Valida `engine/include/eng/rpg/quest.hpp`: con `stage_first > 0`, una quest
// Inactive (stage 0) devolvia `0 - stage_first` envuelto a u8 (p. ej. 254).
// Ahora comprueba el estado (Inactive/Done -> 0), que el stage guardado sea
// coherente con la definicion y devuelve el indice relativo 0..stage_count-1.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/rpg/548_quest_stage_inactive

#include <cstdio>

#include <eng/rpg/quest.hpp>

namespace {

using namespace eng::rpg;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

struct TestItems {
	eng::u16 count(eng::u16, eng::u16) const noexcept { return 0u; }
	bool consume(eng::u16, eng::u16, eng::u8) noexcept { return false; }
};

void test_stage_states() {
	// Quest unica con stage_first = 2 y dos stages (indices globales 2 y 3).
	eng::util::Array<QuestCond, 2> conds {};
	eng::util::Array<QuestAct, 1> acts {};
	eng::util::Array<QuestStage, 4> stages {}; // slots 0/1 dummy; stage global 2/3 reales
	eng::util::Array<QuestDef, 1> quests {};
	// c0: hecho 0 >= 1 | c1: hecho 0 >= 2.
	conds[0] = QuestCond {static_cast<eng::u8>(CondKind::FactGe), 0u, 1u, 0u};
	conds[1] = QuestCond {static_cast<eng::u8>(CondKind::FactGe), 0u, 2u, 0u};
	// a0: hecho 1 = 1.
	acts[0] = QuestAct {static_cast<eng::u8>(ActKind::SetFact), 1u, 1u, 0u};
	stages[2] = QuestStage {0u, 1u, 0u, 1u, false};
	stages[3] = QuestStage {1u, 1u, 0u, 1u, true};
	quests[0] = QuestDef {2u, 2u};
	QuestBook book {quests.span(), stages.span(), conds.span(), acts.span()};

	FactStore<4> facts;
	QuestRuntime<1> rt {};
	TestItems items;

	// Inactiva con stage 0 y stage_first = 2: antiguo 0 - 2 = 254.
	check(quest_state(rt, 0u) == QuestState::Inactive, "quest inactiva al inicio");
	check(quest_stage(book, rt, 0u) == 0u, "quest_stage inactiva = 0 (sin underflow)");
	check(quest_stage(book, rt, 9u) == 0u, "quest inexistente = 0");

	quest_open(book, rt, 0u);
	check(rt.stage[0] == 2u && quest_state(rt, 0u) == QuestState::Active,
	      "quest abierta en su stage_first");
	check(quest_stage(book, rt, 0u) == 0u, "stage relativo 0 al abrir");

	(void)facts.set(0u, 1u);
	check(quest_tick(facts, book, rt, items) == 1u, "avanza el primer stage");
	check(quest_state(rt, 0u) == QuestState::Active, "sigue activa");
	check(quest_stage(book, rt, 0u) == 1u, "stage relativo 1 tras avanzar");

	(void)facts.set(0u, 2u);
	check(quest_tick(facts, book, rt, items) == 1u, "cierra el ultimo stage");
	check(quest_state(rt, 0u) == QuestState::Done, "quest Done");
	check(quest_stage(book, rt, 0u) == 0u, "quest terminada = 0");
}

} // namespace

int main() {
	std::printf("RPG quest_stage (estado inactiva/terminada):\n");
	test_stage_states();
	if (g_fail == 0u) {
		std::printf("OK: quest_stage sin subdesbordamiento y coherente con el estado\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
