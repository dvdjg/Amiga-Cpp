#pragma once

/// \file scheduler.hpp
/// Scheduler central minimo para Copper.
///
/// `ListBuilder` sabe escribir instrucciones `MOVE/WAIT`. Este `Scheduler` empieza
/// a ser una abstraccion de engine: recibe intenciones de varios sistemas y produce
/// una unica copperlist final con metricas de coste.
///
/// La version actual todavia no ordena ni resuelve conflictos entre muchos efectos;
/// eso llegara con `CopperTimeline`. Aun asi, mover el setup EHB y las zonas de
/// paleta aqui ya impide que cada demo/driver escriba registros a mano. Esa regla
/// sera vital cuando convivan:
///
/// - display setup del driver;
/// - color cycling;
/// - splits de parallax;
/// - fondos por sprites;
/// - cambios de prioridad;
/// - efectos raster de demoscene.
///
/// ```text
///   consumidores                      SchedulerT<Report>                       salida
///   ────────────                      ──────────────────                       ──────
///   driver (ehb/ham/tile_scroll) ─┐   ┌───────────────┐  move/wait  ┌──────────────┐
///   copper::Plan (intents) ───────┼──►│ ListBuilder    │◄───────────│ MOVE / WAIT  │
///   demos (125, 053, ...) ────────┘   ├───────────────┤             └──────┬───────┘
///                                     │ Timeline       │  reserve_*         │
///                                     │ (bitset 32 B)  │◄───────────────────┘
///                                     ├───────────────┤
///                                     │ ScheduleReport │  (solo si Report)
///                                     └───────┬───────┘
///                                             │ data() / ok()
///                                             ▼
///                                     Chip RAM (copperlist) ──► Copper (DMA)
/// ```
/// `Report = false` omite Timeline y contadores (hot path mas rapido). El `retarget(...)`
/// re-apunta el emisor a otra lista **sin copiar** la Timeline.

#include <eng/core/types/types.hpp>
#include <eng/graphics/copper/copper.hpp>
#include <eng/graphics/copper/timeline.hpp>
#include <eng/graphics/mode_switch.hpp>
#include <eng/graphics/raster_intent.hpp>

namespace eng::copper {

/// Geometría de display PAL 320×256 lowres (DIW/DDF canónicos). Úsalas al llamar a
/// `emit_planes_display`; no repitas los literales en cada driver.
inline constexpr u16 kPalDiwStrt = 0x2c81u; ///< DIWSTRT (VPOS 0x2c, HPOS 0x81)
inline constexpr u16 kPalDiwStop = 0x2cc1u; ///< DIWSTOP (VPOS 0x2c, HPOS 0xc1)
inline constexpr u16 kPalDdfStrt = 0x0038u; ///< DDFSTRT estándar lores
inline constexpr u16 kPalDdfStop = 0x00d0u; ///< DDFSTOP estándar (20 palabras = 320 px)

/// Informe de una copperlist generada.
///
/// Estos contadores son deliberadamente simples. Sirven para que las demos y
/// futuras herramientas UAF-R puedan decir "esto cabe pero es caro" antes de que
/// aparezcan corrupciones visuales dificiles de depurar.
struct ScheduleReport {
	u16 words_used = 0;               ///< palabras de Copper escritas en total
	u16 display_moves = 0;            ///< MOVEs de display (DMACON/BPLxPT/DIW/DDF…)
	u16 palette_moves = 0;            ///< MOVEs de color (COLORxx)
	u16 waits = 0;                    ///< instrucciones WAIT emitidas
	u16 heavy_palette_zones = 0;      ///< zonas de paleta que exceden el presupuesto de línea
	u16 timeline_over_budget_lines = 0; ///< líneas cuyo coste supera el presupuesto de la Timeline
	u8 heaviest_line = 0;             ///< línea de raster más cargada
	u8 heaviest_line_moves = 0;       ///< nº de MOVEs de la línea más cargada
	u8 unhandled_intents = 0;   // intents que el scheduler base no materializa (ver emit_copper_intents)
	bool ok = false;                  ///< `true` si la lista cupo en el bloque reservado
	bool has_visible_heavy_palette_zone = false; ///< hay zona de paleta pesada en área visible
	bool has_visible_timeline_spill = false;     ///< hay desborde de Timeline en área visible

	/// **Publicable**: la lista cupo, no desborda el presupuesto de la Timeline en área
	/// visible y no dejó intenciones sin manejar. Es el criterio que endurece
	/// `Plan::end_frame()` cuando se compila con `ENG_COPPER_STRICT` (ver
	/// `copper::strict_mode`). Las zonas de paleta pesadas **no** cuentan como defecto:
	/// son un coste deliberado de muchas escenas EHB.
	[[nodiscard]] constexpr bool publishable() const {
		return ok && !has_visible_timeline_spill && unhandled_intents == 0u;
	}
};

/// **Handle tipado a un MOVE de la lista** para parchearlo por frame con precisión
/// quirúrgica. Guarda el emisor (el `Plan` lo reorienta al bloque trasero cada frame, así
/// que el handle sigue siendo válido tras el swap) y el `MoveSlot` de la instrucción:
/// el tipo impide que un parche de dato caiga sobre un WAIT o el opcode de otro MOVE.
/// `set(value)` escribe el word de valor; coste ~1 store tras una comprobación barata.
struct PatchHandle {
	void* owner = nullptr; ///< objeto emisor del MOVE (p. ej. el `ListBuilder`/`Plan`)
	void (*apply)(void*, MoveSlot, u16) = nullptr; ///< `apply(owner, slot, value)`
	MoveSlot slot {}; ///< instrucción MOVE emisora (su dato se parchea)

	/// `true` si el handle apunta a una instrucción (no nulo).
	[[nodiscard]] constexpr bool valid() const { return apply != nullptr; }
	/// Escribe el word de valor del MOVE referenciado (no-op si el handle es nulo).
	void set(u16 value) const {
		if (apply != nullptr) {
			apply(owner, slot, value);
		}
	}
};

/// Compositor central de Copper para las primeras escenas.
///
/// `Report = false` genera una version **sin contadores de informe** en el hot path
/// (no incrementa `display_moves`/`waits` por MOVE/WAIT): el lever real para listas
/// largas donde el coste por operacion importa. `Scheduler` = `SchedulerT<true>`.
template <bool Report = true>
class SchedulerT {
public:
	SchedulerT() = default;

	explicit SchedulerT(MemoryBlock block)
		: m_builder(block) {}

	/// Construye desde una reserva tipada de copperlist (`Block<CopperTag>`).
	///
	/// La `Timeline` se posee **por valor** pero **no borra** sus arrays al construirse
	/// (inicialización perezosa por líneas tocadas): así construir el `Scheduler` en el
	/// hot path no cuesta ~25k ciclos de limpieza en Chip RAM.
	explicit SchedulerT(const eng::Block<eng::CopperTag>& block)
		: m_builder(block) {}

	explicit SchedulerT(const eng::Block<eng::CopperTag, eng::MemoryKind::Chip>& block)
		: m_builder(block) {}

	/// Re-apunta el emisor a otro bloque **sin reconstruir ni copiar** la `Timeline`
	/// (que es grande). Sustituye a `sched = Scheduler{block}`, que copiaba 512+ B por
	/// frame. Limpia el bitset de la timeline (32 B) y el informe.
	void retarget(const eng::Block<eng::CopperTag>& block) {
		m_builder = ListBuilder {block};
		m_timeline.reset();
		m_report = {};
	}

	/// Retarget de la copperlist Chip; actualiza la vista de escritura sin cambiar ownership.
	void retarget(const eng::Block<eng::CopperTag, eng::MemoryKind::Chip>& block) {
		m_builder = ListBuilder {block};
		m_timeline.reset();
		m_report = {};
	}

	/// **Protege el bloque activo** (`DT-032`): mientras el `Plan` tiene un bloque publicado, sus
	/// parches (`patch_data`/`patch_move_reg`/`patch_wait`/`patch_move32`) rechazan cualquier
	/// escritura que caiga dentro de `active`. Un `PatchHandle::set()` fuera del ciclo
	/// `begin_frame`/`end_frame` del `Plan` (cuando el handle apunta ya al bloque que el Copper
	/// está ejecutando) ya no corrompe la lista activa: se ignora y cuenta el rechazo.
	/// \param active  words del bloque activo (vacío desactiva la protección).
	void protect_active_span(eng::Span<u16> active) noexcept {
		m_active_base = active.data();
		m_active_words = static_cast<eng::u32>(active.size());
	}

	/// `true` si el índice `word` del bloque emisor cae en el bloque activo protegido.
	[[nodiscard]] bool writes_active_block(eng::u16 word) const noexcept {
		if (m_active_base == nullptr || m_active_words == 0u) return false;
		const eng::uintptr p = reinterpret_cast<eng::uintptr>(m_builder.data() + word);
		const eng::uintptr b = reinterpret_cast<eng::uintptr>(m_active_base);
		return p >= b && p < b + static_cast<eng::uintptr>(m_active_words) * 2u;
	}

	/// Número de escrituras de parche rechazadas por caer en el bloque activo (`DT-032`).
	[[nodiscard]] eng::u32 active_patch_rejects() const noexcept { return m_active_rejects; }

	/// Emite un MOVE generico a un registro del enum (destino validado por construccion).
	///
	/// Se mantiene publico porque algunos drivers tempranos necesitan registrar
	/// movimientos concretos. A medida que aparezcan APIs mas expresivas, este metodo
	/// deberia usarse cada vez menos fuera del scheduler. Camino caliente: `always_inline`.
	ENG_ALWAYS_INLINE inline void move(Register reg, u16 value) {
		m_builder.move(reg, value);
		if constexpr (Report) {
			++m_report.display_moves;
		}
	}

	/// Emite un MOVE a un destino del **dominio** (`RegisterOffset`): offset ya validado
	/// por un constructor del dominio (colors, punteros, sprites). Inventar un offset
	/// requiere `RegisterOffset{...}` explicito y el validador de setup lo comprueba.
	ENG_ALWAYS_INLINE inline void move(RegisterOffset offset, u16 value) {
		m_builder.move(offset, value);
		if constexpr (Report) {
			++m_report.display_moves;
		}
	}

	/// MOVE con escritura de 32 bits (1 store); útil en copperlists largas por línea.
	ENG_ALWAYS_INLINE inline void move32(RegisterOffset offset, u16 value) {
		m_builder.move32(offset, value);
		if constexpr (Report) {
			++m_report.display_moves;
		}
	}

	/// Emite un MOVE y devuelve un **handle** (slot de la instrucción) para
	/// parchear su dato despues con `patch_data`. Es la via para que un driver
	/// parchee registros por frame sin depender de offsets cableados (ver
	/// `copper::DoubleBuffer`).
	/// \param reg    registro destino.
	/// \param value  palabra de dato.
	/// \return slot del MOVE emitido (para `patch_data`).
	MoveSlot move_at(Register reg, u16 value) {
		++m_report.display_moves;
		return m_builder.move_at(reg, value);
	}

	/// Igual que `move_at(Register, ...)` para destinos del dominio (`RegisterOffset`).
	MoveSlot move_at(RegisterOffset offset, u16 value) {
		++m_report.display_moves;
		return m_builder.move_at(offset, value);
	}

	/// Emite un MOVE **parcheable** y devuelve un `PatchHandle` (guarda el slot y este
	/// emisor). La app lo escribe por frame con `set(value)`; el `Plan` reorienta el
	/// scheduler al bloque trasero, así que el handle sigue válido tras el swap.
	/// \param reg    registro destino.
	/// \param value  palabra de dato inicial.
	/// \return handle para reescribir el dato por frame (`handle.set(v)`).
	[[nodiscard]] PatchHandle patchable(Register reg, u16 value) {
		const MoveSlot slot = move_at(reg, value);
		return PatchHandle {
			this,
			[](void* o, MoveSlot s, u16 v) { static_cast<SchedulerT*>(o)->patch_data(s, v); },
			slot};
	}

	/// Handle a un MOVE **ya emitido**, por su slot (p. ej. una zona de paleta emitida
	/// con `move_at`), para parchearlo por frame.
	[[nodiscard]] PatchHandle patch_handle(MoveSlot slot) {
		return PatchHandle {
			this,
			[](void* o, MoveSlot s, u16 v) { static_cast<SchedulerT*>(o)->patch_data(s, v); },
			slot};
	}

	/// Sobrescribe el dato de un MOVE emitido con `move_at` (mismo handle).
	/// `slot` = MOVE del que se parchea el dato; `value` = nueva palabra de dato.
	/// Si `slot` cae en el bloque activo protegido (`protect_active_span`), no escribe y
	/// cuenta el rechazo (`active_patch_rejects`, DT-032).
	void patch_data(MoveSlot slot, u16 value) {
		if (slot.valid() && rejects_active(slot.data_word())) return;
		m_builder.patch_data(slot, value);
	}

	/// Sobrescribe el REGISTRO (destino) de un MOVE emitido con `move_at`.
	/// `slot` = MOVE cuyo opcode se reescribe; `reg` = nuevo registro destino.
	void patch_move_reg(MoveSlot slot, RegisterOffset reg) {
		if (slot.valid() && rejects_active(slot.opcode_word())) return;
		m_builder.patch_move_reg(slot, reg);
	}

	/// Sobrescribe la LINEA de un WAIT emitido antes. La posicion debe caer en 0..255:
	/// por encima la lista necesita el par de overflow y el builder queda no valido.
	void patch_wait(WaitSlot slot, u16 vpos, u8 hpos = 1) {
		if (slot.valid() && rejects_active(slot.opcode_word())) return;
		m_builder.patch_wait(slot, vpos, hpos);
	}

	// --- Primitivas crudas (para etapas que emiten su propia lista, p. ej. copper chunky).
	//     Delegan en el `ListBuilder` del scheduler (sin contabilidad de Timeline). ---
	WaitSlot wait_raw(u16 vp, u16 hp, u16 mask) { return m_builder.wait_raw(vp, hp, mask); }
	WaitSlot wait_masked(u16 vp, u16 hp, u16 vpmask, u16 hpmask) {
		return m_builder.wait_masked(vp, hp, vpmask, hpmask);
	}
	MoveSlot move32(Register reg, eng::Address<eng::MemoryKind::Chip> address) { return m_builder.move32(reg, address); }
	void patch_move32(MoveSlot slot, eng::Address<eng::MemoryKind::Chip> address) {
		if (slot.valid() && (rejects_active(slot.data_word()) ||
				     rejects_active(slot.next_instruction().data_word()))) {
			return;
		}
		m_builder.patch_move32(slot, address);
	}
	[[nodiscard]] constexpr eng::Address<eng::MemoryKind::Chip> instruction_address(MoveSlot slot) const {
		return m_builder.instruction_address(slot);
	}
	[[nodiscard]] constexpr eng::Address<eng::MemoryKind::Chip> instruction_address(WaitSlot slot) const {
		return m_builder.instruction_address(slot);
	}
	WaitSlot skip(u16 vpos, u16 hpos) { return m_builder.skip(vpos, hpos); }

	/// Carga un puntero BPLxPT desde una intención de display. Mantiene los dos
	/// MOVEs del puntero en el scheduler, también para los splits verticales.
	void move_bitplane_pointer(u8 plane, eng::Address<eng::MemoryKind::Chip> address) {
		m_builder.move_bitplane_pointer(plane, address);
		m_report.display_moves = static_cast<u16>(m_report.display_moves + 2u);
	}

	/// Emite un WAIT de raster sin asociarlo a una paleta. Camino caliente.
	/// \param line  línea de espera (0..255).
	/// \return slot del WAIT (para `patch_wait`).
	ENG_ALWAYS_INLINE inline WaitSlot wait_line(u8 line) {
		const WaitSlot slot = m_builder.wait_line(line);
		if constexpr (Report) {
			m_timeline.reserve_wait(line);
			++m_report.waits;
		}
		return slot;
	}

	/// Emite un WAIT a una linea PAL completa (0..311) manejando el overflow.
	///
	/// Delega en `ListBuilder::wait_line_pal` (port de `CopWaitSafe` de libgfx). El
	/// timeline solo reserva las lineas 0..255 (zona visible); las lineas del borde
	/// inferior/VBlank no compiten por H-BLANK y no se presupuestan aqui.
	/// \return slot del WAIT (para `patch_wait`).
	ENG_ALWAYS_INLINE inline WaitSlot wait_line_safe(u16 line) {
		const WaitSlot slot = m_builder.wait_line_pal(line);
		if constexpr (Report) {
			if (line <= 255u) {
				m_timeline.reserve_wait(static_cast<u8>(line & 0xffu));
			}
			++m_report.waits;
		}
		return slot;
	}

	/// Emite un WAIT a una posicion concreta (V y H): para "copper bars" a mitad de
	/// scanline. Camino caliente.
	/// \return slot del WAIT (para `patch_wait`).
	ENG_ALWAYS_INLINE inline WaitSlot wait_position(u8 line, u8 hpos) {
		const WaitSlot slot = m_builder.wait_position(line, hpos);
		m_timeline.reserve_wait(line);
		++m_report.waits;
		return slot;
	}

	/// WAIT a una POSICION (V y H) de una linea PAL completa (0..311): port exacto de
	/// `CopWaitSafe` conservando la comparacion horizontal (`ListBuilder::wait_position_pal`).
	/// Para cambios de paleta por scanline mas alla de la linea 255 sin perder el H.
	/// \return slot del WAIT (para `patch_wait`).
	ENG_ALWAYS_INLINE inline WaitSlot wait_position_safe(u16 line, u8 hpos) {
		const WaitSlot slot = m_builder.wait_position_pal(line, hpos);
		if (line <= 255u) {
			m_timeline.reserve_wait(static_cast<u8>(line & 0xffu));
		}
		++m_report.waits;
		return slot;
	}

	/// **Rearmado horizontal de un canal de sprite**: espera a `(vstart, hpos)` y reescribe
	/// `SPRxPOS`/`SPRxCTL` **y `SPRxPTH/L` → la estructura de DATA** para redibujar el MISMO
	/// canal más a la derecha en la misma línea (multiplexado horizontal).
	///
	/// La **vista de DATA es obligatoria y tipada** (`ChipView<SpriteTag>`): el DMA hace fetch
	/// de 2 palabras por línea desde `SPRxPT` y **pisa** los registros `SPRxDATA/DATB`, así que
	/// la DATA del sprite vive en esa estructura (una fila por línea) y una forma sin `PT`
	/// sería incorrecta por construcción (ver `winuae/sprite-dma.md` §Armado de un canal).
	///
	/// Se emite **por línea** (el truco se repite en cada scanline del efecto). El
	/// llamador es responsable de la separación ≥24 px entre usos del mismo canal (carrera
	/// contra el haz) y de que `hpos` caiga **tras el fetch de la línea** (DDFSTRT/2).
	/// Ver `graphics::SpriteHorizontalRearm` y
	/// `docs/reference/amiga/techniques/sprite-horizontal-multiplex.md`.
	///
	/// Codificación (AHRM cap. 4): `SPRxPOS = (VSTART[7:0]<<8) | (HSTART[8:1])`;
	/// `SPRxCTL = (VSTOP[7:0]<<8) | (VSTART[8]<<3) | (VSTOP[8]<<2) | (HSTART[0]<<1) | attach`.
	/// Offsets: `SPRxPOS=0x140+x*8`, `SPRxCTL=0x142+x*8`, `SPRxPTH/L=0x120+x*4`
	/// (el bloque de punteros usa stride 4: `SPR0PTH=0x120`, `SPR1PTH=0x124`; POS/CTL usan
	/// stride 8).
	void emit_sprite_horizontal_rearm(const graphics::SpriteHorizontalRearm& r,
					  eng::ChipView<eng::SpriteTag> data) {
		const u16 ch = r.channel & 7u;
		wait_position(static_cast<u8>(r.vstart & 0xffu), static_cast<u8>(r.hpos & 0xfeu));
		const u16 pos = static_cast<u16>(((r.vstart & 0xffu) << 8u) | ((r.hpos >> 1u) & 0xffu));
		const u16 ctl = static_cast<u16>(
			((r.vstop & 0xffu) << 8u) |
			(r.attach ? 0x0080u : 0x0000u) |     // bit 7: ATTACH
			(((r.vstart >> 8u) & 0x1u) << 2u) |   // bit 2: VSTART[8]
			(((r.vstop >> 8u) & 0x1u) << 1u) |    // bit 1: VSTOP[8]
			(r.hpos & 0x1u)                       // bit 0: HSTART[0]
		);
		move(sprite_pos_register(static_cast<u8>(ch)), pos);
		move(sprite_ctl_register(static_cast<u8>(ch)), ctl);
		const eng::u32 addr = data.address(0).value;     // estructura de DATA (el walk la lee)
		move(sprite_pointer_high_register(static_cast<u8>(ch)), static_cast<u16>(addr >> 16u));
		move(sprite_pointer_low_register(static_cast<u8>(ch)), static_cast<u16>(addr & 0xffffu));
	}

	/// **Reposiciona** un canal de sprite horizontalmente a media línea: espera a
	/// `(vline, hpos)` y escribe SOLO `SPRxPOS`. No toca CTL, PT ni DATA.
	///
	/// Es el patrón real del **Risky Woods** / R-Type 2 (copperlist desensamblada): el
	/// canal se arma **una vez** (`emit_sprite_horizontal_rearm` o `arm_object`, con su
	/// `SPRxPT` → estructura de DATA y VSTART/VSTOP que cubren la banda) y el Copper
	/// **solo mueve `SPRxPOS`** repetidamente mientras el haz barre; el walk del DMA
	/// entrega la DATA de cada línea. Es más barato que el rearmado (1 MOVE en vez de 5).
	///
	/// `vline` es la línea del efecto y `hpos` la posición horizontal (low-res px, mismo
	/// valor que el HSTART de `SPRxPOS`). Al final de la línea hay que **resetear** el
	/// canal a la izquierda (otra llamada con el `hpos` inicial) antes de la siguiente.
	void emit_sprite_horizontal_reposition(u8 channel, u8 vline, u16 hpos) {
		const u8 ch = static_cast<u8>(channel & 7u);
		wait_position(vline, static_cast<u8>(hpos & 0xfeu));
		move(sprite_pos_register(ch),
		     static_cast<u16>((static_cast<u16>(vline) << 8u) | ((hpos >> 1u) & 0xffu)));
	}

	/// Declara la **ventana segura** (rango de líneas inclusivo) para lanzar trabajos de
	/// Blitter desde el Copper. `emit_blitter_job`/`CopperIntentKind::BlitterJob` solo se
	/// materializan si su línea cae dentro; fuera se cuentan como no manejados. El
	/// llamador la fija al borde inferior/VBlank (fuera del fetch y de los blits de CPU).
	void set_blitter_window(graphics::BlitterWindow window) {
		m_blitter_window = window;
		m_has_blitter_window = true;
	}

	/// **Lanza un blit desde el Copper** (Técnica A): espera a `top`, programa los registros
	/// del Blitter y escribe `BLTSIZE` al final (arranca el blit). Es un blit sincronizado al
	/// haz; se serializa con la CPU a través de la ventana segura (ver `set_blitter_window`).
	void emit_blitter_job(u16 top, const graphics::BlitterJob& job) {
		wait_line_safe(top);
		move(Register::BLTCON0, job.bltcon0);
		move(Register::BLTCON1, job.bltcon1);
		move(Register::BLTAFWM, job.bltafwm);
		move(Register::BLTALWM, job.bltalwm);
		move(Register::BLTCMOD, static_cast<u16>(job.bltcmod));
		move(Register::BLTBMOD, static_cast<u16>(job.bltbmod));
		move(Register::BLTAMOD, static_cast<u16>(job.bltamod));
		move(Register::BLTDMOD, static_cast<u16>(job.bltdmod));
		if (job.bltapt != nullptr) {
			(void)move32(Register::BLTAPTH, eng::Address<eng::MemoryKind::Chip>::from_storage(job.bltapt));
		}
		if (job.bltbpt != nullptr) {
			(void)move32(Register::BLTBPTH, eng::Address<eng::MemoryKind::Chip>::from_storage(job.bltbpt));
		}
		if (job.bltcpt != nullptr) {
			(void)move32(Register::BLTCPTH, eng::Address<eng::MemoryKind::Chip>::from_storage(job.bltcpt));
		}
		if (job.bltdpt != nullptr) {
			(void)move32(Register::BLTDPTH, eng::Address<eng::MemoryKind::Chip>::from_storage(job.bltdpt));
		}
		move(Register::BLTSIZE, job.bltsize); // arranca el blit (ULTIMO)
	}

	/// Configura una pantalla de PLANOS EHB/plana genérica (paramétrica).
	///
	/// No asume tamaño: el llamador decide la geometría (DIW/DDF) y la anchura de
	/// fila (bytes_per_row); el scheduler solo traduce la intención a BPLCON,
	/// módulos y punteros BPL. Para una ventana 320x256 lowres PAL la demo pasa
	/// diwstrt=0x2c81, diwstop=0x2cc1, ddfstrt=0x0038, ddfstop=0x00d0.
	void emit_planes_display(
		u16 diwstrt, u16 diwstop, u16 ddfstrt, u16 ddfstop,
		u16 bytes_per_row, u16 bplcon0, u8 planes,
		eng::ChipPlaneView bitplanes, u32 plane_bytes
	) {
		// Los planos se enlazan con BPL1MOD/BPL2MOD = 0 (layout continuo por plano);
		// `bytes_per_row` queda en la firma compatible pero no altera los modulos.
		(void)bytes_per_row;
		move(
			Register::DMACON,
			static_cast<u16>(DmaSetClear | DmaMaster | DmaCopper | DmaBitplane)
		);

		move(Register::BPLCON0, bplcon0);            // BPU + bits modo (EHB/HAM/DPF…)
		move(Register::BPLCON1, 0x0000);
		// `0x0024` = PF1P/PF2P `100` = los playfields por DETRÁS de los 4 grupos de
		// sprites (AHRM 3.ª cap. 7, Table 7-2 y el ejemplo `MOVE.W #$0024,BPLCON2`;
		// «sprites have priority over playfields»). En single-playfield el campo que
		// coloca el playfield es PF2P (bits 5-3; nota de Table 7-2 y consulta Grok en
		// docs/debugging/investigaciones/consultas/consulta-bplcon2-single-playfield-priority-en.md);
		// BPLCON2 no tiene reset documentado, así que se escribe siempre. Escribir
		// `0x0000` pondría el playfield DELANTE de todos los sprites y estos solo se
		// verían sobre los píxeles de color 0 del bitmap.
		move(Register::BPLCON2, 0x0024);
		move(Register::BPL1MOD, 0x0000);
		move(Register::BPL2MOD, 0x0000);
		move(Register::DIWSTRT, diwstrt);
		move(Register::DIWSTOP, diwstop);
		move(Register::DDFSTRT, ddfstrt);
		move(Register::DDFSTOP, ddfstop);

		for (u8 plane = 0; plane < planes; ++plane) {
			m_builder.move_bitplane_pointer(plane, bitplanes.address(static_cast<eng::s32>(plane) * static_cast<eng::s32>(plane_bytes)));
			m_report.display_moves += 2;
		}
	}

	/// Emite una zona de conmutación de geometría (`ModeSwitchZone`).
	///
	/// En el WAIT de `zone.top` reprograma, en orden canónico MI09:
	/// `BPLCON0` -> `DDFSTRT`/`DDFSTOP` -> `BPL1MOD`/`BPL2MOD` -> `BPLxPT` (par por
	/// plano) -> `BPLCON3`/`BPLCON1` (opcionales) -> paleta (opcional). Los registros
	/// de modo van DESPUÉS de los punteros (intercalarlos pierde el último plano).
	/// Devuelve `false` si la zona no es utilizable (DDF desalineado, planos fuera de
	/// rango o falta la base cuando `planes > 0`); en ese caso no emite nada.
	bool emit_mode_switch_zone(const graphics::ModeSwitchZone& zone) {
		if (!zone.ddf_aligned() || zone.planes > 6u) {
			return false;
		}
		if (zone.planes > 0u && zone.bitplanes.empty()) {
			return false;
		}
		wait_line_safe(zone.top);
		move(Register::BPLCON0, zone.bplcon0);
		move(Register::DDFSTRT, zone.ddfstrt);
		move(Register::DDFSTOP, zone.ddfstop);
		move(Register::BPL1MOD, zone.bpl1mod);
		move(Register::BPL2MOD, zone.bpl2mod);
		for (u8 p = 0; p < zone.planes; ++p) {
			move_bitplane_pointer(
				p,
				zone.bitplanes.address(
					static_cast<eng::s32>(static_cast<eng::u32>(p) * zone.plane_bytes)
				)
			);
		}
		// Las escrituras de modo que NO son geometría (BPLCON3, BPLCON1) van DESPUES
		// de los punteros: intercalarlas entre BPLCON0 y DDF/módulos/punteros hace
		// que el DMA pierda el ultimo plano del tramo (verificado en WinUAE-DBG con
		// 4/5 planos; ver OPTIMIZACION_GPP_68000.md). Orden canónico estricto:
		// BPLCON0 -> DDF -> módulos -> BPLxPT -> (modo/paleta).
		if (zone.set_bplcon3) {
			move(Register::BPLCON3, zone.bplcon3);
		}
		if (zone.set_bplcon1) {
			move(Register::BPLCON1, zone.bplcon1);
		}
		if (!zone.palette.empty() && zone.palette_colors != 0u) {
			emit_palette(zone.palette, 0, zone.palette_colors);
		}
		return true;
	}

	/// Emite una paleta base completa o parcial.
	///
	/// `colors` es la paleta de dominio (`PaletteWords`, con su tamaño). Los
	/// parametros `first/count` permiten que un efecto actualice solo un tramo sin
	/// que el llamador tenga que recalcular registros COLORxx. Camino caliente.
	ENG_ALWAYS_INLINE inline void emit_palette(eng::PaletteWords colors, u8 first = 0, u8 count = 32) {
		if (colors.empty() || first >= 32) {
			return;
		}
		if (first + count > 32) {
			count = static_cast<u8>(32 - first);
		}
		if (static_cast<eng::u32>(first) + count > colors.size()) {
			count = static_cast<u8>(colors.size() - first);
		}
		for (u8 i = 0; i < count; ++i) {
			m_builder.move(color_register(static_cast<u8>(first + i)), colors[first + i]);
			++m_report.palette_moves;
		}
	}

	/// Como `emit_palette` pero emitido con `move_at`, devolviendo el slot del primer MOVE
	/// (para parchear los colores por frame). Mismo registro en el informe.
	MoveSlot emit_palette_at(eng::PaletteWords colors, u8 first = 0, u8 count = 32) {
		if (colors.empty() || first >= 32) {
			return MoveSlot {};
		}
		if (first + count > 32) {
			count = static_cast<u8>(32 - first);
		}
		if (static_cast<eng::u32>(first) + count > colors.size()) {
			count = static_cast<u8>(colors.size() - first);
		}
		MoveSlot first_slot {};
		for (u8 i = 0; i < count; ++i) {
			const MoveSlot slot = move_at(color_register(static_cast<u8>(first + i)), colors[first + i]);
			if (i == 0u) {
				first_slot = slot;
			}
			++m_report.palette_moves;
		}
		return first_slot;
	}

	/// Espera a una linea y aplica una paleta.
	///
	/// Un cambio de 32 colores en una linea visible es caro: no lo prohibimos porque
	/// muchas escenas EHB lo necesitan en zonas seleccionadas, pero dejamos un aviso
	/// medible para que el exportador y las pruebas puedan razonar sobre el coste.
	void emit_palette_zone(u8 line, eng::PaletteWords colors, u8 first = 0, u8 count = 32) {
		wait_line(line);
		m_timeline.reserve_moves(line, count);
		if (count >= 16) {
			++m_report.heavy_palette_zones;
			if (line >= 0x2c && line <= 0xf0) {
				m_report.has_visible_heavy_palette_zone = true;
			}
		}
		emit_palette(colors, first, count);
	}

	/// Igual que `emit_palette_zone` pero devuelve el slot del primer MOVE (parcheable).
	MoveSlot emit_palette_zone_at(u8 line, eng::PaletteWords colors, u8 first = 0, u8 count = 32) {
		wait_line(line);
		m_timeline.reserve_moves(line, count);
		if (count >= 16) {
			++m_report.heavy_palette_zones;
			if (line >= 0x2c && line <= 0xf0) {
				m_report.has_visible_heavy_palette_zone = true;
			}
		}
		return emit_palette_at(colors, first, count);
	}

	/// Emite una lista de `CopperIntent` (vocabulario portable de la escena).
	///
	/// Es el punto de entrada que materializa el vocabulario de `raster_intent.hpp`:
	/// la escena/efecto describe qué quiere (un cambio de paleta en una franja, un
	/// shift, un split...), y el scheduler lo traduce a WAIT/MOVE de su copperlist.
	///
	/// Contrato:
	///   - `intents` DEBE venir ordenado por `top` ascendente (el llamador garantiza
	///     el orden; aqui no hay heap para ordenar). Se emite cada franja en su linea.
	///   - Soportados: `PaletteLine` y `PaletteSpan`. Los de layout (`ShiftLines`,
	///     `BitplaneSplit`) los materializa `emit_copper_intents_full` (que conoce el
	///     display); `SpriteRearm`/`Priority` aún requieren contexto de canal/prioridad
	///     y se cuentan en `report().unhandled_intents`.
	///
	/// NO `always_inline`: absorber el `switch` de `emit_single_intent` dentro del bucle
	/// expandia ~2,5 KB de codigo en `materialize` (medido en la 086). Es una llamada por
	/// intencion; el despacho se comparte.
	void emit_copper_intents(const graphics::CopperIntent* intents, u8 count) {
		if (intents == nullptr) {
			return;
		}
		for (u8 i = 0; i < count; ++i) {
			emit_single_intent(intents[i], {}, 0, 0);
		}
	}

	/// Ruta rápida para escenas dominadas por `PaletteLine` con **un solo color por
	/// línea** (el caso del degradado continuo: un COLORxx por scanline): evita el
	/// `switch` por elemento y el bucle de 1 de `emit_palette`, emitiendo WAIT+MOVE
	/// directamente. Cualquier otra forma cae a la ruta normal.
	///
	/// Motivo (medido en la 086): 288 intenciones costaban ~387k ciclos (~1.343/intención)
	/// por el despacho + `emit_palette`. Con el cielo a 64 bandas (4 colores por franja)
	/// esta ruta NO aplica y se usa la general.
	void emit_copper_intents_fast(const graphics::CopperIntent* intents, u16 count) {
		emit_copper_intents_fast(eng::Span<const graphics::CopperIntent> {intents, count});
	}

	/// Ruta rápida tipada sobre una vista acotada de intenciones `PaletteLine`; cada línea puede
	/// emitir un WAIT+MOVE directo. Es el overload preferido por planes y consumidores nuevos.
	void emit_copper_intents_fast(eng::Span<const graphics::CopperIntent> intents) {
		for (const graphics::CopperIntent& it : intents) {
			if (it.kind == graphics::CopperIntentKind::PaletteLine && it.count == 1u && !it.colors.empty()) {
				m_builder.wait_line_pal(it.top);
				if (it.top <= 255u) {
					m_timeline.reserve_wait(static_cast<u8>(it.top & 0xffu));
				}
				++m_report.waits;
				if (it.top <= 255u) {
					m_timeline.reserve_moves(static_cast<u8>(it.top & 0xffu), 1u);
				}
				m_builder.move(color_register(it.first), it.colors[it.first]);
				++m_report.palette_moves;
			} else {
				emit_single_intent(it, {}, 0, 0);
			}
		}
	}

	/// Emite un grupo ya ordenado de `PaletteLine` de una scanline: un WAIT y un MOVE por intención.
	/// `order` contiene índices de una scanline; `slot_start` indica la base de los handles en `data_words`.
	/// cada MOVE para conservar los handles del `copper::Plan`. Devuelve false sin escribir si
	/// el grupo no es homogéneo; el caller entonces usa `emit_copper_intents_fast`.
	[[nodiscard]] bool emit_palette_line_batch(eng::Span<const graphics::CopperIntent> intents,
						  eng::Span<const u16> order, eng::Span<MoveSlot> data_words,
						  u16 slot_start) {
		if (order.empty() || static_cast<eng::usize>(slot_start) + order.size() > data_words.size()) return false;
		const u16 count = static_cast<u16>(order.size());
		const u16 first_index = order[0u];
		if (first_index >= intents.size()) return false;
		const graphics::CopperIntent& first = intents[first_index];
		if (first.kind != graphics::CopperIntentKind::PaletteLine || first.count != 1u ||
		    first.first >= 32u || first.colors.empty() || first.first >= first.colors.size()) return false;
		for (u16 i = 1u; i < count; ++i) {
			const u16 index = order[i];
			if (index >= intents.size()) return false;
			const graphics::CopperIntent& it = intents[index];
			if (it.kind != graphics::CopperIntentKind::PaletteLine || it.top != first.top ||
			    it.count != 1u || it.first >= 32u || it.colors.empty() || it.first >= it.colors.size()) return false;
		}

		wait_line_safe(first.top);
		for (u16 i = 0u; i < count; ++i) {
			const graphics::CopperIntent& it = intents[order[i]];
			m_builder.move(color_register(it.first), it.colors[it.first]);
			// El MOVE ocupa las dos ultimas palabras: opcode en `used-2`, dato en `used-1`.
			data_words[slot_start + i] = MoveSlot {static_cast<u16>(m_builder.words_used() - 2u)};
			if constexpr (Report) {
				if (it.top <= 255u) m_timeline.reserve_moves(static_cast<u8>(it.top), 1u);
			}
			++m_report.palette_moves;
		}
		return true;
	}

	/// Igual que `emit_copper_intents`, pero con el layout del display para
	/// materializar también `BitplaneSplit` (re-pointa los bitplanes a
	/// `intent.bitplanes`) y `ShiftLines` (re-pointa a `bitplane_base + shift_x`
	/// bytes). `plane_bytes` es el stride entre planos y `planes` cuántos re-pointar.
	void emit_copper_intents_full(
		const graphics::CopperIntent* intents, u8 count,
		eng::ChipPlaneView bitplane_base, u32 plane_bytes, u8 planes
	) {
		if (intents == nullptr) {
			return;
		}
		for (u8 i = 0; i < count; ++i) {
			emit_single_intent(intents[i], bitplane_base, plane_bytes, planes);
		}
	}

	/// Finaliza la lista y congela el informe.
	void end() {
		m_builder.end();
		m_report.words_used = m_builder.words_used();
		m_report.ok = m_builder.ok();
		if constexpr (Report) {
			const TimelineReport timeline = m_timeline.finish();
			m_report.timeline_over_budget_lines = timeline.over_budget_lines;
			m_report.heaviest_line = timeline.heaviest_line;
			m_report.heaviest_line_moves = timeline.heaviest_line_moves;
			m_report.has_visible_timeline_spill = timeline.has_visible_spill;
		}
	}

	/// `true` si la lista cupo en el bloque reservado (sin desbordes).
	constexpr bool ok() const { return m_builder.ok(); }
	/// Puntero a las palabras de la copperlist (`u16`, Chip RAM).
	constexpr u16* data() const { return m_builder.data(); }

	/// Vista tipada (Chip) de la lista emitida (ver `ListBuilder::chip_view`).
	[[nodiscard]] constexpr eng::ChipView<eng::CopperTag> chip_view() const {
		return m_builder.chip_view();
	}
	/// Nº de palabras de Copper usadas hasta ahora.
	constexpr u16 words_used() const { return m_builder.words_used(); }
	/// Informe de presupuesto acumulado (válido solo si `Report`).
	constexpr const ScheduleReport& report() const { return m_report; }

private:
	/// Materializa UNA intent. `bitplane_base != nullptr` habilita los intents de
	/// layout (BitplaneSplit/ShiftLines); si es null, se marcan como sin manejar.
	///
	/// NO `always_inline`: con el `switch` completo inlineado en el bucle de
	/// `materialize`, gcc expandia ~2,5 KB de codigo dentro del bucle (medido en la 086)
	/// en lugar de compartir el despacho. Aqui interesa una llamada por intencion.
	void emit_single_intent(
		const graphics::CopperIntent& intent, eng::ChipPlaneView bitplane_base, u32 plane_bytes, u8 planes
	) {
		switch (intent.kind) {
			case graphics::CopperIntentKind::PaletteLine:
				wait_line_safe(intent.top);
				if (intent.top <= 255u) {
					m_timeline.reserve_moves(static_cast<u8>(intent.top & 0xffu), intent.count);
				}
				emit_palette(intent.colors, intent.first, intent.count);
				break;
			case graphics::CopperIntentKind::PaletteSpan:
				wait_position(static_cast<u8>(intent.top & 0xffu), static_cast<u8>(intent.hpos & 0xfeu));
				if (intent.top <= 255u) {
					m_timeline.reserve_moves(static_cast<u8>(intent.top & 0xffu), intent.count);
				}
				emit_palette(intent.colors, intent.first, intent.count);
				break;
			case graphics::CopperIntentKind::BitplaneSplit:
				if (bitplane_base.empty() || intent.bitplanes.empty()) {
					m_report.unhandled_intents = static_cast<u8>(m_report.unhandled_intents + 1u);
					break;
				}
				wait_line_safe(intent.top);
				for (u8 p = 0; p < planes; ++p) {
					move_bitplane_pointer(p, intent.bitplanes.address(static_cast<eng::s32>(p) * static_cast<eng::s32>(plane_bytes)));
				}
				break;
			case graphics::CopperIntentKind::ShiftLines:
				if (bitplane_base.empty()) {
					m_report.unhandled_intents = static_cast<u8>(m_report.unhandled_intents + 1u);
					break;
				}
				wait_line_safe(intent.top);
				for (u8 p = 0; p < planes; ++p) {
					const s32 offset = static_cast<s32>(static_cast<u32>(p) * plane_bytes) + static_cast<s32>(intent.shift_x);
					move_bitplane_pointer(p, bitplane_base.address(offset));
				}
				break;
			case graphics::CopperIntentKind::SpriteRearm:
				if (intent.sprite_ptr == nullptr) {
					m_report.unhandled_intents = static_cast<u8>(m_report.unhandled_intents + 1u);
					break;
				}
				wait_line_safe(intent.top);
				{
					// Re-pointa el puntero de DATA del sprite (SPRxPT) para el rearm
					// vertical ("chasing the raster"). No toca SPRxPOS/CTL: el
					// `SpriteManager` los programa por separado.
					const eng::Address<eng::MemoryKind::Chip> addr =
						eng::Address<eng::MemoryKind::Chip>::from_storage(intent.sprite_ptr);
					const u8 ch = static_cast<u8>(intent.sprite_channel & 7u);
					move(sprite_pointer_high_register(ch), static_cast<u16>(addr.value >> 16));
					move(sprite_pointer_low_register(ch), static_cast<u16>(addr.value & 0xffffu));
				}
				break;
			case graphics::CopperIntentKind::Priority:
				wait_line_safe(intent.top);
				// `shift_x` transporta el valor de BPLCON2 (bit 6 = sprites detrás
				// del playfield, 0x0040; 0 = sprites delante).
				move(Register::BPLCON2, static_cast<u16>(intent.shift_x));
				break;
			case graphics::CopperIntentKind::BlitterJob:
				// Serializacion con los blits de CPU: solo dentro de la ventana segura.
				if (intent.blitter_job == nullptr ||
				    (m_has_blitter_window && !m_blitter_window.contains(intent.top))) {
					m_report.unhandled_intents = static_cast<u8>(m_report.unhandled_intents + 1u);
					break;
				}
				emit_blitter_job(intent.top, *intent.blitter_job);
				break;
			default:
				m_report.unhandled_intents = static_cast<u8>(m_report.unhandled_intents + 1u);
				break;
		}
	}

	/// `true` si el word cae en el bloque activo protegido; cuenta el rechazo.
	bool rejects_active(eng::u16 word) noexcept {
		if (!writes_active_block(word)) return false;
		++m_active_rejects;
		return true;
	}

	ListBuilder m_builder {}; ///< emisor de MOVE/WAIT sobre el bloque de copperlist
	Timeline m_timeline; // por valor; NO se limpia al construir (ver timeline.hpp)
	ScheduleReport m_report {}; ///< contadores de presupuesto (solo si `Report`)
	graphics::BlitterWindow m_blitter_window {}; ///< ventana segura para blits de Copper
	bool m_has_blitter_window = false;
	const u16* m_active_base = nullptr; ///< base del bloque activo protegido (DT-032; nullptr = sin protección)
	u32 m_active_words = 0u;            ///< palabras del bloque activo protegido
	u32 m_active_rejects = 0u;          ///< parches rechazados por apuntar al bloque activo
};

/// Instancia por defecto: con informe de presupuesto.
using Scheduler = SchedulerT<true>;

} // namespace eng::copper
