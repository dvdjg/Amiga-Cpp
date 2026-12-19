#pragma once

/// \file tilemap_file.hpp
/// **Tilemap de juego cargado desde fichero** (`eng::TilemapFile`): compone dos
/// `eng::res::FileBuffer` asíncronos (banco de tiles y celdas de mapa) con
/// `playfield::decode_tilemap_view` para que un juego obtenga un `TilemapView`
/// tipado sin gestionar cookies, buffers ni geometría duplicada.
///
/// ```cpp
/// eng::TilemapFile<64u * 1024u, 8u * 1024u> map;
/// map.begin("DH1:levels/cave.bank", "DH1:levels/cave.ids", 48u, 64u, 16u, palette);
/// // por frame: os::file_pump(); while (port.pop(m)) map.on_msg(m);
/// if (map.done()) layer.set_tilemap(map.view());
/// ```
///
/// Es la puerta de nivel A para contenido de tilemap en fichero; el llamador
/// puede bajar a `FileBuffer` + `decode_tilemap_view` si necesita otra política.

#include <eng/core/types/types.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/field/tilemap_view.hpp>
#include <eng/os/message.hpp>
#include <eng/res/file_buffer.hpp>

namespace eng {

/// Carga asíncrona de un tilemap desde dos ficheros (banco + celdas).
/// \tparam BankCapacity bytes máximos del banco de tiles (en BSS, alineado).
/// \tparam CellsCapacity bytes máximos del fichero de celdas del mapa.
template <eng::u32 BankCapacity, eng::u32 CellsCapacity>
class TilemapFile : public eng::util::Noncopyable {
public:
	/// Construye el cargador con ids de E/S propios para lectores concurrentes.
	/// \param bank_stream_id id de E/S del fichero de banco (1..65535).
	/// \param cells_stream_id id de E/S del fichero de celdas (1..65535).
	constexpr explicit TilemapFile(eng::u16 bank_stream_id = 1u,
				       eng::u16 cells_stream_id = 2u) noexcept
		: m_bank(bank_stream_id), m_cells(cells_stream_id) {}

	/// Lanza la lectura asíncrona de banco y celdas y fija la geometría.
	/// \param bank_path ruta del fichero de banco de tiles.
	/// \param cells_path ruta del fichero de celdas (ids u16 por celda).
	/// \param bank_stride_words palabras por tile en el banco (>0).
	/// \param cols columnas del mapa (>0); \param rows filas del mapa (>0).
	/// \param palette paleta opcional asociada al tilemap.
	/// \return `true` si ambas lecturas quedaron pendientes; `false` si la
	///         geometría es inválida o alguna apertura falló.
	[[nodiscard]] bool begin(const char* bank_path, const char* cells_path,
				 eng::u16 bank_stride_words, eng::u16 cols, eng::u16 rows,
				 eng::PaletteWords palette = {}) noexcept {
		reset();
		m_bank_stride_words = bank_stride_words;
		m_cols = cols;
		m_rows = rows;
		m_palette = palette;
		if (bank_stride_words == 0u || cols == 0u || rows == 0u) return false;
		if (!m_bank.begin(bank_path)) return false;
		if (!m_cells.begin(cells_path)) {
			m_bank.reset();
			return false;
		}
		return true;
	}

	/// Entrega un mensaje de E/S a ambos buffers; `true` si alguno lo consumió.
	/// \param m mensaje del puerto (`FileDone`/`FileError` u otro).
	[[nodiscard]] bool on_msg(const eng::os::Msg& m) noexcept {
		const bool bank_hit = m_bank.on_msg(m);
		const bool cells_hit = m_cells.on_msg(m);
		return bank_hit || cells_hit;
	}

	/// Cancela ambas lecturas y olvida geometría/paleta.
	void reset() noexcept {
		m_bank.reset();
		m_cells.reset();
		m_bank_stride_words = 0u;
		m_cols = 0u;
		m_rows = 0u;
		m_palette = {};
	}

	[[nodiscard]] bool pending() const noexcept { return m_bank.pending() || m_cells.pending(); }
	[[nodiscard]] bool done() const noexcept { return m_bank.done() && m_cells.done(); }
	[[nodiscard]] bool failed() const noexcept { return m_bank.failed() || m_cells.failed(); }

	/// Vista de tilemap lista para `TileScroll`/`DpfWorld` cuando `done()`.
	/// \return `TilemapView` válido o vista vacía si faltan datos/geometría.
	[[nodiscard]] playfield::TilemapView view() const noexcept {
		if (!done()) return {};
		return playfield::decode_tilemap_view<eng::TileBankTag, eng::MapCellsTag>(
			m_bank.template view<eng::TileBankTag>(), m_cells.template view<eng::MapCellsTag>(),
			m_bank_stride_words, m_cols, m_rows, m_palette);
	}

private:
	eng::res::FileBuffer<BankCapacity> m_bank {};  ///< banco de tiles asíncrono
	eng::res::FileBuffer<CellsCapacity> m_cells {}; ///< celdas de mapa asíncronas
	eng::u16 m_bank_stride_words = 0u; ///< palabras por tile en el banco
	eng::u16 m_cols = 0u;              ///< columnas del mapa
	eng::u16 m_rows = 0u;              ///< filas del mapa
	eng::PaletteWords m_palette {};    ///< paleta opcional del display
};

} // namespace eng
