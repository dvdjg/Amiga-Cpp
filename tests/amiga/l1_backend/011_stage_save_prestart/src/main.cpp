// L1-011: run_stage_game real en Amiga con prestart(auto&) + StageApp::save().
//
// El juego guarda un payload en SaveStore durante `prestart` (antes del takeover), lo relee
// en `init` (misma caché del backend), comprueba erase y publica el resultado en `detail`
// una vez que el host de escenario ha materializado la capa mínima.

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

/// Juego de escenario mínimo: guarda en `prestart`, relee en `init` y registra una capa.
struct StageSaveProbe {
	eng::BackgroundLayer bg {};
	eng::u32 detail = 0u;
	eng::u16 frames = 0u;
	bool layer_added = false;

	void prestart(auto& app) {
		auto& save = app.save();
		const eng::u8 payload[] = {'p', 'r', 'e', 's', 't', 'a', 'r', 't'};
		eng::u8 out[16] {};
		bool ok = save.valid();
		const bool wrote = save.write("stage", eng::Span<const eng::u8> {payload, sizeof(payload)}).ok();
		const auto read = save.read("stage", eng::Span<eng::u8> {out, sizeof(out)});
		const bool match = read.ok() && read.bytes == sizeof(payload) &&
				   same_bytes(eng::Span<const eng::u8> {out, read.bytes},
					      eng::Span<const eng::u8> {payload, sizeof(payload)});
		const bool wrote_tmp = save.write("stage_tmp", eng::Span<const eng::u8> {payload, sizeof(payload)}).ok();
		const bool erased = wrote_tmp && save.erase("stage_tmp");
		const bool erase_ok = erased && save.read("stage_tmp", eng::Span<eng::u8> {out, sizeof(out)}).status ==
					      eng::SaveStatus::Missing;
		if (ok) detail |= 1u;
		if (wrote) detail |= 2u;
		if (match) detail |= 4u;
		if (erase_ok) detail |= 8u;
	}

	void init(auto& app) {
		eng::u8 out[16] {};
		const auto read = app.save().read("stage", eng::Span<eng::u8> {out, sizeof(out)});
		const eng::u8 payload[] = {'p', 'r', 'e', 's', 't', 'a', 'r', 't'};
		if (read.ok() && read.bytes == sizeof(payload) &&
		    same_bytes(eng::Span<const eng::u8> {out, read.bytes},
			       eng::Span<const eng::u8> {payload, sizeof(payload)})) {
			detail |= 16u;
		}
		bg.bitmap = eng::Bitmap {layer_view()};
		bg.view_w = kViewW;
		bg.view_h = kViewH;
		bg.y = 0;
		bg.depth = 0u;
		bg.parallax_shift = 0u;
		bg.scroll_x = 0;
		layer_added = app.add_background_layer(bg);
		if (layer_added) detail |= 32u;
	}

	void update(auto& app) {
		++frames;
		if (app.surface().valid()) detail |= 64u;
		eng::amiga::mark_ready(detail);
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
