#pragma once

/// \file file_buffer.hpp
/// **Buffer de fichero asíncrono** (`eng::res::FileBuffer<Capacity>`): combina
/// `eng::res::AsyncRead` con un almacenamiento fijo en BSS para que un juego
/// cargue un fichero (mapa Tiled cocinado, configuración, lote de datos…) sin
/// gestionar el buffer ni el cookie de E/S en cada consumidor.
///
/// ```cpp
/// eng::res::FileBuffer<64u * 1024u> file;
/// file.begin("DH1:levels/cave.bundle");
/// // por frame: os::file_pump(); while (port.pop(m)) file.on_msg(m);
/// if (file.done()) level.open(file.bytes());
/// ```
///
/// La lectura usa el tag `'L'` de `AsyncRead`; los mensajes ajenos se ignoran.
/// `bytes()`/`view<Tag>()` solo son válidos en estado `done()` y hasta `reset()`.

#include <eng/core/types/span.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/os/message.hpp>
#include <eng/res/async_load.hpp>

namespace eng::res {

/// Buffer propietario de capacidad fija para una lectura asíncrona completa.
/// \tparam Capacity bytes reservados en el objeto (debe ser > 0; p. ej. tamaño
///         máximo del bundle o fichero que el juego acepta cargar).
template <eng::u32 Capacity>
class FileBuffer : public eng::util::Noncopyable {
	static_assert(Capacity > 0u, "FileBuffer: Capacity debe ser > 0");

public:
	constexpr FileBuffer() noexcept = default;
	/// Crea el buffer con un id de E/S propio para lecturas concurrentes.
	constexpr explicit FileBuffer(eng::u16 stream_id) noexcept : m_read(stream_id) {}
	/// Capacidad máxima de lectura en bytes.
	[[nodiscard]] static constexpr eng::u32 capacity() noexcept { return Capacity; }

	/// Abre `path` y lanza la lectura asíncrona en el buffer interno.
	/// \param path ruta de fichero interpretada por el backend (VFS/OS).
	/// \return `true` si la lectura quedó pendiente; `false` si falló el open.
	[[nodiscard]] bool begin(const char* path) noexcept {
		return m_read.begin(path, eng::Span<eng::u8> {m_data, Capacity});
	}

	/// Entrega un mensaje del puerto a la lectura; devuelve `true` si era suyo.
	/// \param m mensaje del mini-OS (`FileDone`/`FileError` u otro).
	[[nodiscard]] bool on_msg(const eng::os::Msg& m) noexcept {
		return m_read.on_done(m);
	}

	/// Cancela la lectura y reinicia el estado; el contenido deja de ser válido.
	void reset() noexcept { m_read.reset(); }

	[[nodiscard]] AsyncReadState state() const noexcept { return m_read.state(); }
	[[nodiscard]] bool pending() const noexcept { return m_read.pending(); }
	[[nodiscard]] bool done() const noexcept { return m_read.done(); }
	[[nodiscard]] bool failed() const noexcept { return m_read.failed(); }
	/// Tamaño declarado del fichero por el sistema de archivos (si se conoce).
	[[nodiscard]] eng::u32 file_bytes() const noexcept { return m_read.file_bytes(); }
	/// Bytes solicitados al iniciar la lectura (min(file_bytes, Capacity)).
	[[nodiscard]] eng::u32 requested() const noexcept { return m_read.requested(); }
	/// Bytes transferidos cuando `done()`.
	[[nodiscard]] eng::u32 received() const noexcept { return m_read.received(); }

	/// Bytes cargados; vacío hasta `done()`. La vista vive hasta `reset()`.
	[[nodiscard]] eng::Span<const eng::u8> bytes() const noexcept {
		if (!m_read.done()) return {};
		return eng::Span<const eng::u8> {m_data, m_read.received()};
	}

	/// Vista tipada de dominio sobre los bytes cargados; vacía hasta `done()`.
	/// \tparam Tag dominio del asset (`MusicTag`, `PlaneTag`, `AudioTag`…).
	template <class Tag>
	[[nodiscard]] eng::ByteView<Tag> view() const noexcept {
		const eng::Span<const eng::u8> b = bytes();
		return eng::ByteView<Tag> {b.data(), b.size()};
	}

private:
	alignas(16) eng::u8 m_data[Capacity] {}; ///< buffer interno alineado para vistas de palabras/DMA
	AsyncRead m_read {};         ///< estado/handle/cookie de la lectura asíncrona
};

} // namespace eng::res
