// L1-011: run_stage_game real en Amiga con prestart(auto&), StageApp::save() y salida controlada.
//
// Dos ejecuciones encadenadas por verify.sh sobre el mismo dh1:
//  - fase 1: prestart escribe v1 en SaveStore, erase de un slot temporal y update pide
//    request_stop(); al volver al SO, run_demo ejecuta flush_saves() y crea el fichero;
//  - fase 2: un proceso nuevo lee v1 del fichero en prestart (antes del takeover), escribe v2
//    y de nuevo pide request_stop(); flush_saves() sustituye el fichero por rename.

#include <eng/api/game_api.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

constexpr eng::u16 kViewW = 320u;
constexpr eng::u16 kViewH = 256u;
constexpr eng::u16 kWorldW = 336u;
constexpr eng::u16 kWorldH = 256u;
constexpr eng::u8 kPlanes = 1u;
constexpr eng::u16 kRowBytes = kWorldW / 8u;
constexpr eng::u32 kLayerBytes = static_cast<eng::u32>(kRowBytes) * kWorldH * kPlanes;
constexpr eng::u32 kReadyDetail = 0x7fu; // bits 0..6
constexpr eng::u8 kV1[] = {'s', 't', 'a', 'g', 'e', '-', 'v', '1'};
constexpr eng::u8 kV2[] = {'s', 't', 'a', 'g', 'e', '-', 'v', '2', '-', 'o', 'k'};

alignas(16) eng::u8 g_layer[kLayerBytes] {};

eng::graphics::ChipBitmapView<eng::PlaneTag> layer_view() {
	eng::ChipView<eng::PlaneTag> chip {
		eng::Address<eng::MemoryKind::Chip>::from_storage(g_layer), sizeof(g_layer)};
	return eng::graphics::planar_bitmap_view(chip, kWorldW, kWorldH, kPlanes,
						 eng::graphics::PlaneLayout::Interleaved);
}

bool same_bytes(eng::Span<const eng::u8> a, eng::Span<const eng::u8> b) noexcept {
	if (a.size() != b.size()) return false;
	for (eng::usize i = 0u; i < a.size(); ++i) {
		if (a[i] != b[i]) return false;
	}
	return true;
}

/// Juego de escenario mínimo: guarda en prestart, relee en init, registra una capa y pide
/// terminar el bucle para que el host haga flush_saves() al restaurar AmigaDOS.
struct StageSaveProbe {
	eng::BackgroundLayer bg {};
	eng::u32 detail = 0u;
	eng::u16 frames = 0u;
	eng::u8 phase = 0u; // 1 = sin fichero (v1), 2 = v1 leído de disco (escribe v2)

	void prestart(auto& app) {
		auto& save = app.save();
		eng::u8 out[16] {};
		const auto first = save.read("stage", eng::Span<eng::u8> {out, sizeof(out)});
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
		if (!save.valid()) return;
		const bool wrote = save.write("stage", eng::Span<const eng::u8> {expected, expected_len}).ok();
		const auto read = save.read("stage", eng::Span<eng::u8> {out, sizeof(out)});
		const bool match = read.ok() && read.bytes == expected_len &&
				   same_bytes(eng::Span<const eng::u8> {out, read.bytes},
					      eng::Span<const eng::u8> {expected, expected_len});
		if (wrote && match) detail |= 2u;
		const bool wrote_tmp = save.write("stage_tmp", eng::Span<const eng::u8> {expected, expected_len}).ok();
		const bool erased = wrote_tmp && save.erase("stage_tmp");
		const bool erase_ok = erased && save.read("stage_tmp", eng::Span<eng::u8> {out, sizeof(out)}).status ==
					      eng::SaveStatus::Missing;
		if (erase_ok) detail |= 8u;
	}

	void init(auto& app) {
		eng::u8 out[16] {};
		const auto read = app.save().read("stage", eng::Span<eng::u8> {out, sizeof(out)});
		const eng::u8* expected = phase == 2u ? kV2 : kV1;
		const eng::usize expected_len = phase == 2u ? sizeof(kV2) : sizeof(kV1);
		if (read.ok() && read.bytes == expected_len &&
		    same_bytes(eng::Span<const eng::u8> {out, read.bytes},
			       eng::Span<const eng::u8> {expected, expected_len})) {
			detail |= 4u;
		}
		bg.bitmap = eng::Bitmap {layer_view()};
		bg.view_w = kViewW;
		bg.view_h = kViewH;
		bg.y = 0;
		bg.depth = 0u;
		bg.parallax_shift = 0u;
		bg.scroll_x = 0;
		if (app.add_background_layer(bg)) detail |= 16u;
	}

	void update(auto& app) {
		++frames;
		if (app.surface().valid()) detail |= 32u;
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

StageSaveProbe g_game {};

int main() {
	eng::GameDisplay display {};
	display.width = kViewW;
	display.height = kViewH;
	display.color_depth = 1u;
	display.name = "STAGE SAVE PRESTART";
	display.number = 11u;
	display.version_major = 1u;
	display.version_minor = 0u;
	const int rc = eng::run_stage_game(g_game, display);
	return rc;
}
