#pragma once

/// \file sfx_bank.hpp
/// Banco de muestras y política de voces (puro, sin hardware).
///
/// Separa la lógica PORTABLE de la capa de audio de juego del backend Amiga:
/// aquí viven `SfxDef`, `SampleBank`, `VoiceState` y la política `allow_trigger`
/// (cooldown + límite de instancias), que se pueden testear en host. La
/// orquestación con el mixer Amiga (`GameAudio`) está en `game_audio.hpp`.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/direct_map.hpp>
#include <eng/core/util/hash_map.hpp>
#include <eng/core/util/string_view.hpp>

namespace eng::audio {

/// Número máximo de sonidos registrables en un `SampleBank`.
constexpr u8 kMaxSfx = 64;
/// Id inválido (no registrado o banco lleno).
constexpr u8 kSfxInvalid = 0xFFu;

/// Número máximo de voces activas que `GameAudio` sigue a la vez para aplicar
/// la política (límite de instancias, ducking). Debe ser >= al nº de voces del
/// mixer (4 por canal, típicamente 4..8).
constexpr u8 kMaxActiveVoices = 16;

/// Número máximo de grupos de sonido (presupuesto compartido de voces).
constexpr u8 kMaxGroups = 16;

/// Sentinela "nunca disparado" para el cooldown.
constexpr u32 kNever = 0xFFFFFFFFu;

/// Un sonido de juego + su política.
struct SfxDef {
	Span<const u8> data {};   // muestra preprocesada (ver AUDIO_MIXER.md)
	u8  priority = 0;         // mayor gana una voz ocupada
	u8  max_instances = 1;    // instancias simultáneas máximas (0 = sin límite)
	u16 cooldown_frames = 0;  // frames mínimos entre disparos (0 = sin cooldown)
	bool duck_music = false;  // bajar el volumen de la música mientras suena
	u8  group = 0;            // grupo (0 = sin grupo); comparte presupuesto de voces
	bool loop = false;        // reproducir en bucle (Loop) en vez de una vez (Once)
};

/// Catálogo fijo de sonidos (sin heap). Indexa `SfxDef` por `id` (0..kMaxSfx-1) con
/// un `eng::util::DirectMap` de clave densa: array indexado por el propio id + bit de
/// presencia, acceso `O(1)` sin hash ni comparaciones.
class SampleBank {
public:
	constexpr SampleBank() = default;

	/// Registra (o sobrescribe) el sonido `id`. Ignora ids inválidos o vacíos.
	constexpr void add(u8 id, const SfxDef& def) {
		if (def.data.size() != 0u) {
			m_defs.insert_or_assign(id, def);
		}
	}

	/// Registra (o sobrescribe) un sonido por **nombre**. Elige el primer id libre la primera
	/// vez; un registro posterior con el mismo nombre actualiza la misma entrada. El nombre es
	/// una vista no propietaria: debe sobrevivir al banco (literal o tabla estática). `false` si
	/// el nombre está vacío, la muestra también o el banco está lleno.
	[[nodiscard]] constexpr bool add(eng::util::StringView name, const SfxDef& def) {
		if (name.empty() || def.data.size() == 0u) {
			return false;
		}
		if (const eng::u8* existing = m_names.find(name); existing != nullptr) {
			(void)m_defs.insert_or_assign(*existing, def);
			return true;
		}
		u8 id = kSfxInvalid;
		for (u8 candidate = 0u; candidate < kMaxSfx; ++candidate) {
			if (!m_defs.contains(candidate)) {
				id = candidate;
				break;
			}
		}
		if (id == kSfxInvalid || m_names.full() || m_names.insert(name, id) == nullptr) {
			return false;
		}
		(void)m_defs.insert_or_assign(id, def);
		return true;
	}

	/// Devuelve el `SfxDef` de `id`, o `nullptr` si no está registrado.
	constexpr const SfxDef* find(u8 id) const { return m_defs.find(id); }

	/// Devuelve el `SfxDef` registrado con `name`, o `nullptr` si no existe.
	[[nodiscard]] constexpr const SfxDef* find(eng::util::StringView name) const {
		const u8 id = find_id(name);
		return id == kSfxInvalid ? nullptr : m_defs.find(id);
	}

	/// Id asociado a `name` (`kSfxInvalid` si no está). Búsqueda O(1) promedio (`HashMap`).
	[[nodiscard]] constexpr u8 find_id(eng::util::StringView name) const {
		if (name.empty()) {
			return kSfxInvalid;
		}
		const u8* id = m_names.find(name);
		return id == nullptr ? kSfxInvalid : *id;
	}

private:
	eng::util::DirectMap<SfxDef, kMaxSfx> m_defs {};
	/// Nombre → id; vista no propietaria (el nombre debe sobrevivir al banco).
	eng::util::HashMap<eng::util::StringView, u8, kMaxSfx> m_names {};
};

/// Estado de voz por sonido (para la política).
struct VoiceState {
	u32 last_frame = kNever; // último frame en que se disparó
	u8  active = 0;          // instancias activas ahora
};

/// Política pura: ¿se permite disparar `def` en el frame `frame` dado el
/// estado `st`? Aplica cooldown y límite de instancias. Host-testable.
constexpr bool allow_trigger(u32 frame, const SfxDef& def, const VoiceState& st) {
	const bool cooled_down =
		(st.last_frame == kNever) || (frame - st.last_frame >= def.cooldown_frames);
	if (!cooled_down) {
		return false;
	}
	if (def.max_instances != 0u && st.active >= def.max_instances) {
		return false;
	}
	return true;
}

/// Política pura de grupo: ¿el grupo `group` admite una voz más? `group=0` o
/// `group_max=0` significan "sin límite de grupo". Host-testable.
constexpr bool allow_group(u8 group, u8 group_max, u8 group_active) {
	if (group == 0u || group_max == 0u) {
		return true;
	}
	return group_active < group_max;
}

} // namespace eng::audio
