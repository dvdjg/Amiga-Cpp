#pragma once

/// \file amiga_internal.hpp
/// Helpers internos del backend Amiga (registros custom, espera de Blitter, regiones
/// planares y despacho de IRQ). Se extraen de `amiga.cpp` para que los servicios
/// (core, blitter, C2P) vivan en unidades de traduccion separadas compartiendo los mismos
/// helpers. **No forma parte de la API**: la incluyen solo los .cpp del backend.

#include <eng/platform/amiga/backend.hpp>

#include "support/gcc8_c_support.h"
#include <proto/exec.h>
#include <exec/memory.h>

// Handlers de IRQ definidos en ASM (`support/`); el backend los instala por vector.
extern "C" {
void cia_irq();
void level3_irq();
void level4_irq();
}

namespace eng::amiga::detail {


inline volatile unsigned short* const custom_base = reinterpret_cast<volatile unsigned short*>(0xdff000);
inline volatile unsigned long* const vpos_long = reinterpret_cast<volatile unsigned long*>(0xdff004);
inline volatile unsigned long* const cop1lc = reinterpret_cast<volatile unsigned long*>(0xdff080);

constexpr unsigned short custom_dmaconr_offset = 0x002 / 2;
constexpr unsigned short custom_bltcon0_offset = 0x040 / 2;
constexpr unsigned short custom_bltcon1_offset = 0x042 / 2;
constexpr unsigned short custom_bltafwm_offset = 0x044 / 2;
constexpr unsigned short custom_bltalwm_offset = 0x046 / 2;
constexpr unsigned short custom_bltcpt_offset = 0x048 / 2;
constexpr unsigned short custom_bltbpt_offset = 0x04c / 2;
constexpr unsigned short custom_bltapt_offset = 0x050 / 2;
constexpr unsigned short custom_bltdpt_offset = 0x054 / 2;
constexpr unsigned short custom_bltsize_offset = 0x058 / 2;
constexpr unsigned short custom_bltcmod_offset = 0x060 / 2;
constexpr unsigned short custom_bltbmod_offset = 0x062 / 2;
constexpr unsigned short custom_bltamod_offset = 0x064 / 2;
constexpr unsigned short custom_bltdmod_offset = 0x066 / 2;
constexpr unsigned short custom_bltadat_offset = 0x074 / 2; // BLTADAT
constexpr unsigned short custom_bltbdat_offset = 0x072 / 2; // BLTBDAT
constexpr unsigned short custom_bltcdat_offset = 0x070 / 2; // BLTCDAT
constexpr unsigned short custom_bpldat_offset = 0x110 / 2;  // BPL1DAT (+2 por plano)
constexpr unsigned short custom_diwstrt_offset = 0x08e / 2; // DIWSTRT (origen del display)
constexpr unsigned short custom_diwstop_offset = 0x090 / 2; // DIWSTOP
constexpr unsigned short custom_color_offset = 0x180 / 2;
constexpr unsigned short custom_clxcon_offset = 0x098 / 2; // CLXCON (colision de sprites, escritura)
constexpr unsigned short custom_clxdat_offset = 0x00e / 2; // CLXDAT (colision, lectura, autolimpia)
constexpr unsigned short custom_copcon_offset = 0x02e / 2; // COPCON (CDANG: acceso del Copper al Blitter)
constexpr unsigned short copcon_cdang = 0x0002;
constexpr unsigned short custom_copjmp1_offset = 0x088 / 2;
constexpr unsigned short custom_dmacon_offset = 0x096 / 2;
constexpr unsigned short custom_intena_offset = 0x09a / 2;
constexpr unsigned short custom_intenar_offset = 0x01c / 2;   // INTENAR (lectura)
constexpr unsigned short custom_adkcon_offset = 0x09e / 2;    // ADKCON (escritura)
constexpr unsigned short custom_adkconr_offset = 0x010 / 2;   // ADKCONR (lectura)
constexpr unsigned short custom_intreq_offset = 0x09c / 2;
constexpr unsigned short custom_intreqr_offset = 0x01e / 2; // INTREQR (lectura)
constexpr unsigned short dma_setclr = 0x8000;
constexpr unsigned short dma_master = 0x0200;
constexpr unsigned short dma_copper = 0x0080;
constexpr unsigned short dma_blitter = 0x0040;
constexpr unsigned short dma_clear_all = 0x7fff;
constexpr unsigned short dmaconr_blitter_busy = 0x4000;
/// BLTPRI en `DMACONR` (DMACON bit 10): se consulta para RESTAURAR la politica del
/// llamador al final de una espera en vez de forzar OFF (ver `wait_blitter`).
constexpr unsigned short dmaconr_bltpri = 0x0400;// Blitter nasty (BLTPRI, DMACON bit 10): con SETCLR, $8400 activa y $0400 desactiva.
// Da al Blitter prioridad total sobre el 680x0 durante la espera (el display, disco y
// audio conservan sus ciclos de bus; AHRM 3.ª ed. «blitter-nasty», líneas 5803/6600/8269
// de la copia en docs/reference/ahrm/). Es el mismo truco de la macro `BlitWait` del
// original (`spr_layer/Sprite_Layer/GFX/blitter.i:26-31`), que lo usa «to reduce CPU usage
// of chipmemory during wait»: sin él el sondeo del CPU roba un ciclo de bus de cada dos y
// las líneas de blit tardan ~4-8x más (medido en 218: 37 ciclos/palabra en el cookie-cut).
constexpr unsigned short dma_bltpri_set = 0x8400;
constexpr unsigned short dma_bltpri_clear = 0x0400;
constexpr unsigned short blt_use_a = eng::graphics::kBlitterUseA;
constexpr unsigned short blt_use_b = eng::graphics::kBlitterUseB;
constexpr unsigned short blt_use_c = eng::graphics::kBlitterUseC;
constexpr unsigned short blt_use_d = eng::graphics::kBlitterUseD;
constexpr unsigned short blt_minterm_cookie_cut = eng::graphics::kBlitterMintermCookieCut;
constexpr unsigned short blt_minterm_copy_c = eng::graphics::kBlitterMintermCopyC;
constexpr unsigned short blt_minterm_copy_a = eng::graphics::kBlitterMintermCopyA; // D = A
constexpr unsigned short blt_minterm_a_or_b = eng::graphics::kBlitterMintermAOrB;  // D = A | B
constexpr unsigned short blt_desc = eng::graphics::kBlitterDesc; // BLTCON1 BLITREVERSE

inline void write_custom_pointer(unsigned short word_offset, const void* pointer) {
	// Una sola escritura de 32 bits, como el original (`custom_regdef.h` declara
	// BLTxPTH/L como `void *`, y `custom_->bltcpt = ptr` es un long). En 68000
	// (big-endian) el long deja el high word en `word_offset` y el low en +1, igual
	// que dos escrituras de 16; ademas cada acceso a registro custom cuesta ~57
	// ciclos con `cpu_cycle_exact`, asi que fusionarlos ahorra ~57 por puntero.
	*reinterpret_cast<volatile eng::u32*>(&custom_base[word_offset]) =
		reinterpret_cast<eng::u32>(pointer);
}

// Servicio opcional que se ejecuta mientras se espera al Blitter (drenado de fondo).
inline void (*g_blitter_service)(void*, unsigned short) = nullptr;
inline void* g_blitter_service_user = nullptr;
/// `true` mientras el **servicio de blit** (feeder async) está programando un job:
/// `wait_blitter()` no debe re-llamar al servicio desde dentro (anti-recursión).
inline bool g_in_blit_service = false;
/// `true` cuando el servicio de blit registrado es el **feeder de `FramePlan` async**
/// (`frame_plan_async_step`): ese servicio SOLO debe correr desde la IRQ de fin de blit
/// (una entrega por job); si `wait_blitter()` lo despachara desde la tarea principal
/// (p. ej. en la espera `while (m_async_busy) wait_blitter()` de
/// `execute_frame_plan_async`, con el blit de la cadena aun ocupado), la cadena
/// avanzaria DOS veces por job (llamada de tarea + IRQ real) y se descuadraria —
/// bug real de la 116 async (DT-026): submits cortos, "ends" espurios y atasco con la
/// ultima IRQ consumida por el avanzo paralelo. Con esta bandera `wait_blitter()` hace
/// sondeo puro de `BBUSY` (como sin servicio). La pone/quita el instalador async.
inline bool g_blit_service_referee_only = false;

// Motor de fondo por IRQ de CIA-A (nivel 2, peticion PORTS): timer A programable.
inline void (*g_cia_task)(void*, unsigned short) = nullptr;
inline void* g_cia_task_user = nullptr;
inline unsigned long g_cia_old_vector = 0;
inline bool g_cia_installed = false;

// Teclado del mini-SO (CIA-A serie, SP): el despachador lo llama si la IRQ es de SP.
inline void (*g_os_kbd_isr)() = nullptr;

// CIA-A: registros a 0xBFE001 + reg*0x100 (ver <hardware/cia.h> y cia_chips.md).
inline volatile unsigned char* ciaa_reg(unsigned short index) {
	return reinterpret_cast<volatile unsigned char*>(0xbfe001)
	     + static_cast<unsigned long>(index) * 0x100u;
}

// CIA-B: registros a 0xBFD000 + reg*0x100. CIA-B Timer A (tempo de PtPlayer) y Timer B
// (DMA diferido de PtPlayer/P61) quedan para la música; el reloj libre de µs del mini-SO usa
// CIA-A Timer B (ver `start_ciaa_clock` en amiga_os.cpp).
inline volatile unsigned char* ciab_reg(unsigned short index) {
	return reinterpret_cast<volatile unsigned char*>(0xbfd000)
	     + static_cast<unsigned long>(index) * 0x100u;
}

// Handler UNICO del autovector de nivel 3 (VERTB/BLIT/COPER comparten vector). El
// engine lo usa para el tick del juego (VBlank) y para el servicio de blit.
inline void (*g_vbl_task)(void*, unsigned short) = nullptr;
inline void* g_vbl_task_user = nullptr;
inline void (*g_blit_task)(void*, unsigned short) = nullptr;
inline void* g_blit_task_user = nullptr;
/// Instalaciones de servicio de blit **rechazadas** por slot ocupado (diagnóstico de la
/// incoherencia «el feeder async no se instaló»; ver `COHERENCIA_DE_SETUP.md`).
inline eng::u32 g_blit_service_conflicts = 0u;
inline bool g_level3_installed = false;
inline unsigned long g_level3_old_vector = 0;

// --- Cola de jobs del Blitter encadenados por IRQ (nivel 3, BLIT) ----------------------
// El hardware no tiene cola: escribir `BLTSIZE` con el Blitter ocupado espera
// (`waitingblits()`, blitter.cpp; AHRM «blitter-finished»). El patrón para no hacer esperas
// activas por job es encolar los trabajos y que la **IRQ de fin de blit** arranque el
// siguiente (INTF_BLIT, bit 6 de INTREQ → nivel 3; AHRM :6532; WinUAE blitter.cpp:429,
// `INTREQ_INT(6,3)`). La cola vive en RAM normal (solo la lee el CPU: la IRQ y el kick) y
// guarda el **estado completo** de cada job (CON0/CON1, ventanas, módulos, punteros,
// BLTSIZE): el nivel 3 no calcula nada, solo programa y dispara.
struct BlitQueueJob {
	unsigned short con0;   ///< BLTCON0 (canales + minterm + ASH)
	unsigned short con1;   ///< BLTCON1 (BSH en cookie-cut)
	unsigned short afwm;   ///< BLTAFWM
	unsigned short alwm;   ///< BLTALWM (0 = descarta la última palabra/salida)
	unsigned short amod;   ///< BLTAMOD (referencia, se escribe empaquetado con D)
	unsigned short dmod;   ///< BLTDMOD
	unsigned short cmod;   ///< BLTCMOD (empaquetado con B)
	unsigned short bmod;   ///< BLTBMOD
	unsigned short size;   ///< BLTSIZE (alto<<6 | ancho) — su escritura arranca el blit
	unsigned short pad;    ///< alineación a 4 B
	unsigned long a;       ///< punteros DMA (0 = no usado por la operación)
	unsigned long b;
	unsigned long c;
	unsigned long d;
};
constexpr unsigned short kBlitQueueDepth = 64u;

inline BlitQueueJob g_blit_queue_static[kBlitQueueDepth];
/// Puntero a la cola. Por defecto la estática (BSS del programa, puede ser Chip: el Blitter en
/// marcha se come el bus y cada encolado se vuelve lentísimo — medido en la 218 ~7,7k
/// ciclos/job); `AmigaBackend::enable_blitter_queue` la reapunta a **Fast/Slow** (CPU-privada)
/// cuando existe, que es lo correcto para una estructura que solo leen el CPU y la IRQ.
inline BlitQueueJob* g_blit_queue = g_blit_queue_static;
/// Ring **lock-free SPSC**: la CPU solo avanza `tail` (stores de 16 bits), la IRQ solo
/// `head`; vacío ⇔ `head == tail`. Sin contador compartido (su RMW frente a la IRQ obligaba
/// a enmascarar BLIT en cada encolado, y eso costaba ~7k ciclos/job medidos).
inline volatile unsigned short g_blit_q_head = 0;  ///< próximo a ejecutar (IRQ)
inline volatile unsigned short g_blit_q_tail = 0;  ///< próximo a encolar (CPU)
inline volatile unsigned char g_blit_q_inflight = 0; ///< hay un job en el Blitter (o encolado)

/// Arranca el siguiente job de la cola (llamado desde el kick de la CPU y desde la IRQ).
inline void blitter_queue_start_next() {
	if (g_blit_q_head == g_blit_q_tail) {
		g_blit_q_inflight = 0u;
		return;
	}
	const BlitQueueJob& j = g_blit_queue[g_blit_q_head];
	// Pares contiguos en escrituras de 32 bits (CON0/CON1, AFWM/ALWM, CMOD/BMOD, AMOD/DMOD).
	*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltcon0_offset]) =
		(static_cast<unsigned long>(j.con0) << 16u) | j.con1;
	*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltafwm_offset]) =
		(static_cast<unsigned long>(j.afwm) << 16u) | j.alwm;
	*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltcmod_offset]) =
		(static_cast<unsigned long>(j.cmod) << 16u) | j.bmod;
	*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltamod_offset]) =
		(static_cast<unsigned long>(j.amod) << 16u) | j.dmod;
	if (j.c != 0u) {
		*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltcpt_offset]) = j.c;
	}
	if (j.b != 0u) {
		*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltbpt_offset]) = j.b;
	}
	if (j.a != 0u) {
		*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltapt_offset]) = j.a;
	}
	if (j.d != 0u) {
		*reinterpret_cast<volatile unsigned long*>(&custom_base[custom_bltdpt_offset]) = j.d;
	}
	g_blit_q_head = static_cast<unsigned short>((g_blit_q_head + 1u) & (kBlitQueueDepth - 1u));
	// La escritura de BLTSIZE arranca el blit (último registro en programarse).
	custom_base[custom_bltsize_offset] = j.size;
}

// **Señal Exec de VBlank** (modelo de mensajes): la IRQ de nivel 3 (VERTB) incrementa
// `g_vblank_seq` y levanta la señal de la tarea que espera; los bucles de espera
// (`wait_vblank` bloqueante y `os::wait`) **duermen en `Wait()`** en vez de sondear VPOSR.
// El bit se reserva con `AllocSignal` al instalar el servicio de VBlank (la tarea llamante,
// que es la del bucle) y se libera al quitarlo. Es la única dependencia de Exec que el engine
// conserva tras `takeover_display`: no usa servicios del SO, solo señales para no consumir
// CPU mientras no hay nada que procesar.
inline volatile unsigned long g_vblank_seq = 0;
struct VBlankSignal {
	struct Task* task = nullptr; ///< tarea que espera (`FindTask(nullptr)` al armar)
	unsigned char sig = 0xffu;   ///< bit de señal (`AllocSignal`) o 0xff = sin armar
};
inline VBlankSignal& vblank_signal() {
	static VBlankSignal s {};
	return s;
}
/// Arma la señal (idempotente). `false` si `AllocSignal` no tiene bits libres.
inline bool vblank_signal_arm() {
	VBlankSignal& s = vblank_signal();
	if (s.task != nullptr) {
		return true;
	}
	const BYTE bit = AllocSignal(-1);
	if (bit < 0) {
		return false;
	}
	s.sig = static_cast<unsigned char>(bit);
	s.task = FindTask(nullptr);
	return true;
}
/// Libera la señal (llamar con la IRQ ya desarmada).
inline void vblank_signal_release() {
	VBlankSignal& s = vblank_signal();
	if (s.task != nullptr) {
		FreeSignal(s.sig);
	}
	s = VBlankSignal {};
}
[[nodiscard]] inline bool vblank_signal_armed() {
	return vblank_signal().task != nullptr;
}
/// La IRQ de VBlank la levanta (ISR-safe; no hace nada si no está armada).
inline void vblank_signal_raise() {
	const VBlankSignal& s = vblank_signal();
	if (s.task != nullptr) {
		Signal(s.task, 1UL << s.sig);
	}
}
/// **Espera BLOQUEADO al próximo VBlank**: duerme en `Wait()` hasta que la IRQ avanza
/// `g_vblank_seq` por encima de `seen`. Las señales ya latchadas se consumen sin esperar de
/// más: si el VBlank ya ocurrió (el frame se pasó de tiempo), vuelve de inmediato. Devuelve
/// `false` si no hay señal armada (el llamador debe sondear).
inline bool vblank_signal_wait_next(unsigned long& seen) {
	const VBlankSignal& s = vblank_signal();
	if (s.task == nullptr) {
		return false;
	}
	while (g_vblank_seq == seen) {
		Wait(1UL << s.sig);
	}
	seen = g_vblank_seq;
	return true;
}

// Handler UNICO del autovector de nivel 4 (AUD0..3 comparten vector): la IRQ de audio del
// streaming digital. El engine la usa para cambiar de buffer PCM sin parar el DMA.
inline void (*g_audio_task)(void*, unsigned short) = nullptr;
inline void* g_audio_task_user = nullptr;
inline bool g_level4_installed = false;
inline unsigned long g_level4_old_vector = 0;

inline bool wait_blitter() {
	// El bit BBUSY de DMACONR baja cuando el Blitter queda libre. La espera se hace en
	// modo «blitter nasty» (BLTPRI): el CPU suelta el bus mientras sondea y el Blitter
	// lo usa entero, como la macro `BlitWait` del original
	// (`spr_layer/Sprite_Layer/GFX/blitter.i:26-31`; AHRM «blitter-nasty», l. 5803).
	//
	// **Anti-recursión**: si estamos DENTRO del servicio de blit (el feeder async
	// programando el siguiente job y esperando entre planos), NO se vuelve a llamar al
	// servicio — sería re-entrar en el propio feeder y corromper la cadena (bug real
	// encontrado en la 066 con jobs multi-plano por el camino async). Y si el servicio
	// registrado es el feeder del `FramePlan` async (`g_blit_service_referee_only`),
	// tampoco se despacha nunca desde aqui: su unica fuente valida es la IRQ de fin de
	// blit (ver la nota de la bandera).
	if (g_blitter_service == nullptr || g_in_blit_service || g_blit_service_referee_only) {
		// BLTPRI se restaura al estado previo: hay demos (la 116, como el original con
		// `DMAF_BLITHOG`) que lo dejan armado GLOBALMENTE; forzar OFF al salir anulaba
		// esa politica y los blits lanzados sin espera (pre-clear del buffer trasero)
		// corrian a mitad de velocidad robados por el CPU (medido: clear ~2x).
		const bool had_bltpri = (custom_base[custom_dmaconr_offset] & dmaconr_bltpri) != 0u;
		custom_base[custom_dmacon_offset] = dma_bltpri_set;
		while ((custom_base[custom_dmaconr_offset] & dmaconr_blitter_busy) != 0u) {
		}
		if (!had_bltpri) {
			custom_base[custom_dmacon_offset] = dma_bltpri_clear;
		}
		return true;
	}
	// Camino con servicio: drena el fondo durante la espera, con limite anti-bloqueo.
	// Mientras gira, si hay un servicio de fondo registrado, lo ejecuta.
	const bool had_bltpri = (custom_base[custom_dmaconr_offset] & dmaconr_bltpri) != 0u;
	eng::u32 guard = 0x00ffffffu;
	custom_base[custom_dmacon_offset] = dma_bltpri_set;
	while ((custom_base[custom_dmaconr_offset] & dmaconr_blitter_busy) != 0u) {
		g_blitter_service(g_blitter_service_user,
				  static_cast<unsigned short>((*vpos_long & 0x1ff00u) >> 8));
		if (--guard == 0u) {
			if (!had_bltpri) {
				custom_base[custom_dmacon_offset] = dma_bltpri_clear;
			}
			return false;
		}
	}
	if (!had_bltpri) {
		custom_base[custom_dmacon_offset] = dma_bltpri_clear;
	}
	return true;
}

// --- Blitter: linea (line mode) y relleno de area (area fill) ------------------
//
// Portado de la API `libblit` del demoscene (`BlitterLine.c`, `BlitterFillArea.c`)
// y de `amiga-bootcamp/08_graphics/blitter_programming.md` (seccion "Area Fill").
// Tecnica para poligonos convexos:
//   1) dibujar el contorno con line mode (minterm XOR, SING=ONEDOT);
//   2) rellenar con area fill inclusivo (BLTCON1 = DESC|FILL_OR), descendente.
// El relleno funciona bit a bit por plano; para colorear 3 planos con painter se
// usa un plano-mascara 1 bit y luego un cookie-cut por plano (ver fill_triangles).
constexpr unsigned short blt_line_or = eng::graphics::kBlitterLineOr; // BC0F_LINE_OR
constexpr unsigned short blt_linemode = eng::graphics::kBlitterLineMode;
constexpr unsigned short blt_onedot = eng::graphics::kBlitterOneDot;
constexpr unsigned short blt_sud = eng::graphics::kBlitterSud;
constexpr unsigned short blt_sul = eng::graphics::kBlitterSul;
constexpr unsigned short blt_aul = eng::graphics::kBlitterAul;
constexpr unsigned short blt_signflag = eng::graphics::kBlitterSignFlag;
constexpr unsigned short blt_fill_or = 0x0008;
constexpr unsigned short blt_fill_xor = 0x0010;           // BLTCON1 FILL_XOR (area fill exclusivo)
constexpr unsigned short blt_reverse = 0x0002;
constexpr unsigned short blt_line_eor = eng::graphics::kBlitterLineEor; // BC0F_LINE_EOR
constexpr unsigned short blt_minterm_a_or_c = 0x00fa;       // D = A | C
constexpr unsigned short blt_minterm_not_a_and_c = 0x000a;  // D = ~A & C
// C2P 4bpp (portado de fire-rgb): interleave de bytes (A>>8 | B&~0xFF) y su inverso.
constexpr unsigned short blt_c2p_abd = static_cast<unsigned short>(blt_use_a | blt_use_b | blt_use_d);
constexpr unsigned short blt_minterm_c2p_out = 0x00e4;  // (A&C)|(B&~C) = ABC|ANBC|ABNC|NABNC
constexpr unsigned short blt_minterm_c2p_out2 = 0x00d8; // (A&~C)|(B&C) = ABNC|ANBNC|ABC|NABC
constexpr unsigned short blt_shift8 = 0x8000;           // ASHIFT(8)
constexpr unsigned short blt_shift4 = 0x4000;           // ASHIFT(4)

inline unsigned short ror16(unsigned short value, unsigned short n) {
	return static_cast<unsigned short>((value >> n) | (value << (16u - n)));
}

/// Offset de fila `y * row_bytes` con multiplicacion 16x16->32 nativa (`muls.w`),
/// evitando el `__mulsi3` que genera `(u32)y * row_bytes`. Caliente en las lineas
/// (se calcula una vez por arista y plano). Misma forma que `mul_wide` del origen:
/// operandos `s16` directos (HImode) para no pagar `ext.l` por operando.
inline eng::u32 row_offset(eng::s16 y, eng::u16 row_bytes) {
	eng::s32 r;
	const eng::s16 a = y;
	const eng::s16 b = static_cast<eng::s16>(row_bytes);
	asm("muls.w %2,%0" : "=d"(r) : "0"(a), "dm"(b));
	return static_cast<eng::u32>(r);
}

/// Rellena un rectangulo de palabras de UN plano con un valor constante, **preservando el
/// borde parcial** por hardware (cookie-cut). `wx0` = x (pixel) de la primera palabra;
/// `afwm`/`alwm` = mascaras de borde; `fill` = `$FFFF` (poner el plano a 1) o `$0000` (a 0).
inline void blit_fill_region(eng::u8* plane, eng::u16 row_stride, eng::u16 wx0, eng::s16 y,
			     eng::u16 words, eng::u16 h, eng::u16 fill, eng::u16 afwm,
			     eng::u16 alwm) {
	eng::u8* d = plane + row_offset(y, row_stride) + (wx0 >> 3);
	const eng::u16 mod = static_cast<eng::u16>(row_stride - words * 2u);
	wait_blitter();
	// Cookie-cut `D = (A & B) | (~A & C)` (minterm `$CA`): A = mascara de borde (canal A
	// **deshabilitado** -> constante `BLTADAT = $FFFF`, recortada por `AFWM`/`ALWM`; AHRM cap. 6:
	// la mascara se aplica al data register de un canal deshabilitado), B = relleno (`BLTBDAT`),
	// C = **destino** (`BLTCPT`=`BLTDPT`, realimentado). Los bits fuera del rect se **preservan**
	// via C; con `D = A` + `AFWM` se pondrian a 0. Sirve para cualquier rect (alineado:
	// `AFWM = ALWM = $FFFF` -> A = $FFFF -> `D = B`, como antes). Ver la ficha
	// `docs/reference/amiga/techniques/blitter-fill-constant.md`.
	custom_base[custom_bltcon0_offset] =
		static_cast<eng::u16>(0x00cau | blt_use_c | blt_use_d);
	custom_base[custom_bltcon1_offset] = 0;
	custom_base[custom_bltafwm_offset] = afwm;
	custom_base[custom_bltalwm_offset] = alwm;
	custom_base[custom_bltadat_offset] = 0xffffu; // A = mascara (recortada por AFWM/ALWM)
	custom_base[custom_bltbdat_offset] = fill;    // B = relleno
	custom_base[custom_bltcmod_offset] = mod;
	custom_base[custom_bltdmod_offset] = mod;
	write_custom_pointer(custom_bltcpt_offset, d);
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}

/// Borra una region de palabras (D=0) en un plano planar.
inline void blit_clear_region(eng::u8* plane, eng::u16 row_bytes, eng::u16 wx0, eng::s16 y,
		       eng::u16 words, eng::u16 h) {
	eng::u8* d = plane + row_offset(y, row_bytes) + (wx0 >> 3);
	const eng::u16 mod = static_cast<eng::u16>(row_bytes - words * 2u);
	wait_blitter();
	custom_base[custom_bltcon0_offset] = blt_use_d; // minterm 0 => D = 0
	custom_base[custom_bltcon1_offset] = 0;
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltdmod_offset] = mod;
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}

/// **Aplica un patrón 1-bit a un plano** (`D = A & B` con `B = D`, minterm `$C0`): deja el
/// contenido del plano donde el patrón tiene 1 y lo borra donde tiene 0. Un blit por plano
/// sobre la misma caja del area fill; es el paso que convierte el relleno sólido en
/// punteado/tablero/líneas (`eng::graphics::fill_pattern.hpp`). El canal B se apunta al
/// propio destino (realimentación), así que el blit **no** necesita una máscara aparte.
/// `pattern` debe ser un plano 1-bit en Chip con el mismo `row_bytes` que `dst` y la fase
/// anclada a la fila 0 de `dst` (el llamador lo construye con `fill_pattern_plane_cpu`).
inline void blit_apply_pattern(eng::u8* dst, const eng::u8* pattern, eng::u16 row_bytes,
			       eng::u16 words, eng::u16 h) {
	const eng::u16 mod = static_cast<eng::u16>(row_bytes - words * 2u);
	wait_blitter();
	custom_base[custom_bltcon0_offset] =
		static_cast<eng::u16>(blt_use_a | blt_use_b | blt_use_d | 0x00c0u); // D = A & B
	custom_base[custom_bltcon1_offset] = 0;
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltamod_offset] = mod;
	custom_base[custom_bltbmod_offset] = mod;
	custom_base[custom_bltdmod_offset] = mod;
	write_custom_pointer(custom_bltapt_offset, pattern);
	write_custom_pointer(custom_bltbpt_offset, dst);
	write_custom_pointer(custom_bltdpt_offset, dst);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}

/// **Aplica un patrón de filas uniformes por FASES** (`period` = periodo vertical): con un
/// patrón cuya fila es una única palabra repetida (el catálogo de `fill_pattern.hpp`), en vez
/// de leer un plano de patrón palabra a palabra (canales A+B+D = 6 ciclos/palabra) se agrupan
/// las filas por su fase `y mod period` y se hace UN blit por fase con `D` avanzando `period`
/// filas por paso (`DMOD = period·row_bytes − 2·words`) y A **deshabilitado** (constante
/// `BLTADAT` = palabra de la fase, que no consume canal):
///   - palabra `0xFFFF` → nada (el relleno sólido ya vale);
///   - palabra `0x0000` → clear D-only (minterm `0`, **2 ciclos/palabra**);
///   - otra → `D = A & B` con `B = D` (**4 ciclos/palabra**: solo B leído + D escrito).
/// Con Checker4 (`period` 2, palabras `0xCCCC`/`0x3333`) son 2 blits a 4 c/palabra (8,5k
/// palabras → ~34k) en vez de un pase a 6 (~51k); con HLines4, 3 de las 4 fases caen en el
/// clear (1,5 c/palabra de media). Requiere filas uniformes: el llamador lo declara pasando
/// `period` (0 = usar el pase genérico `blit_apply_pattern`).
inline void blit_apply_pattern_phased(eng::u8* dst, const eng::u8* pattern, eng::u16 row_bytes,
				      eng::u16 words, eng::u16 h, eng::u8 period) {
	if (period == 0u || period > 16u) {
		blit_apply_pattern(dst, pattern, row_bytes, words, h);
		return;
	}
	const eng::u16 dmod = static_cast<eng::u16>(static_cast<u32>(period) * row_bytes - words * 2u);
	custom_base[custom_dmacon_offset] = static_cast<eng::u16>(dma_setclr | dma_master | dma_blitter);
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	for (eng::u8 phase = 0u; phase < period && phase < h; ++phase) {
		const eng::u16 word = *reinterpret_cast<const eng::u16*>(
			pattern + static_cast<eng::u32>(phase) * row_bytes);
		const eng::u16 rows = static_cast<eng::u16>((h - phase + period - 1u) / period);
		if (rows == 0u || word == 0xffffu) {
			continue; // sin filas o relleno sólido que pasa tal cual
		}
		eng::u8* d = dst + row_offset(static_cast<eng::s16>(phase), row_bytes);
		wait_blitter();
		if (word == 0x0000u) {
			custom_base[custom_bltcon0_offset] = blt_use_d; // D = 0
			custom_base[custom_bltcon1_offset] = 0;
			custom_base[custom_bltdmod_offset] = dmod;
			write_custom_pointer(custom_bltdpt_offset, d);
		} else {
			custom_base[custom_bltcon0_offset] =
				static_cast<eng::u16>(blt_use_b | blt_use_d | 0x00c0u); // D = A & B
			custom_base[custom_bltcon1_offset] = 0;
			custom_base[custom_bltadat_offset] = word; // A deshabilitado -> constante
			custom_base[custom_bltbmod_offset] = dmod;
			custom_base[custom_bltdmod_offset] = dmod;
			write_custom_pointer(custom_bltbpt_offset, d);
			write_custom_pointer(custom_bltdpt_offset, d);
		}
		custom_base[custom_bltsize_offset] = static_cast<eng::u16>((rows << 6) | words);
	}
}

/// **Fill strided de palabras**: escribe `value` en `rows` palabras separadas `dmod` bytes
/// (D = A con A deshabilitado -> `BLTADAT` constante; 1 palabra por fila). Sirve para parchear
/// la copperlist (p. ej. `SPRxPOS`, constante por columna) sin tocar la CPU. `d` alineada a word.
inline void blit_fill_word_strided(eng::u16* d, eng::u16 value, eng::u16 rows, eng::u16 dmod) {
	wait_blitter();
	custom_base[custom_bltcon0_offset] = static_cast<eng::u16>(blt_use_d | 0x00f0u); // D = A
	custom_base[custom_bltcon1_offset] = 0;
	// Ventanas completas: sin esto heredaria el `ALWM=0` de un lote de BOBs anterior y
	// enmascararia la unica palabra de cada fila (fill de 1 palabra -> no escribiria nada).
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltadat_offset] = value; // A deshabilitado -> constante
	custom_base[custom_bltdmod_offset] = dmod;
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((rows << 6) | 1u);
}

/// **Copy strided de palabras**: copia `words` palabras por fila (A -> D, minterm `$F0`) en `rows`
/// filas, con modulos `smod`/`dmod` (bytes). Sirve para volcar una columna del mundo a la
/// copperlist (DATB+DATA) sin CPU. `s`/`d` alineadas a palabra.
inline void blit_copy_words_strided(const eng::u16* s, eng::u16* d, eng::u16 words, eng::u16 rows,
				    eng::u16 smod, eng::u16 dmod) {
	wait_blitter();
	custom_base[custom_bltcon0_offset] = static_cast<eng::u16>(blt_use_a | blt_use_d | 0x00f0u); // D=A
	custom_base[custom_bltcon1_offset] = 0;
	// Ventanas completas: mismo motivo que en `blit_fill_word_strided` (no heredar el
	// `ALWM=0` de un lote de BOBs).
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltamod_offset] = smod;
	custom_base[custom_bltdmod_offset] = dmod;
	write_custom_pointer(custom_bltapt_offset, s);
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((rows << 6) | words);
}

/// Escribe (OR) el tramo horizontal [xl, xr] (inclusivo, ya recortado) en la fila y de una
/// mascara 1 bpp. La via CPU del relleno por spans del renderer 3D: escribe palabras
/// completas en el interior y mascaras dobles en los extremos. NO toca fuera del tramo.
inline void blit_mask_or_span(eng::u8* mask, eng::u16 row_bytes, eng::s16 y, eng::s16 xl,
			      eng::s16 xr) {
	if (mask == nullptr || xr < xl) {
		return;
	}
	auto* row = reinterpret_cast<eng::u16*>(mask + row_offset(y, row_bytes));
	const eng::u16 w0 = static_cast<eng::u16>(static_cast<eng::u16>(xl) >> 4);
	const eng::u16 w1 = static_cast<eng::u16>(static_cast<eng::u16>(xr) >> 4);
	const eng::u16 lm = static_cast<eng::u16>(0xffffu >> (static_cast<eng::u16>(xl) & 15u));
	const eng::u16 rm = static_cast<eng::u16>(0xffffu << (15u - (static_cast<eng::u16>(xr) & 15u)));
	if (w0 == w1) {
		row[w0] = static_cast<eng::u16>(row[w0] | (lm & rm));
		return;
	}
	row[w0] = static_cast<eng::u16>(row[w0] | lm);
	for (eng::u16 w = static_cast<eng::u16>(w0 + 1u); w < w1; ++w) {
		row[w] = 0xffffu;
	}
	row[w1] = static_cast<eng::u16>(row[w1] | rm);
}

/// Rellena un rectangulo de palabras de UN plano con 1s (D-only, minterm `$FF`; D=0 con
/// `blit_clear_region`). `wx0` = x (pixel) de la primera palabra (multiplo de 16). No usa
/// fuente, asi que no depende de que haya una mascara en Chip RAM.
inline void blit_set_region(eng::u8* plane, eng::u16 row_stride, eng::u16 wx0, eng::s16 y,
		    eng::u16 words, eng::u16 h) {
	eng::u8* d = plane + row_offset(y, row_stride) + (wx0 >> 3);
	const eng::u16 mod = static_cast<eng::u16>(row_stride - words * 2u);
	wait_blitter();
	custom_base[custom_bltcon0_offset] = static_cast<eng::u16>(blt_use_d | 0x00ffu); // minterm $FF => D=1
	custom_base[custom_bltcon1_offset] = 0;
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltdmod_offset] = mod;
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}

/// Dibuja una linea con el Blitter (Bresenham hardware, line mode ONEDOT).
inline void blit_line(eng::u8* plane, eng::u16 row_bytes, eng::s16 x1, eng::s16 y1,
	       eng::s16 x2, eng::s16 y2) {
	if (y1 > y2) {
		eng::s16 t = x1; x1 = x2; x2 = t;
		t = y1; y1 = y2; y2 = t;
	}
	eng::u8* data = plane + row_offset(y1, row_bytes) + ((x1 >> 3) & ~1);
	eng::s16 dx = static_cast<eng::s16>(x2 - x1);
	eng::s16 dy = static_cast<eng::s16>(y2 - y1);
	eng::u16 con1 = static_cast<eng::u16>(blt_linemode | blt_onedot);
	if (dx < 0) {
		dx = static_cast<eng::s16>(-dx);
		if (dx >= dy) {
			con1 = static_cast<eng::u16>(con1 | blt_aul | blt_sud);
		} else {
			con1 = static_cast<eng::u16>(con1 | blt_sul);
			const eng::s16 t = dx; dx = dy; dy = t;
		}
	} else {
		if (dx >= dy) {
			con1 = static_cast<eng::u16>(con1 | blt_sud);
		} else {
			const eng::s16 t = dx; dx = dy; dy = t;
		}
	}
	eng::s16 derr = static_cast<eng::s16>(dy + dy - dx);
	if (derr < 0) {
		con1 = static_cast<eng::u16>(con1 | blt_signflag);
	}
	const eng::u16 con0 = static_cast<eng::u16>(ror16(static_cast<eng::u16>(x1 & 15), 4) | blt_line_or);
	const eng::u16 amod = static_cast<eng::u16>(derr - dx);
	const eng::u16 bmod = static_cast<eng::u16>(dy + dy);
	wait_blitter();
	custom_base[custom_bltcon0_offset] = con0;
	custom_base[custom_bltcon1_offset] = con1;
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltadat_offset] = 0x8000;
	custom_base[custom_bltbdat_offset] = 0xffff;
	custom_base[custom_bltamod_offset] = amod;
	custom_base[custom_bltbmod_offset] = bmod;
	custom_base[custom_bltcmod_offset] = row_bytes;
	custom_base[custom_bltdmod_offset] = row_bytes;
	write_custom_pointer(custom_bltapt_offset,
			     reinterpret_cast<void*>(static_cast<eng::u32>(static_cast<eng::s32>(derr))));
	write_custom_pointer(custom_bltcpt_offset, data);
	write_custom_pointer(custom_bltdpt_offset, data);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((static_cast<eng::u16>(dx) << 6) + 66u);
}

/// Rellena (area fill inclusivo) el interior del contorno ya dibujado en `plane`.
/// Descendente y bit a bit: requiere que el contorno sea de 1 pixel (ONEDOT).
inline void blit_fill_region(eng::u8* plane, eng::u16 row_bytes, eng::u16 wx0, eng::s16 y,
		      eng::u16 words, eng::u16 h) {
	// Relleno DESCENDENTE desde la ULTIMA palabra de la region (port fiel de
	// `BlitterFillArea` de libblit: `BLITREVERSE | FILL_OR`). El relleno de area
	// propaga el "carry" segun la direccion; hacerlo descendente desde el final es
	// lo que rellena correctamente (la version ascendente filtraba/rayaba).
	eng::u8* last = plane + row_offset(static_cast<eng::s16>(y + h - 1), row_bytes) +
			(wx0 >> 3) + static_cast<eng::u32>(words - 1u) * 2u;
	const eng::u16 mod = static_cast<eng::u16>(row_bytes - words * 2u);
	wait_blitter();
	custom_base[custom_bltcon0_offset] = static_cast<eng::u16>(blt_use_a | blt_use_d | 0x00f0); // A_TO_D
	custom_base[custom_bltcon1_offset] = static_cast<eng::u16>(blt_reverse | blt_fill_or);
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltamod_offset] = mod;
	custom_base[custom_bltdmod_offset] = mod;
	write_custom_pointer(custom_bltapt_offset, last);
	write_custom_pointer(custom_bltdpt_offset, last);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}

/// Cookie-cut de la mascara 1 bit a un plano de color: `set` -> D = A | D (pone a
/// 1 donde la mascara), `!set` -> D = ~A & D (borra donde la mascara).
///
/// `dst` es el inicio del PLANO (fila 0); `dst_row_stride` es el avance de una
/// fila DENTRO del plano. Con planos CONTIGUOS (un plano tras otro) vale
/// `row_bytes`; con planos INTERLEAVED (una fila de cada plano seguida) vale
/// `planes*row_bytes`, porque la fila siguiente del mismo plano está tras todos
/// los planos de la fila. `mask` es un plano 1 bit con stride `mask_row_bytes`.
inline void blit_mask_to_plane(eng::u8* dst, eng::u32 dst_row_stride, const eng::u8* mask,
			eng::u16 mask_row_bytes, eng::u16 wx0, eng::s16 y, eng::u16 words,
			eng::u16 h, bool set) {
	const eng::u8* m = mask + row_offset(y, mask_row_bytes) + (wx0 >> 3);
	// El avance de fila del plano cabe en 16 bits (contiguo = row_bytes; interleaved
	// = planes*row_bytes <= 240 en 6 planos): `row_offset` usa muls.w, no __mulsi3.
	eng::u8* d = dst + row_offset(y, static_cast<eng::u16>(dst_row_stride)) + (wx0 >> 3);
	const eng::u16 amod = static_cast<eng::u16>(mask_row_bytes - words * 2u);
	const eng::u16 dmod = static_cast<eng::u16>(dst_row_stride - words * 2u);
	wait_blitter();
	custom_base[custom_bltcon0_offset] = static_cast<eng::u16>(
		blt_use_a | blt_use_c | blt_use_d | (set ? blt_minterm_a_or_c : blt_minterm_not_a_and_c));
	custom_base[custom_bltcon1_offset] = 0;
	custom_base[custom_bltafwm_offset] = 0xffff;
	custom_base[custom_bltalwm_offset] = 0xffff;
	custom_base[custom_bltamod_offset] = amod;
	custom_base[custom_bltcmod_offset] = dmod;
	custom_base[custom_bltdmod_offset] = dmod;
	write_custom_pointer(custom_bltapt_offset, m);
	write_custom_pointer(custom_bltcpt_offset, d);
	write_custom_pointer(custom_bltdpt_offset, d);
	custom_base[custom_bltsize_offset] = static_cast<eng::u16>((h << 6) | words);
}


} // namespace eng::amiga::detail
