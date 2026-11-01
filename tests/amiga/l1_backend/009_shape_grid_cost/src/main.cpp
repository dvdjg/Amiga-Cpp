// L1-009: coste de ShapeGrid con 128 shapes en 68000.
//
// Publica en `g_eng_run_status.detail` los ciclos medios por consulta
// `solid_at` (enteros, sin fracción). El checksum evita que el compilador
// elimine el bucle medido.

#include <eng/api/api.hpp>
#include <eng/core/util/array.hpp>
#include <eng/debug/peripheral.hpp>
#include <eng/debug/version.hpp>
#include <eng/map/shape_grid.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

namespace playfield = eng::playfield;
using eng::s16;
using eng::u16;
using eng::u32;
using eng::u8;

constexpr u32 kReps = 64u;
constexpr u16 kQueries = 128u;

struct ShapeGridCost {
	eng::util::Array<eng::map::CollisionShapeView, eng::map::ShapeGrid::kMaxShapes> shapes {};
	eng::map::ShapeGrid grid {};

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		if (!backend.configure_memory({32u * 1024u, 4u * 1024u, 0u})) {
			eng::debug::mark_failed(g_eng_run_status, 0x00000901u);
			return;
		}
		for (u16 i = 0u; i < shapes.size(); ++i) {
			shapes[i].x = static_cast<s16>((i % 16u) * 160u);
			shapes[i].y = static_cast<s16>((i / 16u) * 160u);
			shapes[i].w = 24u;
			shapes[i].h = 24u;
			shapes[i].material = 1u;
		}
		grid.build({shapes.data(), shapes.size()});
		if (!grid.ready()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00000902u);
			return;
		}
		u32 sum = 0u;
		const u32 t0 = eng::debug::DebugPeripheral::cycle_counter();
		for (u32 r = 0u; r < kReps; ++r) {
			for (u16 i = 0u; i < kQueries; ++i) {
				const s16 x = static_cast<s16>((i % 16u) * 160u + 12u + (r & 3u));
				const s16 y = static_cast<s16>((i / 16u) * 160u + 12u);
				if (grid.solid_at({shapes.data(), shapes.size()}, x, y)) ++sum;
			}
		}
		const u32 t1 = eng::debug::DebugPeripheral::cycle_counter();
		if (sum == 0u) {
			eng::debug::mark_failed(g_eng_run_status, 0x00000903u);
			return;
		}
		const u32 grid_cycles = (t1 - t0) / (kReps * u32(kQueries));
		u32 linear_sum = 0u;
		const u32 t2 = eng::debug::DebugPeripheral::cycle_counter();
		for (u32 r = 0u; r < kReps; ++r) {
			for (u16 i = 0u; i < kQueries; ++i) {
				const s16 x = static_cast<s16>((i % 16u) * 160u + 12u + (r & 3u));
				const s16 y = static_cast<s16>((i / 16u) * 160u + 12u);
				for (u16 k = 0u; k < shapes.size(); ++k) {
					const auto& s = shapes[k];
					if (s.material != 0u && x >= s.x && x < s16(s.x + s.w) &&
					    y >= s.y && y < s16(s.y + s.h)) { ++linear_sum; break; }
				}
			}
		}
		const u32 t3 = eng::debug::DebugPeripheral::cycle_counter();
		if (linear_sum == 0u) {
			eng::debug::mark_failed(g_eng_run_status, 0x00000904u);
			return;
		}
		const u32 linear_cycles = (t3 - t2) / (kReps * u32(kQueries));
		eng::debug::mark_ready(g_eng_run_status,
			(grid_cycles & 0xffffu) | ((linear_cycles & 0xffffu) << 16u));
	}

	void update(eng::amiga::AmigaBackend&, eng::GameContext&) {}
	void render(eng::amiga::AmigaBackend&, eng::GameContext&) {}
};

ShapeGridCost g_game {};

} // namespace

int main() {
	eng::amiga::ensure_boot();
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	backend.set_vblank_sleep(false);
	eng::Engine engine {backend, g_game};
	(void)eng::os::init(engine, 0u);
	engine.set_blit_service_enabled(false);
	engine.run_frames(0xffffu);
	return 0;
}
