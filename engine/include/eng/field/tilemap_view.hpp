#pragma once

/// \file tilemap_view.hpp
/// **Vista de un asset de tilemap** (`eng::playfield::TilemapView`): banco de tiles **contiguos**
/// (`[tile][line][plane]`) + mapa de ids + paleta, sin poseer memoria. Es lo que liga un **atlas**
/// generado por el pipeline (tiles + mapa + paleta) a la capa de scroll (`StripScrollLayer`) sin
/// que el juego escriba un adaptador a mano: el contrato que consume el controlador es
/// `tile_at(col, row) -> id de tile del banco`.
///
/// El **banco** ya empaquetado (tiles de `tile_h*tile_w/8*planes` palabras) lo produce el pipeline
/// de tiles (§4 de `ROADMAP_GAME_API`); aquí solo se describe.

#include <eng/core/types/types.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/field/tile_access.hpp>
#include <eng/graphics/palette.hpp>

namespace eng::playfield {

/// Vista no propietaria de un tilemap: banco de tiles + mapa de ids + paleta.
struct TilemapView {
	const eng::u16* bank = nullptr;      ///< tiles contiguos `[tile][line][plane]`
	eng::u16 bank_stride_words = 0u;     ///< palabras por tile en `bank`
	const eng::u16* tiles = nullptr;     ///< ids de tile, `rows*cols` en orden de filas
	eng::u16 cols = 0u;                  ///< columnas del mapa (periodo del anillo si toroidal)
	eng::u16 rows = 0u;                  ///< filas del mapa
	eng::PaletteWords palette {};        ///< paleta del display (palabras Amiga)

	/// `true` si la vista tiene banco, mapa y dimensiones válidas.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return bank != nullptr && tiles != nullptr && cols != 0u && rows != 0u &&
		       bank_stride_words != 0u;
	}

	/// Id del tile del banco en la celda `(col, row)`, con **wrap toroidal**.
	[[nodiscard]] constexpr eng::u16 tile_at(eng::u16 col, eng::u16 row) const noexcept {
		if (cols == 0u || rows == 0u) return 0u;
		eng::s32 x = col;
		eng::s32 y = row;
		if (!resolve_tile_coord(x, y, 0, 0, cols, rows)) return 0u;
		return tiles[y * cols + x];
	}
};

/// Decodifica banco y celdas de un tilemap desde vistas de bytes ya cargadas
/// (p. ej. `AssetRuntime::bytes<TileBankTag>`/`bytes<MapCellsTag>`), validando
/// que ambas sean múltiplo de palabra y que la reserva cubra `bank_stride_words`
/// y `cols*rows`; no copia ni posee memoria.
/// \tparam BankTag dominio del banco de tiles (bytes de palabras u16).
/// \tparam CellTag dominio de las celdas de mapa (bytes de ids u16).
/// \param bank_bytes banco contiguo `[tile][line][plane]` en el endian de la máquina.
/// \param tiles_bytes ids de tile `rows*cols` en orden de filas.
/// \param bank_stride_words palabras por tile en el banco (>0).
/// \param cols columnas del mapa (>0); \param rows filas del mapa (>0).
/// \param palette paleta opcional del display.
/// \return vista de tilemap válida o vista vacía si falta geometría/reserva.
template <class BankTag, class CellTag>
[[nodiscard]] constexpr TilemapView decode_tilemap_view(
	eng::ByteView<BankTag> bank_bytes, eng::ByteView<CellTag> tiles_bytes,
	eng::u16 bank_stride_words, eng::u16 cols, eng::u16 rows,
	eng::PaletteWords palette = {}) noexcept {
	TilemapView out {};
	if (bank_stride_words == 0u || cols == 0u || rows == 0u ||
	    (bank_bytes.size() & 1u) != 0u || (tiles_bytes.size() & 1u) != 0u) {
		return out;
	}
	const auto bank_words = bank_bytes.as_words();
	const auto tile_words = tiles_bytes.as_words();
	const eng::usize cell_count = cols;
	if (bank_words.size() < bank_stride_words || tile_words.size() < cell_count * rows) {
		return out;
	}
	out.bank = bank_words.data();
	out.bank_stride_words = bank_stride_words;
	out.tiles = tile_words.data();
	out.cols = cols;
	out.rows = rows;
	out.palette = palette;
	return out;
}

} // namespace eng::playfield
