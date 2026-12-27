#pragma once

/// \file music_player.hpp
/// Música de tracker: envoltura C++23 del reproductor P61 (Photon/Scoopex),
/// integrado en el engine desde `demoscene-repo-orig/lib/libp61`.
///
/// El reproductor es un único `.asm` (`support/music/p61.asm` + `P6112-Play.i`),
/// ensamblado con VASM a ELF en `build-demo.sh`. Expone la API `P61_Init`,
/// `P61_Music` (por frame), `P61_End`, `P61_SetPosition` y el bloque de control
/// `P61_ControlBlock` (volumen maestro, flag de reproducción, posición).
///
/// Diseño: el programador de juego usa `MusicModule` (vista `Span` a la memoria
/// del módulo) y `P61Player`; los punteros de registro (`A0/A1/A2`) quedan en la
/// capa interna `p61_amiga`. Los reproductores pt/ahx seguirán el mismo patrón.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>

namespace eng::audio {

/// Módulo de música (vista contigua a la memoria del módulo, sin puntero crudo).
struct MusicModule {
	Span<const u8> data {}; // datos del módulo (.p61 / .mod)
};

/// ¿El módulo P61 tiene los samples **empaquetados**? (bit 6 del `byte 3`, tras el signo
/// opcional `P61A`). Si es así, `P61_Init` exige un buffer de descompresión y el tamaño
/// requerido está en el `offset 4` (little-endian) del módulo. Ver `Player61A.guide`.
[[nodiscard]] inline bool p61_needs_sample_buffer(eng::Span<const eng::u8> module) noexcept {
	if (module.size() < 5u) {
		return false;
	}
	// El signo `P61A` es opcional: los datos empiezan en el offset 4 si está.
	const bool has_sign = module[0] == 'P' && module[1] == '6' && module[2] == '1' &&
			      module[3] == 'A';
	const eng::usize base = has_sign ? 4u : 0u;
	if (module.size() <= base + 4u) {
		return false;
	}
	return (module[base + 3u] & 0x40u) != 0u;
}

/// Tamaño del buffer de muestras empaquetadas (little-endian en el offset 4 del módulo), o 0.
[[nodiscard]] inline eng::u32 p61_sample_buffer_size(eng::Span<const eng::u8> module) noexcept {
	if (module.size() < 8u) {
		return 0u;
	}
	const bool has_sign = module[0] == 'P' && module[1] == '6' && module[2] == '1' &&
			      module[3] == 'A';
	const eng::usize base = has_sign ? 4u : 0u;
	if (module.size() <= base + 4u) {
		return 0u;
	}
	return static_cast<eng::u32>(module[base + 4u]) |
	       (static_cast<eng::u32>(module[base + 5u]) << 8u);
}

#if defined(ENG_AMIGA)
namespace p61_amiga {

/// Bloque de control de P61 (espejo de `p61.h`). Vive en el símbolo global
/// `_P61_ControlBlock` exportado por el ASM; aquí se referencia con su nombre
/// exacto (el identificador con guion bajo coincide con el símbolo VASM).
extern "C" struct P61ControlBlock {
	u16 Master;      // volumen maestro (0..64)
	u16 UseTempo;    // ¿usar tempo?
	u16 Play;        // 0 = parado, 1 = reproduciendo
	u16 E8;          // nybble tras comando E8
	const void* VBR; // base de vectores (si execbase no es válida)
	u16 Pos;         // posición actual (solo lectura)
	u16 Pattern;     // patrón actual (solo lectura)
	u16 Row;         // fila actual (solo lectura)
	s32 ChannelOffset[4];
} _P61_ControlBlock;

/// Bits de DMA de audio pendientes (`P61_dma` del playroutine, **incluye `$8200`**). En el
/// playroutine los aplica `P61_dmason` desde la IRQ de CIA-B (nivel 6); `apply_pending_dma` hace lo
/// mismo desde el frame task cuando esa IRQ no está atendida.
extern "C" {
extern u16 _P61_dma;
}

/// Envolturas de bajo nivel (convención de registros Amiga, vía `jsr _P61Xxx`).

inline s32 init(const void* module, const void* samples, const void* buffer) {
	register volatile const void* m __asm("a0") = module;
	register volatile const void* s __asm("a1") = samples;
	register volatile const void* b __asm("a2") = buffer;
	register volatile u32 result __asm("d0");
	__asm__ volatile("jsr _P61_Init" : "=r"(result) : "r"(m), "r"(s), "r"(b) : "d1", "cc", "memory");
	return static_cast<s32>(result);
}

inline void music() {
	__asm__ volatile("jsr _P61_Music" : : : "d0", "d1", "cc", "memory");
}

inline void end() {
	__asm__ volatile("jsr _P61_End" : : : "d0", "d1", "cc", "memory");
}

/// **Re-arma el DMA de audio** como `P61_dmason`: escribe los bits pendientes (`_P61_dma`) en
/// `DMACON`. El P61 en modo VBlank **difiere** el encendido del DMA a la IRQ de CIA-B (nivel 6), que
/// el `App` no atiende; el frame task (dentro de `os::tick`) lo aplica aquí tras `P61_Music`, con el
/// mismo efecto (encender los canales que el playroutine ha marcado). Ver `MUSIC_PLAYER.md`.
#if defined(ENG_AMIGA)
inline void apply_pending_dma() {
	*reinterpret_cast<volatile u16*>(0xdff096u) = _P61_dma;
}
#endif

inline void set_position(u8 position) {
	register volatile u8 p __asm("d0") = position;
	__asm__ volatile("jsr _P61_SetPosition" : : "r"(p) : "d1", "cc", "memory");
}

} // namespace p61_amiga
#else
namespace p61_amiga {

/// Bloque de control de P61 en host: misma forma portable, sin símbolos ASM m68k.
struct P61ControlBlock {
	u16 Master = 0;
	u16 UseTempo = 0;
	u16 Play = 0;
	u16 E8 = 0;
	const void* VBR = nullptr;
	u16 Pos = 0;
	u16 Pattern = 0;
	u16 Row = 0;
	s32 ChannelOffset[4] {};
};
inline P61ControlBlock _P61_ControlBlock {};
inline u16 _P61_dma = 0;

inline s32 init(const void*, const void*, const void*) { return -1; }
inline void music() {}
inline void end() {}
inline void set_position(u8) {}

} // namespace p61_amiga
#endif // ENG_AMIGA

/// Reproductor de música P61 orientado a juego.
///
/// Uso (tras tomar el display y arrancar el SFX mixer si lo hay):
///   P61Player music;
///   music.play(module);        // P61_Init
///   // cada frame, en update():
///   music.update();            // P61_Music
///   music.set_master_volume(48);
class P61Player {
public:
	/// Inicia la reproducción del módulo. Devuelve true si P61_Init tuvo éxito.
	///
	/// Válido para módulos con los samples **internos sin empaquetar** (bit 6 de `byte 3` = 0).
	/// Si el módulo tiene los samples **empaquetados** (bit 6 = 1, típico de P61Con con
	/// `--pack-samples`), `P61_Init` **exige un buffer** del tamaño que indica el `offset 4` del
	/// módulo: usar la sobrecarga `play(module, buffer)`.
	bool play(const MusicModule& module) {
		return play(module, {});
	}

	/// Inicia la reproducción dando un **buffer de descompresión** de muestras empaquetadas
	/// (A2). Necesario si el módulo tiene el bit 6 de `byte 3` a 1; el tamaño requerido está en
	/// el `offset 4` del módulo (ver `Player61A.guide` y `docs/.../MUSIC_PLAYER.md`).
	bool play(const MusicModule& module, eng::Span<eng::u8> buffer) {
		if (module.data.empty()) {
			return false;
		}
#if defined(ENG_AMIGA)
		m_playing = (p61_amiga::init(module.data.data(), nullptr, buffer.data()) == 0);
		return m_playing;
#else
		(void)buffer;
		m_playing = false;
		return false; // reproductor ASM P61: solo Amiga
#endif
	}

	/// Detiene la música.
	void stop() {
		if (m_playing) {
			p61_amiga::end();
			m_playing = false;
		}
	}

	/// Avanza la reproducción (llamar una vez por frame, en update/VBlank).
	void update() {
		if (m_playing) {
			p61_amiga::music();
#if defined(ENG_AMIGA)
			// El P61 difiere el encendido del DMA a la IRQ de CIA-B (nivel 6); la aplicamos aquí.
			p61_amiga::apply_pending_dma();
#endif
		}
	}

	/// ¿El módulo terminó (sin loop)? El player pone el flag `Play` del control block a 0 al
	/// acabar; `stop()` no lo marca (para distinguir fin natural de parada).
	[[nodiscard]] bool ended() const {
		return m_playing && p61_amiga::_P61_ControlBlock.Play == 0u;
	}

	/// Volumen maestro (0..64).
	void set_master_volume(u8 volume) {
		p61_amiga::_P61_ControlBlock.Master = static_cast<u16>(volume & 0x7fu);
	}

	/// Salta a una posición concreta del módulo.
	void set_position(u8 position) {
		if (m_playing) {
			p61_amiga::set_position(position);
		}
	}

	/// ¿Hay música reproduciéndose?
	constexpr bool is_playing() const { return m_playing; }

	/// Posición actual del módulo (0..n).
	u8 position() const {
		return static_cast<u8>(p61_amiga::_P61_ControlBlock.Pos);
	}

private:
	bool m_playing = false;
};

// ---------------------------------------------------------------------------
// PTPlayer (Protracker .mod, Frank Wille) — modo CIA (el reproductor usa la
// interrupción CIA-B Timer-A para el timing; no requiere update por frame).
// ---------------------------------------------------------------------------

#if defined(ENG_AMIGA)
namespace pt_amiga {

// Las `_Pt*` (`support/music/pt.asm`) salvan `d2-d7/a2-a6` -> solo clobberan `d0/d1/a0/a1`. Se
// declaran esos (menos los que el wrapper fija como entrada/salida). Mismo motivo que en
// `sfx_mixer.hpp` (ver `p61-audio-dma.md`). Aqui NO se sobre-declara con los registros que la
// rutina salva: un clobber enorme dispara un ICE de gcc m68k (`print_operand_address`).
#define PT_CB_ALL "d0", "d1", "a0", "a1"
#define PT_CB_NO_D0 "d1", "a0", "a1"
#define PT_CB_NO_D0D1 "a0", "a1"
#define PT_CB_INIT "d1"

/// Flag de reproducción `_mt_Enable` (byte, 0 = pausa, no-0 = reproducir).
extern "C" volatile u8 _mt_Enable;

inline void init(const void* module, const void* samples, u8 pos) {
	register volatile const void* m __asm("a0") = module;
	register volatile const void* s __asm("a1") = samples;
	register volatile u8 p __asm("d0") = pos;
	__asm__ volatile("jsr _PtInit" : : "r"(m), "r"(s), "r"(p) : PT_CB_INIT, "cc", "memory");
}

inline void install_cia() {
	__asm__ volatile("jsr _PtInstallCIA" : : : PT_CB_ALL, "cc", "memory");
}

inline void remove_cia() {
	__asm__ volatile("jsr _PtRemoveCIA" : : : PT_CB_ALL, "cc", "memory");
}

inline void end() {
	__asm__ volatile("jsr _PtEnd" : : : PT_CB_ALL, "cc", "memory");
}

inline void master_volume(u8 volume) {
	register volatile u8 v __asm("d0") = volume;
	__asm__ volatile("jsr _PtMasterVol" : : "r"(v) : PT_CB_NO_D0, "cc", "memory");
}

inline void channel_mask(u8 mask) {
	register volatile u8 m __asm("d0") = mask;
	__asm__ volatile("jsr _PtChannelMask" : : "r"(m) : PT_CB_NO_D0, "cc", "memory");
}

/// Posición actual del reproductor: D0=fila, D1=patrón. Devuelve
/// `(patrón << 16) | fila` para diagnosticar si la música avanza.
inline u32 get_pos() {
	register volatile u32 row __asm("d0");
	register volatile u32 song __asm("d1");
	__asm__ volatile("jsr _PtGetPos" : "=d"(row), "=d"(song) : : PT_CB_NO_D0D1, "cc", "memory");
	return (row & 0xffffu) | ((song & 0xffu) << 16u);
}

/// Período actual del canal 1 (melodía), para diagnosticar si el tono cambia.
inline u16 get_period() {
	register volatile u32 p __asm("d0");
	__asm__ volatile("jsr _PtGetPeriod" : "=d"(p) : : PT_CB_NO_D0, "cc", "memory");
	return static_cast<u16>(p & 0xffffu);
}

/// Período actual del canal `channel` (0 = AUD0 ... 3 = AUD3), para diagnosticar
/// cada voz de una pieza polifónica por separado.
inline u16 get_channel_period(u8 channel) {
	register volatile u32 p __asm("d0") = channel;
	__asm__ volatile("jsr _PtGetPeriodCh" : "+d"(p) : : PT_CB_NO_D0, "cc", "memory");
	return static_cast<u16>(p & 0xffffu);
}

#undef PT_CB_ALL
#undef PT_CB_NO_D0
#undef PT_CB_NO_D0D1
#undef PT_CB_INIT

} // namespace pt_amiga
#else
namespace pt_amiga {

inline u8 _mt_Enable = 0;

inline void init(const void*, const void*, u8) {}
inline void install_cia() {}
inline void remove_cia() {}
inline void end() {}
inline void master_volume(u8) {}
inline void channel_mask(u8) {}
inline u32 get_pos() { return 0u; }
inline u16 get_period() { return 0u; }
inline u16 get_channel_period(u8) { return 0u; }

} // namespace pt_amiga
#endif // ENG_AMIGA

/// Reproductor de música Protracker (`.mod`), orientado a juego.
///
/// Usa el modo CIA (la interrupción CIA-B se encarga del timing), así que no hay
/// `update()` por frame: solo `play`/`stop`/`set_master_volume`. Arranca la música
/// primero y el SFX mixer después (ver MUSIC_PLAYER.md).
class PtPlayer {
public:
	/// Inicia la reproducción del módulo (devuelve true si hay módulo).
	bool play(const MusicModule& module) {
		if (module.data.empty()) {
			return false;
		}
#if defined(ENG_AMIGA)
		pt_amiga::init(module.data.data(), nullptr, 0);
		pt_amiga::install_cia();
		pt_amiga::_mt_Enable = 1;
		m_playing = true;
		return true;
#else
		m_playing = false;
		return false; // reproductor ASM Protracker: solo Amiga
#endif
	}

	/// Detiene la música y desinstala la interrupción.
	void stop() {
		if (m_playing) {
			pt_amiga::_mt_Enable = 0;
			pt_amiga::remove_cia();
			pt_amiga::end();
			m_playing = false;
		}
	}

	/// Volumen maestro (0..64).
	void set_master_volume(u8 volume) {
		if (m_playing) {
			pt_amiga::master_volume(static_cast<u8>(volume & 0x7fu));
		}
	}

	/// Máscara de canales de música: bit a 1 = canal audible, bit a 0 = silenciado
	/// (bit 0 = AUD0 ... bit 3 = AUD3). P. ej. `channel_mask(0x0E)` silencia AUD0
	/// para el SFX mixer y mantiene AUD1..AUD3 sonando.
	void set_channel_mask(u8 mask) {
		if (m_playing) {
			pt_amiga::channel_mask(mask);
		}
	}

	constexpr bool is_playing() const { return m_playing; }

	/// Posición actual (fila | patrón<<16) para diagnosticar si la música avanza.
	u32 position() const {
		return m_playing ? pt_amiga::get_pos() : 0u;
	}

	/// Período actual del canal 1 (melodía) para diagnosticar si el tono cambia.
	u16 period() const {
		return m_playing ? pt_amiga::get_period() : 0u;
	}

	/// Período actual del canal `channel` (0 = AUD0 ... 3 = AUD3) para diagnosticar
	/// cada voz por separado.
	u16 channel_period(u8 channel) const {
		return m_playing ? pt_amiga::get_channel_period(channel) : 0u;
	}

private:
	bool m_playing = false;
};

/// Reproductor de música **OctaMED** (KONEY/OctaMED-R): 8 voces software sobre los 4 canales HW.
///
/// El módulo va **incrustado** en `support/music/med.asm` (sección `ChipData`, símbolo
/// `MED_MODULE`), así que `play()` **ignora** el argumento `MusicModule`: el módulo es fijo por
/// build. Se arranca con `jsr _startmusic` y se para con `jsr _endmusic`. Es **frame-driven**
/// (`update()` por VBlank) y ocupa **toda** Paula: úsalo solo en modo `AudioMode::TitleOctaMED`
/// (ver `audio_mode.hpp`). Ver `docs/engine/architecture/MUSIC_PLAYER.md` (A1).
class OctaMedPlayer {
public:
	/// Arranca el módulo incrustado. `false` si el build no trae playroutine MED. El módulo
	/// concreto se elige en el ASM con `-DMED_MODULE_NUM=<n>` (1..3 de `assets/amiga/audio/`,
	/// 0 = `octamed_test.med`); aquí se exige que el build traiga el define para activar.
	bool play(const MusicModule& module) {
#if !defined(ENG_AMIGA) || !defined(ENG_AUDIO_OCTAMED) || !defined(MED_MODULE_NUM)
		(void)module;
		return false; // build sin playroutine MED (o sin módulo): no hay `_startmusic`
#else
		(void)module; // el módulo va incrustado en el ASM (MED_MODULE)
		__asm__ volatile("jsr _startmusic" : : : "d0", "d1", "a0", "a1", "cc", "memory");
		m_playing = true;
		return true;
#endif
	}

	/// Para el módulo. `_endmusic` (no re-arranca: un segundo `_startmusic` relocalizaría el
	/// módulo y daría Guru).
	void stop() {
#if defined(ENG_AMIGA) && defined(ENG_AUDIO_OCTAMED) && defined(MED_MODULE_NUM)
		if (m_playing) {
			__asm__ volatile("jsr _endmusic" : : : "d0", "d1", "a0", "a1", "cc", "memory");
			m_playing = false;
		}
#endif
	}

	/// Avanza la reproducción (frame-driven). El playroutine se engancha a su propio timing
	/// (VBlank/CIA según `med_feature_control.i`); esta llamada es un punto de enganche.
	void update() {}

	[[nodiscard]] bool playing() const { return m_playing; }

private:
	bool m_playing = false;
};

} // namespace eng::audio
