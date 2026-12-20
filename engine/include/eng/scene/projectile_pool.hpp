#pragma once

/// \file projectile_pool.hpp
/// **Pool fijo de proyectiles y patrones de emisión** (`eng::scene::ProjectilePool`)
/// reutilizable por shooters, jefes, torretas y cualquier entidad que dispare.
/// Sin heap, sin excepciones y genérico sobre el escalar de posición/velocidad.
///
/// ```cpp
/// eng::scene::ProjectilePool<eng::s16, 32u> shots;
/// shots.spawn(160, 200, 0, -6, 60, 0u, 1u);
/// shots.emit_spread(160, 200, 0, -6, 3u, 0.35f? ...); // usar ángulos por tabla
/// shots.step();
/// ```
///
/// La vida se mide en ticks (`life`); el pool no conoce sprites, HUD ni entrada.

#include <eng/core/types/types.hpp>

namespace eng::scene {

/// Proyectil activo del pool.
/// \tparam S escalar de coordenadas/velocidades (p. ej. `s16`, `s32`, `float`).
template <class S>
struct Projectile {
	S x = S {};      ///< posición X en unidades de mundo
	S y = S {};      ///< posición Y en unidades de mundo
	S vx = S {};     ///< velocidad X por tick
	S vy = S {};     ///< velocidad Y por tick
	eng::u16 life = 0u; ///< ticks restantes; 0 = inactivo
	eng::u8 owner = 0u; ///< bando/duelo lógico del emisor
	eng::u8 kind = 0u;  ///< índice de arte/perfil de daño del juego
};

/// Pool de capacidad fija con reciclaje por vida y patrones de disparo.
/// \tparam S escalar de posición/velocidad; \tparam Capacity número máximo de proyectiles (> 0).
template <class S, eng::u16 Capacity>
class ProjectilePool {
	static_assert(Capacity > 0u, "ProjectilePool: Capacity debe ser > 0");

public:
	static constexpr eng::u16 kNoSlot = 0xffffu;

	constexpr ProjectilePool() noexcept = default;

	/// Vacía el pool (todos los slots quedan libres).
	constexpr void clear() noexcept {
		m_active = 0u;
		m_cursor = 0u;
		for (eng::u16 i = 0u; i < Capacity; ++i) m_items[i] = Projectile<S> {};
	}

	/// Reserva un slot libre y dispara un proyectil.
	/// \param x,y posición inicial; \param vx,vy velocidad por tick.
	/// \param life ticks de vida (>0); \param owner bando; \param kind perfil de arte/daño.
	/// \return índice del slot o `kNoSlot` si el pool está lleno.
	[[nodiscard]] eng::u16 spawn(S x, S y, S vx, S vy, eng::u16 life,
				     eng::u8 owner = 0u, eng::u8 kind = 0u) noexcept {
		if (life == 0u || m_active >= Capacity) return kNoSlot;
		eng::u16 slot = kNoSlot;
		for (eng::u16 n = 0u; n < Capacity; ++n) {
			const eng::u16 i = (m_cursor + n) % Capacity;
			if (m_items[i].life == 0u) {
				slot = i;
				m_cursor = (i + 1u) % Capacity;
				break;
			}
		}
		if (slot == kNoSlot) return kNoSlot;
		m_items[slot] = Projectile<S> {x, y, vx, vy, life, owner, kind};
		++m_active;
		return slot;
	}

	/// Avanza un tick: mueve los proyectiles activos y descuenta vida.
	/// \return número de proyectiles que expiraron en este tick.
	eng::u16 step() noexcept {
		eng::u16 expired = 0u;
		for (eng::u16 i = 0u; i < Capacity; ++i) {
			Projectile<S>& p = m_items[i];
			if (p.life == 0u) continue;
			p.x = p.x + p.vx;
			p.y = p.y + p.vy;
			--p.life;
			if (p.life == 0u) {
				--m_active;
				++expired;
			}
		}
		return expired;
	}

	/// Retira un proyectil por índice (impacto o colisión).
	/// \return `true` si estaba activo y se liberó.
	bool release(eng::u16 slot) noexcept {
		if (slot >= Capacity || m_items[slot].life == 0u) return false;
		m_items[slot] = Projectile<S> {};
		--m_active;
		return true;
	}

	[[nodiscard]] constexpr eng::u16 active_count() const noexcept { return m_active; }
	[[nodiscard]] static constexpr eng::u16 capacity() noexcept { return Capacity; }
	/// Proyectil almacenado en un slot (aunque esté inactivo).
	/// \param slot índice `0..Capacity-1`; fuera de rango devuelve el slot 0.
	/// \return referencia al proyectil del slot.
	[[nodiscard]] constexpr const Projectile<S>& at(eng::u16 slot) const noexcept {
		return m_items[slot < Capacity ? slot : 0u];
	}
	[[nodiscard]] constexpr bool active(eng::u16 slot) const noexcept {
		return slot < Capacity && m_items[slot].life != 0u;
	}

	/// Emite un abanico simétrico de `count` proyectiles alrededor de `(base_dx, base_dy)`
	/// usando una tabla de direcciones normalizadas por el llamador. `directions` contiene
	/// `count` pares `(dx, dy)` ya escalados a la velocidad deseada; los slots que no quepan
	/// se ignoran y se devuelve cuántos se crearon.
	/// \param x,y origen; \param directions pares consecutivos dx,dy; \param count nº de pares.
	/// \param life ticks; \param owner bando; \param kind perfil.
	/// \return proyectiles creados (`0..count`).
	eng::u16 emit_directions(S x, S y, const S* directions, eng::u16 count, eng::u16 life,
				 eng::u8 owner = 0u, eng::u8 kind = 0u) noexcept {
		if (directions == nullptr) return 0u;
		eng::u16 created = 0u;
		for (eng::u16 n = 0u; n < count; n += 2u) {
			if (n + 1u >= count) break;
			if (spawn(x, y, directions[n], directions[n + 1u], life, owner, kind) == kNoSlot) break;
			++created;
		}
		return created;
	}

private:
	Projectile<S> m_items[Capacity] {}; ///< slots del pool
	eng::u16 m_active = 0u;              ///< proyectiles con vida > 0
	eng::u16 m_cursor = 0u;              ///< siguiente slot de búsqueda (round-robin)
};

/// Disparo en abanico con velocidades ya calculadas en una tabla de 2*N entradas.
/// Es un alias de `emit_directions` para el vocabulario de shooters; el llamador
/// decide la tabla (single, spread, ring) y no se impone trigonometría en runtime.
/// \tparam S escalar de posición/velocidad; \tparam Capacity capacidad del pool.
/// \param pool destino; \param x,y origen; \param directions pares dx,dy; \param count nº de pares;
/// \param life ticks; \param owner bando; \param kind perfil. \return proyectiles creados.
template <class S, eng::u16 Capacity>
eng::u16 emit_fan(ProjectilePool<S, Capacity>& pool, S x, S y, const S* directions,
		  eng::u16 count, eng::u16 life, eng::u8 owner = 0u, eng::u8 kind = 0u) noexcept {
	return pool.emit_directions(x, y, directions, count, life, owner, kind);
}

} // namespace eng::scene
