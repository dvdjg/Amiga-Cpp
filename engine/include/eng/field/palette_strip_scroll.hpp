#pragma once

/// \file palette_strip_scroll.hpp
/// **Fondo DPF de tiras de paleta con scroll vertical sobre un framebuffer continuo**.
///
/// Materializa el patrón de `png2amiga --mode lores --dpf --strips`: una imagen de
/// `Lines` filas vive entera en **un único bitmap** interleaved; una ventana de
/// `Config::window_height` líneas se desliza en vertical cambiando los punteros `BPLxPT`, y
/// por cada línea se emiten las tiras de paleta del asset (MOVEs de color antes y
/// después de un WAIT a mitad de barrido). El Copper ejecuta una copperlist
/// **doble-buffered**: la CPU parchea la inactiva y la publica en VBlank.
///
/// El módulo no posee la imagen ni las tablas de tiras: recibe vistas no propietarias
/// (`ChipView<PlaneTag>` y `Span<const u16>`), de modo que el asset puede vivir en
/// `.MEMF_CHIP`/`.rodata` o en un bloque de la arena. La copperlist sí es suya (dos
/// bloques en Chip vía `copper::DoubleBuffer`).
///
/// ```cpp
/// using Scroll = eng::playfield::PaletteStripScroll<427u, 9u, 20u>;
/// Scroll::Config cfg {};
/// cfg.window_height = 212u;
/// cfg.bplcon0 = eng::graphics::composition::bplcon0_for(
///     eng::graphics::composition::SceneMode::DualPlayfield, 6u);
/// cfg.palette = eng::PaletteWords {asset::kPalette, 16u};
/// Scroll scroll;
/// scroll.begin(backend.memory_manager(), cfg, image, line_moves);
/// scroll.takeover(backend);
/// // por frame, tras VBlank:
/// scroll.frame(backend, y);
/// ```
///
/// Ver la demo `demos/techniques/amiga/playfield/212_dpf_strips_background` y el
/// test HOST-512.

#include <eng/core/types/domains.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/field/field_display.hpp>
#include <eng/graphics/copper/copper.hpp>
#include <eng/graphics/copper/double_buffer.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/memory/memory_manager.hpp>
#include <eng/setup/coherence.hpp>

namespace eng::playfield {

/// Copperlist de tiras de paleta con scroll vertical.
///
/// \tparam Lines         filas lógicas del framebuffer (p. ej. 427). El asset debe
///                       aportar `Lines` entradas de tiras; rango 1..65535.
/// \tparam BaseMoves     MOVEs de paleta que se ejecutan **antes** del WAIT1 de cada
///                       línea (9 en `--strips`; 0 en un asset sliced puro). Rango
///                       0..31.
/// \tparam StripMoves    MOVEs de tira que se ejecutan **después** del WAIT1 de cada
///                       línea (20 en `--strips`). Rango 1..31.
///
/// La altura visible es **runtime** (`Config::window_height`): el mismo tipo sirve
/// para ventanas de 171, 212 o 256 líneas sin recompilar. La ventana no puede cruzar
/// la línea 255 de raster (el módulo no emite el par de overflow del Copper).
template <eng::u16 Lines, eng::u8 BaseMoves, eng::u8 StripMoves>
class PaletteStripScroll {
	static_assert(Lines > 0u, "PaletteStripScroll: Lines debe ser > 0");
	static_assert(BaseMoves <= 31u, "PaletteStripScroll: BaseMoves debe ser <= 31");
	static_assert(StripMoves <= 31u,
		      "PaletteStripScroll: StripMoves debe caer en [0, 31]");
	static_assert(static_cast<eng::u32>(Lines) * (BaseMoves + StripMoves) <= 0xffffu,
		      "PaletteStripScroll: la tabla de tiras debe caber en un índice u16");

public:
	/// Número de palabras de una entrada de línea: base + WAIT1 + tiras + WAIT2.
	static constexpr eng::u16 kEntryWords = static_cast<eng::u16>(
		BaseMoves * 2u + 2u + StripMoves * 2u + 2u);
	/// Capacidad de una copperlist: cabecera con holgura (paleta de hasta 32 colores
	/// + 6 punteros + COP2LC) + `Lines` entradas + terminador.
	static constexpr eng::u16 kCopperWords =
		static_cast<eng::u16>(128u + static_cast<eng::u32>(Lines) * kEntryWords + 2u);
	/// Bytes por bloque de copperlist (el doble buffer reserva dos).
	static constexpr eng::u32 kCopperBytes = static_cast<eng::u32>(kCopperWords) * 2u;
	static_assert(static_cast<eng::u32>(Lines) * kEntryWords + 130u <= 0xffffu,
		      "PaletteStripScroll: la copperlist debe caber en un índice u16");

	/// Configuración de display y geometría del asset.
	///
	/// Los campos de display se copian tal cual a `FieldHeaderConfig`; el módulo no
	/// decide `BPLCON0` ni la paleta (los aporta el llamador para que el mismo módulo
	/// sirva a DPF, EHB o HAM). Los tamaños deben describir el bitmap real: el módulo
	/// valida que `image.size() >= Lines * row_bytes`.
	struct Config {
		eng::u16 bplcon0 = 0u;     ///< BPLCON0 del campo (BPU + COLOR + DBLPF/HAM/EHB).
		eng::u16 dmacon = 0u;      ///< DMACON de la cabecera (master/copper/bitplane).
		eng::u16 bpl1mod = 0u;     ///< BPL1MOD (bytes) entre filas del plano 0.
		eng::u16 bpl2mod = 0u;     ///< BPL2MOD (bytes) entre filas de los planos impares.
		eng::u16 diwstrt = 0x2c81u; ///< DIWSTRT del display.
		eng::u16 diwstop = 0x2cc1u; ///< DIWSTOP del display.
		eng::u16 ddfstrt = 0x0038u; ///< DDFSTRT del fetch.
		eng::u16 ddfstop = 0x00d0u; ///< DDFSTOP del fetch.
		eng::u16 window_height = 0u; ///< Filas visibles (1..Lines); obligatorio.
		eng::u16 first_raster_line = 44u; ///< VPOS de la primera línea visible.
		eng::u16 wait1_hpos = 0x38u; ///< HPOS del WAIT1 (inicio de las tiras).
		eng::u16 wait2_hpos = 0xe0u; ///< HPOS del WAIT2 (fin de línea).
		eng::u8 planes = 6u;       ///< Planos del bitmap (1..6).
		eng::u16 bytes_per_row = 40u; ///< Bytes por fila de **un** plano.
		eng::u16 row_bytes = 240u; ///< Bytes por fila de **todos** los planos.
		/// Canvas PF1 opcional (3 planos interleaved, `window_height` filas). Si se
		/// aporta, los punteros PF1 (BPL1/3/5) quedan fijos en él y solo PF2
		/// (BPL2/4/6) scrollea; el llamador pone `bpl1mod` al paso de fila PF1
		/// (`3*pf1_bytes_per_row - pf1_bytes_per_row`). Debe ser `planes == 6`.
		eng::ChipView<eng::PlaneTag> pf1 {};
		eng::u16 pf1_bytes_per_row = 0u; ///< Bytes por fila de un plano PF1 (40 en lores).
		eng::PaletteWords palette {}; ///< Paleta inicial (la emite la cabecera).
	};

	/// Reserva las dos copperlist y emite la estructura completa en ambas.
	///
	/// \param memory     gestor de memoria del engine; la copperlist va a Chip.
	/// \param cfg        display y geometría (ver `Config`).
	/// \param image      vista Chip del framebuffer completo (`Lines * row_bytes`).
	/// \param line_moves pares (índice COLOR 0..31, valor RGB444) por línea: los
	///                   `BaseMoves` primeros van antes del WAIT1 y los `StripMoves`
	///                   siguientes después. Debe contener `Lines * (BaseMoves + StripMoves)`
	///                   pares en orden de línea.
	/// \return `false` si la configuración no es válida, no cabe la copperlist o la
	///         lista emitida no pasa `eng::setup::check_copper_list`.
	[[nodiscard]] bool begin(eng::MemoryManager& memory, const Config& cfg,
				 eng::ChipView<eng::PlaneTag> image,
				 eng::Span<const eng::u16> line_moves) {
		if (cfg.planes == 0u || cfg.planes > 6u || cfg.bytes_per_row == 0u ||
		    cfg.window_height == 0u || cfg.window_height > Lines ||
		    static_cast<eng::u32>(cfg.row_bytes) !=
			    static_cast<eng::u32>(cfg.bytes_per_row) * cfg.planes ||
		    static_cast<eng::u32>(cfg.first_raster_line) + cfg.window_height > 256u ||
		    image.empty() ||
		    image.size() < static_cast<eng::u32>(Lines) * cfg.row_bytes ||
		    line_moves.size() <
			    static_cast<eng::u32>(Lines) * (BaseMoves + StripMoves) * 2u ||
		    (!cfg.pf1.empty() &&
		     (cfg.planes != 6u || cfg.pf1_bytes_per_row == 0u ||
		      cfg.pf1.size() < 3u * cfg.pf1_bytes_per_row * cfg.window_height)) ||
		    !eng::setup::check_bplcon0(cfg.bplcon0, cfg.planes).ok()) {
			return false;
		}
		m_cfg = cfg;
		m_window_height = cfg.window_height;
		m_image = image;
		m_line_moves = line_moves;
		if (!m_copper.begin(memory, kCopperBytes)) {
			return false;
		}
		// La estructura es la misma en ambos bloques; los slots (índices) valen
		// para el bloque inactivo tras cada flip.
		if (!build_list() || !build_list()) {
			return false;
		}
		// `DoubleBuffer` arranca con active=1: las dos emisiones dejan el bloque 1
		// activo (el que verá el primer `takeover`).
		m_ok = true;
		return true;
	}

	/// Toma el control del display mostrando el bloque activo (una vez).
	/// \tparam Backend backend de plataforma con `takeover_display`.
	template <typename Backend>
	void takeover(Backend& backend) const {
		m_copper.takeover(backend);
	}

	/// Publica la ventana `[scroll, scroll + window_height)`.
	///
	/// Parchea la copperlist **inactiva** (COP2LC, 6 punteros y las dos WAIT de cada
	/// línea visible), la voltea y la instala con `COP1LC`. Debe llamarse tras VBlank
	/// (punto seguro de `App`/`Engine`).
	///
	/// \param backend backend de plataforma con `install_copper_list`.
	/// \param scroll  fila superior de la ventana; rango `[0, Lines - window_height]`.
	/// \return `false` si el scroll sale del rango o el módulo no está listo.
	template <typename Backend>
	[[nodiscard]] bool frame(Backend& backend, eng::u16 scroll) {
		if (!m_ok || static_cast<eng::u32>(scroll) + m_window_height > Lines) {
			return false;
		}
		patch_frame(scroll);
		m_copper.flip();
		m_copper.install(backend);
		return true;
	}

	/// `true` si `begin` completó la reserva y las dos listas.
	[[nodiscard]] constexpr bool ok() const noexcept { return m_ok; }
	/// Filas del framebuffer (`Lines`).
	static constexpr eng::u16 image_height() noexcept { return Lines; }
	/// Filas visibles configuradas en `begin` (`Config::window_height`).
	[[nodiscard]] constexpr eng::u16 window_height() const noexcept {
		return m_window_height;
	}
	/// Último `scroll` válido (`Lines - window_height`).
	[[nodiscard]] constexpr eng::u16 max_scroll() const noexcept {
		return static_cast<eng::u16>(Lines - m_window_height);
	}
	/// Vista de la copperlist activa (depuración; no poseer).
	[[nodiscard]] eng::ChipView<eng::CopperTag> active_view() const {
		return m_copper.active_view();
	}

private:
	/// Emite la lista completa en el bloque **inactivo** (cabecera + entradas + END).
	bool build_list() {
		copper::SchedulerT<false> sched {m_copper.inactive_block()};
		eng::playfield::FieldHeaderConfig header {};
		header.dmacon = m_cfg.dmacon;
		header.bplcon0 = m_cfg.bplcon0;
		header.bplcon1 = 0u;
		header.bplcon2 = 0u;
		header.bpl1mod = m_cfg.bpl1mod;
		header.bpl2mod = m_cfg.bpl2mod;
		header.diwstrt = m_cfg.diwstrt;
		header.diwstop = m_cfg.diwstop;
		header.ddfstrt = m_cfg.ddfstrt;
		header.ddfstop = m_cfg.ddfstop;
		header.palette = m_cfg.palette;
		eng::playfield::emit_field_display_header(sched, header);

		for (eng::u8 p = 0u; p < m_cfg.planes; ++p) {
			const eng::Address<eng::MemoryKind::Chip> a =
				(!m_cfg.pf1.empty() && (p & 1u) == 0u)
					? m_cfg.pf1.address(static_cast<eng::u32>(p / 2u) *
							    m_cfg.pf1_bytes_per_row)
					: m_image.address(static_cast<eng::u32>(p) *
							  m_cfg.bytes_per_row);
			m_ptr_hi[p] = sched.move_at(
				copper::bitplane_pointer_high_register(p),
				static_cast<eng::u16>(a.value >> 16u));
			m_ptr_lo[p] = sched.move_at(
				copper::bitplane_pointer_low_register(p),
				static_cast<eng::u16>(a.value & 0xffffu));
		}
		m_cop2_hi = sched.move_at(copper::Register::COP2LCH, 0u);
		m_cop2_lo = sched.move_at(copper::Register::COP2LCL, 0u);
		sched.move(copper::Register::COPJMP2, kCopJumpStrobe);

		m_entry_word = sched.words_used();
		for (eng::u16 y = 0u; y < Lines; ++y) {
			for (eng::u8 i = 0u; i < BaseMoves; ++i) {
				const eng::u32 k = (static_cast<eng::u32>(y) *
						    (BaseMoves + StripMoves) + i) * 2u;
				sched.move(copper::color_register(
						   static_cast<eng::u8>(m_line_moves[k])),
					   m_line_moves[k + 1u]);
			}
			const eng::u16 vp = static_cast<eng::u16>(
				(m_cfg.first_raster_line + y) & 0xffu);
			m_wait1[y] = sched.wait_position(static_cast<eng::u8>(vp),
							 m_cfg.wait1_hpos);
			for (eng::u8 i = 0u; i < StripMoves; ++i) {
				const eng::u32 k = (static_cast<eng::u32>(y) *
						    (BaseMoves + StripMoves) + BaseMoves + i) * 2u;
				sched.move(copper::color_register(
						   static_cast<eng::u8>(m_line_moves[k])),
					   m_line_moves[k + 1u]);
			}
			m_wait2[y] = sched.wait_position(static_cast<eng::u8>(vp),
							 m_cfg.wait2_hpos);
		}
		sched.end();
		if (!sched.ok()) {
			return false;
		}
		m_copper.flip();
		return eng::setup::check_copper_list(sched).ok();
	}

	/// Parchea la lista inactiva para la ventana `scroll`.
	void patch_frame(eng::u16 scroll) {
		const eng::u16 scroll_v = scroll;
		const eng::Span<eng::u16> words = m_copper.inactive_span();
		const copper::WaitSlot* wait1 = m_wait1;
		const copper::WaitSlot* wait2 = m_wait2;
		const eng::u16 first = m_cfg.first_raster_line;
		const eng::u8 hpos1 = m_cfg.wait1_hpos;
		const eng::u8 hpos2 = m_cfg.wait2_hpos;
		const eng::u32 entry = static_cast<eng::u32>(m_entry_word) +
				       static_cast<eng::u32>(kEntryWords) * scroll_v;
		const eng::Address<eng::MemoryKind::Chip> entry_addr =
			m_copper.inactive_view().address(static_cast<eng::s32>(entry) * 2);
		copper::patch_data(words, m_cop2_hi,
				   static_cast<eng::u16>(entry_addr.value >> 16u));
		copper::patch_data(words, m_cop2_lo,
				   static_cast<eng::u16>(entry_addr.value & 0xffffu));
		for (eng::u8 p = 0u; p < m_cfg.planes; ++p) {
			if (!m_cfg.pf1.empty() && (p & 1u) == 0u) {
				continue; // PF1 fijo en su canvas; solo PF2 scrollea
			}
			const eng::Address<eng::MemoryKind::Chip> a =
				m_image.address(static_cast<eng::u32>(scroll_v) * m_cfg.row_bytes +
						static_cast<eng::u32>(p) * m_cfg.bytes_per_row);
			copper::patch_data(words, m_ptr_hi[p],
					   static_cast<eng::u16>(a.value >> 16u));
			copper::patch_data(words, m_ptr_lo[p],
					   static_cast<eng::u16>(a.value & 0xffffu));
		}
		for (eng::u16 i = 0u; i < m_window_height; ++i) {
			const eng::u16 y = static_cast<eng::u16>(scroll_v + i);
			const eng::u16 vp = static_cast<eng::u16>(first + i);
			copper::patch_wait(words, wait1[y], vp, hpos1);
			copper::patch_wait(words, wait2[y], vp, hpos2);
		}
	}

	static constexpr eng::u16 kCopJumpStrobe = 0x7fffu; ///< valor de disparo de COPJMP2

	eng::copper::DoubleBuffer m_copper {}; ///< dos bloques; la CPU escribe el inactivo
	eng::ChipView<eng::PlaneTag> m_image {}; ///< framebuffer completo (no propietario)
	eng::Span<const eng::u16> m_line_moves {}; ///< MOVEs base+tira por línea (no propietario)
	Config m_cfg {}; ///< configuración validada en `begin`
	eng::u16 m_window_height = 0u; ///< filas visibles (runtime, validada en `begin`)
	copper::MoveSlot m_ptr_hi[6] {}; ///< slots BPLxPTH (mismo índice en ambos bloques)
	copper::MoveSlot m_ptr_lo[6] {}; ///< slots BPLxPTL
	copper::WaitSlot m_wait1[Lines] {}; ///< WAIT1 por línea
	copper::WaitSlot m_wait2[Lines] {}; ///< WAIT2 por línea
	copper::MoveSlot m_cop2_hi {}; ///< slot COP2LCH
	copper::MoveSlot m_cop2_lo {}; ///< slot COP2LCL
	eng::u16 m_entry_word = 0u; ///< offset (palabras) de la entrada 0
	bool m_ok = false; ///< `begin` completó reserva y listas
};

} // namespace eng::playfield
