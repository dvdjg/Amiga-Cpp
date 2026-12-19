#pragma once

/// \file strip_composer.hpp
/// **Compositor del scroller de tiras** (`StripComposer<Geom>`): emite la copperlist **una vez**
/// (con handles de las words de `BPLxPT`/`BPLCON1` y del split) y por frame **parchea** solo los
/// valores de `strip_copper_values` (fine scroll, punteros de la ventana y split), sin re-emitir.
/// Es el camino de scroll rápido (referencia en `docs/debugging/investigaciones/consultas/consulta-scroll-*`).
///
/// El llamador posee el anillo; `set_ring(base)` da su dirección (Chip) y `patch(c)` aplica el plan.
/// `build()` emite en ambos bloques del doble buffer; `install()` publica `COP1LC`.

#include <eng/core/types/types.hpp>
#include <eng/field/strip_scroller.hpp>
#include <eng/graphics/composition/limits.hpp>
#include <eng/graphics/copper/copper.hpp>
#include <eng/graphics/copper/double_buffer.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {

/// Valores de display del compositor de tiras (cabecera estatica + paleta).
inline constexpr eng::u16 kStripDiwStrt = 0x2c81u; ///< DIWSTRT (vpos 0x2c, hpos 0x81)
inline constexpr eng::u16 kStripDiwStop = 0x2cc1u; ///< DIWSTOP de la ventana completa de 256 líneas (PAL)
/// DIWSTOP para `viewport_h` líneas visibles desde la línea 0x2c. La codificación OCS suma 256
/// cuando el stop tiene el bit 7 a 0 (misma fórmula que `xlimited_detail::diwstop_for_viewport`,
/// `engine/include/eng/field/xlimited_base.hpp`): sin esto el compositor muestra 256 líneas
/// sobre un anillo de 208 y las últimas filas salen de memoria ajena.
[[nodiscard]] constexpr eng::u16 strip_diwstop_for_viewport(eng::u16 viewport_h) noexcept {
	const eng::u16 vstop = 0x2cu + viewport_h;
	const eng::u16 diwstop = (vstop << 8u) | 0x00c1u;
	return diwstop;
}
inline constexpr eng::u16 kStripDdfStrt = 0x0030u; ///< DDFSTRT con la palabra extra de scroll
inline constexpr eng::u16 kStripDdfStop = 0x00d0u; ///< DDFSTOP estandar 320

template <class Geom>
class StripComposer {
public:
	/// Reserva el doble buffer de copperlist y guarda la paleta; `copper_bytes` acota la lista.
	/// \param mem          gestor de memoria (el doble buffer va a Chip).
	/// \param palette      colores de la copperlist.
	/// \param copper_bytes tamaño (bytes) de cada bloque de copperlist.
	/// \return `false` si no caben los bloques.
	bool init(MemoryManager& mem, const eng::PaletteWords& palette, u32 copper_bytes = 1024u) noexcept {
		m_palette = palette;
		m_ok = m_copper.begin(mem, copper_bytes);
		return m_ok;
	}

	/// Fija la direccion base (Chip) del anillo (los `BPLxPT` se calculan sobre ella).
	/// \param base  base del anillo en Chip.
	constexpr void set_ring(const eng::u16* base) noexcept { m_base = base; }

	/// **Fija la geometría** (instancia): el NTTP la aporta por su tipo; la runtime, de valores.
	/// \param g  geometría del anillo.
	constexpr void set_geometry(const Geom& g) noexcept { m_geom = g; }

	/// Emite la lista completa en **ambos** bloques del doble buffer (una vez).
	/// \return `false` si no se inicializó o la lista desborda.
	bool build() noexcept {
		if (!m_ok) return false;
		if (!emit()) return false;
		m_copper.flip();
		if (!emit()) return false;
		m_copper.flip();
		m_built = true;
		return true;
	}

	/// **Parchea** en el bloque inactivo los valores de Copper (BPLxPT de la ventana + BPLCON1 +
	/// split) y lo publica. No re-emite la lista. Los parches van por slots tipados (`MoveSlot`):
	/// no pueden caer sobre el opcode del MOVE ni sobre un WAIT.
	/// \param c  valores de Copper del frame (`strip_copper_values`).
	/// \return `false` si la lista no está construida o falta la base del anillo.
	bool patch(const StripCopper& c) noexcept {
		if (!m_built || m_base == nullptr) return false;
		const eng::Span<eng::u16> w = m_copper.inactive_span();
		copper::patch_data(w, m_bplcon1_slot, c.bplcon1);
		for (eng::u8 p = 0u; p < m_geom.planes; ++p) {
			const eng::u32 addr = base_addr(c.pt_byte[p]);
			copper::patch_data(w, m_pt_slot[p][0], static_cast<eng::u16>(addr >> 16u));
			copper::patch_data(w, m_pt_slot[p][1], static_cast<eng::u16>(addr & 0xffffu));
			if (m_geom.split_vertical) {
				copper::patch_data(w, m_split_pt_slot[p][0], static_cast<eng::u16>(addr >> 16u));
				copper::patch_data(w, m_split_pt_slot[p][1], static_cast<eng::u16>(addr & 0xffffu));
			}
		}
		m_copper.flip();
		return true;
	}

	/// Congela el sistema y arranca la copperlist (setup); `install` publica el bloque inactivo.
	/// \param backend  el backend.
	template <class Backend>
	void takeover(Backend& backend) const noexcept {
		if (m_built) m_copper.takeover(backend);
	}
	/// Publica (`COP1LC`) el bloque inactivo ya parcheado por `patch`.
	/// \param backend  el backend.
	template <class Backend>
	void install(Backend& backend) const noexcept {
		if (m_built) m_copper.install(backend);
	}

	[[nodiscard]] constexpr bool ok() const noexcept { return m_ok; }
	[[nodiscard]] constexpr bool built() const noexcept { return m_built; }
	[[nodiscard]] constexpr copper::MoveSlot bplcon1_slot() const noexcept { return m_bplcon1_slot; }
	/// Slot del MOVE parcheable de `BPLxPT` del plano `plane` (`hl` 0=alto, 1=bajo).
	[[nodiscard]] constexpr copper::MoveSlot pt_slot(eng::u8 plane, eng::u8 hl) const noexcept {
		return m_pt_slot[plane][hl];
	}
	[[nodiscard]] const eng::u16* debug_active_words() const noexcept { return m_copper.active_words(); }

private:
	/// Dirección Chip del anillo + `off` (base de los `BPLxPT`).
	[[nodiscard]] eng::u32 base_addr(eng::u32 off) const noexcept {
		return reinterpret_cast<eng::uintptr>(m_base) + off;
	}

	/// Emite la copperlist completa una vez en el bloque inactivo (setup), con los slots.
	bool emit() noexcept {
		copper::SchedulerT<false> sched { m_copper.inactive_block() };
		sched.move(copper::Register::DMACON, static_cast<eng::u16>(copper::DmaSetClear |
									    copper::DmaMaster |
									    copper::DmaCopper |
									    copper::DmaBitplane));
		sched.move(copper::Register::BPLCON0,
			   graphics::composition::bplcon0_for(graphics::composition::SceneMode::Standard,
							      m_geom.planes));
		m_bplcon1_slot = sched.move_at(copper::Register::BPLCON1, 0u);
		sched.move(copper::Register::BPLCON2, 0u);
		sched.move(copper::Register::BPL1MOD, m_geom.bpl_mod);
		sched.move(copper::Register::BPL2MOD, m_geom.bpl_mod);
		sched.move(copper::Register::DIWSTRT, kStripDiwStrt);
		sched.move(copper::Register::DIWSTOP, strip_diwstop_for_viewport(m_geom.viewport_h));
		sched.move(copper::Register::DDFSTRT, kStripDdfStrt);
		sched.move(copper::Register::DDFSTOP, kStripDdfStop);
		sched.emit_palette(m_palette, 0u, 32u);
		for (eng::u8 p = 0u; p < m_geom.planes; ++p) {
			m_pt_slot[p][0] = sched.move_at(copper::bitplane_pointer_high_register(p), 0u);
			m_pt_slot[p][1] = sched.move_at(copper::bitplane_pointer_low_register(p), 0u);
		}
		if (m_geom.split_vertical) {
			// Split: la linea de corte es `0x2c + viewport_h`. Si cruza la 255 (OCS VPOS de 8
			// bits), se usa la secuencia two-WAIT ($ffdf,$fffe + $0001,$fffe).
			if (m_geom.split_crosses_255) {
				sched.wait_raw(0xffu, 0xdfu, 0xfffeu);
				sched.wait_raw(0x00u, 0x01u, 0xfffeu);
			} else {
				sched.wait_raw(static_cast<eng::u16>(m_geom.split_line), 0x01u, 0xfffeu);
			}
			for (eng::u8 p = 0u; p < m_geom.planes; ++p) {
				m_split_pt_slot[p][0] =
					sched.move_at(copper::bitplane_pointer_high_register(p), 0u);
				m_split_pt_slot[p][1] =
					sched.move_at(copper::bitplane_pointer_low_register(p), 0u);
			}
		}
		sched.end();
		m_ok = m_ok && sched.ok();
		return m_ok;
	}

	copper::DoubleBuffer m_copper {};
	eng::PaletteWords m_palette {};
	Geom m_geom {};
	const eng::u16* m_base = nullptr;
	copper::MoveSlot m_bplcon1_slot {}; ///< MOVE parcheable de `BPLCON1` (fine scroll)
	copper::MoveSlot m_pt_slot[8][2] {}; ///< MOVEs parcheables de `BPLxPTH`/`BPLxPTL` (ventana)
	copper::MoveSlot m_split_pt_slot[8][2] {}; ///< MOVEs de los punteros del split vertical
	bool m_ok = false;
	bool m_built = false;
};

} // namespace eng::playfield
