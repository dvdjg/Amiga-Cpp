#pragma once

/// \file type_traits.hpp
/// Rasgos de tipo mínimos del engine (`eng::util`), sin `<type_traits>`.
///
/// El runtime Amiga es freestanding (`-nostdlib`, sin STL hosted) y no puede usar
/// `std::is_same`, `std::enable_if`, etc. Esta cabecera aporta el subconjunto que
/// necesitan las utilidades genéricas del engine (contenedores de capacidad fija,
/// algoritmos sobre `Span`, `Optional`/`Expected`): comparar tipos, quitar
/// `cv`/referencia, elegir un tipo por condición y habilitar sobrecargas.
///
/// Todo es `constexpr` y no genera código: son metadatos de compilación. Los
/// rasgos que el compilador ya resuelve de forma nativa se apoyan en sus builtins
/// (`__is_integral`, `__is_trivially_copyable`…), que en GCC/m68k son exactos.
///
/// Uso:
///   static_assert(eng::util::is_same_v<eng::u32, unsigned long>);
///   template <class T, eng::util::enable_if_t<eng::util::is_integral_v<T>, int> = 0>
///   constexpr T twice(T x) { return x + x; }

#include <eng/core/types/types.hpp>

namespace eng::util {

/// Constante integral con tipo: base de todos los rasgos.
template <class T, T V>
struct integral_constant {
	static constexpr T value = V;
	using value_type = T;
	using type = integral_constant;
	constexpr operator value_type() const noexcept { return V; }
	[[nodiscard]] constexpr value_type operator()() const noexcept { return V; }
};

/// `true`/`false` como tipo (patrón de etiqueta de los rasgos).
using true_type = integral_constant<bool, true>;
using false_type = integral_constant<bool, false>;

template <bool B>
using bool_constant = integral_constant<bool, B>;

// --- Identidad --------------------------------------------------------------

template <class T, class U>
struct is_same : false_type {};
template <class T>
struct is_same<T, T> : true_type {};
template <class T, class U>
inline constexpr bool is_same_v = is_same<T, U>::value;

/// Concepto `same_as`: el subconjunto de `<concepts>` que usan los conceptos del
/// engine (p. ej. `Allocator`), sin depender de la STL hosted.
template <class T, class U>
concept same_as = is_same_v<T, U>;

// --- Cualificadores y referencias -------------------------------------------

template <class T>
struct remove_const {
	using type = T;
};
template <class T>
struct remove_const<const T> {
	using type = T;
};
template <class T>
struct remove_volatile {
	using type = T;
};
template <class T>
struct remove_volatile<volatile T> {
	using type = T;
};
template <class T>
struct remove_cv {
	using type = typename remove_volatile<typename remove_const<T>::type>::type;
};

template <class T>
struct remove_reference {
	using type = T;
};
template <class T>
struct remove_reference<T&> {
	using type = T;
};
template <class T>
struct remove_reference<T&&> {
	using type = T;
};

template <class T>
using remove_const_t = typename remove_const<T>::type;
template <class T>
using remove_volatile_t = typename remove_volatile<T>::type;
template <class T>
using remove_cv_t = typename remove_cv<T>::type;
template <class T>
using remove_reference_t = typename remove_reference<T>::type;
/// Quita `cv` y referencia de una sola vez (lo que suele querer un parámetro por valor).
template <class T>
using remove_cvref_t = remove_cv_t<remove_reference_t<T>>;

template <class T>
struct is_lvalue_reference : false_type {};
template <class T>
struct is_lvalue_reference<T&> : true_type {};
template <class T>
inline constexpr bool is_lvalue_reference_v = is_lvalue_reference<T>::value;

template <class T>
struct is_rvalue_reference : false_type {};
template <class T>
struct is_rvalue_reference<T&&> : true_type {};
template <class T>
inline constexpr bool is_rvalue_reference_v = is_rvalue_reference<T>::value;

// --- Punteros ---------------------------------------------------------------

template <class T>
struct remove_pointer {
	using type = T;
};
template <class T>
struct remove_pointer<T*> {
	using type = T;
};
template <class T>
struct remove_pointer<T* const> {
	using type = T;
};
template <class T>
struct remove_pointer<T* volatile> {
	using type = T;
};
template <class T>
using remove_pointer_t = typename remove_pointer<T>::type;

// --- Selección y habilitación ----------------------------------------------

/// Elige `T` si `B`, `F` si no.
template <bool B, class T, class F>
struct conditional {
	using type = T;
};
template <class T, class F>
struct conditional<false, T, F> {
	using type = F;
};
template <bool B, class T, class F>
using conditional_t = typename conditional<B, T, F>::type;

/// SFINAE de sobrecargas: `enable_if_t<cond, T>` solo existe si `cond` es `true`.
template <bool B, class T = void>
struct enable_if {};
template <class T>
struct enable_if<true, T> {
	using type = T;
};
template <bool B, class T = void>
using enable_if_t = typename enable_if<B, T>::type;

template <class...>
using void_t = void;

/// Identidad de tipo: `type_identity_t<T>` es `T`, pero al ser una forma dependiente
/// **bloquea la deducción** de `T` en el parámetro donde aparece (útil cuando el tipo
/// debe venir de otro argumento o de un valor por defecto, no del literal que se pasa).
template <class T>
struct type_identity {
	using type = T;
};
template <class T>
using type_identity_t = typename type_identity<T>::type;

// --- Categorías de tipo -----------------------------------------------------
//
// GCC no expone `__is_integral`/`__is_arithmetic` como builtins (sí
// `__is_enum`, `__is_class`, `__is_trivially_copyable`…), así que las categorías
// básicas se especializan a mano. Es la misma lista que usan las utilidades
// genéricas del engine y no depende de `<type_traits>`.

template <class T>
struct is_integral : false_type {};
template <>
struct is_integral<bool> : true_type {};
template <>
struct is_integral<char> : true_type {};
template <>
struct is_integral<signed char> : true_type {};
template <>
struct is_integral<unsigned char> : true_type {};
template <>
struct is_integral<short> : true_type {};
template <>
struct is_integral<unsigned short> : true_type {};
template <>
struct is_integral<int> : true_type {};
template <>
struct is_integral<unsigned int> : true_type {};
template <>
struct is_integral<long> : true_type {};
template <>
struct is_integral<unsigned long> : true_type {};
template <>
struct is_integral<long long> : true_type {};
template <>
struct is_integral<unsigned long long> : true_type {};
template <>
struct is_integral<wchar_t> : true_type {};
template <>
struct is_integral<char16_t> : true_type {};
template <>
struct is_integral<char32_t> : true_type {};
#if defined(__cpp_char8_t)
template <>
struct is_integral<char8_t> : true_type {};
#endif
template <class T>
inline constexpr bool is_integral_v = is_integral<T>::value;

template <class T>
struct is_floating_point : false_type {};
template <>
struct is_floating_point<float> : true_type {};
template <>
struct is_floating_point<double> : true_type {};
template <>
struct is_floating_point<long double> : true_type {};
template <class T>
inline constexpr bool is_floating_point_v = is_floating_point<T>::value;

template <class T>
struct is_arithmetic : bool_constant<is_integral_v<T> || is_floating_point_v<T>> {};
template <class T>
inline constexpr bool is_arithmetic_v = is_arithmetic<T>::value;

namespace detail {

template <class T, class = void>
struct signed_impl : false_type {};
template <class T>
struct signed_impl<T, enable_if_t<is_arithmetic_v<T>>> : bool_constant<(T(-1) < T(0))> {};

template <class T, class = void>
struct unsigned_impl : false_type {};
template <class T>
struct unsigned_impl<T, enable_if_t<is_integral_v<T>>> : bool_constant<!((T)(-1) < (T)0)> {};

} // namespace detail

template <class T>
struct is_signed : detail::signed_impl<T> {};
template <class T>
inline constexpr bool is_signed_v = is_signed<T>::value;

template <class T>
struct is_unsigned : detail::unsigned_impl<T> {};
template <class T>
inline constexpr bool is_unsigned_v = is_unsigned<T>::value;

/// `is_pointer` sin depender de `__is_pointer` (GCC < 16 no lo expone). Coincide
/// con `T*`, incluidos los `const`/`volatile` de nivel superior del propio puntero.
template <class T>
struct is_pointer : false_type {};
template <class T>
struct is_pointer<T*> : true_type {};
template <class T>
struct is_pointer<T* const> : true_type {};
template <class T>
struct is_pointer<T* volatile> : true_type {};
template <class T>
struct is_pointer<T* const volatile> : true_type {};
template <class T>
inline constexpr bool is_pointer_v = is_pointer<T>::value;

template <class T>
struct is_enum : bool_constant<__is_enum(T)> {};
template <class T>
inline constexpr bool is_enum_v = is_enum<T>::value;

template <class T>
struct is_class : bool_constant<__is_class(T)> {};
template <class T>
inline constexpr bool is_class_v = is_class<T>::value;

namespace detail {
/// `const T` de un tipo funcion no queda cualificado (el `const` se ignora sobre
/// tipos funcion), de modo que el patron no coincide: es la base de `is_function`.
template <class T>
struct is_const_qualified : false_type {};
template <class T>
struct is_const_qualified<const T> : true_type {};
} // namespace detail

/// `is_function` sin `__is_function` (GCC < 16). Una funcion no es referencia y
/// al aplicarle `const` sigue sin quedar cualificada; `void` queda excluido porque
/// `const void` si es const.
template <class T>
struct is_function
    : bool_constant<!is_lvalue_reference_v<T> && !is_rvalue_reference_v<T> &&
                    !detail::is_const_qualified<const T>::value> {};
template <class T>
inline constexpr bool is_function_v = is_function<T>::value;

/// Un tipo copiable con `memcpy` (memoria y valor idénticos): los contenedores de
/// capacidad fija del engine lo usan para decidir entre copia trivial y por elemento.
template <class T>
struct is_trivially_copyable : bool_constant<__is_trivially_copyable(T)> {};
template <class T>
inline constexpr bool is_trivially_copyable_v = is_trivially_copyable<T>::value;

/// Clang 23+ marca `__has_trivial_destructor`/`__has_trivial_constructor` como obsoletos
/// (`-Wdeprecated-builtins`) y recomienda sus equivalentes `__is_*`; GCC 15 (m68k) aun no
/// tiene esos `__is_*`, asi que se elige por compilador. MSVC acepta los `__has_*`.
#if defined(__clang__)
template <class T>
struct is_trivially_destructible : bool_constant<__is_trivially_destructible(T)> {};
template <class T>
struct is_trivially_default_constructible : bool_constant<__is_trivially_constructible(T)> {};
#else
template <class T>
struct is_trivially_destructible : bool_constant<__has_trivial_destructor(T)> {};
template <class T>
struct is_trivially_default_constructible : bool_constant<__has_trivial_constructor(T)> {};
#endif
template <class T>
inline constexpr bool is_trivially_destructible_v = is_trivially_destructible<T>::value;
template <class T>
inline constexpr bool is_trivially_default_constructible_v =
	is_trivially_default_constructible<T>::value;

// --- Entero sin signo del mismo ancho ---------------------------------------

namespace detail {

/// Entero sin signo de exactamente `Bytes` bytes (1, 2 o 4). El ancho exacto
/// importa en 68000: la aritmética de bits debe operar sobre 16/32 bits reales y
/// no sobre el `unsigned long` (4 bytes en m68k y Windows, 8 en Linux).
template <unsigned Bytes>
struct uint_of;
template <>
struct uint_of<1> {
	using type = decltype(eng::u8{});
};
template <>
struct uint_of<2> {
	using type = decltype(eng::u16{});
};
template <>
struct uint_of<4> {
	using type = decltype(eng::u32{});
};
/// Necesario en host LP64 (`usize`/`u64` son de 8 bytes); en m68k no se usa.
template <>
struct uint_of<8> {
	using type = decltype(eng::u64{});
};

} // namespace detail

/// Representación sin signo del MISMO ancho que `T` (falla al instanciar si `T`
/// no es entero de 1, 2 o 4 bytes; `bool` se trata como 1 byte).
template <class T>
struct make_unsigned {
	static_assert(is_integral_v<T>, "make_unsigned: T no es un entero");
	using type = typename detail::uint_of<sizeof(T)>::type;
};
template <class T>
using make_unsigned_t = typename make_unsigned<T>::type;

// --- Entero con signo del mismo ancho ---------------------------------------

namespace detail {

/// Entero CON signo de exactamente `Bytes` bytes (1, 2, 4 u 8). Complemento de
/// `uint_of`: los centinelas `-1` de las tablas de predecesores necesitan el mismo
/// ancho que el índice, no un `int` distinto por plataforma.
template <unsigned Bytes>
struct int_of;
template <>
struct int_of<1> {
	using type = decltype(eng::s8{});
};
template <>
struct int_of<2> {
	using type = decltype(eng::s16{});
};
template <>
struct int_of<4> {
	using type = decltype(eng::s32{});
};
template <>
struct int_of<8> {
	using type = decltype(eng::s64{});
};

} // namespace detail

/// Representación CON signo del MISMO ancho que `T` (p. ej. `u16 -> s16`): para tablas
/// de predecesores cuyo índice es sin signo y usan `-1` como "no visitado".
template <class T>
struct make_signed {
	static_assert(is_integral_v<T>, "make_signed: T no es un entero");
	using type = typename detail::int_of<sizeof(T)>::type;
};
template <class T>
using make_signed_t = typename make_signed<T>::type;

namespace detail {

/// Cuerpo de `signed_max` (la conversión de `~T{0}` a `T` se hace por copia, sin
/// list-init: el complemento de un entero pequeño promociona a `int` negativo).
template <class T>
constexpr eng::u32 signed_max_impl() {
	static_assert(is_unsigned_v<T>, "signed_max: T debe ser un entero sin signo");
	T m = ~T {0}; // p. ej. u16: -1 -> 65535
	T half = m >> 1u;
	return half;
}

} // namespace detail

/// Máximo representable del entero CON signo del mismo ancho que `T` (u16 -> 32767):
/// cota de las tablas de predecesores (`-1` = no visitado) de grafos y rejillas.
template <class T>
inline constexpr eng::u32 signed_max = detail::signed_max_impl<T>();

/// Tipo subyacente de un `enum` (para serializar o indexar por su valor).
template <class T>
struct underlying_type {
	static_assert(is_enum_v<T>, "underlying_type: T no es un enum");
	using type = __underlying_type(T);
};
template <class T>
using underlying_type_t = typename underlying_type<T>::type;

/// Convierte un `enum class` a su valor entero (equivalente a `std::to_underlying`).
template <class T>
[[nodiscard]] constexpr underlying_type_t<T> to_underlying(T value) noexcept {
	return static_cast<underlying_type_t<T>>(value);
}

} // namespace eng::util
