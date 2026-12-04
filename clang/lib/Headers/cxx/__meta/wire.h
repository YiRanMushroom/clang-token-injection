/*===---- __meta/wire.h - <meta>: wire types (token injection) -------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Wire types (token_injection_wire.hpp and the structured native interface,
 * token_injection_native.h), with -ftoken-injection and a standard library:
 * std::meta::wire_token and the encoding the compiler converts to and from
 * TIN_VALUE_LIST (__wire_encode, __wire_decode). The behaviour (encoding,
 * kinds, messages) is that of the GCC implementation's <meta>; written for
 * Clang, not copied.
 *
 * A wire type T has
 *   constexpr std::tuple<E...> to_wire() const;
 *   static constexpr T from_wire(E...);
 *   static constexpr unsigned long long wire_check;   // 0: unchecked
 * where every E is a wire element: bool, an integer, a floating type, an
 * enumeration, info, std::string or std::string_view, a std::vector of a
 * wire element, or a wire type.
 *
 * The encoding of a value is a reflection:
 *   - a wire type value, a non-empty vector: an array object of info
 *     (reflect_constant_array): for a wire type the check value first, then
 *     one encoded element per element of to_wire;
 *   - an empty vector: the null reflection;
 *   - bool, a signed integer or enumeration, an unsigned integer, a floating
 *     value, a reflection: reflect_constant of the value as bool, long long,
 *     unsigned long long, double, info;
 *   - a string: reflect_constant_string.
 * The compiler reads and builds encodings for native code
 * (clang/lib/AST/Meta/MetaNative.cpp), and std::meta::wire_token makes a
 * value token that is the call __wire_decode<T>(encoding) where it is
 * injected (__builtin_ti_token_seq 15, clang/lib/AST/Meta/MetaTokens.cpp).
 */

#ifndef __CLANG_META_WIRE_H
#define __CLANG_META_WIRE_H

#include <__meta/core.h>
#include <__meta/define.h>
#include <__meta/exception.h>
#include <__meta/names.h>
#include <__meta/predicates.h>
#include <__meta/substitute.h>
#include <__meta/tokens.h>
#include <__meta/types.h>

#if defined(__cpp_impl_token_injection) && __has_include(<string>) &&          \
    __has_include(<tuple>) && __has_include(<vector>) &&                       \
    __has_include(<ranges>) && __has_include(<array>) &&                       \
    __has_include(<span>)

#include <concepts>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace std {
namespace meta {

template <class _Tp>
concept __wire_type = requires(const _Tp &__t) {
  __t.to_wire();
  { _Tp::wire_check } -> convertible_to<unsigned long long>;
};

template <class _Tp> inline constexpr bool __is_wire_vector = false;
template <class _Tp, class _Ap>
inline constexpr bool __is_wire_vector<vector<_Tp, _Ap>> = true;

template <__wire_type _Tp> consteval info __wire_encode(const _Tp &__v);

/// The encoding of one wire element.
template <class _Ep> consteval info __wire_encode_element(const _Ep &__e) {
  if constexpr (is_same_v<_Ep, info> || is_same_v<_Ep, bool>)
    return meta::reflect_constant(__e);
  else if constexpr (is_integral_v<_Ep>) {
    if constexpr (is_signed_v<_Ep>)
      return meta::reflect_constant(static_cast<long long>(__e));
    else
      return meta::reflect_constant(static_cast<unsigned long long>(__e));
  } else if constexpr (is_enum_v<_Ep>)
    return meta::reflect_constant(static_cast<long long>(__e));
  else if constexpr (is_floating_point_v<_Ep>)
    return meta::reflect_constant(static_cast<double>(__e));
  else if constexpr (is_same_v<_Ep, string> || is_same_v<_Ep, string_view>)
    return meta::reflect_constant_string(string_view(__e));
  else if constexpr (__is_wire_vector<_Ep>) {
    if (__e.empty())
      return info();
    vector<info> __elems;
    for (const auto &__x : __e)
      __elems.push_back(meta::__wire_encode_element(__x));
    return meta::reflect_constant_array(__elems);
  } else {
    static_assert(__wire_type<_Ep>, "not a wire element type");
    return meta::__wire_encode(__e);
  }
}

/// The encoding of the wire type value __v: a list of the check value and
/// the encoded elements of __v.to_wire().
template <__wire_type _Tp> consteval info __wire_encode(const _Tp &__v) {
  vector<info> __elems{meta::reflect_constant(
      static_cast<unsigned long long>(_Tp::wire_check))};
  std::apply(
      [&__elems](const auto &...__e) {
        (__elems.push_back(meta::__wire_encode_element(__e)), ...);
      },
      __v.to_wire());
  return meta::reflect_constant_array(__elems);
}

/// What the encoding __r is, as the messages name it.
consteval string __wire_kind(info __r) {
  if (__r == info())
    return "an empty list";
  info __t = meta::dealias(meta::remove_cv(meta::type_of(__r)));
  if (meta::is_value(__r)) {
    if (__t == meta::dealias(^^info))
      return "a reflection";
    if (__t == ^^bool)
      return "a bool";
    if (__t == ^^long long)
      return "a signed integer";
    if (__t == ^^unsigned long long)
      return "an unsigned integer";
    if (__t == ^^double)
      return "a floating-point number";
  } else if ((meta::is_object(__r) || meta::is_variable(__r)) &&
             meta::is_array_type(__t)) {
    info __e = meta::dealias(meta::remove_cv(meta::remove_extent(__t)));
    if (__e == ^^char)
      return "a string";
    if (__e == meta::dealias(^^info))
      return "a list";
  }
  return "an unknown kind";
}

template <__wire_type _Tp> consteval _Tp __wire_decode(info __r);

/// Throws unless the encoding __r is __kind.
consteval void __wire_expect(info __r, const char *__kind,
                             const string &__where, info __type) {
  string __got = meta::__wire_kind(__r);
  if (__got != __kind)
    throw meta::exception(__where + ": " + __kind + " expected, " + __got +
                              " received",
                          __type);
}

/// The wire element of type _Ep that __r encodes; __where begins the
/// messages.
template <class _Ep>
consteval _Ep __wire_decode_element(info __r, const string &__where) {
  if constexpr (is_same_v<_Ep, info>) {
    meta::__wire_expect(__r, "a reflection", __where, ^^_Ep);
    return meta::extract<info>(__r);
  } else if constexpr (is_same_v<_Ep, bool>) {
    meta::__wire_expect(__r, "a bool", __where, ^^_Ep);
    return meta::extract<bool>(__r);
  } else if constexpr ((is_integral_v<_Ep> && is_signed_v<_Ep>) ||
                       is_enum_v<_Ep>) {
    meta::__wire_expect(__r, "a signed integer", __where, ^^_Ep);
    return static_cast<_Ep>(meta::extract<long long>(__r));
  } else if constexpr (is_integral_v<_Ep>) {
    meta::__wire_expect(__r, "an unsigned integer", __where, ^^_Ep);
    return static_cast<_Ep>(meta::extract<unsigned long long>(__r));
  } else if constexpr (is_floating_point_v<_Ep>) {
    meta::__wire_expect(__r, "a floating-point number", __where, ^^_Ep);
    return static_cast<_Ep>(meta::extract<double>(__r));
  } else if constexpr (is_same_v<_Ep, string> || is_same_v<_Ep, string_view>) {
    meta::__wire_expect(__r, "a string", __where, ^^_Ep);
    return _Ep(meta::extract<const char *>(__r));
  } else if constexpr (__is_wire_vector<_Ep>) {
    _Ep __out;
    if (__r == info())
      return __out;
    meta::__wire_expect(__r, "a list", __where, ^^_Ep);
    __SIZE_TYPE__ __n = meta::extent(meta::type_of(__r));
    const info *__p = meta::extract<const info *>(__r);
    for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i)
      __out.push_back(
          meta::__wire_decode_element<typename _Ep::value_type>(
              __p[__i], __where + "[" + std::to_string(__i) + "]"));
    return __out;
  } else {
    static_assert(__wire_type<_Ep>, "not a wire element type");
    meta::__wire_expect(__r, "a list", __where, ^^_Ep);
    return meta::__wire_decode<_Ep>(__r);
  }
}

/// The value of the wire type _Tp that the list __r encodes. The check
/// values (unless either is 0), the number of elements and their kinds must
/// match; otherwise std::meta::exception.
template <__wire_type _Tp> consteval _Tp __wire_decode(info __r) {
  using _Tuple = remove_cvref_t<decltype(declval<const _Tp &>().to_wire())>;
  constexpr __SIZE_TYPE__ _Np = tuple_size_v<_Tuple>;
  string __name = "wire: " + string(meta::display_string_of(^^_Tp));
  meta::__wire_expect(__r, "a list", __name, ^^_Tp);
  __SIZE_TYPE__ __n = meta::extent(meta::type_of(__r));
  const info *__p = meta::extract<const info *>(__r);
  if (__n != _Np + 1)
    throw meta::exception(__name + ": " + std::to_string(_Np + 1) +
                              " elements expected (the check value and " +
                              std::to_string(_Np) + " members), " +
                              std::to_string(__n) + " received",
                          ^^_Tp);
  if (meta::__wire_kind(__p[0]) != "an unsigned integer")
    throw meta::exception(__name + ": the check value expected first, " +
                              meta::__wire_kind(__p[0]) + " received",
                          ^^_Tp);
  unsigned long long __theirs = meta::extract<unsigned long long>(__p[0]);
  unsigned long long __ours = _Tp::wire_check;
  if (__theirs && __ours && __theirs != __ours)
    throw meta::exception(__name + ": check value " +
                              std::to_string(__theirs) + " does not match " +
                              std::to_string(__ours) + " (the members differ)",
                          ^^_Tp);
  return [&]<__SIZE_TYPE__... _Is>(index_sequence<_Is...>) {
    return _Tp::from_wire(meta::__wire_decode_element<
                          tuple_element_t<_Is, _Tuple>>(
        __p[_Is + 1], __name + ": element " + std::to_string(_Is + 1))...);
  }(make_index_sequence<_Np>());
}

/// A value token for the value __v of a wire type: injected, it is a
/// prvalue of _Tp equal to __v (the call __wire_decode<_Tp>(encoding),
/// evaluated where it is injected); native code reads it with token_value.
template <__wire_type _Tp> consteval token wire_token(const _Tp &__v) {
  return token(__token_tag(),
               __builtin_ti_token_seq(15, ^^_Tp, meta::__wire_encode(__v)));
}

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_WIRE_H
