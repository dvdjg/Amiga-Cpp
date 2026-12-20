#pragma once

/// \file palette_file.hpp
/// **Paleta asíncrona desde fichero** (`eng::res::PaletteFile<MaxColors>`): compone un
/// `FileBuffer` de `MaxColors * 2` bytes con la decodificación big-endian a palabras
/// Amiga `0x0RGB` y expone una vista `PaletteWords` lista para `TilemapView`,
/// `ScrollPlan` o `emit_palette`.
///
/// ```cpp
/// eng::res::PaletteFile<32u> pal(3u); // stream_id distinto de otros FileBuffer
/// pal.begin("DH1:terrain.palette");
/// // por frame: os::file_pump(); while (port.pop(m)) pal.on_msg(m);
/// if (pal.done()) view.palette = pal.words();
/// ```
///
/// El fichero debe contener un número par de bytes `2 * n` con `1 <= n <= MaxColors`,
/// sin truncado por capacidad; un tamaño impar, vacío o mayor que la capacidad deja
/// `failed()` en `true` y `done()` en `false`. `words()` solo es válida hasta `reset()`.

#include <eng/core/data/byte_order.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/types.hpp>
#include <eng/os/message.hpp>
#include <eng/res/file_buffer.hpp>

namespace eng::res {

/// Carga asíncrona de una paleta big-endian en palabras Amiga.
/// \tparam MaxColors número máximo de colores aceptados (debe ser > 0; la
///         capacidad del buffer interno es `MaxColors * 2` bytes).
template <eng::u16 MaxColors = 32u>
class PaletteFile {
	static_assert(MaxColors > 0u, "PaletteFile: MaxColors debe ser > 0");

public:
	/// Construye la paleta con un id de E/S propio para lecturas concurrentes.
	/// \param stream_id id de E/S (`1..65535`; distinto del de otros `FileBuffer`).
	constexpr explicit PaletteFile(eng::u16 stream_id = 1u) noexcept : m_file(stream_id) {}

	/// Capacidad máxima en colores.
	[[nodiscard]] static constexpr eng::u16 capacity() noexcept { return MaxColors; }

	/// Abre `path` y lanza la lectura asíncrona del fichero de paleta.
	/// \param path ruta interpretada por el backend (VFS/OS).
	/// \return `true` si la lectura quedó pendiente; `false` si falló la apertura.
	[[nodiscard]] bool begin(const char* path) noexcept {
		reset();
		return m_file.begin(path);
	}

	/// Entrega un mensaje del puerto al `FileBuffer` interno y decodifica al completarse.
	/// \param m mensaje del mini-OS (`FileDone`/`FileError` u otro).
	/// \return `true` si el mensaje era de esta lectura.
	[[nodiscard]] bool on_msg(const eng::os::Msg& m) noexcept {
		if (!m_file.on_msg(m)) return false;
		if (m_file.done() && !m_bad) decode();
		return true;
	}

	/// Cancela la lectura y olvida los colores decodificados; `words()` deja de ser válida.
	void reset() noexcept {
		m_file.reset();
		m_count = 0u;
		m_bad = false;
	}

	[[nodiscard]] bool pending() const noexcept { return m_file.pending(); }
	[[nodiscard]] bool failed() const noexcept { return m_bad || m_file.failed(); }
	/// `true` si el fichero se leyó completo, sin truncado y con un número de colores válido.
	[[nodiscard]] bool done() const noexcept { return m_file.done() && !m_bad && m_count != 0u; }
	/// Número de colores decodificados (0 hasta `done()` o tras `failed()`/`reset()`).
	[[nodiscard]] eng::u16 count() const noexcept { return m_count; }
	/// Tamaño declarado del fichero por el sistema de archivos (si se conoce).
	[[nodiscard]] eng::u32 file_bytes() const noexcept { return m_file.file_bytes(); }
	/// Bytes solicitados al iniciar la lectura (`min(file_bytes, MaxColors * 2)`).
	[[nodiscard]] eng::u32 requested() const noexcept { return m_file.requested(); }
	/// Bytes transferidos cuando `done()`.
	[[nodiscard]] eng::u32 received() const noexcept { return m_file.received(); }

	/// Vista de dominio sobre los colores decodificados; vacía si no está `done()`.
	[[nodiscard]] eng::PaletteWords words() const noexcept {
		if (!done()) return {};
		return eng::PaletteWords {m_words, m_count};
	}

private:
	/// Decodifica big-endian los bytes leídos a `m_words`; marca `m_bad` si el tamaño es par
	/// pero inválido (vacío, truncado o mayor que `MaxColors`).
	void decode() noexcept {
		const eng::Span<const eng::u8> bytes = m_file.bytes();
		if (bytes.size() < 2u || (bytes.size() & 1u) != 0u ||
		    m_file.file_bytes() != m_file.requested() || m_file.received() != m_file.requested()) {
			m_bad = true;
			return;
		}
		eng::u16 colors = 0u;
		for (eng::u32 offset = 0u; offset < bytes.size(); offset += 2u) {
			if (colors >= MaxColors) {
				m_bad = true;
				return;
			}
			m_words[colors++] = eng::read_be16(bytes.data() + offset);
		}
		m_count = colors;
	}

	FileBuffer<MaxColors * 2u> m_file {};
	eng::u16 m_words[MaxColors] {}; ///< colores decodificados (big-endian -> huesped/m68k)
	eng::u16 m_count = 0u;          ///< colores válidos en `m_words`
	bool m_bad = false;              ///< tamaño impar, vacío, truncado o > MaxColors
};

} // namespace eng::res
