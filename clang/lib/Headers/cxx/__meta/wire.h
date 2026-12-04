/*===---- __meta/wire.h - <meta>: wire types (token injection) -------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Wire types (gtl/wire and the structured native interface,
 * gtl/native.h), with -ftoken-injection and a standard library:
 * std::meta::wire_token, std::meta::wire_value, std::meta::wire_traits and
 * the encoding the compiler converts to and from TIN_VALUE_LIST
 * (__wire_encode, __wire_decode). The behaviour (encoding,
 * kinds, messages) is that of the GCC implementation's <meta>; written for
 * Clang, not copied.
 *
 * A wire type T has
 *   constexpr std::tuple<E...> to_wire() const;
 *   static constexpr T from_wire(E...);
 *   static constexpr unsigned long long wire_check;   // 0: unchecked
 *   static constexpr const char *wire_name;           // optional: "ns::T"
 * where every E is a wire element: bool, an integer, a floating type, an
 * enumeration, info, std::string or std::string_view, a std::vector of a
 * wire element, or a wire type. A type that cannot be changed is a wire type
 * through a specialization of std::meta::wire_traits<T> with the same
 * members as static functions (to_wire(const T &)); <gtl/wire> makes one for
 * every gtl::wire<T>. T's own members come first.
 *
 * The encoding of a value is a reflection:
 *   - a wire type value, a non-empty vector: an array object of info
 *     (reflect_constant_array): for a wire type (wire format 2, native
 *     interface version 4) the check value, the qualified name (wire_name
 *     without a leading "::", or ""), then one encoded element per element
 *     of to_wire;
 *   - an empty vector: the null reflection;
 *   - bool, a signed integer or enumeration, an unsigned integer, a floating
 *     value, a reflection: reflect_constant of the value as bool, long long,
 *     unsigned long long, double, info;
 *   - a string: reflect_constant_string.
 * The compiler reads and builds encodings for native code
 * (clang/lib/AST/Meta/MetaNative.cpp), and std::meta::wire_token makes a
 * value token that is the call __wire_decode<T>(encoding) where it is
 * injected (__builtin_ti_token_seq 15, clang/lib/AST/Meta/MetaTokens.cpp);
 * std::meta::wire_value reads the encoding back (__builtin_ti_token_seq 16).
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

/// The wire members of a type that cannot be changed (see above).
template <class _Tp> struct wire_traits {};

template <class _Tp>
concept __wire_own = requires(const _Tp &__t) {
  __t.to_wire();
  { _Tp::wire_check } -> convertible_to<unsigned long long>;
};

template <class _Tp>
concept __wire_type = __wire_own<_Tp> || requires(const _Tp &__t) {
  wire_traits<_Tp>::to_wire(__t);
  { wire_traits<_Tp>::wire_check } -> convertible_to<unsigned long long>;
};

/// Where the wire members of _Tp are: _Tp or wire_traits<_Tp>.
template <class _Tp>
using __wire_holder = conditional_t<__wire_own<_Tp>, _Tp, wire_traits<_Tp>>;

/// The elements of the wire type value __v (to_wire).
template <class _Tp> constexpr auto __wire_to(const _Tp &__v) {
  if constexpr (__wire_own<_Tp>)
    return __v.to_wire();
  else
    return wire_traits<_Tp>::to_wire(__v);
}

/// The qualified name of the wire type _Tp as it is sent: wire_name without
/// a leading "::", or "" when _Tp has none.
template <class _Tp> consteval string __wire_name() {
  if constexpr (requires { __wire_holder<_Tp>::wire_name; }) {
    string_view __n = __wire_holder<_Tp>::wire_name;
    while (!__n.empty() && (__n[0] == ':' || __n[0] == ' '))
      __n.remove_prefix(1);
    return string(__n);
  } else
    return "";
}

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

/// The encoding of the wire type value __v (a list, format 2): the check
/// value, the qualified name, then the encoded elements of to_wire.
template <__wire_type _Tp> consteval info __wire_encode(const _Tp &__v) {
  vector<info> __elems{meta::reflect_constant(
      static_cast<unsigned long long>(__wire_holder<_Tp>::wire_check))};
  __elems.push_back(meta::reflect_constant_string(meta::__wire_name<_Tp>()));
  std::apply(
      [&__elems](const auto &...__e) {
        (__elems.push_back(meta::__wire_encode_element(__e)), ...);
      },
      meta::__wire_to(__v));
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

/// The value of the wire type _Tp that the list __r encodes (format 2: the
/// check value, the qualified name, the elements). The check values (unless
/// either is 0), the qualified names (unless either is empty), the number of
/// elements and their kinds must match; otherwise std::meta::exception.
template <__wire_type _Tp> consteval _Tp __wire_decode(info __r) {
  using _Tuple =
      remove_cvref_t<decltype(meta::__wire_to(declval<const _Tp &>()))>;
  constexpr __SIZE_TYPE__ _Np = tuple_size_v<_Tuple>;
  string __ours_name = meta::__wire_name<_Tp>();
  string __name =
      "wire: " + (__ours_name.empty()
                      ? string(meta::display_string_of(^^_Tp))
                      : __ours_name);
  meta::__wire_expect(__r, "a list", __name, ^^_Tp);
  __SIZE_TYPE__ __n = meta::extent(meta::type_of(__r));
  const info *__p = meta::extract<const info *>(__r);
  if (__n >= 1 && meta::__wire_kind(__p[0]) != "an unsigned integer")
    throw meta::exception(__name + ": the check value expected first, " +
                              meta::__wire_kind(__p[0]) + " received",
                          ^^_Tp);
  if (__n < 2 || meta::__wire_kind(__p[1]) != "a string")
    throw meta::exception(
        __name + ": the list has no qualified name after the check value: "
                 "it was made by an older <gtl/wire> (wire format 1, table "
                 "version 3); rebuild the native library with the current "
                 "headers",
        ^^_Tp);
  string __theirs_name = meta::extract<const char *>(__p[1]);
  unsigned long long __theirs = meta::extract<unsigned long long>(__p[0]);
  unsigned long long __ours = __wire_holder<_Tp>::wire_check;
  if (!__theirs_name.empty() && !__ours_name.empty() &&
      __theirs_name != __ours_name)
    throw meta::exception(__name + ": the other side sent " + __theirs_name +
                              ", a different entity (the qualified names "
                              "differ)",
                          ^^_Tp);
  if (__theirs && __ours && __theirs != __ours)
    throw meta::exception(__name + ": check value " +
                              std::to_string(__theirs) + " does not match " +
                              std::to_string(__ours) +
                              " (the element types differ)",
                          ^^_Tp);
  if (__n != _Np + 2)
    throw meta::exception(__name + ": " + std::to_string(_Np + 2) +
                              " elements expected (the check value, the "
                              "name and " +
                              std::to_string(_Np) + " members), " +
                              std::to_string(__n) + " received",
                          ^^_Tp);
  return [&]<__SIZE_TYPE__... _Is>(index_sequence<_Is...>) {
    return __wire_holder<_Tp>::from_wire(
        meta::__wire_decode_element<tuple_element_t<_Is, _Tuple>>(
            __p[_Is + 2], __name + ": element " + std::to_string(_Is + 1))...);
  }(make_index_sequence<_Np>());
}

/// A value token for the value __v of a wire type: injected, it is a
/// prvalue of _Tp equal to __v (the call __wire_decode<_Tp>(encoding),
/// evaluated where it is injected); native code reads it with token_value.
template <__wire_type _Tp> consteval token wire_token(const _Tp &__v) {
  return token(__token_tag(),
               __builtin_ti_token_seq(15, ^^_Tp, meta::__wire_encode(__v)));
}

/// The value of type _Tp that the value token __t holds: the inverse of
/// wire_token for a wire type _Tp (the list is decoded as by __wire_decode:
/// another qualified name, check value, element count or kind throws), and
/// for an arithmetic _Tp the value of a value token (or of the entity token
/// of a constant, \(reflect_constant(v))) of exactly that type. Anything
/// else throws std::meta::exception.
template <class _Tp> consteval _Tp wire_value(token __t) {
  string __want =
      "std::meta::wire_value<" + string(meta::display_string_of(^^_Tp)) + ">: ";
  if constexpr (__wire_type<_Tp>) {
    if (!meta::is_value_token(__t))
      throw meta::exception(__want + "'" +
                                string(meta::display_string_of(__t)) +
                                "' is not a value token",
                            ^^_Tp);
    info __enc = __builtin_ti_token_seq(16, __t.__info());
    if (__enc == info())
      throw meta::exception(__want + "the value token does not hold a value "
                                     "of a wire type",
                            ^^_Tp);
    return meta::__wire_decode<_Tp>(__enc);
  } else if constexpr (is_arithmetic_v<_Tp>) {
    info __c;
    if (meta::is_value_token(__t) &&
        __builtin_ti_token_seq(16, __t.__info()) == info())
      __c = meta::constant_of(__t);
    else if (meta::is_entity_token(__t) && meta::is_value(meta::entity_of(__t)))
      __c = meta::entity_of(__t);
    else
      throw meta::exception(__want + "'" +
                                string(meta::display_string_of(__t)) +
                                "' is not a value token",
                            ^^_Tp);
    if (meta::dealias(meta::remove_cv(meta::type_of(__c))) != ^^_Tp)
      throw meta::exception(
          __want + "a value of type " + string(meta::display_string_of(^^_Tp)) +
              " expected, a value of type " +
              string(meta::display_string_of(meta::type_of(__c))) +
              " received",
          ^^_Tp);
    return meta::extract<_Tp>(__c);
  } else
    static_assert(false, "std::meta::wire_value: the type must be a wire "
                         "type or an arithmetic type");
}

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_WIRE_H
