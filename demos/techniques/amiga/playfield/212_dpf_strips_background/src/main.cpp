// Lanzar:
//   Depurar   : bash ./tools/build/build-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --debug   && bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --keep-running
//   Optimizada: bash ./tools/build/build-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --release && bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --keep-running

// ============================================================================
// Demo 212 — fondo DPF de tiras desde un único framebuffer (320x427)
// ============================================================================
//
// Tutorial (§1.13 de AGENTS.md): un fondo DPF 3+3 **precocinado** (png2amiga
// `--mode lores --dpf --strips`) vive entero en **un único bitmap** de 320x427;
// una ventana de 320x212 se desliza en vertical sobre él y las tiras de paleta
// por línea siguen a la imagen. No hay tiles ni streaming: el framebuffer es el
// asset y el coste por frame es parchear la copperlist inactiva y publicarla.
//
// El trabajo de hardware lo encapsula `eng::playfield::PaletteStripScroll`
// (`engine/include/eng/field/palette_strip_scroll.hpp`), validado por HOST-512:
//   - Emite una vez la cabecera (DMACON/BPLCONx/DIW/DDF/paleta) y las 427
//     entradas (9 MOVEs base + WAIT1 + 20 MOVEs de tira + WAIT2) en **dos**
//     bloques de Copper.
//   - Por frame parchea la lista inactiva (COP2LC, 6 punteros BPLxPT y las WAIT
//     de la ventana) y la publica con COP1LC en VBlank. El doble buffer evita
//     que el Copper ejecute una ventana mientras la CPU escribe otra.
//   - La ventana visible (44..256) no cruza la línea 255: no hace falta el par
//     de overflow del Copper.
//
// Por qué NO se usa `run_frames` (IRQ): bajo un SO vivo (runner/Shell) el
// planificador de Exec reescribe INTENA y el camino de `Wait()` puede morir
// (familia 212/DT-011). Esta demo usa el modo por sondeo validado en la 119/128
// y toma de control canónica (`takeover_system`). Ver
// `docs/debugging/investigaciones/212-vblank-irq-apagada-por-el-so.md`.
//
// Asset: `assets/amiga/fromthe/fromthe.cpp` (viewer de png2amiga) ->
// `tools/assets/png2amiga-viewer-to-asset.mjs` -> `out/assets/fromthe/`.
// ============================================================================

#include <eng/api/api.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/field/canvas_playfield.hpp>
#include <eng/field/diff_text.hpp>
#include <eng/field/palette_strip_scroll.hpp>
#include <eng/graphics/composition/limits.hpp>
#include <eng/platform/amiga/backend.hpp>

// Constantes, paleta y declaraciones del asset (generado por el prebuild).
#include "../../../../../../out/assets/fromthe/fromthe_asset.h"

// `SysBase` y `g_eng_run_status` los define el engine (débiles, `amiga_boot.cpp`);
// la demo no declara plomería de plataforma (gate `demo-ergonomics`).

// Bitplanes DMA (6 planos interleaved, 40 B por plano y fila) en Chip. El
// runner carga las secciones `.MEMF_CHIP` en Chip RAM; `Address::from_storage`
// es la frontera documentada que usa esa garantía.
__asm__(".section fromthe_planes.MEMF_CHIP, \"aw\"\n"
	".globl fromthe_planes\nfromthe_planes:\n"
	".align 2\n"
	".incbin \"out/assets/fromthe/fromthe_planes.bin\"\n");

// MOVEs de tira (29 por línea: 9 base + 20 de barrido) en solo lectura; la CPU
// los lee una vez en init para construir la copperlist.
__asm__(".section .rodata\n"
	".globl fromthe_strips\nfromthe_strips:\n"
	".align 2\n"
	".incbin \"out/assets/fromthe/fromthe_strips.bin\"\n");

namespace {

namespace asset = fromthe_asset;
namespace copper = eng::copper;

using eng::s8;
using eng::s16;
using eng::u16;
using eng::u32;
using eng::u8;

// Ventana visible configurable en compilación: 212 (por defecto), 171 o 256.
// 212/171 empiezan en la línea 44; 256 empieza en 0 y no puede bajar más.
#ifndef K212_WINDOW_HEIGHT
#define K212_WINDOW_HEIGHT 212
#endif
constexpr u16 kWindowHeight = static_cast<u16>(K212_WINDOW_HEIGHT);
// 256 exige VSTART=0 y un WAIT de Copper en la línea 0 que el módulo no cubre:
// la ventana se ve con ruido horizontal (probado on-target). Solo 171 y 212.
static_assert(kWindowHeight != 256u,
	      "K212_WINDOW_HEIGHT=256 no esta validado (VSTART=0/WAIT linea 0); usar 171 o 212");
constexpr bool kWindowFromZero = kWindowHeight == 256u;
constexpr u16 kFirstRasterLine = kWindowFromZero ? 0u : 44u;
constexpr u16 kDiwStart = kWindowFromZero ? 0x0081u : 0x2c81u; // VSTART=0/44
constexpr u16 kDiwStop = (kWindowHeight == 171u) ? 0xd7c1u : 0x00c1u; // VSTOP=215/256
constexpr u16 kDdfStart = 0x0038u; // 20 palabras/fila en lores (AHRM cap. 3)
constexpr u16 kDdfStop = 0x00d0u;
// PF1 (canvas HUD de 3 planos, fila 120) y PF2 (imagen de 6 planos, fila 240).
constexpr u16 kPf1Modulo = static_cast<u16>(3u * asset::kBytesPerRow - asset::kBytesPerRow); // 80
constexpr u16 kPf2Modulo = static_cast<u16>(asset::kRowBytes - asset::kBytesPerRow);         // 200
constexpr u16 kMaxScroll = static_cast<u16>(asset::kImageHeight - kWindowHeight);             // 215/256/171
constexpr u8 kFirstVisibleFrame = 2u; // margen para que el primer frame esté estable
// El overlay del host (UaeLib) es síncrono; el primer texto sale a 1 s, con la
// ventana de fps llena, y después se redibuja cada 5 s. `tick` mantiene el fps
// cada frame sin host; el `clear` es obligatorio (la capa de texto no tiene fondo).
constexpr u32 kHudFirstFrame = 50u;
constexpr u32 kHudPeriodFrames = 250u;
constexpr u32 kReadyDetail = 0x21200000u; // marcador 0x21 en el byte alto de `detail`

constexpr eng::debug::Version kVersion {1u, 0u}; // el build inyecta el número de build

/// Etapas de init con nombre (AGENTS §1.18: sin códigos hexadecimales en `mark_failed`).
enum class Fail : u32 {
	Memory = 0x00021201u,
	Scroll = 0x00021202u,
	Pf1 = 0x00021203u,
};

/// Tipo de la capa de tiras: el asset fija filas, ventana, MOVEs base y de tira.
using StripScroll = eng::playfield::PaletteStripScroll<
	asset::kImageHeight, asset::kBaseMoves, asset::kMovesPerLine>;

/// Estado del scroll y de la capa. Vive en BSS (no en la pila de main).
struct DpfStripsGame {
	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		eng::debug::mark_init_started(eng::debug::g_eng_run_status);
		// Bajo SO vivo: control total de la máquina (Forbid + LoadView(NULL) +
		// OwnBlitter) antes de tocar DMA/IRQ. Ver `takeover-y-restauracion-canonica.md`.
		(void)backend.takeover_system();
		// La capa reserva dos copperlist (~2x53 KB) en Chip; los 102 KB de planos
		// ya están en Chip (sección del asset) y no los pide la arena.
		if (!backend.configure_memory({160u * 1024u, 8u * 1024u, 4u * 1024u})) {
			eng::debug::mark_failed(eng::debug::g_eng_run_status,
						static_cast<u32>(Fail::Memory));
			return;
		}
		constexpr auto kSceneMode = asset::kDpf
			? eng::graphics::composition::SceneMode::DualPlayfield
			: (asset::kHam ? eng::graphics::composition::SceneMode::Ham
					     : eng::graphics::composition::SceneMode::Standard);
		StripScroll::Config cfg {};
		cfg.bplcon0 = eng::graphics::composition::bplcon0_for(kSceneMode, asset::kPlanes);
		cfg.dmacon = static_cast<u16>(copper::DmaSetClear | copper::DmaMaster |
					      copper::DmaCopper | copper::DmaBitplane);
		cfg.bpl1mod = kPf1Modulo;
		cfg.bpl2mod = kPf2Modulo;
		cfg.diwstrt = kDiwStart;
		cfg.diwstop = kDiwStop;
		cfg.ddfstrt = kDdfStart;
		cfg.ddfstop = kDdfStop;
		cfg.window_height = kWindowHeight;
		cfg.first_raster_line = kFirstRasterLine;
		cfg.wait1_hpos = asset::kWait1Hpos;
		cfg.wait2_hpos = asset::kWait2Hpos;
		cfg.planes = asset::kPlanes;
		cfg.bytes_per_row = asset::kBytesPerRow;
		cfg.row_bytes = asset::kRowBytes;
		cfg.palette = eng::PaletteWords {asset::kPalette, asset::kPaletteCount};

		// Canvas PF1 fijo para el fps guest: 3 planos, 320xwindow_height. No
		// scrollea; la Copper lo muestra delante de PF2 (el texto tapa la imagen).
		eng::playfield::CanvasPlayfield::Config pf1_cfg {};
		pf1_cfg.width = 320u;
		pf1_cfg.height = kWindowHeight;
		pf1_cfg.planes = 3u;
		pf1_cfg.row_bytes = asset::kBytesPerRow;
		if (!m_pf1_hud.begin(backend.memory_manager(), pf1_cfg)) {
			eng::debug::mark_failed(eng::debug::g_eng_run_status,
						static_cast<u32>(Fail::Pf1));
			return;
		}
		m_pf1_surface = eng::playfield::Surface {m_pf1_hud, {0, 0, 320, 8}};
		cfg.pf1 = m_pf1_hud.bitmap().chip_planes();
		cfg.pf1_bytes_per_row = asset::kBytesPerRow;

		const eng::ChipView<eng::PlaneTag> image {
			eng::Address<eng::MemoryKind::Chip>::from_storage(fromthe_planes),
			asset::kPlaneBytes};
		const eng::Span<const eng::u16> moves {
			fromthe_strips,
			static_cast<eng::u32>(asset::kStripLines) * asset::kEntryMoves * 2u};
		if (!m_layer.begin(backend.memory_manager(), cfg, image, moves)) {
			eng::debug::mark_failed(eng::debug::g_eng_run_status,
						static_cast<u32>(Fail::Scroll));
			return;
		}
		m_layer.takeover(backend);
		m_ready = true;
	}

	void update(eng::amiga::AmigaBackend&, eng::GameContext&) {
		if (!m_ready) {
			return;
		}
#if defined(K212_FREEZE_SCROLL)
		// Sonda estática: fija la ventana para separar el render de la carrera
		// de parcheo del scroll dinámico.
		m_scroll = 173u;
#else
		// Ping-pong vertical de 1 línea por frame: revela las 427 líneas del
		// framebuffer en la ventana de 212 sin saltos ni repintado.
		const s16 next = static_cast<s16>(m_scroll + m_dir);
		if (next < 0 || next > static_cast<s16>(kMaxScroll)) {
			m_dir = static_cast<s8>(-m_dir);
			m_scroll = static_cast<u16>(m_scroll + m_dir);
		} else {
			m_scroll = static_cast<u16>(next);
		}
#endif
		eng::debug::g_eng_run_status.detail = (0x21u << 24u) |
						      (static_cast<u32>(m_scroll) << 8u) |
						      (m_dir > 0 ? 1u : 0u);
	}

	void render(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!m_ready) {
			return;
		}
		// La capa parchea la copperlist inactiva y la publica en VBlank; el
		// Copper ejecuta la activa. Así paleta y punteros cambian juntos.
		if (!m_layer.frame(backend, m_scroll)) {
			m_ready = false;
			eng::debug::mark_failed(eng::debug::g_eng_run_status,
						static_cast<u32>(Fail::Scroll));
			return;
		}
		// `tick` mantiene la ventana de fps cada frame sin tocar el host; el
		// overlay se redibuja cada 5 s porque `draw` cruza a la UaeLib y puede
		// perder un VBlank (el texto necesita `clear`: no tiene fondo).
		if (m_hud_countdown == 0u) {
			m_stats.clear();
			m_stats << "Y=" << m_scroll << (m_dir > 0 ? " down" : " up");
			m_host_hud.draw(backend.debug(), "212 DPF STRIPS", kVersion,
					context.frame.frame_index, eng::debug::prof_clock(),
					m_stats.c_str());
			m_hud_countdown = kHudPeriodFrames;
		} else {
			m_host_hud.tick(context.frame.frame_index, eng::debug::prof_clock());
		}
		if (m_hud_countdown > 0u) {
			--m_hud_countdown;
		}
		// Fps guest en PF1: `DiffText` repinta solo las celdas que cambian; el
		// texto queda fijo sobre la imagen que scrollea en PF2. No cruza al host.
#if !defined(K212_NO_PF1_TEXT)
		// Reconstruye el texto solo cuando cambia la ventana de fps (1/s): el
		// frame cambia cada frame y repintar su celda cuesta un campo entero.
		const u32 fps10 = m_host_hud.fps10();
		if (fps10 != m_pf1_fps10) {
			m_pf1_fps10 = fps10;
			m_pf1_line.clear();
			m_pf1_line << 'F' << context.frame.frame_index << ' '
				   << eng::util::scaled(fps10, 1u) << "FPS";
		}
		(void)m_pf1_text.paint(m_pf1_surface, 16, 0, m_pf1_line.c_str(), 7u);
#endif
		eng::debug::probe_when_ready(eng::debug::g_eng_run_status,
					     context.frame.frame_index);
		if (context.frame.frame_index >= kFirstVisibleFrame && !m_marked) {
			m_marked = true;
			eng::debug::mark_ready(eng::debug::g_eng_run_status,
					       kReadyDetail | static_cast<u32>(m_scroll));
		}
	}

private:
	StripScroll m_layer {}; ///< copperlist doble-buffered + tiras
	eng::playfield::CanvasPlayfield m_pf1_hud {}; ///< canvas PF1 fijo del fps
	eng::playfield::Surface m_pf1_surface {}; ///< clip del texto PF1 (320x8)
	eng::playfield::DiffText<32u> m_pf1_text {}; ///< repintado por celdas
	eng::util::TextLine<32u> m_pf1_line {}; ///< "F<frame> <fps>FPS"
	u32 m_pf1_fps10 = 0xffffffffu; ///< última ventana pintada (reconstruye el texto)
	u16 m_scroll = 0u; ///< fila superior de la ventana (0..215)
	s8 m_dir = 1; ///< +1 = baja la ventana, -1 = sube
	eng::debug::HostHud m_host_hud {};
	eng::util::TextLine<64u> m_stats {};
	bool m_ready = false;
	bool m_marked = false;
	u32 m_hud_countdown = kHudFirstFrame; ///< frames hasta redibujar el HUD
};

} // namespace

// Estado del juego en BSS (no en la pila de `main`): el runner fija 128 KB de
// pila y un lanzador AmigaDOS da menos.
static DpfStripsGame g_game {};

int main() {
	eng::debug::reset(eng::debug::g_eng_run_status);

	eng::amiga::AmigaBackend backend {};
	eng::Engine engine {backend, g_game};
	// Espera activa + sondeo: modo estable bajo el SO vivo del runner (familia 212).
	backend.set_vblank_sleep(false);
	engine.run_frames_polling(0xffffu);
	return 0;
}
