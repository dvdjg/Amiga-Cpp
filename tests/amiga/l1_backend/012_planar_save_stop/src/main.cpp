// L1-012: run_game planar real en Amiga con prestart, App::save(), request_stop() y flush_saves().
//
// Dos ejecuciones encadenadas por verify.sh sobre el mismo dh1:
//  - fase 1: prestart escribe v1 en SaveStore, erase de un slot temporal y update pide
//    request_stop(); al volver al SO, run_demo ejecuta flush_saves() y crea el fichero;
//  - fase 2: un proceso nuevo lee v1 del fichero en prestart, escribe v2 y de nuevo pide
//    request_stop(); flush_saves() sustituye el fichero existente por rename.

#include <eng/api/game_api.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

constexpr eng::u32 kReadyDetail = 0x7fu; // bits 0..6
constexpr eng::u8 kV1[] = {'p', 'l', 'a', 'n', 'a', 'r', '-', 'v', '1'};
constexpr eng::u8 kV2[] = {'p', 'l', 'a', 'n', 'a', 'r', '-', 'v', '2', '-', 'o', 'k'};

bool same_bytes(eng::Span<const eng::u8> a, eng::Span<const eng::u8> b) noexcept {
	if (a.size() != b.size()) return false;
	for (eng::usize i = 0u; i < a.size(); ++i) {
		if (a[i] != b[i]) return false;
	}
	return true;
}

struct PlanarSaveProbe {
	eng::u32 detail = 0u;
	eng::u16 frames = 0u;
	eng::u8 phase = 0u; // 1 = sin fichero (v1), 2 = v1 leído de disco (escribe v2)

	void prestart(auto& app) {
		auto& save = app.save();
		eng::u8 out[16] {};
		const auto first = save.read("planar", eng::Span<eng::u8> {out, sizeof(out)});
		const eng::u8* expected = kV1;
		eng::usize expected_len = sizeof(kV1);
		if (first.status == eng::SaveStatus::Missing) {
			phase = 1u;
			detail |= 1u;
		} else if (first.status == eng::SaveStatus::Ok &&
			   same_bytes(eng::Span<const eng::u8> {out, first.bytes},
				      eng::Span<const eng::u8> {kV1, sizeof(kV1)})) {
			phase = 2u;
			expected = kV2;
			expected_len = sizeof(kV2);
			detail |= 1u;
		} else {
			return;
		}
		detail |= 16u; // prestart reconocido (fase 1 o 2)
		if (!save.valid()) return;
		const bool wrote = save.write("planar", eng::Span<const eng::u8> {expected, expected_len}).ok();
		const auto read = save.read("planar", eng::Span<eng::u8> {out, sizeof(out)});
		const bool match = read.ok() && read.bytes == expected_len &&
				   same_bytes(eng::Span<const eng::u8> {out, read.bytes},
					      eng::Span<const eng::u8> {expected, expected_len});
		if (wrote && match) detail |= 2u;
		const bool wrote_tmp = save.write("planar_tmp", eng::Span<const eng::u8> {expected, expected_len}).ok();
		const bool erased = wrote_tmp && save.erase("planar_tmp");
		const bool erase_ok = erased && save.read("planar_tmp", eng::Span<eng::u8> {out, sizeof(out)}).status ==
					      eng::SaveStatus::Missing;
		if (erase_ok) detail |= 8u;
	}

	void init(auto& app) {
		eng::u8 out[16] {};
		const auto read = app.save().read("planar", eng::Span<eng::u8> {out, sizeof(out)});
		const eng::u8* expected = phase == 2u ? kV2 : kV1;
		const eng::usize expected_len = phase == 2u ? sizeof(kV2) : sizeof(kV1);
		if (read.ok() && read.bytes == expected_len &&
		    same_bytes(eng::Span<const eng::u8> {out, read.bytes},
			       eng::Span<const eng::u8> {expected, expected_len})) {
			detail |= 4u;
		}
	}

	void update(auto& app) {
		++frames;
		(void)app.input();
		detail |= 32u;
		eng::amiga::mark_ready(detail);
		if (frames >= 3u && (detail & 0x3fu) == 0x3fu) {
			detail |= 64u;
			eng::amiga::mark_ready(detail);
			app.request_stop();
		}
	}

	void render(auto&) {}
};

} // namespace

PlanarSaveProbe g_game {};

int main() {
	eng::GameDisplay display {};
	display.width = 64u;
	display.height = 64u;
	display.color_depth = 2u;
	display.buffers = 1u;
	display.name = "PLANAR SAVE STOP";
	display.number = 12u;
	display.version_major = 1u;
	display.version_minor = 0u;
	const int rc = eng::run_game(g_game, display);
	return rc;
}
