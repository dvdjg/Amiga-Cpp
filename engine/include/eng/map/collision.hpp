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
	/// \param x celda X.
	/// \param y celda Y.
	/// \return valor 0..255; 0 si no hay máscara o está fuera.
	[[nodiscard]] constexpr eng::u8 value_at(eng::s32 x, eng::s32 y) const noexcept {
		if (!valid()) return 0u;
		if (!eng::playfield::resolve_tile_coord(x, y, m_width, m_height,
							m_wrap_x, m_wrap_y)) {
			return 0u;
		}
		return m_cells[static_cast<eng::u32>(y) * m_width + static_cast<eng::u32>(x)];
	}

	/// Ancho de la máscara en celdas.
	[[nodiscard]] constexpr eng::u16 width() const noexcept { return m_width; }
	/// Alto de la máscara en celdas.
	[[nodiscard]] constexpr eng::u16 height() const noexcept { return m_height; }

private:
	eng::Span<const eng::u8> m_cells {};
	eng::u16 m_width = 0u;
	eng::u16 m_height = 0u;
	eng::u16 m_wrap_x = 0u;
	eng::u16 m_wrap_y = 0u;
};

/// Forma rectangular de colisión en píxeles de mundo (objetos/puertas).
struct CollisionShapeView {
	s16 x = 0;      ///< borde izquierdo en píxeles de mundo.
	s16 y = 0;      ///< borde superior en píxeles de mundo.
	u16 w = 0u;     ///< ancho en píxeles.
	u16 h = 0u;     ///< alto en píxeles.
	u8 material = 1u; ///< material/flags de gameplay (0 = libre).
	u8 reserved = 0u; ///< reservado; debe ser 0 en el formato actual.
};

/// Consulta combinada de celdas + formas rectangulares.
class CollisionView {
public:
	constexpr CollisionView() noexcept = default;
	/// Construye la consulta combinada.
	/// \param tiles máscara por celda.
	/// \param shapes formas no propietarias; deben sobrevivir a la vista.
	constexpr CollisionView(TileCollisionView tiles, eng::Span<const CollisionShapeView> shapes = {}) noexcept
		: m_tiles(tiles), m_shapes(shapes) {}

	/// Reemplaza las vistas de la consulta.
	/// \param tiles máscara por celda.
	/// \param shapes formas no propietarias.
	void bind(TileCollisionView tiles, eng::Span<const CollisionShapeView> shapes = {}) noexcept {
		m_tiles = tiles;
		m_shapes = shapes;
	}
	/// Consulta combinada por celda y por punto de mundo.
	/// \param cell_x celda X (puede ser negativa si el mapa envuelve).
	/// \param cell_y celda Y (puede ser negativa si el mapa envuelve).
	/// \param world_x píxel X de mundo; `-1` desactiva la consulta de shapes.
	/// \param world_y píxel Y de mundo; `-1` desactiva la consulta de shapes.
	/// \return `true` si la celda o una shape con material != 0 contiene el punto.
	[[nodiscard]] constexpr bool solid_at(s32 cell_x, s32 cell_y, s32 world_x = -1, s32 world_y = -1) const noexcept {
		if (m_tiles.solid_at(cell_x, cell_y)) return true;
		if (world_x >= 0 && world_y >= 0) {
			for (const CollisionShapeView& shape : m_shapes) {
				if (shape.material == 0u) continue;
				if (world_x >= shape.x && world_x < static_cast<s32>(shape.x) + shape.w &&
				    world_y >= shape.y && world_y < static_cast<s32>(shape.y) + shape.h) return true;
			}
		}
		return false;
	}
	/// Máscara de celdas subyacente.
	[[nodiscard]] constexpr const TileCollisionView& tiles() const noexcept { return m_tiles; }
	/// Formas rectangulares activas.
	[[nodiscard]] constexpr eng::Span<const CollisionShapeView> shapes() const noexcept { return m_shapes; }
	[[nodiscard]] constexpr u16 width() const noexcept { return m_tiles.width(); }
	[[nodiscard]] constexpr u16 height() const noexcept { return m_tiles.height(); }

private:
	TileCollisionView m_tiles {};
	eng::Span<const CollisionShapeView> m_shapes {};
};

} // namespace eng::map
