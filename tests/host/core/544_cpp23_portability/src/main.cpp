// ============================================================================
// Test HOST-544: portabilidad C++23 del subconjunto logico (core/ai/rpg/sim)
// ============================================================================
//
// TU de compilacion que incluye TODAS las cabeceras de `eng/core`,
// `eng/ai/planning`, `eng/ai/navigation` y `eng/rpg`, mas `eng/sim/world.hpp`
// en un solo `main.cpp`. El test pasa en GCC/Clang C++23 y sirve de TU de
// referencia para MSVC (`/std:c++latest`); ademas ejercita en runtime las piezas
// que sustituyen a las extensiones GNU: tipos exactos, `ENG_TRAP`/`ENG_ASSERT`,
// `bit_cast`, `countl_zero`/`countr_zero`, hash de texto y la convivencia
// `grid.hpp` (coordenada hexagonal `Hex`) + `text_line.hpp` (`hex()` -> `HexValue`).
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/core/544_cpp23_portability
//   (MSVC: ver README.md; compila este mismo src/main.cpp con /std:c++latest)

#include <cstdio>

#include <eng/adv/camera.hpp>
#include <eng/adv/hotspot.hpp>
#include <eng/adv/navigation.hpp>
#include <eng/adv/room.hpp>
#include <eng/adv/say.hpp>
#include <eng/adv/script_hooks.hpp>
#include <eng/adv/types.hpp>
#include <eng/adv/verb.hpp>
#include <eng/adv/walkbox.hpp>
#include <eng/core/data/byte_order.hpp>
#include <eng/core/data/crc32.hpp>
#include <eng/core/data/ct_array.hpp>
#include <eng/core/data/mesh3d.hpp>
#include <eng/core/data/polygon.hpp>
#include <eng/core/data/rtc.hpp>
#include <eng/core/data/sort.hpp>
#include <eng/core/data/utf8.hpp>
#include <eng/core/data/wire_edge.hpp>
#include <eng/core/math/arith.hpp>
#include <eng/core/math/expr.hpp>
#include <eng/core/math/fast_div.hpp>
#include <eng/core/math/fixed.hpp>
#include <eng/core/math/fixed_affine.hpp>
#include <eng/core/math/fixed_math.hpp>
#include <eng/core/math/frustum.hpp>
#include <eng/core/math/geometry.hpp>
#include <eng/core/math/interp.hpp>
#include <eng/core/math/inv_sqrt.hpp>
#include <eng/core/math/isqrt.hpp>
#include <eng/core/math/light.hpp>
#include <eng/core/math/linalg.hpp>
#include <eng/core/math/minifloat.hpp>
#include <eng/core/math/minifloat_math.hpp>
#include <eng/core/math/noise.hpp>
#include <eng/core/math/numeric_traits.hpp>
#include <eng/core/math/random.hpp>
#include <eng/core/math/scalar.hpp>
#include <eng/core/math/scalar_fwd.hpp>
#include <eng/core/math/scalar_math.hpp>
#include <eng/core/math/scalar_ops.hpp>
#include <eng/core/math/sinetable.hpp>
#include <eng/core/math/spline.hpp>
#include <eng/core/types/box.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/memory_kind.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/action_buffer.hpp>
#include <eng/core/util/algorithm.hpp>
#include <eng/core/util/allocator.hpp>
#include <eng/core/util/arena_alloc.hpp>
#include <eng/core/util/array.hpp>
#include <eng/core/util/binary.hpp>
#include <eng/core/util/bit.hpp>
#include <eng/core/util/bitset.hpp>
#include <eng/core/util/bitstream.hpp>
#include <eng/core/util/bloom.hpp>
#include <eng/core/util/broadphase.hpp>
#include <eng/core/util/callback.hpp>
#include <eng/core/util/chunked_vector.hpp>
#include <eng/core/util/collision.hpp>
#include <eng/core/util/collision3d.hpp>
#include <eng/core/util/color.hpp>
#include <eng/core/util/direct_map.hpp>
#include <eng/core/util/dsp.hpp>
#include <eng/core/util/dynamic_bitset.hpp>
#include <eng/core/util/dynamic_hash_map.hpp>
#include <eng/core/util/dynamic_string.hpp>
#include <eng/core/util/enum_set.hpp>
#include <eng/core/util/event.hpp>
#include <eng/core/util/expected.hpp>
#include <eng/core/util/flat_map.hpp>
#include <eng/core/util/flat_set.hpp>
#include <eng/core/util/frame_timer.hpp>
#include <eng/core/util/function_ref.hpp>
#include <eng/core/util/graph.hpp>
#include <eng/core/util/grid.hpp>
#include <eng/core/util/hash.hpp>
#include <eng/core/util/hash_map.hpp>
#include <eng/core/util/hash_set.hpp>
#include <eng/core/util/heap_alloc.hpp>
#include <eng/core/util/index_list.hpp>
#include <eng/core/util/intent_queue.hpp>
#include <eng/core/util/interval.hpp>
#include <eng/core/util/intmath.hpp>
#include <eng/core/util/intrusive_list.hpp>
#include <eng/core/util/lru_cache.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/core/util/optional.hpp>
#include <eng/core/util/pathfinding.hpp>
#include <eng/core/util/pool.hpp>
#include <eng/core/util/priority_queue.hpp>
#include <eng/core/util/quantizer.hpp>
#include <eng/core/util/ring_buffer.hpp>
#include <eng/core/util/scope_guard.hpp>
#include <eng/core/util/sequence.hpp>
#include <eng/core/util/small_vector.hpp>
#include <eng/core/util/sparse_set.hpp>
#include <eng/core/util/stack_queue.hpp>
#include <eng/core/util/state_machine.hpp>
#include <eng/core/util/static_string.hpp>
#include <eng/core/util/static_vector.hpp>
#include <eng/core/util/stats.hpp>
#include <eng/core/util/string_interner.hpp>
#include <eng/core/util/string_view.hpp>
#include <eng/core/util/task.hpp>
#include <eng/core/util/text.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/core/util/type_traits.hpp>
#include <eng/core/util/union_find.hpp>
#include <eng/core/util/util.hpp>
#include <eng/core/util/variant.hpp>
#include <eng/core/util/vector.hpp>
#include <eng/ai/decision/agent_fsm.hpp>
#include <eng/ai/decision/behavior_tree.hpp>
#include <eng/ai/decision/blackboard.hpp>
#include <eng/ai/decision/utility.hpp>
#include <eng/ai/planning/goap.hpp>
#include <eng/ai/planning/htn.hpp>
#include <eng/ai/planning/numeric_goap.hpp>
#include <eng/ai/perception/agent_memory.hpp>
#include <eng/ai/perception/influence_map.hpp>
#include <eng/ai/steering/crowd.hpp>
#include <eng/ai/steering/steering.hpp>
#include <eng/ai/navigation/flow_field.hpp>
#include <eng/ai/navigation/navmesh_lite.hpp>
#include <eng/ai/navigation/point.hpp>
#include <eng/ai/navigation/waypoints.hpp>
#include <eng/rpg/affix.hpp>
#include <eng/rpg/clock.hpp>
#include <eng/rpg/combat.hpp>
#include <eng/rpg/craft.hpp>
#include <eng/rpg/equipment.hpp>
#include <eng/rpg/facts.hpp>
#include <eng/rpg/hud_bridge.hpp>
#include <eng/rpg/interaction.hpp>
#include <eng/rpg/inventory.hpp>
#include <eng/rpg/items.hpp>
#include <eng/rpg/quest.hpp>
#include <eng/rpg/save.hpp>
#include <eng/rpg/sim_bridge.hpp>
#include <eng/rpg/stats.hpp>
#include <eng/rpg/types.hpp>
#include <eng/rpg/world.hpp>
#include <eng/sim/archetypes.hpp>
#include <eng/sim/articulated_body3d.hpp>
#include <eng/sim/avatar.hpp>
#include <eng/sim/behavior.hpp>
#include <eng/sim/biome.hpp>
#include <eng/sim/body.hpp>
#include <eng/sim/climate.hpp>
#include <eng/sim/colony.hpp>
#include <eng/sim/communication.hpp>
#include <eng/sim/compound_body3d.hpp>
#include <eng/sim/convention.hpp>
#include <eng/sim/creature.hpp>
#include <eng/sim/culture.hpp>
#include <eng/sim/domain.hpp>
#include <eng/sim/economy.hpp>
#include <eng/sim/expression.hpp>
#include <eng/sim/genetics.hpp>
#include <eng/sim/hierarchy.hpp>
#include <eng/sim/introspection.hpp>
#include <eng/sim/inventory.hpp>
#include <eng/sim/knowledge.hpp>
#include <eng/sim/lifecycle.hpp>
#include <eng/sim/lod.hpp>
#include <eng/sim/memory.hpp>
#include <eng/sim/mental_map.hpp>
#include <eng/sim/mind.hpp>
#include <eng/sim/model_body3d.hpp>
#include <eng/sim/needs.hpp>
#include <eng/sim/object.hpp>
#include <eng/sim/pack.hpp>
#include <eng/sim/persona.hpp>
#include <eng/sim/personality.hpp>
#include <eng/sim/physics3d.hpp>
#include <eng/sim/planner.hpp>
#include <eng/sim/psyche.hpp>
#include <eng/sim/psyche_traits.hpp>
#include <eng/sim/read.hpp>
#include <eng/sim/relationship.hpp>
#include <eng/sim/rumor.hpp>
#include <eng/sim/season.hpp>
#include <eng/sim/senses.hpp>
#include <eng/sim/society.hpp>
#include <eng/sim/species.hpp>
#include <eng/sim/terrain.hpp>
#include <eng/sim/tracker.hpp>
#include <eng/sim/types.hpp>
#include <eng/sim/world.hpp>
#include <eng/sim/world_core.hpp>
#include <eng/sim/gen/world_gen.hpp>

namespace {

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

} // namespace

int main() {
	// Tipos exactos en todos los compiladores soportados (no dependen de `int`/`long`).
	static_assert(sizeof(eng::u8) == 1u && sizeof(eng::u16) == 2u && sizeof(eng::u32) == 4u &&
		      sizeof(eng::u64) == 8u, "anchos unsigned exactos");
	static_assert(sizeof(eng::s8) == 1u && sizeof(eng::s16) == 2u && sizeof(eng::s32) == 4u &&
		      sizeof(eng::s64) == 8u, "anchos signed exactos");
	static_assert(sizeof(eng::uintptr) == sizeof(void*), "uintptr del ancho de puntero");

	// `ENG_TRAP` (a traves de Span::at/Optional) no debe dispararse en el camino valido.
	eng::u8 storage[4] {1u, 2u, 3u, 4u};
	eng::Span<eng::u8> sp {storage};
	check(sp.at(2u) == 3u, "Span::at valido");
	eng::util::Optional<eng::u16> opt;
	check(!opt.has_value(), "Optional vacio");
	opt = static_cast<eng::u16>(7u);
	check(opt.value() == 7u && opt.has_value(), "Optional con valor");

	// bit_cast portable y ops de bits: mismos resultados que la version GNU.
	check(eng::util::bit_cast<eng::u32>(1.0f) == 0x3f800000u, "bit_cast float->u32");
	check(eng::util::bit_cast<float>(0x3f800000u) == 1.0f, "bit_cast u32->float");
	check(eng::util::countl_zero(static_cast<eng::u16>(1u)) == 15, "clz u16");
	check(eng::util::countr_zero(static_cast<eng::u16>(8u)) == 3, "ctz u16");
	check(eng::util::countl_zero(static_cast<eng::u32>(0u)) == 32, "clz 0 = ancho");
	check(eng::util::popcount(static_cast<eng::u16>(0xF0F0u)) == 8, "popcount u16");

	// hash_string sin reinterpret_cast en constexpr: mismo valor que hash_bytes.
	const char text[] = "amiga-cpp";
	const eng::u8 bytes[] = {'a', 'm', 'i', 'g', 'a', '-', 'c', 'p', 'p'};
	const eng::u32 hs = eng::util::hash_string(eng::util::StringView {text, 9u});
	const eng::u32 hb = eng::util::hash_bytes(eng::Span<const eng::u8> {bytes});
	check(hs == hb, "hash_string == hash_bytes (sin reinterpret_cast)");
	check(eng::util::hash_string(eng::util::StringView {"amiga-cpp"}) == hs,
	      "hash_string constexpr con literal");

	// Convivencia de `eng::util::Hex` (grid) con `HexValue` (text_line).
	const eng::util::Hex hcoord {2, -1};
	eng::util::Hex neighbours[6] {};
	eng::util::hex_neighbors(hcoord, neighbours);
	check(neighbours[0] == eng::util::Hex {3, -1}, "Hex de grid");
	eng::util::TextLine<32> line;
	line << eng::util::hex(0xabu, 4u);
	check(line.c_str()[0] == '0' && line.c_str()[1] == '0' && line.c_str()[2] == 'a' &&
		      line.c_str()[3] == 'b', "TextLine + hex()");

	// `headroom`: subconjunto sim/rpg/ai incluido y con simbolos instanciables.
	eng::rpg::ItemStore<2> store;
	eng::rpg::ItemInstance item {};
	item.type = 1u;
	item.qty = 1u;
	check(store.spawn(item).valid(), "ItemStore compila y arranca");
	eng::ai::NavMesh<eng::s16, 4, 4, 4, eng::ai::NavCrossWide> nav;
	check(nav.poly_count() == 0u, "NavMesh<NavCrossWide> compila");
	eng::sim::SimWorld<> world;
	check(world.frame() == 0u, "SimWorld compila");

	if (g_fail == 0u) {
		std::printf("OK: portabilidad C++23 (core/ai/rpg/sim, sin extensiones sin guardar)\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
