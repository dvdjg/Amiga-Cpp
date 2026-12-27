#pragma once

/// \file types.hpp
/// Tipos fundamentales del engine.
///
/// Esta cabecera evita depender de `stdint.h` o de la STL porque el toolchain
/// `m68k-amiga-elf` del plugin no ofrece un entorno C++ hosted completo. La idea
/// es que todo el codigo compartido use estos alias y structs pequenos, de modo
/// que luego pueda compilarse tambien para otros backends retro.

/// **Detección de compilador y primitivas portables** (sección de `types.hpp`): centraliza las pocas
/// extensiones que el engine necesita para freestanding/Amiga y les da una alternativa
/// estándar o específica de MSVC.
///
/// El runtime Amiga se compila con GCC (`m68k-amiga-elf`) en modo `gnu++23` y sin STL;
/// las herramientas host y los tests pueden compilar con GCC, Clang o MSVC en modo
/// `c++23`. En vez de dispersar `__builtin_*`/`__attribute__` por las cabeceras, este
/// archivo define:
///
/// - `ENG_TRAP()` / `ENG_UNREACHABLE()`: parada dura de depuración. En GCC/Clang emite
///   `__builtin_trap()` (en m68k un `illegal` 0x4afc, el punto exacto del fallo); en
///   MSVC usa `__debugbreak()`/`__assume(0)`; en un compilador desconocido, `abort()`.
/// - `ENG_HAS_BUILTIN(x)` / `ENG_HAS_INCLUDE(x)`: detección de builtins/cabeceras sin
///   asumir que el compilador define `__has_builtin`/`__has_include`.
/// - `ENG_ALWAYS_INLINE` / `ENG_NOINLINE`: atributos de inlining; en GCC/Clang son
///   `[[gnu::always_inline]]`/`[[gnu::noinline]]`, en MSVC `ENG_ALWAYS_INLINE` queda
///   vacío (el `inline` del código basta) y `ENG_NOINLINE` es `__declspec(noinline)`.
/// - `ENG_USED` / `ENG_WEAK`: atributos de enlace para símbolos observados por el
///   depurador/runner; en MSVC no tienen equivalente y quedan vacíos.
///
/// No incluye ninguna cabecera del engine ni de la STL (salvo el `abort` de último
/// recurso en compiladores desconocidos). Vive en `types.hpp` (cabecera fundamental que
/// ya incluye todo el engine) para no crear una cabecera pública nueva fuera de la API
/// estable (`tools/check/api-contract.mjs` lo prohíbe sin aprobación R0).

/// Detección de familia de compilador (clang-cl define también `_MSC_VER`; se clasifica
/// como Clang porque expone los builtins de Clang).
#if defined(__clang__)
#define ENG_COMPILER_CLANG 1
#else
#define ENG_COMPILER_CLANG 0
#endif
#if defined(__GNUC__) && !defined(__clang__)
#define ENG_COMPILER_GCC 1
#else
#define ENG_COMPILER_GCC 0
#endif
#if defined(_MSC_VER) && !defined(__clang__)
#define ENG_COMPILER_MSVC 1
#else
#define ENG_COMPILER_MSVC 0
#endif

/// `1` si el compilador expone `__has_builtin` y `x` es un builtin; `0` si no hay
/// detección o el compilador no lo conoce. MSVC 19.52 no define `__has_builtin`.
#if defined(__has_builtin)
#define ENG_HAS_BUILTIN(x) __has_builtin(x)
#else
#define ENG_HAS_BUILTIN(x) 0
#endif

/// `1` si el compilador puede comprobar `__has_include(<x>)` y la cabecera existe.
#if defined(__has_include)
#define ENG_HAS_INCLUDE(x) __has_include(x)
#else
#define ENG_HAS_INCLUDE(x) 0
#endif

/// **Parada dura** ante una violación de invariante de programa (rango inválido, uso de
/// estado imposible). En GCC/Clang es `__builtin_trap()` (m68k: instrucción `illegal`
/// 0x4afc); en MSVC, `__debugbreak()`; en otros, `abort()` (solo ahí se incluye
/// `<cstdlib>`). Su uso debe ir en una función `[[noreturn]]` o en una rama que no
/// devuelve el control. \return no devuelve el control.
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_TRAP() __builtin_trap()
#elif ENG_COMPILER_MSVC
#define ENG_TRAP() __debugbreak()
#else
#include <cstdlib>
#define ENG_TRAP() abort()
#endif

/// **Código inalcanzable** para el optimizador y el lector: en GCC/Clang
/// `__builtin_unreachable()`, en MSVC `__assume(0)`, en el resto `ENG_TRAP()`. Úsalo
/// solo cuando todas las alternativas válidas estén cubiertas; si el valor llega en
/// runtime es comportamiento indefinido. \return no devuelve el control.
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_UNREACHABLE() __builtin_unreachable()
#elif ENG_COMPILER_MSVC
#define ENG_UNREACHABLE() __assume(0)
#else
#define ENG_UNREACHABLE() ENG_TRAP()
#endif

/// Fuerza el inline en helpers diminutos y calientes. En GCC/Clang es
/// `[[gnu::always_inline]]`; en MSVC queda vacío (el `inline` del código, o la definición
/// dentro de la clase, se encarga; MSVC no admite `__forceinline` en funciones
/// `constexpr` de forma portable). Se coloca antes del tipo de retorno.
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_ALWAYS_INLINE [[gnu::always_inline]]
#else
#define ENG_ALWAYS_INLINE
#endif

/// Prohíbe el inline (aislar un punto de medida o evitar que GCC sustituya una rutina
/// por una libcall). En GCC/Clang es `[[gnu::noinline]]`; en MSVC,
/// `__declspec(noinline)`; en el resto, vacío.
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_NOINLINE [[gnu::noinline]]
#elif ENG_COMPILER_MSVC
#define ENG_NOINLINE __declspec(noinline)
#else
#define ENG_NOINLINE
#endif

/// Evita que el linker elimine un símbolo que solo observa la herramienta externa
/// (runner/depurador/perfilador). Vacío en MSVC (no hay atributo equivalente portable).
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_USED [[gnu::used]]
#else
#define ENG_USED
#endif

/// Símbolo débil reemplazable por el juego/enlazado final (p. ej. un gancho opcional).
/// En GCC/Clang es `__attribute__((weak))`; en MSVC no se usa (los ganchos Amiga solo se
/// compilan con el toolchain m68k GCC).
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_WEAK __attribute__((weak))
#else
#define ENG_WEAK
#endif

/// Coloca una variable estática en una sección concreta (p. ej. `.data` o `.MEMF_CHIP` en
/// el enlazador Amiga). En GCC/Clang es `__attribute__((section(name)))`; en MSVC no hay
/// secciones con nombre equivalentes portables, así que no tiene efecto (el layout en
/// host/MSVC no depende de `.data` vs `.bss` para el enlazado Amiga).
#if ENG_COMPILER_GCC || ENG_COMPILER_CLANG
#define ENG_SECTION(name) __attribute__((section(name)))
#else
#define ENG_SECTION(name)
#endif

/// `bit_cast` usa el builtin del compilador cuando existe (GCC, Clang y MSVC lo traen);
/// solo si no hay builtin y el host tiene `<bit>` se incluye la cabecera estándar.
#if !(ENG_HAS_BUILTIN(__builtin_bit_cast) || ENG_COMPILER_MSVC) && ENG_HAS_INCLUDE(<bit>)
#include <bit>
#define ENG_BIT_CAST_USE_STD 1
#else
#define ENG_BIT_CAST_USE_STD 0
#endif

namespace eng {

/// **Aserción de invariante sin coste en release.** En Amiga (`ENG_AMIGA`, lo define el build de
/// demos) o en host con `ENG_DEBUG` definido, un fallo **detiene la CPU** (`ENG_TRAP`, que en
/// m68k es `__builtin_trap`/`illegal` y en MSVC `__debugbreak`, como `Span::at`) para localizar
/// el bug; en release (m68k de producción) `c` **no se evalúa** y no cuesta nada. Úsala para
/// invariantes que el tipo no puede imponer (lifetime, rangos de ancho): ver `MEMORY_OWNERSHIP.md`
/// §"Contrato del developer".
#if defined(ENG_AMIGA) || defined(ENG_DEBUG)
#define ENG_ASSERT(c) ((c) ? (void)0 : ENG_TRAP())
#else
#define ENG_ASSERT(c) ((void)0)
#endif

/// Enteros con ancho exacto, portables entre m68k, host LP64 y MSVC.
///
/// Cuando el compilador expone los builtins `__UINT*_TYPE__`/`__INT*_TYPE__` (GCC, Clang)
/// se usan esos: el ancho de `int`/`long` cambia entre plataformas (en `m68k-amiga-elf`
/// `int` es de 16 bits y `long` de 32; en LP64 `long` es de 64). MSVC no define esos
/// macros, así que se cae a los tipos estándar de ancho fijo (`unsigned char`/`short`/
/// `int`/`long long`) que MSVC garantiza en 1/2/4/8 bytes; en ambos casos no se incluye
/// `<cstdint>` ni la STL. `usize` es el `decltype(sizeof(0))` del compilador (el `size_t`
/// de C++) y `uintptr` usa `__UINTPTR_TYPE__` si existe o el mismo entero de `sizeof`.
#if defined(__UINT8_TYPE__) && defined(__UINT16_TYPE__) && defined(__UINT32_TYPE__) && \
	defined(__UINT64_TYPE__) && defined(__INT8_TYPE__) && defined(__INT16_TYPE__) &&     \
	defined(__INT32_TYPE__) && defined(__INT64_TYPE__) && defined(__SIZE_TYPE__) &&      \
	defined(__UINTPTR_TYPE__)
using u8 = __UINT8_TYPE__;
using u16 = __UINT16_TYPE__;
using u32 = __UINT32_TYPE__;
using u64 = __UINT64_TYPE__;
using s8 = __INT8_TYPE__;
using s16 = __INT16_TYPE__;
using s32 = __INT32_TYPE__;
using s64 = __INT64_TYPE__;
using usize = __SIZE_TYPE__;
using uintptr = __UINTPTR_TYPE__;
#else
using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using u64 = unsigned long long;
using s8 = signed char;
using s16 = short;
using s32 = int;
using s64 = long long;
using usize = decltype(sizeof(0));
using uintptr = decltype(sizeof(0));
#endif

/// Anchos exactos garantizados en cualquier compilador soportado (m68k `int`=16 no debe
/// confundirse con un `int` de 32: por eso existen estos alias y no se usa `int` crudo).
static_assert(sizeof(u8) == 1u && sizeof(u16) == 2u && sizeof(u32) == 4u && sizeof(u64) == 8u,
	      "eng: los enteros sin signo deben medir 1/2/4/8 bytes");
static_assert(sizeof(s8) == 1u && sizeof(s16) == 2u && sizeof(s32) == 4u && sizeof(s64) == 8u,
	      "eng: los enteros con signo deben medir 1/2/4/8 bytes");
static_assert(sizeof(uintptr) == sizeof(void*),
	      "eng: uintptr debe poder representar una direccion");

/// **Coordenada/índice de píxel de pantalla** dependiente de la plataforma.
///
/// En **68000** conviene `s16`: las coordenadas de pantalla caben de sobra (320×256, 640×512) y la
/// aritmética de 16 bits es mucho más barata que la de 32 (no arrastra `mulu32`/`divs32` ni
/// registros completos). En **host** (64 bits) se usa `s32` para no desbordar en tests y algoritmos
/// grandes. No es «el `int` de C» (dependiente de ABI): es explícito por plataforma.
///
/// No confundir con `eng::coord` (coordenada de simulación, `Fixed`) ni con `eng::intw` (entero de
/// palabra natural): `pix` es el tipo de dominio de las primitivas de rasterizado.
///
/// Regla de uso: el **tipo de dominio** de coordenadas de píxel es `eng::pix`; los **intermedios que
/// pueden desbordar** (`dx*dy`, divisiones de línea, áreas, `x + w`) se calculan en `s32`/`s64`
/// **local y explícito**, con comentario. Ver `docs/guides/optimization/OPTIMIZACION_GPP_68000.md` §12.
#if defined(__m68k__)
using pix = s16;
#else
using pix = s32;
#endif

namespace detail {
/// `is_same` minimo (sin STL): lo usan `Ref`/`Span` para restringir sus conversiones.
template <typename A, typename B>
struct same {
	static constexpr bool value = false;
};
template <typename A>
struct same<A, A> {
	static constexpr bool value = true;
};
} // namespace detail

/// Tamano 2D pequeno para resoluciones, tiles, sprites y buffers.
struct Size2u {
	u16 width;
	u16 height;
};

/// Punto 2D con signo. Suficiente para coordenadas de pantalla y offsets locales.
struct Point2s {
	s16 x;
	s16 y;
};

/// Resultado comun para APIs del engine que no deben lanzar excepciones.
///
/// Las excepciones estan desactivadas en el runtime Amiga. Las funciones que puedan
/// fallar devuelven valores explicitos o bloques invalidos.
enum class Result : u8 {
	Ok,
	OutOfMemory,
	InvalidArgument,
	Unsupported,
	HardwareLimit,
	Corrupt, ///< el contenido no supera su verificación (p. ej. CRC de `.engz`)
};

/// Alinea un entero hacia arriba.
///
/// Se usa para asegurar que bitplanes, copperlists, sprites y buffers del blitter
/// quedan en limites apropiados. El valor de `alignment` debe ser potencia de dos.
constexpr u32 align_up(u32 value, u32 alignment) {
	return (value + alignment - 1u) & ~(alignment - 1u);
}

/// Variante de `align_up` para direcciones.
constexpr uintptr align_up_ptr(uintptr value, uintptr alignment) {
	return (value + alignment - 1u) & ~(alignment - 1u);
}

} // namespace eng

/// `eng::util::bit_cast` vive en `types.hpp` (no en `bit.hpp`) porque los escalares
/// (`scalar_math.hpp`/`minifloat.hpp`) lo necesitan sin arrastrar más dependencias a la
/// fachada pública; `bit.hpp` lo reexporta implícitamente al incluir `types.hpp`.
namespace eng::util {

/// Reinterpreta el patrón de bits de un tipo como otro del MISMO tamaño, sin violar el
/// aliasing. Requiere tipos copiables trivialmente (p. ej. `u32`↔`float`; el builtin y
/// `std::bit_cast` lo exigen). Ruta GCC/Clang/Amiga: `__builtin_bit_cast` (constexpr, sin
/// cabeceras); ruta MSVC: su `__builtin_bit_cast` (MSVC 19.52 no define `__has_builtin`);
/// ruta sin builtin: `std::bit_cast` de `<bit>` si existe, o `union` (no `constexpr`) como
/// último recurso para no romper la compilación de un host exótico.
/// \tparam To tipo destino (mismo tamaño que `From`).
/// \tparam From tipo origen.
/// \param src valor cuyo patrón de bits se reinterpreta.
/// \return valor de tipo `To` con los mismos bits.
template <class To, class From>
[[nodiscard]] constexpr To bit_cast(const From& src) noexcept {
	static_assert(sizeof(To) == sizeof(From), "bit_cast: los tipos deben medir lo mismo");
#if ENG_HAS_BUILTIN(__builtin_bit_cast) || ENG_COMPILER_MSVC
	return __builtin_bit_cast(To, src);
#elif ENG_BIT_CAST_USE_STD
	return std::bit_cast<To>(src);
#else
	union Pun {
		From f;
		To t;
	};
	Pun u {};
	u.f = src;
	return u.t;
#endif
}

} // namespace eng::util

#undef ENG_BIT_CAST_USE_STD
