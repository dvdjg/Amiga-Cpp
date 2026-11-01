#pragma once

/// \file file_tile_page_source.hpp
/// **Fuente de páginas desde fichero** para `TilePagePrefetcher`. Usa la E/S
/// asíncrona de `eng::os` (`file_read_async` + `file_is_busy`) y un buffer de
/// staging propiedad del llamador; no reserva memoria.
///
/// El bucle debe llamar a `eng::os::file_pump()` como hace el resto del mini-SO.
/// La fuente no hace lecturas por frame: el prefetcher pide una página y la
/// consume cuando el driver la marca lista.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/map/tile_page_prefetcher.hpp>
#include <eng/os/file.hpp>

namespace eng::map {

class FileTilePageSource {
public:
	/// Configura la fuente.
	/// \param path fichero de páginas; debe sobrevivir a la fuente.
	/// \param page_bytes bytes por página.
	/// \param staging buffer de staging; debe tener al menos `page_bytes`.
	/// \param page_base_offset offset del fichero donde empieza la página 0.
	void configure(const char* path, u16 page_bytes, eng::Span<u8> staging,
		       u32 page_base_offset = 0u) noexcept {
		if (m_handle != 0u) eng::os::file_close(m_handle);
		m_path = path;
		m_page_bytes = page_bytes;
		m_staging = staging;
		m_page_base_offset = page_base_offset;
		m_page = 0u;
		m_handle = 0u;
	}

	/// Cierra el fichero si sigue abierto.\n	~FileTilePageSource() {
		if (m_handle != 0u) eng::os::file_close(m_handle);
	}

	/// Devuelve la vista de callbacks que consume el prefetcher.\n	[[nodiscard]] TilePageSource source() noexcept {
		return TilePageSource {this, &begin_callback, &poll_callback};
	}

private:
	/// Callback de arranque de lectura.\n	static bool begin_callback(void* user, u16 page, u32) noexcept {
		return static_cast<FileTilePageSource*>(user)->begin(page);
	}
	/// Callback de sondeo/copia del staging.\n	static u16 poll_callback(void* user, u16 page, eng::Span<u8> destination) noexcept {
		return static_cast<FileTilePageSource*>(user)->poll(page, destination);
	}

	/// Arranca la lectura asíncrona de una página.\n	bool begin(u16 page) noexcept {
		if (m_path == nullptr || m_page_bytes == 0u || m_staging.size() < m_page_bytes) return false;
		if (m_handle == 0u) m_handle = eng::os::file_open(m_path, eng::os::FileMode::Read);
		if (m_handle == 0u) return false;
		const u32 offset = m_page_base_offset + u32(page) * m_page_bytes;
		if (eng::os::file_size(m_handle) < offset + m_page_bytes) return false;
		const eng::os::IoNotify notify {false, eng::os::MsgPrio::Low, 0u};
		if (!eng::os::file_read_async(m_handle, m_staging, offset, notify)) return false;
		m_page = page;
		return true;
	}

	/// Copia la página si el driver ya terminó; 0 = pendiente.\n	u16 poll(u16 page, eng::Span<u8> destination) noexcept {
		if (page != m_page || m_handle == 0u || eng::os::file_is_busy(m_handle)) return 0u;
		if (destination.size() < m_page_bytes) return 0u;
		for (u16 i = 0u; i < m_page_bytes; ++i) destination[i] = m_staging[i];
		return m_page_bytes;
	}

	const char* m_path = nullptr;
	eng::os::FileHandle m_handle = 0u;
	eng::Span<u8> m_staging {};
	u16 m_page_bytes = 0u;
	u16 m_page = 0u;
	u32 m_page_base_offset = 0u;
};

} // namespace eng::map
