#pragma once

/// \file save.hpp
/// **Guardado por slots del contrato D** (eng::SaveStore): estado, resultado y adaptador
/// sobre un backend que exponga save_read/save_write/save_erase. El juego usa
/// pp.save() sin conocer DOS, ficheros ni bancos; la persistencia la decide el backend.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/string_view.hpp>

namespace eng {

/// **Estado de una operación de guardado** (`eng::SaveStore`).
enum class SaveStatus : u8 {
	Ok = 0u,        ///< Lectura/escritura completada.
	Missing = 1u,   ///< El slot no existe.
	IoError = 2u,   ///< Fallo de E/S o backend sin almacenamiento.
	Corrupt = 3u,   ///< Cabecera/versión/CRC inválidos (contenido dañado o formato ajeno).
	TooLarge = 4u,  ///< El payload no cabe en `kMaxBytes` o en el buffer de lectura.
	Invalid = 5u,   ///< Nombre o argumentos inválidos.
};

/// Resultado de `SaveStore::read/write`: estado y bytes de payload (sin cabecera).
struct SaveResult {
	SaveStatus status = SaveStatus::IoError; ///< Estado de la operación.
	u32 bytes = 0u;                          ///< Bytes de payload leídos/escritos (0 si no Ok).
	/// `true` si la operación terminó correctamente.
	[[nodiscard]] constexpr bool ok() const noexcept { return status == SaveStatus::Ok; }
};

/// **Almacén de guardado del juego** (`app.save()`): slots pequeños con nombre lógico para
/// récords, ajustes y progreso. El juego no nombra ficheros, DOS ni bancos: escribe/lee un
/// payload de hasta `kMaxBytes` y el backend decide dónde persiste (host: memoria simulada;
/// Amiga: fichero `dh1:save_<nombre>.sav` diferido al fin de la sesión para no llamar a
/// AmigaDOS con el sistema tomado). Cada slot se guarda con cabecera `ESV1` + longitud +
/// checksum; una lectura con cabecera o checksum incorrectos devuelve `SaveStatus::Corrupt`
/// sin entregar datos y un `write` sustituye el slot completo (nunca deja medio slot nuevo).
/// El nombre admite `[A-Za-z0-9_-]`, 1..`kMaxName` caracteres.
class SaveStore {
public:
	static constexpr usize kMaxName = 20u; ///< Longitud máxima del nombre lógico del slot.
	static constexpr u32 kMaxBytes = 512u; ///< Payload máximo por slot (bytes).
	static constexpr u32 kHeaderBytes = 10u; ///< Cabecera `ESV1` + longitud u16 + CRC32 u32.

	/// Almacén vacío (sin backend): todas las operaciones devuelven `IoError`.
	SaveStore() = default;

	/// `true` si el backend expone almacenamiento de guardado.
	[[nodiscard]] bool valid() const noexcept { return fn_read != nullptr && fn_write != nullptr; }

	/// Lee el slot `name` en `dst`. Si el payload no cabe en `dst`, devuelve `TooLarge` sin
	/// copiar. Si la cabecera o el checksum no cuadran, `Corrupt`. No modifica `dst` en error.
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	/// \param dst buffer de destino (debe tener al menos el tamaño del payload).
	/// \return estado + bytes de payload.
	[[nodiscard]] SaveResult read(util::StringView name, Span<u8> dst) const noexcept {
		if (!valid()) return {SaveStatus::IoError, 0u};
		if (!valid_name(name)) return {SaveStatus::Invalid, 0u};
		const s32 got = fn_read(ctx, name, Span<u8> {m_frame, sizeof(m_frame)});
		if (got < 0) return {map_error(got), 0u};
		const u32 n = static_cast<u32>(got);
		if (n < kHeaderBytes) return {SaveStatus::Corrupt, 0u};
		if (m_frame[0] != 'E' || m_frame[1] != 'S' || m_frame[2] != 'V' || m_frame[3] != '1') {
			return {SaveStatus::Corrupt, 0u};
		}
		const u32 len = static_cast<u32>(m_frame[4]) | (static_cast<u32>(m_frame[5]) << 8u);
		if (len > kMaxBytes || kHeaderBytes + len != n) return {SaveStatus::Corrupt, 0u};
		const u32 crc = static_cast<u32>(m_frame[6]) | (static_cast<u32>(m_frame[7]) << 8u) |
				(static_cast<u32>(m_frame[8]) << 16u) | (static_cast<u32>(m_frame[9]) << 24u);
		u32 actual = 2166136261u;
		for (u32 i = 0u; i < len; ++i) {
			actual = (actual ^ m_frame[kHeaderBytes + i]) * 16777619u;
		}
		if (actual != crc) return {SaveStatus::Corrupt, 0u};
		if (len > dst.size()) return {SaveStatus::TooLarge, 0u};
		for (u32 i = 0u; i < len; ++i) dst[i] = m_frame[kHeaderBytes + i];
		return {SaveStatus::Ok, len};
	}

	/// Escribe `src` en el slot `name` con cabecera y checksum. El payload máximo es
	/// `kMaxBytes`. El backend debe sustituir el slot completo (en Amiga se difiere al cierre
	/// de sesión: escribe un temporal completo y luego sustituye el original por rename).
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	/// \param src payload a persistir.
	/// \return estado + bytes de payload escritos.
	SaveResult write(util::StringView name, Span<const u8> src) noexcept {
		if (!valid()) return {SaveStatus::IoError, 0u};
		if (!valid_name(name)) return {SaveStatus::Invalid, 0u};
		if (src.size() > kMaxBytes) return {SaveStatus::TooLarge, 0u};
		const u32 len = static_cast<u32>(src.size());
		m_frame[0] = 'E'; m_frame[1] = 'S'; m_frame[2] = 'V'; m_frame[3] = '1';
		m_frame[4] = static_cast<u8>(len & 0xffu);
		m_frame[5] = static_cast<u8>((len >> 8u) & 0xffu);
		u32 crc = 2166136261u;
		for (u32 i = 0u; i < len; ++i) {
			m_frame[kHeaderBytes + i] = src[i];
			crc = (crc ^ src[i]) * 16777619u;
		}
		m_frame[6] = static_cast<u8>(crc & 0xffu);
		m_frame[7] = static_cast<u8>((crc >> 8u) & 0xffu);
		m_frame[8] = static_cast<u8>((crc >> 16u) & 0xffu);
		m_frame[9] = static_cast<u8>((crc >> 24u) & 0xffu);
		const s32 put = fn_write(ctx, name, Span<const u8> {m_frame, kHeaderBytes + len});
		if (put < 0) return {map_error(put), 0u};
		return {SaveStatus::Ok, len};
	}

	/// Borra el slot `name`. Devuelve `true` si el backend aceptó el borrado (un slot ya
	/// inexistente puede devolver `true` o `false` según backend; en host es idempotente).
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	bool erase(util::StringView name) noexcept {
		if (!valid() || fn_erase == nullptr || !valid_name(name)) return false;
		return fn_erase(ctx, name);
	}

private:
	/// Un nombre de slot es no vacío, <= kMaxName y solo `[A-Za-z0-9_-]`.
	[[nodiscard]] static constexpr bool valid_name(util::StringView name) noexcept {
		if (name.empty() || name.size() > kMaxName) return false;
		for (usize i = 0u; i < name.size(); ++i) {
			const char c = name[i];
			const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
					(c >= '0' && c <= '9') || c == '_' || c == '-';
			if (!ok) return false;
		}
		return true;
	}
	[[nodiscard]] static constexpr SaveStatus map_error(s32 code) noexcept {
		if (code == -1) return SaveStatus::Missing;
		if (code == -3) return SaveStatus::TooLarge;
		return SaveStatus::IoError;
	}

	/// Constructor amigo que enlaza el almacén con un backend concreto.
	/// \tparam Backend tipo del backend que expone `save_read`/`save_write`.
	template <class Backend>
	friend SaveStore make_save_store(Backend& backend) noexcept;

	void* ctx = nullptr; ///< backend no propietario (contexto opaco).
	s32 (*fn_read)(void*, util::StringView, Span<u8>) = nullptr; ///< lectura cruda de slot.
	s32 (*fn_write)(void*, util::StringView, Span<const u8>) = nullptr; ///< escritura cruda.
	bool (*fn_erase)(void*, util::StringView) = nullptr; ///< borrado crudo (opcional).
	mutable u8 m_frame[kHeaderBytes + kMaxBytes] {}; ///< marco de trabajo (cabecera + payload).
};

/// Construye el adaptador `SaveStore` del contrato D sobre un backend que exponga
/// `save_read`/`save_write` (y opcionalmente `save_erase`). Si no los expone, el almacén
/// devuelve `IoError` sin fallar. Lo usa `App::save()`.
/// \tparam Backend tipo del backend del `App`.
/// \param backend backend del `App` (debe sobrevivir al adaptador; el `App` lo posee).
/// \return almacén de guardado ligado al backend.
template <class Backend>
[[nodiscard]] inline SaveStore make_save_store(Backend& backend) noexcept {
	SaveStore out {};
	out.ctx = static_cast<void*>(&backend);
	if constexpr (requires(Backend& b, util::StringView n, Span<u8> d) { b.save_read(n, d); }) {
		out.fn_read = [](void* c, util::StringView n, Span<u8> d) -> s32 {
			return static_cast<Backend*>(c)->save_read(n, d);
		};
	}
	if constexpr (requires(Backend& b, util::StringView n, Span<const u8> s) { b.save_write(n, s); }) {
		out.fn_write = [](void* c, util::StringView n, Span<const u8> s) -> s32 {
			return static_cast<Backend*>(c)->save_write(n, s);
		};
	}
	if constexpr (requires(Backend& b, util::StringView n) { b.save_erase(n); }) {
		out.fn_erase = [](void* c, util::StringView n) -> bool {
			return static_cast<Backend*>(c)->save_erase(n);
		};
	}
	return out;
}

} // namespace eng
