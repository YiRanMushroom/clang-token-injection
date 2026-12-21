/*===---- __meta/structural.h - <meta>: structural_interface ---------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_STRUCTURAL_H
#define __CLANG_META_STRUCTURAL_H

#include <__meta/core.h>
#include <__meta/access.h>
#include <__meta/define.h>
#include <__meta/names.h>
#include <__meta/substitute.h>
#include <__meta/types.h>

// Template arguments of types that are not structural. The primary template
// std::meta::structural_interface is declared in <__meta/core.h>. The
// library's specializations: basic_string_view and span<const T> by their
// contents (in static storage, where equal contents are the same object),
// tuple by its elements, access_context.

#if __has_include(<ranges>) && __has_include(<vector>) &&                      \
    __has_include(<array>) && __has_include(<span>) &&                         \
    __has_include(<string>) && __has_include(<string_view>) &&                 \
    __has_include(<tuple>) && __has_include(<utility>)
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace std {
namespace meta {

namespace __structural {

// The structural representation of a basic_string_view: its characters, in
// static storage, and their number.
template <class _CharT> struct __string_rep {
  const _CharT *__data;
  __SIZE_TYPE__ __size;
};

// The structural representation of a span<const T>: its elements, in static
// storage, and their number.
template <class _Tp> struct __array_rep {
  const _Tp *__data;
  __SIZE_TYPE__ __size;
};

// The structural representation of a tuple: its elements, head first.
template <class... _Ts> struct __tuple_rep;
template <> struct __tuple_rep<> {};
template <class _T0, class... _Ts> struct __tuple_rep<_T0, _Ts...> {
  _T0 __head;
  __tuple_rep<_Ts...> __tail;
};

// The __tuple_rep of the elements, and element _Ip of one.
constexpr __tuple_rep<> __make_tuple_rep() { return {}; }
template <class _T0, class... _Ts>
constexpr __tuple_rep<_T0, _Ts...> __make_tuple_rep(const _T0 &__h,
                                                    const _Ts &...__t) {
  return {__h, __structural::__make_tuple_rep(__t...)};
}

template <__SIZE_TYPE__ _Ip, class _T0, class... _Ts>
constexpr const auto &__tuple_rep_get(const __tuple_rep<_T0, _Ts...> &__r) {
  if constexpr (_Ip == 0)
    return __r.__head;
  else
    return __structural::__tuple_rep_get<_Ip - 1>(__r.__tail);
}

// The structural representation of an access_context.
struct __access_rep {
  info __scope;
  info __designating_class;
};

// A character as it is written in a string literal.
template <class _CharT> constexpr void __append_char(string &__s, _CharT __c) {
  auto __v = static_cast<unsigned long long>(__c);
  if (__c == _CharT('"') || __c == _CharT('\\')) {
    __s += '\\';
    __s += static_cast<char>(__v);
  } else if (__c == _CharT('\n')) {
    __s += "\\n";
  } else if (__v >= 0x20 && __v < 0x7f) {
    __s += static_cast<char>(__v);
  } else {
    const char *__digits = "0123456789abcdef";
    string __hex;
    do {
      __hex.insert(__hex.begin(), __digits[__v % 16]);
      __v /= 16;
    } while (__v);
    __s += "\\x{";
    __s += __hex;
    __s += '}';
  }
}

// Characters printed as themselves (printable ASCII but '"' and '\\').
template <class _CharT>
constexpr void __append_plain(string &__s, const _CharT *__p,
                              __SIZE_TYPE__ __n) {
  if constexpr (is_same_v<_CharT, char>)
    __s.append(__p, __n);
  else
    for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i)
      __s += static_cast<char>(__p[__i]);
}

// How the compiler prints the value __v as a template argument.
template <class _Tp> consteval string __display_value(const _Tp &__v) {
  return string(meta::display_string_of(meta::reflect_constant(__v)));
}

} // namespace __structural

template <class _CharT, class _Traits>
struct structural_interface<basic_string_view<_CharT, _Traits>> {
  static consteval __structural::__string_rep<_CharT>
  to_structural(basic_string_view<_CharT, _Traits> __s) {
    return {std::define_static_string(__s), __s.size()};
  }
  static constexpr basic_string_view<_CharT, _Traits>
  from_structural(__structural::__string_rep<_CharT> __r) {
    return basic_string_view<_CharT, _Traits>(__r.__data, __r.__size);
  }
  static consteval string display(basic_string_view<_CharT, _Traits> __s) {
    // Runs of characters printed as themselves are appended at once.
    string __res;
    __res.reserve(__s.size() + 2);
    __res += '"';
    const _CharT *__p = __s.data();
    __SIZE_TYPE__ __n = __s.size(), __run = 0;
    for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i) {
      _CharT __c = __p[__i];
      auto __v = static_cast<unsigned long long>(__c);
      if (__v >= 0x20 && __v < 0x7f && __c != _CharT('"') &&
          __c != _CharT('\\'))
        continue;
      __structural::__append_plain(__res, __p + __run, __i - __run);
      __structural::__append_char(__res, __c);
      __run = __i + 1;
    }
    __structural::__append_plain(__res, __p + __run, __n - __run);
    __res += '"';
    return __res;
  }
};

template <class _Tp, __SIZE_TYPE__ _Ext>
  requires(meta::is_structural_type(^^_Tp))
struct structural_interface<span<const _Tp, _Ext>> {
  static consteval __structural::__array_rep<_Tp>
  to_structural(span<const _Tp, _Ext> __s) {
    span<const _Tp> __a = std::define_static_array(__s);
    return {__a.data(), __a.size()};
  }
  static constexpr span<const _Tp, _Ext>
  from_structural(__structural::__array_rep<_Tp> __r) {
    return span<const _Tp, _Ext>(__r.__data, __r.__size);
  }
  static consteval string display(span<const _Tp, _Ext> __s) {
    string __res = "{";
    for (__SIZE_TYPE__ __i = 0; __i != __s.size(); ++__i) {
      if (__i)
        __res += ", ";
      __res += __structural::__display_value(__s[__i]);
    }
    __res += '}';
    return __res;
  }
};

template <class... _Ts>
  requires(meta::is_structural_type(^^_Ts) && ...)
struct structural_interface<tuple<_Ts...>> {
  static constexpr __structural::__tuple_rep<_Ts...>
  to_structural(const tuple<_Ts...> &__t) {
    return [&]<__SIZE_TYPE__... _Is>(index_sequence<_Is...>) {
      return __structural::__make_tuple_rep(std::get<_Is>(__t)...);
    }(index_sequence_for<_Ts...>());
  }
  static constexpr tuple<_Ts...>
  from_structural(const __structural::__tuple_rep<_Ts...> &__r) {
    return [&]<__SIZE_TYPE__... _Is>(index_sequence<_Is...>) {
      return tuple<_Ts...>(__structural::__tuple_rep_get<_Is>(__r)...);
    }(index_sequence_for<_Ts...>());
  }
  static consteval string display(const tuple<_Ts...> &__t) {
    string __res = "{";
    [&]<__SIZE_TYPE__... _Is>(index_sequence<_Is...>) {
      ((__res += (_Is ? ", " : ""),
        __res += __structural::__display_value(std::get<_Is>(__t))),
       ...);
    }(index_sequence_for<_Ts...>());
    __res += '}';
    return __res;
  }
};

template <> struct structural_interface<access_context> {
  static consteval __structural::__access_rep
  to_structural(const access_context &__c) {
    return {__c.scope(), __c.designating_class()};
  }
  static consteval access_context
  from_structural(__structural::__access_rep __r) {
    return access_context(__r.__scope, __r.__designating_class);
  }
  static consteval string display(const access_context &__c) {
    string __res = "access_context{";
    if (__c.scope() != info()) {
      __res += meta::display_string_of(__c.scope());
      if (__c.designating_class() != info()) {
        __res += ", ";
        __res += meta::display_string_of(__c.designating_class());
      }
    }
    __res += '}';
    return __res;
  }
};

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_STRUCTURAL_H
