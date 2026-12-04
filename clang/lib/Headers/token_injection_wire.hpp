//===--- token_injection_wire.hpp - Wire types of the native interface ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Wire types: values of class types across the boundary of the structured
// native interface (std::meta::native_call, token_injection_native.h),
// without any assumption about their layout.
//
// A wire type T has
//
//   constexpr std::tuple<E...> to_wire () const;
//   static constexpr T from_wire (E...);
//   static constexpr unsigned long long wire_check;   // 0: unchecked
//
// where every E is bool, an integer, a floating type, an enumeration,
// info, std::string or std::string_view, std::vector of such an E, or a
// wire type.  It crosses the boundary as a TIN_VALUE_LIST: the check value
// first, then one value per element.  The compiler evaluates to_wire (and
// from_wire) in the constant evaluator; native code (gtl::native:: in
// token_injection_native.hpp) runs the natively compiled ones.  A check
// value that differs (when neither is 0), a wrong number of elements or a
// wrong kind is an error: gtl::native::exception natively, std::meta::exception at
// compile time.
//
// The same header is compiled by both sides: at compile time (default)
// gtl::native::wire::info is std::meta::info; with TOKEN_INJECTION_RUNTIME defined
// (native code, the convention of the support header) it is gtl::native::info.
//
//   struct shape
//   {
//     std::string name; int n; gtl::native::wire::info type; std::vector<int> v;
//     TIN_WIRE (shape, name, n, type, v)
//   };
//
// TIN_WIRE (T, members...) writes wire_tuple, wire_name, wire_check (from
// the names of the members and the kinds of their types, the same value
// on both sides), to_wire and from_wire (aggregate initialization) in
// both modes.  At compile time, gtl::native::wire::make_wire (^^T) generates the
// same members from the reflection of an aggregate (usable in a consteval
// block inside the class: queue_injection (gtl::native::wire::make_wire (^^T)));
// its check value equals that of TIN_WIRE with the members in declaration
// order, so a type declared with make_wire at compile time can talk to
// native code that declares the same type with TIN_WIRE.  A type shared
// by both sides through this header uses TIN_WIRE (native code cannot run
// reflection).

#ifndef TOKEN_INJECTION_WIRE_HPP
#define TOKEN_INJECTION_WIRE_HPP

#if defined(TOKEN_INJECTION_RUNTIME)
#include "token_injection_native.hpp"
namespace gtl::native::wire { using info = ::gtl::native::info; }
#else
#include <meta>
namespace gtl::native::wire { using info = ::std::meta::info; }
#endif

// constexpr for to_wire and from_wire, except in native code compiled as
// C++17 (std::string is not a literal type there; native code runs them at
// run time anyway).
#if defined(TOKEN_INJECTION_RUNTIME) && __cplusplus < 202002L
#define TIN_WIRE_CONSTEXPR
#else
#define TIN_WIRE_CONSTEXPR constexpr
#endif

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace gtl::native::wire {

namespace detail {

constexpr std::uint64_t
fnv (std::uint64_t h, char c)
{ return (h ^ static_cast<unsigned char> (c)) * 1099511628211ull; }

constexpr std::uint64_t
fnv_number (std::uint64_t h, std::uint64_t n)
{
  for (int i = 0; i < 8; ++i)
    h = fnv (h, static_cast<char> ((n >> (8 * i)) & 0xff));
  return h;
}

template <class T> struct is_vector : std::false_type { };
template <class T, class A>
struct is_vector<std::vector<T, A>> : std::true_type { };

template <class T, class = void> struct has_check : std::false_type { };
template <class T>
struct has_check<T, std::void_t<decltype (T::wire_check)>>
  : std::true_type { };

template <class> inline constexpr bool always_false = false;

// The kind of the element type T, folded into H.
template <class T>
constexpr std::uint64_t
kind (std::uint64_t h)
{
  using U = std::remove_cv_t<T>;
  if constexpr (std::is_same_v<U, info>)
    return fnv (h, 'r');
  else if constexpr (std::is_same_v<U, bool>)
    return fnv (h, 'b');
  else if constexpr (std::is_integral_v<U>)
    return fnv (fnv (h, std::is_signed_v<U> ? 'i' : 'u'),
                static_cast<char> ('0' + sizeof (U)));
  else if constexpr (std::is_floating_point_v<U>)
    return fnv (fnv (h, 'f'), static_cast<char> ('0' + sizeof (U)));
  else if constexpr (std::is_enum_v<U>)
    return fnv (fnv (h, 'e'), static_cast<char> ('0' + sizeof (U)));
  else if constexpr (std::is_same_v<U, std::string>
                     || std::is_same_v<U, std::string_view>)
    return fnv (h, 's');
  else if constexpr (is_vector<U>::value)
    return kind<typename U::value_type> (fnv (h, 'v'));
  else if constexpr (has_check<U>::value)
    return fnv_number (fnv (h, 'w'), U::wire_check);
  else
    {
      static_assert (always_false<U>, "not a wire element type");
      return h;
    }
}

// Fold the next name of the comma-separated list at P into H; the
// position after it.
constexpr const char *
next_name (const char *p, std::uint64_t &h)
{
  while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n')
    ++p;
  while (*p && *p != ' ' && *p != ',' && *p != '\t' && *p != '\n')
    h = fnv (h, *p++);
  return p;
}

template <class Tuple, std::size_t... I>
constexpr std::uint64_t
fold (const char *names, std::index_sequence<I...>)
{
  std::uint64_t h = 14695981039346656037ull;
  const char *p = names;
  ((p = next_name (p, h), h = fnv (h, ':'),
    h = kind<std::tuple_element_t<I, Tuple>> (h), h = fnv (h, ';')), ...);
  return h;
}

} // namespace detail

/// The check value of a wire type whose to_wire returns TUPLE, the
/// elements named by NAMES (comma-separated): a hash of the names and
/// the kinds of the element types (never 0).
template <class Tuple>
constexpr unsigned long long
check (const char *names)
{
  std::uint64_t h = detail::fold<Tuple> (
    names, std::make_index_sequence<std::tuple_size_v<Tuple>> ());
  return h ? h : 1;
}

#if !defined(TOKEN_INJECTION_RUNTIME) && defined(__cpp_impl_token_injection)
/// The members TIN_WIRE writes, for the aggregate CLS (all its
/// non-static data members, in declaration order), as tokens to inject
/// into the class: queue_injection (gtl::native::wire::make_wire (^^T)) in a
/// consteval block of T.
consteval std::meta::token_sequence
make_wire (std::meta::info cls)
{
  using namespace std::meta;
  std::string tname (identifier_of (cls));
  token_sequence types, values;
  std::string names;
  bool first = true;
  for (info m : nonstatic_data_members_of (cls, access_context::unchecked ()))
    {
      if (!first)
        {
          types += ^^{ , };
          values += ^^{ , };
          names += ", ";
        }
      first = false;
      types += ^^{ \(type_of (m)) };
      values += ^^{ this->\(m) };
      names += identifier_of (m);
    }
  // Brackets are unbalanced in the pieces: tokenize, not ^^{ }.
  token_sequence out = tokenize ("using wire_tuple = ::std::tuple<");
  out += types;
  out += tokenize (">; static constexpr const char *wire_name = \"", tname,
                   "\"; static constexpr unsigned long long wire_check = "
                   "::gtl::native::wire::check<wire_tuple> (\"", names,
                   "\"); constexpr wire_tuple to_wire () const "
                   "{ return wire_tuple (");
  out += values;
  out += tokenize ("); } template <class... A> static constexpr ", tname,
                   " from_wire (A &&...a) { return ", tname,
                   " { static_cast<A &&> (a)... }; }");
  return out;
}
#endif

} // namespace gtl::native::wire

// TIN_WIRE (T, m1, m2, ...): the members of a wire type for the aggregate
// T with the non-static data members m1, m2, ... (up to 16), in both
// modes.  Write it after the members.
#define TIN_WIRE(T, ...)                                                    \
  using wire_tuple = ::std::tuple<TIN_WIRE_DECLTYPES (__VA_ARGS__)>;        \
  static constexpr const char *wire_name = #T;                              \
  static constexpr unsigned long long wire_check                            \
    = ::gtl::native::wire::check<wire_tuple> (#__VA_ARGS__);                        \
  TIN_WIRE_CONSTEXPR wire_tuple to_wire () const                            \
  { return wire_tuple (__VA_ARGS__); }                                      \
  template <class... A>                                                     \
  static TIN_WIRE_CONSTEXPR T from_wire (A &&...a)                          \
  { return T { static_cast<A &&> (a)... }; }

#define TIN_WIRE_EXPAND(x) x
#define TIN_WIRE_CAT2(a, b) a##b
#define TIN_WIRE_CAT(a, b) TIN_WIRE_CAT2 (a, b)
#define TIN_WIRE_NTH(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, \
                     _14, _15, _16, N, ...) N
#define TIN_WIRE_COUNT(...)                                                 \
  TIN_WIRE_EXPAND (TIN_WIRE_NTH (__VA_ARGS__, 16, 15, 14, 13, 12, 11, 10, 9, \
                                 8, 7, 6, 5, 4, 3, 2, 1))
#define TIN_WIRE_DECLTYPES(...)                                             \
  TIN_WIRE_EXPAND (TIN_WIRE_CAT (TIN_WIRE_DT_, TIN_WIRE_COUNT (__VA_ARGS__)) \
                   (__VA_ARGS__))
#define TIN_WIRE_DT_1(a) decltype (a)
#define TIN_WIRE_DT_2(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_1 (__VA_ARGS__))
#define TIN_WIRE_DT_3(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_2 (__VA_ARGS__))
#define TIN_WIRE_DT_4(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_3 (__VA_ARGS__))
#define TIN_WIRE_DT_5(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_4 (__VA_ARGS__))
#define TIN_WIRE_DT_6(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_5 (__VA_ARGS__))
#define TIN_WIRE_DT_7(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_6 (__VA_ARGS__))
#define TIN_WIRE_DT_8(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_7 (__VA_ARGS__))
#define TIN_WIRE_DT_9(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_8 (__VA_ARGS__))
#define TIN_WIRE_DT_10(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_9 (__VA_ARGS__))
#define TIN_WIRE_DT_11(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_10 (__VA_ARGS__))
#define TIN_WIRE_DT_12(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_11 (__VA_ARGS__))
#define TIN_WIRE_DT_13(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_12 (__VA_ARGS__))
#define TIN_WIRE_DT_14(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_13 (__VA_ARGS__))
#define TIN_WIRE_DT_15(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_14 (__VA_ARGS__))
#define TIN_WIRE_DT_16(a, ...) decltype (a), TIN_WIRE_EXPAND (TIN_WIRE_DT_15 (__VA_ARGS__))

#endif // TOKEN_INJECTION_WIRE_HPP
