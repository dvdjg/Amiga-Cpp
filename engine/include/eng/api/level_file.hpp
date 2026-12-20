#pragma once

/// \file level_file.hpp
/// **MapBundle asíncrono desde fichero**: `eng::LevelFile<Capacity>` compone un
/// `FileBuffer<Capacity>` con `Level::open(bytes, options)`. Al completarse la
/// lectura valida el bundle completo (cabecera, capas, paleta, chunks opcionales)
/// y deja el `Level` listo para consultar capas, colisión, objetos o animaciones.
///
/// ```cpp
/// eng::LevelFile<32u * 1024u> file(1u);
/// file.begin("DH1:levels/cave.bundle", options);
/// // por frame: os::file_pump(); while (port.pop(m)) file.on_msg(m);
/// if (file.done()) { const auto& level = file.level(); ... }
/// ```
///
/// El `Level` referencia los bytes del buffer interno: `level()` solo es válido
/// hasta `reset()` o la destrucción de `LevelFile`. Un bundle inválido deja
/// `failed()` en `true`, `done()` en `false` y `level().error()` con el motivo.

#include <eng/core/types/types.hpp>
#include <eng/level.hpp>
#include <eng/os/message.hpp>
#include <eng/res/file_buffer.hpp>

namespace eng {

/// Carga asíncrona de un `MapBundle` en un buffer fijo y apertura de `Level`.
/// \tparam Capacity capacidad máxima en bytes del bundle (debe ser > 0).
template <eng::u32 Capacity>
class LevelFile {
	static_assert(Capacity > 0u, "LevelFile: Capacity debe ser > 0");

public:
	/// Construye el cargador con un id de E/S propio para lecturas concurrentes.
	/// \param stream_id id de E/S (`1..65535`; distinto del de otros `FileBuffer`).
	constexpr explicit LevelFile(eng::u16 stream_id = 1u) noexcept : m_file(stream_id) {}

	/// Capacidad máxima del bundle en bytes.
	[[nodiscard]] static constexpr eng::u32 capacity() noexcept { return Capacity; }

	/// Abre `path` y lanza la lectura; guarda las opciones para `Level::open` al completar.
	/// \param path ruta del bundle interpretada por el backend (VFS/OS).
	/// \param options geometría de cámara/viewport y arenas de opciones de `Level::open`.
	/// \return `true` si la lectura quedó pendiente; `false` si falló la apertura.
	[[nodiscard]] bool begin(const char* path, LevelOpenOptions options = {}) noexcept {
		reset();
		m_options = options;
		return m_file.begin(path);
	}

	/// Entrega un mensaje al `FileBuffer` interno; al completarse abre y valida el `Level`.
	/// \param m mensaje del mini-OS (`FileDone`/`FileError` u otro).
	/// \return `true` si el mensaje era de esta lectura.
	[[nodiscard]] bool on_msg(const eng::os::Msg& m) noexcept {
		if (!m_file.on_msg(m)) return false;
		if (m_file.done() && !m_bad) {
			if (!m_level.open(m_file.bytes(), m_options)) {
				m_bad = true;
				m_level.close();
			}
		}
		return true;
	}

	/// Cancela la lectura y cierra el nivel; invalida `level()` y `bytes()`.
	void reset() noexcept {
		m_level.close();
		m_file.reset();
		m_bad = false;
		m_options = {};
	}

	[[nodiscard]] bool pending() const noexcept { return m_file.pending(); }
	/// `true` si el fichero se leyó completo y el `MapBundle` abrió un `Level` válido.
	[[nodiscard]] bool done() const noexcept { return m_file.done() && !m_bad && m_level.valid(); }
	/// `true` si falló la lectura, el bundle era inválido o `Level::open` lo rechazó.
	[[nodiscard]] bool failed() const noexcept { return m_bad || m_file.failed(); }
	/// Bytes cargados del bundle; vacío hasta `done()`.
	[[nodiscard]] eng::Span<const eng::u8> bytes() const noexcept {
		if (!done()) return {};
		return m_file.bytes();
	}
	/// Nivel abierto sobre los bytes cargados; vacío hasta `done()` o tras `failed()`/`reset()`.
	[[nodiscard]] Level& level() noexcept { return m_level; }
	[[nodiscard]] const Level& level() const noexcept { return m_level; }

private:
	eng::res::FileBuffer<Capacity> m_file {}; ///< lectura asíncrona del bundle
	Level m_level {};                    ///< nivel abierto sobre `m_file` cuando `done()`
	LevelOpenOptions m_options {};       ///< opciones guardadas para `Level::open`
	bool m_bad = false;                  ///< `Level::open` rechazó el bundle leído
};

} // namespace eng
