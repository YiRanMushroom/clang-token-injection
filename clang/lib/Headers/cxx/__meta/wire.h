/*===---- __meta/wire.h - <meta>: values crossing to native code -----------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Native compile-time code (recon/spec/behavior.md 4.2): std::meta::wire<T>
 * says how a value of type T is copied between the compiler and native code;
 * what goes over is always a std::meta::wire_data (one arithmetic value, one
 * string, or a list of wire_data). wire_data is an ordinary type, used at
 * compile time by the compiler and at run time by the native code, which is
 * compiled by this compiler with this header.
 *
 * Between the two sides a wire_data travels as bytes (__wire_serialize /
 * __wire_parse below; the format is private to this header and the code the
 * compiler generates):
 *   'i' signed integer      8 bytes, little endian, two's complement
 *   'u' unsigned integer    8 bytes
 *   'f' floating value      two doubles hi, lo (8 bytes each, value hi + lo)
 *   's' string              8-byte length, then the bytes
 *   'l' list                8-byte count, then the elements
 */

#ifndef __CLANG_META_WIRE_H
#define __CLANG_META_WIRE_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/names.h>
#include <__meta/predicates.h>
#include <__meta/substitute.h>
#include <__meta/types.h>

#if __has_include(<string>) && __has_include(<vector>) &&                      \
    __has_include(<span>) && __has_include(<limits>)

#include <bit>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace std {
namespace meta {

/// A wrong use of a wire_data, or a value that cannot be represented.
class bad_wire
#if __CLANG_META_EXCEPTION_BASE
    : public ::std::exception
#endif
{
  ::std::string __what_;

public:
  constexpr explicit bad_wire(::std::string __w) : __what_(::std::move(__w)) {}
  constexpr const char *what() const noexcept
#if __CLANG_META_EXCEPTION_BASE
      override
#endif
  {
    return __what_.c_str();
  }
};

template <class _Tp>
concept __wire_arithmetic =
    is_arithmetic_v<_Tp> && same_as<_Tp, remove_cv_t<_Tp>>;

// What follows is instantiated only by the code that uses it (native code
// and the native calls), not by every user of <meta>: wire_data is a
// template, and so are the functions and specializations below, whose
// bodies name it through a dependent type. (Library templates named in the
// body of an ordinary inline function, or in a template's non-dependent
// code, are instantiated in every translation unit.)
template <class _Dp, class _Tp> struct __lazy {
  using type = _Tp;
};
template <class _Dp, class _Tp> using __lazy_t = typename __lazy<_Dp, _Tp>::type;

template <class _Dp = void> class __wire_data;
/// A value as it crosses between the program and native code (4.2).
using wire_data = __wire_data<>;

template <class _Dp> class __wire_data {
public:
  enum class __kind : unsigned char {
    __sint = 'i',
    __uint = 'u',
    __float = 'f',
    __str = 's',
    __lst = 'l'
  };

private:
  struct __node;
  __node *__p_ = nullptr;

  constexpr explicit __wire_data(__node *__p) : __p_(__p) {}
  constexpr static __node *__copy(const __node *__p);

  [[noreturn]] constexpr static void __fail(const char *__what) {
    throw bad_wire(__what);
  }

public:
  /// One arithmetic value.
  template <__wire_arithmetic _Tp> constexpr __wire_data(_Tp __v);
  /// One string.
  constexpr __wire_data(::std::string_view __s);
  /// A list.
  constexpr static __wire_data list(::std::span<const __wire_data> __l);
  constexpr static __wire_data list(initializer_list<__wire_data> __l) {
    return list(::std::span<const __wire_data>(__l.begin(), __l.size()));
  }

  constexpr __wire_data(const __wire_data &__o) : __p_(__copy(__o.__p_)) {}
  constexpr __wire_data(__wire_data &&__o) noexcept
      : __p_(::std::exchange(__o.__p_, nullptr)) {}
  constexpr __wire_data &operator=(const __wire_data &__o) {
    if (this != &__o) {
      __node *__n = __copy(__o.__p_);
      __destroy();
      __p_ = __n;
    }
    return *this;
  }
  constexpr __wire_data &operator=(__wire_data &&__o) noexcept {
    if (this != &__o) {
      __destroy();
      __p_ = ::std::exchange(__o.__p_, nullptr);
    }
    return *this;
  }
  constexpr ~__wire_data() { __destroy(); }

  /// The value as _Tp (arithmetic, exactly representable; or std::string).
  template <class _Tp> constexpr _Tp as() const;
  /// The length of the list.
  constexpr ::std::size_t size() const;
  /// An element of the list.
  constexpr __wire_data operator[](::std::size_t __i) const;

  // Not part of the interface: the compiler's generated code and the
  // library's own specializations use them.
  constexpr __kind __get_kind() const;
  constexpr void __serialize(::std::string &__output) const;
  constexpr static __wire_data __parse(const char *&__p, const char *__end);

private:
  constexpr void __destroy();
};

template <class _Dp> struct __wire_data<_Dp>::__node {
  __kind __k;
  long long __i = 0;
  unsigned long long __u = 0;
  long double __f = 0;
  ::std::string __s;
  ::std::vector<__wire_data> __l;
};

template <class _Dp>
constexpr typename __wire_data<_Dp>::__node *__wire_data<_Dp>::__copy(const __node *__p) {
  return __p ? new __node(*__p) : nullptr;
}

template <class _Dp>
constexpr void __wire_data<_Dp>::__destroy() {
  delete __p_;
  __p_ = nullptr;
}

template <class _Dp>
template <__wire_arithmetic _Tp>
constexpr __wire_data<_Dp>::__wire_data(_Tp __v) : __p_(new __node{}) {
  if constexpr (is_floating_point_v<_Tp>) {
    __p_->__k = __kind::__float;
    __p_->__f = static_cast<long double>(__v);
  } else if constexpr (is_same_v<_Tp, bool> || is_unsigned_v<_Tp>) {
    __p_->__k = __kind::__uint;
    __p_->__u = static_cast<unsigned long long>(__v);
  } else {
    __p_->__k = __kind::__sint;
    __p_->__i = static_cast<long long>(__v);
  }
}

template <class _Dp>
constexpr __wire_data<_Dp>::__wire_data(::std::string_view __s) : __p_(new __node{}) {
  __p_->__k = __kind::__str;
  __p_->__s.assign(__s.data(), __s.size());
}

template <class _Dp>
constexpr __wire_data<_Dp> __wire_data<_Dp>::list(::std::span<const __wire_data> __l) {
  __node *__n = new __node{};
  __n->__k = __kind::__lst;
  __n->__l.assign(__l.begin(), __l.end());
  return __wire_data(__n);
}

template <class _Dp>
constexpr typename __wire_data<_Dp>::__kind __wire_data<_Dp>::__get_kind() const {
  if (!__p_)
    __fail("std::meta::wire_data: use of a moved-from value");
  return __p_->__k;
}

template <class _Dp>
constexpr ::std::size_t __wire_data<_Dp>::size() const {
  if (__get_kind() != __kind::__lst)
    __fail("std::meta::wire_data::size: not a list");
  return __p_->__l.size();
}

template <class _Dp>
constexpr __wire_data<_Dp> __wire_data<_Dp>::operator[](::std::size_t __i) const {
  if (__get_kind() != __kind::__lst)
    __fail("std::meta::wire_data::operator[]: not a list");
  if (__i >= __p_->__l.size())
    __fail("std::meta::wire_data::operator[]: index out of range");
  return __p_->__l[__i];
}

// Whether the integer __v is a value of the integral type _Tp.
template <class _Tp, class _Up> constexpr bool __wire_in_range(_Up __v) {
  using _L = numeric_limits<_Tp>;
  if constexpr (is_signed_v<_Up>) {
    if (__v < 0)
      return is_signed_v<_Tp> &&
             static_cast<long long>(__v) >= static_cast<long long>((_L::min)());
    return static_cast<unsigned long long>(__v) <=
           static_cast<unsigned long long>((_L::max)());
  } else {
    return __v <= static_cast<unsigned long long>((_L::max)());
  }
}

// 2^__n as a long double (exact).
constexpr long double __wire_pow2(int __n) {
  long double __r = 1;
  for (int __i = 0; __i < __n; ++__i)
    __r *= 2;
  return __r;
}

template <class _Dp>
template <class _Tp> constexpr _Tp __wire_data<_Dp>::as() const {
  if constexpr (is_same_v<_Tp, ::std::string>) {
    if (__get_kind() != __kind::__str)
      __fail("std::meta::wire_data::as<std::string>: not a string");
    return __p_->__s;
  } else {
    static_assert(__wire_arithmetic<_Tp>,
                  "std::meta::wire_data::as<T>: T must be an arithmetic type "
                  "or std::string");
    constexpr const char *__no =
        "std::meta::wire_data::as<T>: the value cannot be represented "
        "exactly in T";
    switch (__get_kind()) {
    case __kind::__lst:
      __fail("std::meta::wire_data::as<T>: a list is not a value");
    case __kind::__str:
      __fail("std::meta::wire_data::as<T>: a string is not an arithmetic "
             "value");
    case __kind::__sint: {
      long long __v = __p_->__i;
      if constexpr (is_same_v<_Tp, bool>) {
        if (__v != 0 && __v != 1)
          __fail(__no);
        return __v == 1;
      } else if constexpr (is_integral_v<_Tp>) {
        if (!__wire_in_range<_Tp>(__v))
          __fail(__no);
        return static_cast<_Tp>(__v);
      } else {
        _Tp __t = static_cast<_Tp>(__v);
        // 2^63 cannot be converted back; no long long equals it.
        if (static_cast<long double>(__t) >= __wire_pow2(63) ||
            static_cast<long long>(__t) != __v)
          __fail(__no);
        return __t;
      }
    }
    case __kind::__uint: {
      unsigned long long __v = __p_->__u;
      if constexpr (is_same_v<_Tp, bool>) {
        if (__v > 1)
          __fail(__no);
        return __v == 1;
      } else if constexpr (is_integral_v<_Tp>) {
        if (!__wire_in_range<_Tp>(__v))
          __fail(__no);
        return static_cast<_Tp>(__v);
      } else {
        _Tp __t = static_cast<_Tp>(__v);
        if (static_cast<long double>(__t) >= __wire_pow2(64) ||
            static_cast<unsigned long long>(__t) != __v)
          __fail(__no);
        return __t;
      }
    }
    case __kind::__float: {
      long double __v = __p_->__f;
      if constexpr (is_floating_point_v<_Tp>) {
        _Tp __t = static_cast<_Tp>(__v);
        if (__v == __v && static_cast<long double>(__t) != __v)
          __fail(__no);
        return __t;
      } else {
        // An integral value in the range of _Tp (bool: 0 or 1).
        constexpr int __bits = is_same_v<_Tp, bool>
                                   ? 1
                                   : numeric_limits<_Tp>::digits;
        long double __lo =
            is_signed_v<_Tp> ? -__wire_pow2(__bits) : 0.0L;
        long double __hi = __wire_pow2(__bits);
        if (!(__v >= __lo && __v < __hi))
          __fail(__no);
        _Tp __t = static_cast<_Tp>(__v);
        if (static_cast<long double>(__t) != __v)
          __fail(__no);
        return __t;
      }
    }
    }
    __fail(__no);
  }
}

template <class _Sp>
constexpr void __wire_put8(_Sp &__output, unsigned long long __v) {
  for (int __i = 0; __i < 8; ++__i)
    __output.push_back(static_cast<char>((__v >> (8 * __i)) & 0xff));
}

constexpr unsigned long long __wire_get8(const char *&__p, const char *__end) {
  if (__end - __p < 8)
    throw bad_wire("std::meta::wire_data: truncated data");
  unsigned long long __v = 0;
  for (int __i = 0; __i < 8; ++__i)
    __v |= static_cast<unsigned long long>(
               static_cast<unsigned char>(__p[__i]))
           << (8 * __i);
  __p += 8;
  return __v;
}

// A long double crosses exactly: a class byte (0 finite, 1 infinity, 2 NaN;
// 0x80 when the sign is set), then for a finite value an exponent and the
// significand as an integer of up to 128 bits: v = (hi * 2^64 + lo) * 2^e.
// Every step below multiplies or divides by a power of two and is exact.
template <class _Sp>
constexpr void __wire_put_float(_Sp &__output, long double __v) {
  unsigned char __c = __builtin_signbit(__v) ? 0x80 : 0;
  if (__builtin_isnan(__v)) {
    __output.push_back(static_cast<char>(__c | 2));
    return;
  }
  if (__builtin_isinf(__v)) {
    __output.push_back(static_cast<char>(__c | 1));
    return;
  }
  __output.push_back(static_cast<char>(__c));
  long double __a = __c ? -__v : __v;
  long long __e = 0;
  unsigned long long __hi = 0, __lo = 0;
  if (__a != 0) {
    constexpr int __d = numeric_limits<long double>::digits;
    const long double __p64 = __wire_pow2(64);
    const long double __top = __wire_pow2(__d);
    const long double __bottom = __wire_pow2(__d - 1);
    while (__a >= __top * __p64) {
      __a /= __p64;
      __e += 64;
    }
    while (__a >= __top) {
      __a /= 2;
      ++__e;
    }
    while (__a * __p64 < __bottom) {
      __a *= __p64;
      __e -= 64;
    }
    while (__a < __bottom) {
      __a *= 2;
      --__e;
    }
    // __a is now an integer below 2^digits.
    long double __h = static_cast<long double>(
        static_cast<unsigned long long>(__a / __p64));
    __hi = static_cast<unsigned long long>(__h);
    __lo = static_cast<unsigned long long>(__a - __h * __p64);
  }
  __wire_put8(__output, static_cast<unsigned long long>(__e));
  __wire_put8(__output, __hi);
  __wire_put8(__output, __lo);
}

constexpr long double __wire_get_float(const char *&__p, const char *__end) {
  if (__p == __end)
    throw bad_wire("std::meta::wire_data: truncated data");
  unsigned char __c = static_cast<unsigned char>(*__p++);
  bool __neg = __c & 0x80;
  long double __a;
  switch (__c & 0x7f) {
  case 1:
    __a = numeric_limits<long double>::infinity();
    break;
  case 2:
    __a = numeric_limits<long double>::quiet_NaN();
    break;
  case 0: {
    long long __e = static_cast<long long>(__wire_get8(__p, __end));
    unsigned long long __hi = __wire_get8(__p, __end);
    unsigned long long __lo = __wire_get8(__p, __end);
    if (__e > 20000 || __e < -20000)
      throw bad_wire("std::meta::wire_data: malformed data");
    const long double __p64 = __wire_pow2(64);
    __a = static_cast<long double>(__hi) * __p64 +
          static_cast<long double>(__lo);
    for (; __e >= 64; __e -= 64)
      __a *= __p64;
    for (; __e > 0; --__e)
      __a *= 2;
    for (; __e <= -64; __e += 64)
      __a /= __p64;
    for (; __e < 0; ++__e)
      __a /= 2;
    break;
  }
  default:
    throw bad_wire("std::meta::wire_data: malformed data");
  }
  return __neg ? -__a : __a;
}

template <class _Dp>
constexpr void __wire_data<_Dp>::__serialize(::std::string &__output) const {
  __kind __k = __get_kind();
  __output.push_back(static_cast<char>(__k));
  switch (__k) {
  case __kind::__sint:
    __wire_put8(__output, static_cast<unsigned long long>(__p_->__i));
    break;
  case __kind::__uint:
    __wire_put8(__output, __p_->__u);
    break;
  case __kind::__float:
    __wire_put_float(__output, __p_->__f);
    break;
  case __kind::__str:
    __wire_put8(__output, __p_->__s.size());
    __output.append(__p_->__s);
    break;
  case __kind::__lst:
    __wire_put8(__output, __p_->__l.size());
    for (const __wire_data &__e : __p_->__l)
      __e.__serialize(__output);
    break;
  }
}

template <class _Dp>
constexpr __wire_data<_Dp> __wire_data<_Dp>::__parse(const char *&__p, const char *__end) {
  if (__p == __end)
    __fail("std::meta::wire_data: truncated data");
  __node *__n = new __node{};
  __wire_data __r(__n);
  __n->__k = static_cast<__kind>(*__p++);
  switch (__n->__k) {
  case __kind::__sint:
    __n->__i = static_cast<long long>(__wire_get8(__p, __end));
    break;
  case __kind::__uint:
    __n->__u = __wire_get8(__p, __end);
    break;
  case __kind::__float:
    __n->__f = __wire_get_float(__p, __end);
    break;
  case __kind::__str: {
    unsigned long long __len = __wire_get8(__p, __end);
    if (static_cast<unsigned long long>(__end - __p) < __len)
      __fail("std::meta::wire_data: truncated data");
    __n->__s.assign(__p, __len);
    __p += __len;
    break;
  }
  case __kind::__lst: {
    unsigned long long __len = __wire_get8(__p, __end);
    for (unsigned long long __i = 0; __i < __len; ++__i)
      __n->__l.push_back(__parse(__p, __end));
    break;
  }
  default:
    __fail("std::meta::wire_data: malformed data");
  }
  return __r;
}

/// How a value of type _Tp is copied across; not defined: _Tp cannot cross.
template <class _Tp> struct wire;

/// Whether _Tp crosses: wire<_Tp> is defined and has to and from.
template <class _Tp>
concept __wire_crosses = requires(const _Tp &__t, const wire_data &__d) {
  { wire<_Tp>::to(__t) } -> same_as<wire_data>;
  { wire<_Tp>::from(__d) } -> same_as<_Tp>;
};

/// Whether a _Tp can be sent: wire<_Tp> has to (from is not needed when the
/// native code reads it as another type, translate_wire).
template <class _Tp>
concept __wire_sendable = requires(const _Tp &__t) {
  { wire<_Tp>::to(__t) } -> same_as<wire_data>;
};

/// The type the native code reads a _Tp as, for a _Tp that can be written
/// (wire<_Tp>::to) but not read back as itself (recon/spec/behavior.md 4.2);
/// not defined: _Tp is not translated.
template <class _Tp> struct translate_wire;

template <class _Tp>
concept __wire_translated = requires { typename translate_wire<_Tp>::type; };

/// What the native code has for _Tp, as seen here: _Tp if it crosses, else
/// translate_wire<_Tp>::type if there is one, else _Tp (which then cannot
/// cross). The compiler spells the native call with it.
template <class _Tp> struct __native_translation {
  using type = _Tp;
};
template <class _Tp>
  requires(!__wire_crosses<_Tp> && __wire_translated<_Tp>)
struct __native_translation<_Tp> {
  using type = typename translate_wire<_Tp>::type;
};

// Whether _Tp is a specialization of the class template std::NAME (inline
// and implementation namespaces such as std::__cxx11 skipped).
template <class _Tp> consteval bool __wire_is_std(string_view __name) {
  info __t = dealias(^^_Tp);
  if (!has_template_arguments(__t))
    return false;
  info __tmpl = template_of(__t);
  if (!has_identifier(__tmpl) || identifier_of(__tmpl) != __name)
    return false;
  info __p = parent_of(__tmpl);
  while (is_namespace(__p) && has_identifier(__p) &&
         identifier_of(__p).starts_with("__"))
    __p = parent_of(__p);
  return __p == ^^::std;
}

template <class _Tp>
concept __wire_object = same_as<_Tp, remove_cvref_t<_Tp>>;

// The arithmetic types.
template <__wire_arithmetic _Tp> struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) { return __lazy_t<_Tp, wire_data>(__v); }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    return __d.template as<_Tp>();
  }
};

// The enumeration types, as the value of the underlying type.
template <class _Tp>
  requires is_enum_v<_Tp> && __wire_object<_Tp>
struct wire<_Tp> {
  using __u = underlying_type_t<_Tp>;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    return __lazy_t<_Tp, wire_data>(static_cast<__u>(__v));
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    return static_cast<_Tp>(__d.template as<__u>());
  }
};

template <class _Tp>
  requires same_as<_Tp, ::std::string>
struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(const ::std::string &__s) {
    return __lazy_t<_Tp, wire_data>(::std::string_view(__s));
  }
  static constexpr ::std::string from(const __lazy_t<_Tp, wire_data> &__d) {
    return __d.template as<::std::string>();
  }
};

// The views (4.2): written as what they show, read in the native code as
// std::string and std::vector; never read back as themselves.
template <class _Tp>
  requires same_as<_Tp, ::std::string_view>
struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(const ::std::string_view &__s) {
    return __lazy_t<_Tp, wire_data>(__s);
  }
};
template <> struct translate_wire<::std::string_view> {
  using type = ::std::string;
};

template <class _Tp, ::std::size_t _Ext>
  requires __wire_sendable<remove_cv_t<_Tp>>
struct wire<::std::span<_Tp, _Ext>> {
  static constexpr __lazy_t<_Tp, wire_data> to(const ::std::span<_Tp, _Ext> &__v) {
    ::std::vector<__lazy_t<_Tp, wire_data>> __l;
    for (const auto &__x : __v)
      __l.push_back(wire<remove_cv_t<_Tp>>::to(__x));
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
};
template <class _Tp, ::std::size_t _Ext>
struct translate_wire<::std::span<_Tp, _Ext>> {
  using type = ::std::vector<remove_cv_t<_Tp>>;
};

// Every element of a list, rebuilt.
template <class _Tp>
constexpr void __wire_check_size(const __lazy_t<_Tp, wire_data> &__d, ::std::size_t __n) {
  if (__d.size() != __n)
    throw bad_wire(::std::string("std::meta::wire<") +
                   ::std::string(display_string_of(^^_Tp)) +
                   ">::from: a list of the wrong length");
}

// std::pair and std::tuple: a list of the elements.
template <class _Tp>
  requires __wire_object<_Tp> &&
           (__wire_is_std<_Tp>("pair") || __wire_is_std<_Tp>("tuple"))
struct wire<_Tp> {
  static constexpr bool __ok = []<::std::size_t... _Is>(
                                   index_sequence<_Is...>) {
    return (__wire_crosses<tuple_element_t<_Is, _Tp>> && ...);
  }(make_index_sequence<tuple_size_v<_Tp>>());

  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v)
    requires __ok
  {
    return [&]<::std::size_t... _Is>(index_sequence<_Is...>) {
      ::std::vector<__lazy_t<_Tp, wire_data>> __l;
      (__l.push_back(wire<tuple_element_t<_Is, _Tp>>::to(get<_Is>(__v))), ...);
      return __lazy_t<_Tp, wire_data>::list(__l);
    }(make_index_sequence<tuple_size_v<_Tp>>());
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d)
    requires __ok
  {
    __wire_check_size<_Tp>(__d, tuple_size_v<_Tp>);
    return [&]<::std::size_t... _Is>(index_sequence<_Is...>) {
      return _Tp(wire<tuple_element_t<_Is, _Tp>>::from(__d[_Is])...);
    }(make_index_sequence<tuple_size_v<_Tp>>());
  }
};

// std::optional: a list of no element or one.
template <class _Tp>
  requires __wire_object<_Tp> && (__wire_is_std<_Tp>("optional")) &&
           __wire_crosses<typename _Tp::value_type>
struct wire<_Tp> {
  using __e = typename _Tp::value_type;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    if (!__v)
      return __lazy_t<_Tp, wire_data>::list({});
    __lazy_t<_Tp, wire_data> __x = wire<__e>::to(*__v);
    return __lazy_t<_Tp, wire_data>::list(::std::span<const __lazy_t<_Tp, wire_data>>(&__x, 1));
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    if (__d.size() == 0)
      return _Tp();
    __wire_check_size<_Tp>(__d, 1);
    return _Tp(wire<__e>::from(__d[0]));
  }
};

// std::expected<T, E>: the list {true, value} or {false, error}.
template <class _Tp>
  requires __wire_object<_Tp> && (__wire_is_std<_Tp>("expected")) &&
           __wire_crosses<typename _Tp::value_type> &&
           __wire_crosses<typename _Tp::error_type>
struct wire<_Tp> {
  using __v = typename _Tp::value_type;
  using __e = typename _Tp::error_type;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__x) {
    __lazy_t<_Tp, wire_data> __l[] = {__lazy_t<_Tp, wire_data>(__x.has_value()),
                       __x.has_value() ? wire<__v>::to(*__x)
                                       : wire<__e>::to(__x.error())};
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    __wire_check_size<_Tp>(__d, 2);
    if (__d[0].template as<bool>())
      return _Tp(wire<__v>::from(__d[1]));
    return _Tp(typename _Tp::unexpected_type(wire<__e>::from(__d[1])));
  }
};

// std::array: a list of exactly N elements.
template <class _Tp>
  requires __wire_object<_Tp> && (__wire_is_std<_Tp>("array")) &&
           __wire_crosses<typename _Tp::value_type>
struct wire<_Tp> {
  using __e = typename _Tp::value_type;
  static constexpr ::std::size_t __n = tuple_size_v<_Tp>;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    ::std::vector<__lazy_t<_Tp, wire_data>> __l;
    for (const __e &__x : __v)
      __l.push_back(wire<__e>::to(__x));
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    __wire_check_size<_Tp>(__d, __n);
    return [&]<::std::size_t... _Is>(index_sequence<_Is...>) {
      return _Tp{wire<__e>::from(__d[_Is])...};
    }(make_index_sequence<__n>());
  }
};

// The other standard containers: a list of the elements (for a map, each
// element is the list {key, value}).
template <class _Tp>
consteval bool __wire_is_std_container() {
  for (string_view __n :
       {"vector", "deque", "list", "forward_list", "set", "multiset",
        "unordered_set", "unordered_multiset", "map", "multimap",
        "unordered_map", "unordered_multimap"})
    if (__wire_is_std<_Tp>(__n))
      return true;
  return false;
}

template <class _Tp> struct __wire_element {
  using type = typename _Tp::value_type;
};
template <class _Tp>
  requires requires { typename _Tp::mapped_type; }
struct __wire_element<_Tp> {
  using type =
      pair<typename _Tp::key_type, typename _Tp::mapped_type>;
};

template <class _Tp>
  requires __wire_object<_Tp> && (__wire_is_std_container<_Tp>()) &&
           __wire_crosses<typename __wire_element<_Tp>::type>
struct wire<_Tp> {
  using __e = typename __wire_element<_Tp>::type;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    ::std::vector<__lazy_t<_Tp, wire_data>> __l;
    for (const auto &__x : __v)
      __l.push_back(wire<__e>::to(__e(__x)));
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    ::std::vector<__e> __l;
    for (::std::size_t __i = 0, __n = __d.size(); __i != __n; ++__i)
      __l.push_back(wire<__e>::from(__d[__i]));
    return _Tp(__l.begin(), __l.end());
  }
};

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_WIRE_H
