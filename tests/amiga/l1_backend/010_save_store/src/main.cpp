// L1-010: SaveStore real en AmigaDOS (dh1), con escritura diferida y segunda ejecución.
//
// Primera ejecución: el slot no existe, se escribe v1, se comprueba la lectura en caché,
// se prueba erase en otro slot y flush_saves() deja el fichero definitivo en dh1. Segunda
// ejecución: se lee v1 del fichero en prestart antes de arrancar el App, se sustituye por v2 y
// flush_saves() reemplaza el fichero existente. La sonda publica el detalle de la fase en `detail`.

#include <eng/api/api.hpp>
#include <eng/os/file.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <exec/execbase.h>
#include <proto/exec.h>

#include "support/gcc8_c_support.h"

struct ExecBase* SysBase = nullptr;

extern "C" {
__attribute__((used)) volatile eng::debug::RunStatus g_eng_run_status {
	eng::debug::run_status_magic,
	eng::debug::run_status_version,
	static_cast<eng::u16>(eng::debug::RunState::Cold),
	0u,
	0u,
};
}

namespace {

constexpr eng::u8 kV1[] = {'L', '1', '0', '1', '0', '-', 'v', '1'};
constexpr eng::u8 kV2[] = {'L', '1', '0', '1', '0', '-', 'v', '2', '-', 'o', 'k'};
constexpr eng::u32 kDetailRun1 = 0x1ffu; // bits 0..8
constexpr eng::u32 kDetailRun2 = 0x1fu;  // bits 0..4

bool same_bytes(eng::Span<const eng::u8> a, eng::Span<const eng::u8> b) noexcept {
	if (a.size() != b.size()) return false;
	for (eng::usize i = 0u; i < a.size(); ++i) {
		if (a[i] != b[i]) return false;
	}
	return true;
}

bool file_exists(const char* path) {
	const eng::os::FileHandle h = eng::os::file_open(path, eng::os::FileMode::Read);
	if (h == 0u) return false;
	eng::os::file_close(h);
	return true;
}

struct SaveProbe {
	void prestart(auto& app) {
		auto& save = app.save();
		eng::u8 out[32] {};
		const auto first = save.read("l1010", eng::Span<eng::u8> {out, sizeof(out)});
		bool ok = save.valid();
		if (first.status == eng::SaveStatus::Missing) {
			ok = ok && save.write("l1010", eng::Span<const eng::u8> {kV1, sizeof(kV1)}).ok();
			const auto read1 = save.read("l1010", eng::Span<eng::u8> {out, sizeof(out)});
			ok = ok && read1.ok() && same_bytes(eng::Span<const eng::u8> {out, read1.bytes},
							    eng::Span<const eng::u8> {kV1, sizeof(kV1)});
			ok = ok && save.write("l1010e", eng::Span<const eng::u8> {kV1, sizeof(kV1)}).ok();
			ok = ok && save.erase("l1010e");
			ok = ok && save.read("l1010e", eng::Span<eng::u8> {out, sizeof(out)}).status ==
					 eng::SaveStatus::Missing;
			if (!ok) {
				eng::debug::mark_failed(g_eng_run_status, 0x00010101u);
				return;
			}
			m_run1 = true;
		} else if (first.status == eng::SaveStatus::Ok) {
			ok = ok && same_bytes(eng::Span<const eng::u8> {out, first.bytes},
					      eng::Span<const eng::u8> {kV1, sizeof(kV1)});
			ok = ok && save.write("l1010", eng::Span<const eng::u8> {kV2, sizeof(kV2)}).ok();
			const auto read2 = save.read("l1010", eng::Span<eng::u8> {out, sizeof(out)});
			ok = ok && read2.ok() && same_bytes(eng::Span<const eng::u8> {out, read2.bytes},
							    eng::Span<const eng::u8> {kV2, sizeof(kV2)});
			if (!ok) {
				eng::debug::mark_failed(g_eng_run_status, 0x00010102u);
				return;
			}
			m_run1 = false;
		} else {
			eng::debug::mark_failed(g_eng_run_status, 0x00010103u);
			return;
		}
		m_read_ok = ok;
		m_first_started = true;
	}

	void init(auto&) {}
	void update(auto&) {}
	void render(auto&) {}

	bool m_run1 = false;
	bool m_first_started = false;
	bool m_read_ok = false;
};

} // namespace

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	if (!backend.configure_game_memory()) {
		eng::debug::mark_failed(g_eng_run_status, 0x00010110u);
		return 0;
	}

	SaveProbe game {};
	bool prepared = false;
	bool run1 = false;
	{
		eng::App app {backend, game, backend.memory_manager()};
		game.prestart(app);
		if (!game.m_first_started) return 0;
		prepared = game.m_read_ok;
		run1 = game.m_run1;
		// AmigaDOS sigue vivo: el test persiste la caché igual que el cierre de `run_demo`.
		backend.flush_saves();
	}
	const bool disk_ok = file_exists("dh1:save_l1010.sav") &&
			     !file_exists("dh1:save_l1010.sav.tmp");
	eng::u32 detail = 0u;
	if (run1) {
		detail = (prepared ? 0x7fu : 0u) | (disk_ok ? 0x80u : 0u) |
			 (file_exists("dh1:save_l1010e.sav") ? 0u : 0x100u);
		if (detail != kDetailRun1) {
			eng::debug::mark_failed(g_eng_run_status, detail);
			return 0;
		}
	} else {
		detail = (prepared ? 0x0fu : 0u) | (disk_ok ? 0x10u : 0u);
		if (detail != kDetailRun2) {
			eng::debug::mark_failed(g_eng_run_status, detail);
			return 0;
		}
	}
	eng::debug::mark_ready(g_eng_run_status, detail);
	return 0;
}
