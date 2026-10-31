#pragma once

/// \file palette_cycle.hpp
/// Primer efecto grafico reutilizable del engine: ciclo de paleta.
///
/// En Amiga, cambiar colores suele ser mucho mas barato que redibujar pixels. Un
/// ciclo de paleta permite animar agua, fuego, luces, neones o maquinaria dejando
/// los bitplanes quietos y modificando solo varios registros `COLORxx`.
///
/// La API esta pensada para mantenerse portable:
///
/// - la logica de juego no sabe nada de registros custom;
/// - el efecto trabaja sobre una paleta fisica de 32 colores;
/// - el driver/scheduler decidiran si esos cambios se escriben en Copper, CPU,
///   doble buffer de copperlist o incluso otro backend futuro.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/palette32.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/raster_intent.hpp>

namespace eng::graphics::effects {

/// Capacidad de secuencias independientes por indice de una `PaletteCycleEffect`.
/// Un destino por registro fisico (`COLOR00..COLOR31`); no hay heap.
inline constexpr u8 kPaletteCycleMaxSequences = 32u;

/// Numero maximo de pasos de una secuencia por indice.
inline constexpr u8 kPaletteCycleMaxSteps = 8u;

/// Descriptor de un tramo circular dentro de una paleta EHB.
///
/// `first` y `count` seleccionan colores fisicos `COLOR00..COLOR31`. En EHB, los
/// indices half-brite derivados tambien cambian automaticamente porque dependen de
/// esos mismos registros base. Este modo se usa cuando no hay secuencias por indice.
struct PaletteCycleRange {
	u8 first = 0;        ///< primer registro fisico `COLORxx` (0..31).
	u8 count = 0;        ///< numero de colores del tramo circular (0 se corrige a 1).
	u8 speed_frames = 1; ///< frames por paso; 0 se corrige a 1.
};

/// Efecto de ciclo de paleta sin asignaciones dinamicas.
///
/// Cumple el concepto `eng::graphics::Effect<E, FramePlan>` (ver `raster_intent.hpp`):
/// el juego llama `update(frame)` y `apply_into(plan)`; el efecto aporta al plan un
/// parche base de paleta con el tramo rotado, y el driver decide como materializarlo
/// (parche de copperlist, CPU, doble buffer...). No escribe registros.
///
/// Dos modos mutuamente excluyentes:
///
/// - **Tramo circular** (`configure`): rota un unico rango contiguo.
/// - **Secuencias por indice** (`set_sequence`): cada registro destino elige su
///   propio indice fuente en cada paso y puede tener velocidad y longitud
///   independientes. Es el modo para agua + fuego + flores en una misma paleta.
class PaletteCycleEffect {
public:
	constexpr PaletteCycleEffect() = default;

	/// Configura el tramo que se va a rotar.
	///
	/// Un `speed_frames` de 1 avanza cada frame; valores mayores hacen la animacion
	/// mas lenta. Si `first/count` salen de los 32 registros fisicos, se recortan de
	/// forma segura.
	/// \param range  tramo a rotar (first/count/speed_frames), recortado a 32 registros.
	void configure(PaletteCycleRange range) {
		if (range.first >= 32u) {
			range.first = 31u;
			range.count = 1u;
		}
		if (range.count == 0u) {
			range.count = 1u;
		}
		if (range.first + range.count > 32u) {
			range.count = static_cast<u8>(32u - range.first);
		}
		if (range.speed_frames == 0u) {
			range.speed_frames = 1u;
		}

		m_range = range;
		m_phase = 0;
		clear_sequences();
	}

	/// Añade o sustituye una secuencia independiente para un registro de color.
	///
	/// Cada paso de la secuencia indica qué índice de la paleta fuente ocupa el
	/// registro `destination` en ese frame. La secuencia es circular y puede tener
	/// velocidad y número de pasos propios. Llamar a este método desactiva el modo
	/// de tramo circular; `configure` vuelve a activarlo.
	///
	/// \param destination      registro fisico destino (`0..31`).
	/// \param source_indices   indices fuente por paso (`0..31`), 1..kMaxSteps.
	/// \param speed_frames     frames por paso; 0 se corrige a 1.
	/// \return `false` si el destino, algun indice o el tamano estan fuera de rango,
	///         o si no queda capacidad de secuencias; `true` si se copio.
	bool set_sequence(u8 destination, Span<const u8> source_indices, u8 speed_frames = 1u) {
		if (destination >= 32u || source_indices.empty() ||
		    source_indices.size() > kPaletteCycleMaxSteps) {
			return false;
		}
		for (usize i = 0; i < source_indices.size(); ++i) {
			if (source_indices[i] >= 32u) {
				return false;
			}
		}
		if (speed_frames == 0u) {
			speed_frames = 1u;
		}

		u8 slot = 0u;
		while (slot < m_sequence_count && m_sequences[slot].destination != destination) {
			++slot;
		}
		if (slot == m_sequence_count) {
			if (m_sequence_count >= kPaletteCycleMaxSequences) {
				return false;
			}
			m_sequences[slot].destination = destination;
			++m_sequence_count;
		}
		m_sequences[slot].speed_frames = speed_frames;
		m_sequences[slot].steps = static_cast<u8>(source_indices.size());
		for (u8 i = 0u; i < m_sequences[slot].steps; ++i) {
			m_sequences[slot].source[i] = source_indices[i];
		}
		return true;
	}

	/// Desactiva las secuencias por indice y vuelve al modo de tramo configurado.
	void clear_sequences() { m_sequence_count = 0; }

	/// Numero de secuencias por indice activas (0 = modo de tramo circular).
	constexpr u8 sequence_count() const { return m_sequence_count; }

	/// Avanza el estado temporal del efecto.
	/// \param frame_index  contador de frame global; en modo tramo se divide por
	///                     `speed_frames`; en modo secuencias cada una usa el suyo.
	void update(u16 frame_index) {
		m_frame_index = frame_index;
		m_phase = static_cast<u8>((frame_index / m_range.speed_frames) % m_range.count);
	}

	/// Copia `source` en `destination` aplicando la rotacion configurada.
	///
	/// El efecto no modifica la paleta original. Esto es importante para un motor
	/// retained-mode: los assets cocinados permanecen inmutables y cada frame se
	/// generan vistas/runtime state baratas.
	/// \param source       paleta cocinada (inmutable).
	/// \param destination  paleta destino (se sobreescribe con la rotacion).
	void apply(
		const eng::Palette32& source,
		eng::Palette32& destination
	) const {
		apply_from(source.color, destination.color);
	}

	/// Vincula la paleta fuente cocinada (inmutable) que este efecto rota.
	///
	/// El efecto produce su propia paleta runtime (ver `runtime_palette()`) y, al
	/// llamar a `apply_into`, aporta el parche al plan. Asi la demo no coordina
	/// paletas a mano: solo enlaza el asset una vez y llama `update`+`apply_into`.
	void bind_source(const eng::Palette32& source) {
		m_source = source.color;
		m_runtime = source;
	}

	/// Paleta runtime derivada (la rota respecto a la fuente vinculada).
	constexpr const eng::Palette32& runtime_palette() const { return m_runtime; }

	/// Recalcula `runtime_palette()` desde el estado actual (`bind_source`+`update`)
	/// **sin** tocar un `FramePlan`: para quien parchea la paleta por handles.
	void refresh() { apply_fixed(); }

	/// Aporta este efecto al plan: recalcula la paleta runtime con el modo activo
	/// (tramo o secuencias) y registra un parche base. En modo tramo usa
	/// `first/count`; en modo secuencias cubre el rango mínimo/máximo de destinos.
	/// Es el método del concepto `Effect<PaletteCycleEffect, FramePlan>`.
	void apply_into(FramePlan& plan) {
		if (m_source == nullptr) {
			return;
		}
		apply_fixed();
		if (m_sequence_count != 0u) {
			u8 first = 32u;
			u8 last = 0u;
			for (u8 i = 0u; i < m_sequence_count; ++i) {
				const u8 destination = m_sequences[i].destination;
				if (destination < first) first = destination;
				if (destination > last) last = destination;
			}
			plan.add_base_palette_patch(m_runtime, first,
						    static_cast<u8>(last - first + 1u));
		} else {
			plan.add_base_palette_patch(m_runtime, m_range.first, m_range.count);
		}
	}

	/// Tramo circular configurado. En modo secuencias no describe el parche; usa
	/// `sequence_count()` para saber que modo esta activo.
	constexpr PaletteCycleRange range() const { return m_range; }
	constexpr u8 phase() const { return m_phase; }

private:
	/// Secuencia circular de un registro destino; `source[0..steps-1]` son indices
	/// de la paleta fuente y `speed_frames` el ritmo.
	struct IndexSequence {
		u8 destination = 0;
		u8 speed_frames = 1;
		u8 steps = 0;
		u8 source[kPaletteCycleMaxSteps] {};
	};

	/// Copia la fuente y aplica el modo activo (tramo o secuencias) en `destination`.
	/// \param source      paleta fuente inmutable (32 colores).
	/// \param destination buffer destino de 32 colores; se sobreescribe entero.
	void apply_from(const u16* source, u16* destination) const {
		for (u8 i = 0; i < 32u; ++i) {
			destination[i] = source[i];
		}
		if (m_sequence_count != 0u) {
			for (u8 i = 0u; i < m_sequence_count; ++i) {
				const IndexSequence& sequence = m_sequences[i];
				const u8 step = static_cast<u8>(
					(m_frame_index / sequence.speed_frames) % sequence.steps);
				destination[sequence.destination] = source[sequence.source[step]];
			}
			return;
		}
		for (u8 i = 0; i < m_range.count; ++i) {
			const u8 source_index = static_cast<u8>(
				m_range.first + ((i + m_phase) % m_range.count)
			);
			destination[m_range.first + i] = source[source_index];
		}
	}

	/// Refresca `m_runtime` desde `m_source` con el modo actual.
	void apply_fixed() {
		if (m_source == nullptr) {
			return;
		}
		apply_from(m_source, m_runtime.color);
	}

	PaletteCycleRange m_range { 0, 1, 1 };
	u8 m_phase = 0;
	u8 m_sequence_count = 0;
	u16 m_frame_index = 0;
	const u16* m_source = nullptr;
	IndexSequence m_sequences[kPaletteCycleMaxSequences] {};
	eng::Palette32 m_runtime {};
};

// Evidencia del contrato: el primer efecto reutilizable cumple `Effect<E, FramePlan>`.
static_assert(Effect<PaletteCycleEffect, FramePlan>);

} // namespace eng::graphics::effects
