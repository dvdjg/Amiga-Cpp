#pragma once

/// \file collision.hpp
/// **Consulta de colisión de celdas** de un mapa cocinado: una máscara de
/// solidez por celda, separada del tile visual. Es el primer contrato de
/// gameplay del pipeline Tiled; las shapes/materiales finos se añadirán sin
/// cambiar esta consulta O(1).
///
/// El buffer no se posee: el cooker lo emite junto al mapa (p. ej. Un binario
/// `collision.bin`) y el juego lo mantiene vivo. `wrap_x/y == 0` significa borde
/// acotado; los mapas toroidales envuelven en el eje declarado.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/tile_access.hpp>

namespace eng::map {

/// Vista no propietaria de una máscara de solidez por celda.
///
/// `cells` contiene un valor por celda en orden row-major; `1` (o distinto de 0)
/// es sólido. El tamaño debe ser `width*height`; una vista inválida devuelve
/// `false` en todas las consultas.
class TileCollisionView {
public:
	constexpr TileCollisionView() noexcept = default;

	/// Liga la máscara y sus dimensiones. No copia ni reserva.
	/// \param cells   valores por celda; debe sobrevivir a la vista.
	/// \param width   ancho en celdas.
	/// \param height  alto en celdas.
	/// \param wrap_x  periodo de envoltura en celdas; 0 = eje acotado.
	/// \param wrap_y  periodo de envoltura en celdas; 0 = eje acotado.
	constexpr void bind(eng::Span<const eng::u8> cells, eng::u16 width,
			    eng::u16 height, eng::u16 wrap_x = 0u,
			    eng::u16 wrap_y = 0u) noexcept {
		m_cells = cells;
		m_width = width;
		m_height = height;
		m_wrap_x = wrap_x;
		m_wrap_y = wrap_y;
	}

	/// `true` si la máscara cubre al menos una celda y las dimensiones cuadran.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return !m_cells.empty() && m_width != 0u && m_height != 0u &&
		       m_cells.size() >= static_cast<eng::usize>(m_width) * m_height;
	}

	/// `true` si la celda es sólida. Fuera de un eje acotado devuelve `false`.
	[[nodiscard]] constexpr bool solid_at(eng::s32 x, eng::s32 y) const noexcept {
		if (!valid()) return false;
		if (!eng::playfield::resolve_tile_coord(x, y, m_width, m_height,
							m_wrap_x, m_wrap_y)) {
			return false;
		}
		return m_cells[static_cast<eng::u32>(y) * m_width + static_cast<eng::u32>(x)] != 0u;
	}

	/// Valor de la celda (material/flag) o 0 fuera de rango.
	[[nodiscard]] constexpr eng::u8 value_at(eng::s32 x, eng::s32 y) const noexcept {
		if (!valid()) return 0u;
		if (!eng::playfield::resolve_tile_coord(x, y, m_width, m_height,
							m_wrap_x, m_wrap_y)) {
			return 0u;
		}
		return m_cells[static_cast<eng::u32>(y) * m_width + static_cast<eng::u32>(x)];
	}

	[[nodiscard]] constexpr eng::u16 width() const noexcept { return m_width; }
	[[nodiscard]] constexpr eng::u16 height() const noexcept { return m_height; }

private:
	eng::Span<const eng::u8> m_cells {};
	eng::u16 m_width = 0u;
	eng::u16 m_height = 0u;
	eng::u16 m_wrap_x = 0u;
	eng::u16 m_wrap_y = 0u;
};

} // namespace eng::map
