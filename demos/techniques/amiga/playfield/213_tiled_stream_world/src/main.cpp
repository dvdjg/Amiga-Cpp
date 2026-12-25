// Demo 213: Beginning Fields paginado por bandas, con páginas desde fichero.
//
// El banco de páginas vive en `dh1:pages.bin`; solo dos slots están en Chip.
// `FileTilePageSource` lee la página y `TilePagePrefetcher` la copia al slot.
// `PagedLayerView` resuelve VisualId -> página -> slot.

#include <eng/api/api.hpp>
#include <eng/audio/audio_system.hpp>
#include <eng/debug/run_status.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/field/paged_level_presenter.hpp>
#include <eng/map/file_tile_page_source.hpp>
#include <eng/map/tile_page_fence.hpp>
#include <eng/map/tile_page_prefetcher.hpp>
#include <eng/os/file.hpp>
#include <eng/platform/amiga/backend.hpp>


#include "../../../../../../out/assets/tiled/beginning-fields-band/map_bundle.h"


// Banco de slots (Chip, 2 páginas de 320 tiles).
__asm__(".section pages_slot.MEMF_CHIP, \"aw\"\n"
	".globl g_slot_bank\ng_slot_bank:\n"
	".align 2\n"
	".space 307200\n"
	".globl g_slot_bank_size\ng_slot_bank_size:\n"
	".long 307200");
extern "C" unsigned char g_slot_bank[];
extern "C" const unsigned int g_slot_bank_size;

namespace {

namespace playfield = eng::playfield;

constexpr eng::u16 kTile = 16u;
constexpr eng::u16 kViewportW = 320u;
constexpr eng::u16 kViewportH = 256u;
constexpr eng::u8 kPlanes = TILED_MAP_PLANES;
constexpr eng::u16 kPageTiles = 320u;
constexpr eng::u16 kSlotCount = 5u;
constexpr eng::u32 kPageBytes = kPageTiles * (kTile / 8u) * kTile * kPlanes;
constexpr eng::u32 kPrefetchWords = 4096u;
constexpr eng::u32 kReadyDetail = 0x21300000u;
constexpr eng::u32 kAudioAliveBit = 0x1u;
constexpr eng::u32 kAudioFailBits = 0xf0u;
constexpr eng::u32 kBandPixels = 128u;

constexpr playfield::ScrollConsts kScrollConsts {
	kTile, kTile, kViewportH, static_cast<eng::u32>(kViewportH) * kPlanes, kPlanes};


eng::u16 g_palette[32] {};
eng::u8 g_file_staging[kPageBytes] {};

struct DemoGame {
	using Presenter = playfield::PagedLevelPresenter<kScrollConsts, eng::amiga::AmigaBackend>;
	eng::Ref<Presenter> presenter {};
	eng::map::TilePagePrefetcher prefetcher {};
	eng::map::FileTilePageSource file_source {};

	eng::s32 camera_x = 0;
	eng::s32 camera_y = 0;
	eng::u16 requested_band = 0xffffu;
	bool ready = false;

	void build_palette() {
		const auto& asset = presenter->level().asset();
		const eng::u16 count = asset.palette_count() < 32u ? asset.palette_count() : 32u;
		for (eng::u16 i = 0u; i < count; ++i) g_palette[i] = asset.palette_word(i);
	}

	bool wait_for(eng::u16 page) {
		if (presenter->level().pages().ready(page)) return true;
		if (!prefetcher.request(page)) return false;
		for (eng::u16 i = 0u; i < 600u && !presenter->level().pages().ready(page); ++i) {
		eng::os::file_pump();
			(void)prefetcher.step(kPrefetchWords);
		}
		return presenter->level().pages().ready(page);
	}

	bool pre_ready = false;
	eng::u32 m_theme_len = 0u;

	void prestart(auto& app) {
		presenter = app.template own<Presenter>();
		if (!presenter) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::debug::mark_init_started(eng::debug::g_eng_run_status);
		if (!presenter->open({kMapBundle, sizeof(kMapBundle)}, {}, kSlotCount, 0u, kPageTiles)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		build_palette();
		auto& cfg = presenter->config();
		cfg.fetch_mode = 0u;
		cfg.y_mode = playfield::AxisPolicy::Off;
		cfg.direction = playfield::DirectionPolicy::Bidirectional;
		cfg.display_height = kViewportH;
		cfg.max_step = 2u;
		cfg.blocks_prebuilt = g_slot_bank;
		cfg.blocks_prebuilt_size = g_slot_bank_size;
		cfg.palette = g_palette;

		for (eng::u16 p = 0u; p < presenter->level().pages().page_count(); ++p) {
			(void)presenter->level().pages().evict(p);
		}
		file_source.configure("dh1:pages.bin", static_cast<eng::u16>(kPageBytes),
			eng::Span<eng::u8> {g_file_staging, sizeof(g_file_staging)});
		eng::os::FileHandle probe = eng::os::file_open("dh1:pages.bin", eng::os::FileMode::Read);
		if (probe == 0u) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::os::file_close(probe);
		prefetcher.configure(presenter->level().pages(),
			eng::as_chip(eng::Pattern {g_slot_bank, g_slot_bank_size}),
			static_cast<eng::u16>(kPageBytes), {}, kPageBytes);
		prefetcher.bind_source(file_source.source());
		prefetcher.bind_slots(presenter->slots());
		presenter->bind_page_prefetcher(prefetcher, 0u);
		if (!wait_for(0u) || !wait_for(1u) || !wait_for(2u) || !wait_for(3u) || !wait_for(4u)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::os::FileHandle music = eng::os::file_open("dh1:theme.p61", eng::os::FileMode::Read);
		if (music == 0u) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		const eng::u32 music_size = eng::os::file_size(music);
		if (music_size == 0u || music_size > sizeof(g_file_staging) ||
		    eng::os::file_read_sync(music, eng::Span<eng::u8> {g_file_staging, music_size}, 0u) !=
			    static_cast<eng::s32>(music_size)) {
			eng::os::file_close(music);
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::os::file_close(music);
		m_theme_len = music_size;
		requested_band = 0u;
		pre_ready = true;
	}

	void init(auto& app) {
		if (!pre_ready) return;
		presenter->track_camera(&camera_x, &camera_y);
		if (!app.add_level(*presenter)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::audio::AudioConfig audio_cfg {};
		audio_cfg.mode = eng::audio::AudioMode::MusicOnly;
		audio_cfg.mixer_hw_mask = 0u;
		audio_cfg.music_hw_mask = 0x0fu;
		if (!app.audio_init(audio_cfg)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::audio::MusicModule module {
			eng::Span<const eng::u8>(reinterpret_cast<const eng::u8*>(g_file_staging),
						 static_cast<eng::usize>(m_theme_len))};
		if (!app.audio().play_music(module, eng::audio::MusicFormat::P61)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		ready = true;
		eng::debug::mark_ready(eng::debug::g_eng_run_status, kReadyDetail);
	}

	void update(auto& app) {
		(void)app;
		if (!ready) return;
		camera_x += 1;
		if (camera_x >= 320) camera_x = 0;
		const eng::u16 band = static_cast<eng::u16>(camera_x / kBandPixels);
		if (band != requested_band) {
			requested_band = band;
			for (eng::u16 p = band; p < presenter->level().pages().page_count() && p <= band + 4u; ++p) {
				(void)prefetcher.request(p);
			}
		}
		eng::os::file_pump();
	}

	void render(auto& app) {
		if (app.frame() == 150u) {
			const bool audio_alive = app.audio().music_playing() &&
						 app.audio().p61().is_playing() &&
						 app.audio().p61().position() != 0u;
			eng::debug::g_eng_run_status.detail =
				kReadyDetail | (audio_alive ? kAudioAliveBit : kAudioFailBits);
		}
		eng::debug::probe_when_ready(eng::debug::g_eng_run_status, app.frame());
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = kViewportW;
	display.height = kViewportH;
	display.color_depth = 1u;
	eng::MemoryConfig memory {104u * 1024u, 0u * 1024u, 8u * 1024u, 0u};
	DemoGame game {};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Active);
}
