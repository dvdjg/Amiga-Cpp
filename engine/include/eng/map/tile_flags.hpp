#pragma once

/// \file tile_flags.hpp
/// Flags semanticos por celda para gameplay (`eng::map::TileFlagView`): solido, plataforma
/// de un solo sentido, escalera y peligro. El engine no interpreta el movimiento: el juego
/// consulta `has(tx, ty, TileFlag::...)` y decide su politica (subir escalera, dano,
/// atravesar one-way, etc.). Una vista invalida o fuera de rango devuelve `false`.
///
/// `Solid` es el bit que usan los adaptadores de colision; `OneWay`, `Ladder` y `Hazard`
/// son consultas de gameplay separadas para no mezclar solidos con reglas de genero.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>

namespace eng::map {

enum class TileFlag : eng::u8 {
	Solid = 1u << 0u,
	OneWay = 1u << 1u,
	Ladder = 1u << 2u,
	Hazard = 1u << 3u,
	Breakable = 1u << 4u,
};

class TileFlagView {
public:
	constexpr TileFlagView() noexcept = default;

	/// Enlaza la vista a la matriz de flags del juego (no propietaria): `cells` en orden
	/// `[y*width + x]`, un byte de bits `TileFlag` por celda.
	/// \param cells   bytes de flags (debe cubrir `width*height`).
	/// \param width   ancho lógico en celdas.
	/// \param height  alto lógico en celdas.
	constexpr void bind(eng::Span<const eng::u8> cells, eng::u16 width, eng::u16 height) noexcept {
		m_cells = cells;
		m_width = width;
		m_height = height;
	}

	/// ¿La vista es utilizable? Matriz no vacía, dimensiones > 0 y `cells` cubre `width*height`.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return !m_cells.empty() && m_width != 0u && m_height != 0u &&
		       m_cells.size() / m_width >= m_height;
	}

	/// Byte de flags de la celda `(x, y)`; `0` si la vista es inválida o la celda cae fuera.
	[[nodiscard]] constexpr eng::u8 flags_at(eng::s32 x, eng::s32 y) const noexcept {
		if (!valid() || x < 0 || y < 0 || x >= static_cast<eng::s32>(m_width) ||
		    y >= static_cast<eng::s32>(m_height)) {
			return 0u;
		}
		return m_cells[static_cast<eng::u32>(y) * m_width + static_cast<eng::u32>(x)];
	}

	/// ¿La celda `(x, y)` tiene el flag `flag` activo? `false` fuera de rango o vista inválida.
	[[nodiscard]] constexpr bool has(eng::s32 x, eng::s32 y, TileFlag flag) const noexcept {
		return (flags_at(x, y) & static_cast<eng::u8>(flag)) != 0u;
	}

	[[nodiscard]] constexpr eng::u16 width() const noexcept { return m_width; }
	[[nodiscard]] constexpr eng::u16 height() const noexcept { return m_height; }

private:
	eng::Span<const eng::u8> m_cells {};
	eng::u16 m_width = 0u;
	eng::u16 m_height = 0u;
};

} // namespace eng::map
