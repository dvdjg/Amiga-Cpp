// Demo 217: Beginning Fields desde DH1 con `LevelFile`, paginas en 4 slots y
// desalojo LRU real. Toda la E/S se completa en `prestart()` antes de que la
// escena tome el display: `LevelFile` valida `map.bundle` y el banco de paginas
// se reparte entre los 4 slots Chip y una pagina de staging (pagina 4). El
// scroll horizontal cruza las 5 bandas de 8 columnas (128 px): al entrar una
// banda nueva, `TilePageSlots` desaloja la victima LRU de la cache logica y del
// banco DMA, y `PageSwapSource` intercambia en sitio la pagina entrante
// (staging) con la victima (slot), de modo que la victima queda en staging para
// su recarga.

#include <eng/api/api.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/paged_level_presenter.hpp>
#include <eng/map/tile_page_prefetcher.hpp>
#include <eng/os/file.hpp>
#include <eng/platform/amiga/entry.hpp>

// Banco de slots en Chip (fuera del MemoryManager): 4 x 320 tiles x 192 B = 245760 B.
__asm__(".section page_slots.MEMF_CHIP, \"aw\"\n"
	".globl g_slot_bank\ng_slot_bank:\n"
	".align 4\n"
	".space 245760\n"
	".globl g_slot_bank_size\ng_slot_bank_size:\n"
	".long 245760");
extern "C" unsigned char g_slot_bank[];
extern "C" const unsigned int g_slot_bank_size;

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kPlanes = 6u;
constexpr eng::u16 kRingHeight = 256u; // X-only Ring: sin corkscrew vertical
constexpr eng::u16 kPageTiles = 320u;
constexpr eng::u16 kBandRows = 8u;
constexpr eng::s32 kBandPixels = static_cast<eng::s32>(kBandRows) * kTile;
constexpr eng::u32 kPageBytes = 320u * 2u * 16u * 6u; // 61440 B por banda EHB
constexpr eng::u32 kPagesBytes = kPageBytes * 5u;      // 5 bandas
constexpr eng::u16 kSlotCount = 4u;
constexpr eng::u16 kPageCount = 5u;
constexpr eng::u32 kPrefetchWords = 4096u;
constexpr eng::u32 kMaxBundleBytes = 8192u;
constexpr eng::u16 kPaletteColors = 32u;
constexpr eng::u32 kSwapChunkBytes = 4096u; // bytes intercambiados por frame en la recarga (múltiplo de 4)
constexpr eng::u32 kReadyFrame = 260u;
constexpr eng::u32 kReadyDetailBase = 0x21700000u;
constexpr eng::u16 kHudPeriod = 30u;

constexpr eng::playfield::ScrollConsts kScrollConsts {
	kTile, kTile, kRingHeight, static_cast<eng::u32>(kRingHeight) * kPlanes, kPlanes};

eng::u16 g_palette[kPaletteColors] {};
alignas(4) eng::u8 g_staging[kPageBytes] {}; ///< única página fuera de los 4 slots

using Presenter = eng::playfield::PagedLevelPresenter<kScrollConsts, eng::amiga::AmigaBackend>;
using BundleFile = eng::LevelFile<kMaxBundleBytes>;

/// Fuente cooperativa para 4 slots / 5 páginas: la página que falta vive en
/// `staging`; al cargarla, el slot ya contiene la víctima LRU y se intercambian
/// ambos buffers en sitio. `outside` pasa a ser la víctima.
struct PageSwapSource {
	eng::map::TilePageSlots* slots = nullptr;
	eng::u8* staging = nullptr;
	eng::u16 page_bytes = 0u;
	eng::u16 outside = 0xffffu;
	eng::u32 progress = 0u;

	constexpr void configure(eng::map::TilePageSlots& s, eng::u8* buffer, eng::u16 bytes,
				 eng::u16 outside_page) noexcept {
		slots = &s;
		staging = buffer;
		page_bytes = bytes;
		outside = outside_page;
		progress = 0u;
	}

	[[nodiscard]] eng::map::TilePageSource source() noexcept {
		return eng::map::TilePageSource {this, &begin_cb, &poll_cb};
	}

	static bool begin_cb(void* user, eng::u16 page, eng::u32) noexcept {
		PageSwapSource& self = *static_cast<PageSwapSource*>(user);
		if (self.slots == nullptr || self.staging == nullptr || self.outside != page) return false;
		const eng::u16 victim = self.slots->last_evicted();
		if (victim == eng::map::TilePageSlots::kNoSlot) return false;
		self.outside = victim;
		self.progress = 0u;
		return true;
	}

	/// Intercambia como máximo `kSwapChunkBytes` por llamada; el prefetcher
	/// acumula `source_progress` y completa la página en varios frames.
	static eng::u16 poll_cb(void* user, eng::u16, eng::Span<eng::u8> destination) noexcept {
		PageSwapSource& self = *static_cast<PageSwapSource*>(user);
		if (self.staging == nullptr || self.progress >= self.page_bytes || destination.empty()) {
			return 0u;
		}
		const eng::u32 remaining = self.page_bytes - self.progress;
		eng::u32 chunk = remaining < kSwapChunkBytes ? remaining : kSwapChunkBytes;
		if (destination.size() < chunk) chunk = static_cast<eng::u32>(destination.size());
		if (chunk == 0u) return 0u;
		const eng::u32 words = chunk / 4u;
		eng::u32* destination_words = reinterpret_cast<eng::u32*>(destination.data());
		eng::u32* staging_words = reinterpret_cast<eng::u32*>(self.staging + self.progress);
		eng::u32 i = 0u;
		for (; i + 4u <= words; i += 4u) {
			const eng::u32 a0 = destination_words[i]; destination_words[i] = staging_words[i]; staging_words[i] = a0;
			const eng::u32 a1 = destination_words[i + 1u]; destination_words[i + 1u] = staging_words[i + 1u]; staging_words[i + 1u] = a1;
			const eng::u32 a2 = destination_words[i + 2u]; destination_words[i + 2u] = staging_words[i + 2u]; staging_words[i + 2u] = a2;
			const eng::u32 a3 = destination_words[i + 3u]; destination_words[i + 3u] = staging_words[i + 3u]; staging_words[i + 3u] = a3;
		}
		for (; i < words; ++i) {
			const eng::u32 saved = destination_words[i];
			destination_words[i] = staging_words[i];
			staging_words[i] = saved;
		}
		self.progress += chunk;
		return static_cast<eng::u16>(chunk);
	}
};

struct FileBundleGame {
	Presenter m_presenter {};
	eng::map::TilePagePrefetcher m_prefetcher {};
	PageSwapSource m_swap_source {};
	BundleFile m_bundle {1u};
	eng::debug::HostHud m_hud {};
	eng::util::TextLine<96> m_stats {};
	eng::s32 m_cam_x = 0;
	eng::s32 m_cam_y = 0;
	eng::s32 m_max_cam_x = 0;
	eng::s32 m_dir = 1;
	eng::u16 m_pinned[kSlotCount] {};
	eng::u8 m_pinned_count = 0u;
	bool m_loaded = false;
	bool m_ready = false;

	[[nodiscard]] eng::u32 misses() const noexcept { return m_prefetcher.requested_pages(); }
	[[nodiscard]] eng::u32 completed() const noexcept { return m_prefetcher.completed_pages(); }
	[[nodiscard]] eng::u32 bytes() const noexcept { return m_prefetcher.bytes_completed(); }

	/// Equivalente a `prestart` de `run_demo`: se ejecuta con AmigaDOS vivo antes
	/// de que el presenter arranque el display. Carga y valida `map.bundle` con
	/// `LevelFile` y reparte `pages.bin` en los 4 slots + staging.
	[[nodiscard]] bool prestart() {
		if (!m_bundle.begin("dh1:map.bundle")) return false;
		for (eng::u8 i = 0u; i < 8u && m_bundle.pending(); ++i) (void)eng::os::file_pump();
		eng::os::Msg msg {};
		while (eng::os::system_port().pop(msg)) (void)m_bundle.on_msg(msg);
		if (!m_bundle.done() || m_bundle.failed()) return false;
		const eng::os::FileHandle handle = eng::os::file_open("dh1:pages.bin", eng::os::FileMode::Read);
		if (handle == 0u) return false;
		if (eng::os::file_size(handle) != kPagesBytes) {
			eng::os::file_close(handle);
			return false;
		}
		eng::u32 offset = 0u;
		for (eng::u16 p = 0u; p < kPageCount; ++p) {
			eng::u8* destination = p < kSlotCount ? g_slot_bank + static_cast<eng::u32>(p) * kPageBytes
							      : g_staging;
			const eng::s32 n = eng::os::file_read_sync(
				handle, eng::Span<eng::u8> {destination, kPageBytes}, offset);
			if (n != static_cast<eng::s32>(kPageBytes)) {
				eng::os::file_close(handle);
				return false;
			}
			offset += kPageBytes;
		}
		eng::os::file_close(handle);
		m_loaded = true;
		return true;
	}

	void build_palette() {
		const auto& asset = m_presenter.level().asset();
		const eng::u16 count = asset.palette_count() < kPaletteColors ? asset.palette_count()
									      : kPaletteColors;
		for (eng::u16 i = 0u; i < count; ++i) g_palette[i] = asset.palette_word(i);
	}

	/// Fija la ventana de hasta 4 bandas (visibles + lookahead en la direccion de
	/// avance) y las pinea en la caché: el prefetcher sólo puede desalojar páginas
	/// fuera de la ventana. Las bandas que faltan se piden; las ya listas se conservan.
	void update_window() {
		auto& pages = m_presenter.level().pages();
		for (eng::u8 i = 0u; i < m_pinned_count; ++i) pages.unpin(m_pinned[i]);
		m_pinned_count = 0u;
		const auto add_band = [&](eng::s32 band) {
			if (band < 0 || band >= static_cast<eng::s32>(pages.page_count()) ||
			    m_pinned_count >= kSlotCount) {
				return;
			}
			const eng::u16 p = static_cast<eng::u16>(band);
			for (eng::u8 i = 0u; i < m_pinned_count; ++i) {
				if (m_pinned[i] == p) return;
			}
			(void)pages.pin(p);
			m_presenter.slots().touch(p);
			m_pinned[m_pinned_count++] = p;
		};
		const eng::u16 first = static_cast<eng::u16>(m_cam_x / kBandPixels);
		const eng::u16 last = static_cast<eng::u16>((m_cam_x + kWidth - 1) / kBandPixels);
		for (eng::s32 b = first; b <= last; ++b) add_band(b);
		// La columna de guarda/fetch del anillo puede pedir la banda siguiente; en un mapa
		// toroidal esa banda envuelve a la 0 (o a la última). Si sólo se pidieran bandas en
		// rango, la guarda dibujaría placeholder de una página desalojada en el borde.
		const eng::s32 page_count = static_cast<eng::s32>(pages.page_count());
		const bool wraps = m_presenter.level().base().wrap_x != 0u;
		eng::s32 ahead = m_dir > 0 ? static_cast<eng::s32>(last) + 1
					    : static_cast<eng::s32>(first) - 1;
		for (eng::u8 tries = 0u; tries < static_cast<eng::u8>(kSlotCount * 2u) &&
		     m_pinned_count < kSlotCount; ++tries) {
			if (ahead < 0 || ahead >= page_count) {
				if (!wraps) break;
				if (ahead < 0) ahead += page_count;
				else ahead -= page_count;
			}
			if (ahead < 0 || ahead >= page_count) break;
			add_band(ahead);
			ahead += m_dir > 0 ? 1 : -1;
		}
		for (eng::u8 i = 0u; i < m_pinned_count; ++i) {
			const eng::u16 p = m_pinned[i];
			if (!pages.ready(p)) (void)m_prefetcher.request(p);
		}
	}

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		eng::debug::mark_init_started(eng::debug::g_eng_run_status);
		// 104K chip (ring de la escena + copper), 16K slow (estado), 8K fast (CPU).
		if (!backend.configure_memory({104u * 1024u, 16u * 1024u, 8u * 1024u})) {
			eng::amiga::mark_failed(eng::debug::BootFail::Memory);
			return;
		}
		if (!prestart()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::LevelOpenOptions options {};
		options.viewport_w = kWidth;
		options.viewport_h = kHeight;
		if (!m_presenter.open(m_bundle.bytes(), options, kSlotCount, 0u, kPageTiles)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		auto& asset = m_presenter.level().asset();
		if (asset.planes() != kPlanes || asset.tile_width() != kTile || asset.tile_height() != kTile ||
		    asset.layer(0u).width * kTile < kWidth) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		auto& pages = m_presenter.level().pages();
		if (pages.page_count() != kPageCount) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_max_cam_x = static_cast<eng::s32>(asset.layer(0u).width * kTile) -
			      static_cast<eng::s32>(kWidth);
		build_palette();
		auto& cfg = m_presenter.config();
		cfg.fetch_mode = 0u;
		cfg.x_mode = eng::playfield::AxisPolicy::Ring;
		cfg.y_mode = eng::playfield::AxisPolicy::Off;
		cfg.direction = eng::playfield::DirectionPolicy::Bidirectional;
		cfg.display_height = kRingHeight;
		cfg.max_step = 2u;
		cfg.blocks_prebuilt = g_slot_bank;
		cfg.blocks_prebuilt_size = g_slot_bank_size;
		cfg.palette = g_palette;

		for (eng::u16 p = 0u; p < pages.page_count(); ++p) (void)pages.evict(p);
		// Slots 0..3 = paginas 0..3; staging = pagina 4 (unica Missing).
		for (eng::u16 p = 0u; p < kSlotCount; ++p) {
			if (m_presenter.slots().assign(pages, p) != p) {
				eng::amiga::mark_failed(eng::debug::BootFail::Game);
				return;
			}
			pages.complete(p);
			m_presenter.slots().touch(p);
		}
		m_swap_source.configure(m_presenter.slots(), g_staging, static_cast<eng::u16>(kPageBytes),
					kSlotCount);
		m_prefetcher.configure(pages,
			eng::as_chip(eng::Pattern {g_slot_bank, g_slot_bank_size}),
			static_cast<eng::u16>(kPageBytes), {}, kPageBytes);
		m_prefetcher.bind_source(m_swap_source.source());
		m_prefetcher.bind_slots(m_presenter.slots());
		m_presenter.bind_page_prefetcher(m_prefetcher, kPrefetchWords);
		m_cam_x = 0;
		m_cam_y = 0;
		m_dir = 1;
		m_presenter.track_camera(&m_cam_x, &m_cam_y);
		update_window();
		if (!m_presenter.begin(backend.memory_manager(), backend)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_ready = true;
	}

	void update(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!m_ready) return;
		m_cam_x += m_dir * 2;
		if (m_cam_x >= m_max_cam_x) {
			m_cam_x = m_max_cam_x;
			m_dir = -1;
		} else if (m_cam_x <= 0) {
			m_cam_x = 0;
			m_dir = 1;
		}
		update_window();
		m_presenter.frame(backend);
		if ((context.frame.frame_index % kHudPeriod) == 0u) {
			m_stats.clear();
			m_stats << "miss=" << misses() << " evict=" << m_presenter.slots().evictions()
				<< " pages=" << completed() << " KB=" << (bytes() >> 10u);
			m_hud.draw(backend.debug(), "217 FILE MAPBUNDLE", eng::debug::Version {1u, 0u},
				   context.frame.frame_index, eng::debug::prof_clock(), m_stats.c_str());
		}
	}

	void render(eng::amiga::AmigaBackend&, eng::GameContext& context) {
		if (!m_ready) return;
		if (context.frame.frame_index >= kReadyFrame) {
			const eng::u32 detail = kReadyDetailBase |
				((m_presenter.slots().evictions() & 0xffu) << 16u) |
				((completed() & 0xffu) << 8u) | (misses() & 0xffu);
			eng::amiga::mark_ready(detail);
		}
		eng::debug::probe_when_ready(eng::debug::g_eng_run_status, context.frame.frame_index);
	}
};

} // namespace

int main() {
	eng::amiga::ensure_boot();
	eng::amiga::AmigaBackend backend {};
	backend.set_vblank_sleep(false);
	FileBundleGame game {};
	eng::Engine engine {backend, game};
	(void)eng::os::init(engine, 0u);
	engine.run_frames(0xffffu);
	return 0;
}
