/*===---- __meta/wire.h - <meta>: values crossing to native code -----------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Native compile-time code: std::meta::wire<T>
 * says how a value of type T is copied between the compiler and native code;
 * what goes over is always a std::meta::wire_data (one arithmetic value, one
 * string, or a list of wire_data). wire_data is an ordinary type, used at
 * compile time by the compiler and at run time by the native code, which is
 * compiled by this compiler with this header.
 *
 * A wire_data is one block of memory holding its encoded bytes: raw memory
 * (std::meta::raw) in constant evaluation, the heap in native code. Each
 * scalar is one store, a list copies its elements' bytes,
 * and a native call is given the block's address and length; in process the
 * native side reads it in place. The format is private to this header, the
 * code the compiler generates and the compiler (SemaNativeQuery.cpp):
 *   'i' signed integer      8 bytes, two's complement
 *   'u' unsigned integer    8 bytes
 *   'I' wider integer       a sign byte (1 negative), an 8-byte count n,
 *                           then the magnitude in n 8-byte words, least
 *                           significant first: an integer 'i' and 'u'
 *                           cannot hold, of any width (a _BitInt)
 *   'f' floating value      a class byte (0 finite, 1 infinity, 2 NaN; 0x80
 *                           the sign), then for a finite value an 8-byte
 *                           exponent e and a 16-byte significand m, high half
 *                           first: the value is m * 2^e, exactly, whatever
 *                           floating-point type it came from
 *   's' string              8-byte length, then the bytes
 *   'l' list                8-byte count, then the elements
 *   'a' list of numbers     the element class ('i' signed, 'u' unsigned, 'b'
 *                           bool, 'f' floating), its size (1, 2, 4 or 8), an
 *                           8-byte count, then the values as they are in
 *                           memory: a vector, array or span of numbers, in one
 *                           copy each way (std::meta::raw::store_range and
 *                           load_range)
 * 8-byte numbers are little endian: the byte order of every host the compiler
 * runs on, which raw memory and native code use.
 */

#ifndef __CLANG_META_WIRE_H
#define __CLANG_META_WIRE_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/names.h>
#include <__meta/predicates.h>
#include <__meta/substitute.h>
#include <__meta/types.h>
#include <__meta/raw.h>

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

// The 128-bit unsigned integer the wire computes in: unsigned _BitInt(128)
// on a target without __int128 (i686, armv7), whose programs have no
// __int128 values to encode.
#ifdef __SIZEOF_INT128__
using __wire_u128 = unsigned __int128;
#else
using __wire_u128 = unsigned _BitInt(128);
#endif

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

// The arithmetic types are the compiler's (__is_arithmetic and the other
// built-in traits below), not the library's: the library's traits leave out
// some of them, and which ones depends on the library and the language mode
// (__int128 outside GNU modes in libstdc++, _Float16, __bf16, __float128).
template <class _Tp>
concept __wire_arithmetic =
    __is_arithmetic(_Tp) && same_as<_Tp, remove_cv_t<_Tp>>;

// What follows is instantiated only by the code that uses it (native code
// and the native calls), not by every user of <meta>: wire_data is a
// template, and so are the functions and specializations below, whose
// bodies name it through a dependent type. (Library templates named in the
// body of an ordinary inline function, or in a template's non-dependent
// code, are instantiated in every translation unit.)
template <class _Dp, class _Tp> struct __lazy {
  using type = _Tp;
};
template <class _Dp, class _Tp>
using __lazy_t = typename __lazy<_Dp, _Tp>::type;

// 2^__n in the floating-point type _Tp: exact, or an infinity or zero.
template <class _Tp> constexpr _Tp __wire_pow2(int __n) {
  _Tp __r = 1;
  for (; __n > 0; --__n)
    __r *= 2;
  for (; __n < 0; ++__n)
    __r /= 2;
  return __r;
}
// The bits in the significand of the floating-point type _Tp.
template <class _Tp>
constexpr int __wire_digits = [] {
  _Tp __p = 1;
  int __d = 0;
  while (static_cast<_Tp>(__p + 1) - __p == 1) {
    __p *= 2;
    ++__d;
  }
  return __d;
}();
// The step (a power of two, at most 2^64) by which a value of _Tp is scaled:
// one that keeps 2^digits * step finite.
template <class _Tp>
constexpr int __wire_step = [] {
  int __k = 64;
  while (__k > 1 &&
         __builtin_isinf(__wire_pow2<_Tp>(__wire_digits<_Tp> + __k)))
    __k /= 2;
  return __k;
}();

// A number as it crosses: (-1)^__neg * __m * 2^__e (__cls 0), an infinity
// (1), a NaN (2), or (3) an integer whose odd part is wider than 128 bits (an
// 'I' value only a _BitInt wider than 128 bits holds; as<T> reads it from
// the words). __canonical makes __m odd (0 with __e 0), so that equal values
// compare equal whatever type they came from.
struct __wire_number {
  unsigned char __cls = 0;
  bool __neg = false;
  __wire_u128 __m = 0;
  long long __e = 0;
  constexpr void __canonical() {
    if (__m == 0) {
      __e = 0;
    } else {
      int __z = __builtin_ctzg(__m);
      __m >>= __z;
      __e += __z;
    }
  }
  constexpr bool operator==(const __wire_number &) const = default;
};

// The width of a bit-precise integer type (a _BitInt wider than 128 bits
// crosses through the unsigned type of its width, word by word).
template <class> constexpr int __wire_bitint_width = 0;
template <unsigned _Np> constexpr int __wire_bitint_width<_BitInt(_Np)> = _Np;
template <unsigned _Np>
constexpr int __wire_bitint_width<unsigned _BitInt(_Np)> = _Np;

// Conversions between a floating value and 128 bits made of 64-bit halves:
// a direct one is a compiler-rt call (__fixunssfti, __floatuntidf, ...) that
// an MSVC link does not have. __x is an integer below 2^digits.
template <class _Tp> constexpr __wire_u128 __wire_u128_of(_Tp __x) {
  if constexpr (__wire_digits<_Tp> <= 64) {
    return static_cast<unsigned long long>(__x);
  } else {
    const _Tp __p64 = __wire_pow2<_Tp>(64);
    unsigned long long __hi = static_cast<unsigned long long>(__x / __p64);
    unsigned long long __lo =
        static_cast<unsigned long long>(__x - static_cast<_Tp>(__hi) * __p64);
    return static_cast<__wire_u128>(__hi) << 64 | __lo;
  }
}
// The value of __m in _Tp, rounded twice when it does not fit (the decoder
// checks that the value it makes encodes as what it read).
template <class _Tp> constexpr _Tp __wire_float_of(__wire_u128 __m) {
  unsigned long long __hi = static_cast<unsigned long long>(__m >> 64);
  _Tp __t = static_cast<_Tp>(static_cast<unsigned long long>(__m));
  // Only then 2^64, which _Float16 does not hold.
  if (__hi)
    __t += static_cast<_Tp>(__hi) * __wire_pow2<_Tp>(64);
  return __t;
}

// The number __v is: a floating value with its significand an integer below
// 2^digits (every step multiplies or divides by a power of two and is exact);
// an integer of at most 128 bits as it is.
template <class _Tp> constexpr __wire_number __wire_number_of(_Tp __v) {
  __wire_number __n;
  if constexpr (__is_floating_point(_Tp)) {
    __n.__neg = __builtin_signbit(__v);
    if (__builtin_isnan(__v)) {
      __n.__cls = 2;
      return __n;
    }
    if (__builtin_isinf(__v)) {
      __n.__cls = 1;
      return __n;
    }
    _Tp __x = __n.__neg ? -__v : __v;
    if (__x != 0) {
      constexpr int __d = __wire_digits<_Tp>, __k = __wire_step<_Tp>;
      const _Tp __pk = __wire_pow2<_Tp>(__k);
      const _Tp __top = __wire_pow2<_Tp>(__d);
      const _Tp __bottom = __wire_pow2<_Tp>(__d - 1);
      for (; __x >= __top * __pk; __n.__e += __k)
        __x /= __pk;
      for (; __x >= __top; ++__n.__e)
        __x /= 2;
      for (; __x * __pk < __bottom; __n.__e -= __k)
        __x *= __pk;
      for (; __x < __bottom; --__n.__e)
        __x *= 2;
      __n.__m = __wire_u128_of(__x);
    }
  } else {
    if constexpr (__is_signed(_Tp))
      __n.__neg = __v < 0;
    __n.__m = static_cast<__wire_u128>(__v);
    if (__n.__neg)
      __n.__m = -__n.__m;
  }
  return __n;
}

// The little-endian 8-byte number at __p, which advances past it; a bad_wire
// if fewer than 8 bytes are left before __end.
constexpr unsigned long long __wire_read64(const char *&__p,
                                           const char *__end) {
  if (__end - __p < 8)
    throw bad_wire("the wire data is truncated");
  unsigned long long __v = 0;
  for (int __i = 0; __i < 8; ++__i)
    __v |= static_cast<unsigned long long>(
               static_cast<unsigned char>(__p[__i]))
           << (8 * __i);
  __p += 8;
  return __v;
}

// The memory of a wire_data: one block holding its encoded bytes. In
// constant evaluation it is raw memory (the std::meta::raw builtins, called
// directly), at run time (native code) the heap. Either way an address is an
// integer, and the compiler and native code read a block in place.
using __wire_address = unsigned long long;

// Native code: the pointer an address holds.
inline void *__wire_ptr(__wire_address __a) {
  return reinterpret_cast<void *>(static_cast<__UINTPTR_TYPE__>(__a));
}
constexpr __wire_address __wire_alloc(::std::size_t __n) {
  if consteval {
    return __builtin_meta_raw_alloc(__n);
  } else {
    return reinterpret_cast<__UINTPTR_TYPE__>(::operator new(__n ? __n : 1));
  }
}
constexpr void __wire_free(__wire_address __a) {
  if consteval {
    __builtin_meta_raw_free(__a);
  } else {
    ::operator delete(__wire_ptr(__a));
  }
}
constexpr unsigned char __wire_load8(__wire_address __a) {
  if consteval {
    return __builtin_meta_raw_load8(__a);
  } else {
    return *static_cast<const unsigned char *>(__wire_ptr(__a));
  }
}
constexpr unsigned long long __wire_load64(__wire_address __a) {
  if consteval {
    return __builtin_meta_raw_load64(__a);
  } else {
    unsigned long long __v;
    __builtin_memcpy(&__v, __wire_ptr(__a), 8);
    return __v;
  }
}
constexpr void __wire_store8(__wire_address __a, unsigned char __v) {
  if consteval {
    __builtin_meta_raw_store8(__a, __v);
  } else {
    *static_cast<unsigned char *>(__wire_ptr(__a)) = __v;
  }
}
constexpr void __wire_store64(__wire_address __a, unsigned long long __v) {
  if consteval {
    __builtin_meta_raw_store64(__a, __v);
  } else {
    __builtin_memcpy(__wire_ptr(__a), &__v, 8);
  }
}
constexpr void __wire_copy(__wire_address __d, __wire_address __s,
                           ::std::size_t __n) {
  if consteval {
    __builtin_meta_raw_copy(__d, __s, __n);
  } else {
    __builtin_memmove(__wire_ptr(__d), __wire_ptr(__s), __n);
  }
}
/// __n bytes (1, 2, 4 or 8) at __a, as an unsigned integer.
constexpr unsigned long long __wire_load_n(__wire_address __a,
                                           unsigned __n) {
  if consteval {
    switch (__n) {
    case 1:
      return __builtin_meta_raw_load8(__a);
    case 2:
      return __builtin_meta_raw_load16(__a);
    case 4:
      return __builtin_meta_raw_load32(__a);
    default:
      return __builtin_meta_raw_load64(__a);
    }
  } else {
    unsigned long long __v = 0;
    __builtin_memcpy(&__v, __wire_ptr(__a), __n);
    return __v;
  }
}
/// The __n values [__f, __f + __n) to __d as they are in memory, and back:
/// one call (std::meta::raw::store_range / load_range) in constant
/// evaluation.
template <class _Tp>
constexpr void __wire_store_range(__wire_address __d, const _Tp *__f,
                                  ::std::size_t __n) {
  if consteval {
    __builtin_meta_raw_store_range(__d, __f, __n);
  } else {
    __builtin_memcpy(__wire_ptr(__d), __f, __n * sizeof(_Tp));
  }
}
template <class _Tp>
constexpr void __wire_load_range(_Tp *__f, __wire_address __s,
                                 ::std::size_t __n) {
  if consteval {
    __builtin_meta_raw_load_range(__f, __s, __n);
  } else {
    __builtin_memcpy(__f, __wire_ptr(__s), __n * sizeof(_Tp));
  }
}

// The value bits of the integral type _Tp, not bool, of at most 16 bytes (the
// sign bit included): found by conversion, which is modular, since a
// bit-precise integer can be narrower than its storage.
template <class _Tp>
constexpr int __wire_width = [] {
  int __k = 0;
  while (__k < 128 &&
         static_cast<_Tp>(static_cast<__wire_u128>(1) << __k) > 0)
    ++__k;
  return __is_signed(_Tp) ? __k + 1 : __k;
}();
// The largest value of _Tp (as __wire_width).
template <class _Tp>
constexpr __wire_u128 __wire_max =
    __wire_width<_Tp> - __is_signed(_Tp) == 128
        ? ~static_cast<__wire_u128>(0)
        : (static_cast<__wire_u128>(1)
           << (__wire_width<_Tp> - __is_signed(_Tp))) -
              1;
// Whether the integral type _Tp is 1, 2, 4 or 8 bytes with no padding bits.
template <class _Tp> constexpr bool __wire_full_width() {
  if constexpr (sizeof(_Tp) != 1 && sizeof(_Tp) != 2 && sizeof(_Tp) != 4 &&
                sizeof(_Tp) != 8)
    return false;
  else if constexpr (__is_same(_Tp, bool))
    return true;
  else
    return __wire_width<_Tp> == 8 * sizeof(_Tp);
}
// The element types a list stores as they are in memory (format 'a' below):
// integers, bool, characters, enumerations, float and double.
template <class _Tp>
concept __wire_packable =
    same_as<_Tp, remove_cv_t<_Tp>> &&
    ((__is_integral(_Tp) && __wire_full_width<_Tp>()) ||
     (is_enum_v<_Tp> && __wire_arithmetic<underlying_type_t<_Tp>> &&
      (sizeof(_Tp) == 1 || sizeof(_Tp) == 2 || sizeof(_Tp) == 4 ||
       sizeof(_Tp) == 8)) ||
     same_as<_Tp, float> || same_as<_Tp, double>);
// The element class of a packed list: 'i' signed, 'u' unsigned, 'b' bool,
// 'f' floating point.
template <class _Tp> constexpr unsigned char __wire_class() {
  if constexpr (is_enum_v<_Tp>)
    return __wire_class<underlying_type_t<_Tp>>();
  else if constexpr (is_same_v<_Tp, bool>)
    return 'b';
  else if constexpr (is_floating_point_v<_Tp>)
    return 'f';
  else if constexpr (is_unsigned_v<_Tp>)
    return 'u';
  else
    return 'i';
}

/// Copies [__p, __p + __n) (the evaluator's characters in constant
/// evaluation) to __d.
constexpr void __wire_copy_from(__wire_address __d, const char *__p,
                                ::std::size_t __n) {
  if consteval {
    if (__n)
      __builtin_meta_raw_copy_from(__d, __p, __n);
  } else {
    __builtin_memcpy(__wire_ptr(__d), __p, __n);
  }
}
/// The bytes [__a, __a + __n) as characters (in constant evaluation a new
/// string literal holding them).
constexpr ::std::string_view __wire_view(__wire_address __a,
                                         ::std::size_t __n) {
  if consteval {
    return ::std::string_view(__builtin_meta_raw_view(__a, __n), __n);
  } else {
    return ::std::string_view(static_cast<const char *>(__wire_ptr(__a)), __n);
  }
}

template <class _Dp = void> class __wire_data;
/// A value as it crosses between the program and native code.
using wire_data = __wire_data<>;

template <class _Dp> class __wire_data {
public:
  enum class __kind : unsigned char {
    __sint = 'i',
    __uint = 'u',
    __big = 'I',
    __float = 'f',
    __str = 's',
    __lst = 'l'
  };

private:
  // The block: a header of four 8-byte fields, the address of the encoded
  // bytes (the format above), their length, and for operator[] the element
  // last reached and its offset (so that the elements of a list read in
  // order are found in linear time); then the bytes, except in a view
  // (__view), whose bytes are elsewhere and not freed. 0 when moved from.
  __wire_address __p_ = 0;

  struct __take {}; // selects the constructor that adopts the block __p
  constexpr __wire_data(__take, __wire_address __p) : __p_(__p) {}
  constexpr static __wire_address __header(__wire_address __data,
                                           ::std::size_t __n,
                                           __wire_address __h) {
    __wire_store64(__h, __data);
    __wire_store64(__h + 8, __n);
    __wire_store64(__h + 16, 0);
    __wire_store64(__h + 24, 9);
    return __h;
  }
  // A new block for __n bytes; they are at __bytes() of the result.
  constexpr static __wire_address __block(::std::size_t __n) {
    __wire_address __h = __wire_alloc(32 + __n);
    return __header(__h + 32, __n, __h);
  }
  constexpr __wire_address __bytes() const { return __wire_load64(__p_); }
  // The length of the encoded value at __a (well formed).
  constexpr static ::std::size_t __skip(__wire_address __a);
  // The length of the encoded value at __p, checked against __end.
  constexpr static ::std::size_t __measure(const char *__p, const char *__end);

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

  constexpr __wire_data(const __wire_data &__o) {
    if (__o.__p_)
      __p_ = __copy_of(__o.__address(), __o.__length()).__release();
  }
  constexpr __wire_data(__wire_data &&__o) noexcept
      : __p_(::std::exchange(__o.__p_, 0)) {}
  constexpr __wire_data &operator=(const __wire_data &__o) {
    if (this != &__o)
      *this = __wire_data(__o);
    return *this;
  }
  constexpr __wire_data &operator=(__wire_data &&__o) noexcept {
    if (this != &__o) {
      __destroy();
      __p_ = ::std::exchange(__o.__p_, 0);
    }
    return *this;
  }
  constexpr ~__wire_data() { __destroy(); }

  /// What the value is: one arithmetic value, one string or a list (each of
  /// a moved-from wire_data throws bad_wire).
  constexpr bool is_number() const {
    __kind __k = __get_kind();
    return __k != __kind::__str && __k != __kind::__lst;
  }
  constexpr bool is_string() const { return __get_kind() == __kind::__str; }
  constexpr bool is_list() const { return __get_kind() == __kind::__lst; }
  /// The value as _Tp (arithmetic, exactly representable; or std::string).
  template <class _Tp> constexpr _Tp as() const;
  /// The length of the list.
  constexpr ::std::size_t size() const;
  /// An element of the list.
  constexpr __wire_data operator[](::std::size_t __i) const;

  // Not part of the interface: the compiler's generated code and the
  // library's own specializations use them.
  constexpr __kind __get_kind() const;
  /// The arithmetic value (a std::meta::bad_wire for a string or a list).
  constexpr __wire_number __number() const;
  constexpr void __serialize(::std::string &__output) const;
  constexpr static __wire_data __parse(const char *&__p, const char *__end);
  /// A list of the __n values [__first, __first + __n), stored as they are
  /// in memory (format 'a'); it is a list like any other.
  template <class _Tp>
  constexpr static __wire_data __packed(const _Tp *__first, ::std::size_t __n);
  /// The length of the list if it is stored as values of _Tp's class and
  /// size, else size_t(-1); then __unpack copies them to __first.
  template <class _Tp> constexpr ::std::size_t __packed_size() const;
  template <class _Tp>
  constexpr void __unpack(_Tp *__first, ::std::size_t __n) const {
    __wire_load_range(__first, __bytes() + 11, __n);
  }
  /// The encoded bytes: what the compiler or the native code is given.
  constexpr __wire_address __address() const { return __wire_load64(__p_); }
  constexpr ::std::size_t __length() const { return __wire_load64(__p_ + 8); }
  /// A copy of the encoded bytes [__a, __a + __n) (well formed).
  constexpr static __wire_data __copy_of(__wire_address __a,
                                         ::std::size_t __n) {
    __wire_address __h = __block(__n);
    __wire_copy(__h + 32, __a, __n);
    return __wire_data(__take{}, __h);
  }
  /// Native code: the encoded bytes [__p, __p + __n) the compiler gave, read
  /// in place.
  static __wire_data __view(const char *__p, ::std::size_t __n);

private:
  // as<_Tp>(), by the kind of _Tp.
  static constexpr const char *__inexact =
      "cannot convert 'std::meta::wire_data' to the requested type: the "
      "value cannot be represented exactly";
  // The encoded bytes end too early, or are not an encoding.
  static constexpr const char *__truncated =
      "cannot read 'std::meta::wire_data': the bytes are truncated";
  static constexpr const char *__malformed =
      "cannot read 'std::meta::wire_data': the bytes are malformed";
  constexpr ::std::string __string() const;
  template <class _Tp>
  constexpr static _Tp __float_of(const __wire_number &__n);
  template <class _Tp>
  constexpr _Tp __wide_int_of(const __wire_number &__n) const;
  template <class _Tp> constexpr static _Tp __int_of(const __wire_number &__n);

  constexpr __wire_address __release() { return ::std::exchange(__p_, 0); }
  constexpr void __destroy() {
    if (__p_)
      __wire_free(__p_);
    __p_ = 0;
  }
};

template <class _Dp>
template <__wire_arithmetic _Tp>
constexpr __wire_data<_Dp>::__wire_data(_Tp __v) {
  if constexpr (__is_floating_point(_Tp)) {
    __wire_number __n = __wire_number_of(__v);
    __p_ = __block(__n.__cls ? 2 : 26);
    __wire_store8(__p_ + 32, static_cast<unsigned char>(__kind::__float));
    __wire_store8(__p_ + 33, (__n.__neg ? 0x80 : 0) | __n.__cls);
    if (!__n.__cls) {
      __wire_store64(__p_ + 34, static_cast<unsigned long long>(__n.__e));
      __wire_store64(__p_ + 42, static_cast<unsigned long long>(__n.__m >> 64));
      __wire_store64(__p_ + 50, static_cast<unsigned long long>(__n.__m));
    }
  } else {
    // The sign and the magnitude's words, least significant first; __k of
    // them up to the last that is not zero.
    constexpr int __nw =
        sizeof(_Tp) > sizeof(__wire_u128) ? (sizeof(_Tp) + 7) / 8 : 2;
    bool __neg = false;
    unsigned long long __w[__nw] = {};
    if constexpr (sizeof(_Tp) > sizeof(__wire_u128)) {
      using _Up = unsigned _BitInt(__wire_bitint_width<_Tp>);
      _Up __u = static_cast<_Up>(__v);
      if constexpr (__is_signed(_Tp))
        if (__v < 0) {
          __neg = true;
          __u = -__u;
        }
      for (int __i = 0; __u != 0; ++__i, __u >>= 64)
        __w[__i] = static_cast<unsigned long long>(__u);
    } else {
      __wire_number __n = __wire_number_of(__v);
      __neg = __n.__neg;
      __w[0] = static_cast<unsigned long long>(__n.__m);
      __w[1] = static_cast<unsigned long long>(__n.__m >> 64);
    }
    int __k = __nw;
    while (__k > 0 && __w[__k - 1] == 0)
      --__k;
    if (__is_signed(_Tp) && __k <= 1 &&
        (__neg ? __w[0] <= 1ull << 63 : __w[0] < 1ull << 63)) {
      __p_ = __block(9);
      __wire_store8(__p_ + 32, static_cast<unsigned char>(__kind::__sint));
      __wire_store64(__p_ + 33, __neg ? 0ull - __w[0] : __w[0]);
    } else if (!__is_signed(_Tp) && __k <= 1) {
      __p_ = __block(9);
      __wire_store8(__p_ + 32, static_cast<unsigned char>(__kind::__uint));
      __wire_store64(__p_ + 33, __w[0]);
    } else {
      __p_ = __block(10 + 8 * __k);
      __wire_store8(__p_ + 32, static_cast<unsigned char>(__kind::__big));
      __wire_store8(__p_ + 33, __neg);
      __wire_store64(__p_ + 34, static_cast<unsigned long long>(__k));
      for (int __i = 0; __i < __k; ++__i)
        __wire_store64(__p_ + 42 + 8 * __i, __w[__i]);
    }
  }
}

template <class _Dp>
constexpr __wire_data<_Dp>::__wire_data(::std::string_view __s)
    : __p_(__block(9 + __s.size())) {
  __wire_store8(__p_ + 32, static_cast<unsigned char>(__kind::__str));
  __wire_store64(__p_ + 33, __s.size());
  __wire_copy_from(__p_ + 41, __s.data(), __s.size());
}

template <class _Dp>
constexpr __wire_data<_Dp>
__wire_data<_Dp>::list(::std::span<const __wire_data> __l) {
  ::std::size_t __n = 9;
  for (const __wire_data &__e : __l) {
    __e.__get_kind();
    __n += __e.__length();
  }
  __wire_address __h = __block(__n);
  __wire_address __q = __h + 32;
  __wire_store8(__q, static_cast<unsigned char>(__kind::__lst));
  __wire_store64(__q + 1, __l.size());
  ::std::size_t __off = 9;
  for (const __wire_data &__e : __l) {
    ::std::size_t __en = __e.__length();
    __wire_copy(__q + __off, __e.__address(), __en);
    __off += __en;
  }
  return __wire_data(__take{}, __h);
}

template <class _Dp>
constexpr ::std::size_t __wire_data<_Dp>::__skip(__wire_address __a) {
  if (__wire_load8(__a) == 'a')
    return 11 + __wire_load8(__a + 2) * __wire_load64(__a + 3);
  switch (static_cast<__kind>(__wire_load8(__a))) {
  case __kind::__sint:
  case __kind::__uint:
    return 9;
  case __kind::__big:
    return 10 + 8 * __wire_load64(__a + 2);
  case __kind::__float:
    return (__wire_load8(__a + 1) & 0x7f) == 0 ? 26 : 2;
  case __kind::__str:
    return 9 + __wire_load64(__a + 1);
  case __kind::__lst: {
    ::std::size_t __off = 9;
    for (unsigned long long __i = 0, __c = __wire_load64(__a + 1); __i != __c;
         ++__i)
      __off += __skip(__a + __off);
    return __off;
  }
  }
  __fail(__malformed);
}

template <class _Dp>
constexpr ::std::size_t __wire_data<_Dp>::__measure(const char *__p,
                                                    const char *__end) {
  ::std::size_t __left = static_cast<::std::size_t>(__end - __p);
  if (__left == 0)
    __fail(__truncated);
  if (*__p == 'a') {
    if (__left < 11)
      __fail(__truncated);
    unsigned char __c = static_cast<unsigned char>(__p[1]);
    unsigned __s = static_cast<unsigned char>(__p[2]);
    bool __ok = __c == 'f' ? __s == 4 || __s == 8
                : __c == 'b' ? __s == 1
                : (__c == 'i' || __c == 'u') &&
                      (__s == 1 || __s == 2 || __s == 4 || __s == 8);
    if (!__ok)
      __fail(__malformed);
    const char *__q = __p + 3;
    unsigned long long __c8 = __wire_read64(__q, __end);
    if (__c8 > (__left - 11) / __s)
      __fail(__truncated);
    return 11 + __c8 * __s;
  }
  switch (static_cast<__kind>(*__p)) {
  case __kind::__sint:
  case __kind::__uint:
    if (__left < 9)
      __fail(__truncated);
    return 9;
  case __kind::__big: {
    if (__left < 10)
      __fail(__truncated);
    if (static_cast<unsigned char>(__p[1]) > 1)
      __fail(__malformed);
    const char *__q = __p + 2;
    unsigned long long __c = __wire_read64(__q, __end);
    if (__c > (__left - 10) / 8)
      __fail(__truncated);
    return 10 + 8 * __c;
  }
  case __kind::__float: {
    if (__left < 2)
      __fail(__truncated);
    unsigned char __c = static_cast<unsigned char>(__p[1]) & 0x7f;
    if (__c > 2)
      __fail(__malformed);
    if (__c != 0)
      return 2;
    if (__left < 26)
      __fail(__truncated);
    return 26;
  }
  case __kind::__str: {
    const char *__q = __p + 1;
    unsigned long long __len = __wire_read64(__q, __end);
    if (static_cast<unsigned long long>(__end - __q) < __len)
      __fail(__truncated);
    return 9 + __len;
  }
  case __kind::__lst: {
    const char *__q = __p + 1;
    unsigned long long __c = __wire_read64(__q, __end);
    ::std::size_t __off = 9;
    for (unsigned long long __i = 0; __i != __c; ++__i)
      __off += __measure(__p + __off, __end);
    return __off;
  }
  }
  __fail(__malformed);
}

// A packed list ('a') is a list.
template <class _Dp>
constexpr typename __wire_data<_Dp>::__kind
__wire_data<_Dp>::__get_kind() const {
  if (!__p_)
    __fail("use of a moved-from 'std::meta::wire_data'");
  unsigned char __k = __wire_load8(__bytes());
  return __k == 'a' ? __kind::__lst : static_cast<__kind>(__k);
}

template <class _Dp>
constexpr ::std::size_t __wire_data<_Dp>::size() const {
  if (__get_kind() != __kind::__lst)
    __fail(
        "cannot take the size of a 'std::meta::wire_data' that is not a list");
  __wire_address __b = __bytes();
  return __wire_load8(__b) == 'a' ? __wire_load64(__b + 3)
                                  : __wire_load64(__b + 1);
}

template <class _Dp>
template <class _Tp>
constexpr __wire_data<_Dp> __wire_data<_Dp>::__packed(const _Tp *__first,
                                                      ::std::size_t __n) {
  __wire_address __h = __block(11 + __n * sizeof(_Tp));
  __wire_address __q = __h + 32;
  __wire_store8(__q, 'a');
  __wire_store8(__q + 1, __wire_class<_Tp>());
  __wire_store8(__q + 2, sizeof(_Tp));
  __wire_store64(__q + 3, __n);
  __wire_store_range(__q + 11, __first, __n);
  return __wire_data(__take{}, __h);
}

template <class _Dp>
template <class _Tp>
constexpr ::std::size_t __wire_data<_Dp>::__packed_size() const {
  __get_kind();
  __wire_address __b = __bytes();
  if (__wire_load8(__b) != 'a' ||
      __wire_load8(__b + 1) != __wire_class<_Tp>() ||
      __wire_load8(__b + 2) != sizeof(_Tp))
    return static_cast<::std::size_t>(-1);
  return __wire_load64(__b + 3);
}

template <class _Dp>
constexpr __wire_data<_Dp>
__wire_data<_Dp>::operator[](::std::size_t __i) const {
  if (__get_kind() != __kind::__lst)
    __fail("cannot index a 'std::meta::wire_data' that is not a list");
  __wire_address __b = __bytes();
  if (__wire_load8(__b) == 'a') {
    if (__i >= __wire_load64(__b + 3))
      __fail("'std::meta::wire_data' index out of range");
    unsigned char __c = __wire_load8(__b + 1);
    unsigned __s = __wire_load8(__b + 2);
    unsigned long long __v = __wire_load_n(__b + 11 + __i * __s, __s);
    switch (__c) {
    case 'b':
      return __wire_data(__v != 0);
    case 'u':
      return __wire_data(__v);
    case 'f':
      if (__s == 4)
        return __wire_data(
            __builtin_bit_cast(float, static_cast<unsigned int>(__v)));
      return __wire_data(__builtin_bit_cast(double, __v));
    default: {
      unsigned __shift = 64 - 8 * __s;
      return __wire_data(static_cast<long long>(__v << __shift) >> __shift);
    }
    }
  }
  if (__i >= __wire_load64(__b + 1))
    __fail("'std::meta::wire_data' index out of range");
  // The cursor in the header: the element last reached and its offset.
  ::std::size_t __at = __wire_load64(__p_ + 16),
                __off = __wire_load64(__p_ + 24);
  if (__i < __at) {
    __at = 0;
    __off = 9;
  }
  for (; __at < __i; ++__at)
    __off += __skip(__b + __off);
  __wire_store64(__p_ + 16, __at);
  __wire_store64(__p_ + 24, __off);
  return __copy_of(__b + __off, __skip(__b + __off));
}

template <class _Dp>
constexpr __wire_number __wire_data<_Dp>::__number() const {
  __wire_number __n;
  switch (__get_kind()) {
  case __kind::__lst:
    __fail("cannot convert a 'std::meta::wire_data' list to a value");
  case __kind::__str:
    __fail("cannot convert a 'std::meta::wire_data' string to an "
           "arithmetic type");
  case __kind::__sint: {
    long long __v = static_cast<long long>(__wire_load64(__bytes() + 1));
    __n.__neg = __v < 0;
    __n.__m = static_cast<__wire_u128>(__v);
    if (__n.__neg)
      __n.__m = -__n.__m;
    break;
  }
  case __kind::__uint:
    __n.__m = __wire_load64(__bytes() + 1);
    break;
  case __kind::__big: {
    // Made canonical here, from the lowest and highest words that are not
    // zero: a magnitude of any width whose odd part has at most 128 bits is
    // a number like another; a wider one is class 3.
    __n.__neg = __wire_load8(__bytes() + 1);
    unsigned long long __c = __wire_load64(__bytes() + 2);
    auto __word = [&](unsigned long long __i) {
      return __wire_load64(__bytes() + 10 + 8 * __i);
    };
    unsigned long long __lo = 0, __hi = __c;
    while (__lo < __c && __word(__lo) == 0)
      ++__lo;
    if (__lo == __c)
      break;
    while (__word(__hi - 1) == 0)
      --__hi;
    --__hi;
    int __z = __builtin_ctzg(__word(__lo));
    long long __bits = 64 * static_cast<long long>(__hi - __lo) + 64 -
                       __builtin_clzg(__word(__hi)) - __z;
    if (__bits > 128) {
      __n.__cls = 3;
      break;
    }
    // At most three words (an odd part of 128 bits shifted by __z > 0).
    __n.__e = 64 * static_cast<long long>(__lo) + __z;
    __n.__m = static_cast<__wire_u128>(__word(__lo)) >> __z;
    if (__lo + 1 <= __hi)
      __n.__m |= static_cast<__wire_u128>(__word(__lo + 1)) << (64 - __z);
    if (__lo + 2 <= __hi)
      __n.__m |= static_cast<__wire_u128>(__word(__lo + 2))
                 << (128 - __z);
    break;
  }
  case __kind::__float: {
    unsigned char __c = __wire_load8(__bytes() + 1);
    __n.__neg = __c & 0x80;
    __n.__cls = __c & 0x7f;
    if (__n.__cls > 2)
      __fail(__malformed);
    if (__n.__cls == 0) {
      __n.__e = static_cast<long long>(__wire_load64(__bytes() + 2));
      __n.__m = static_cast<__wire_u128>(__wire_load64(__bytes() + 10))
                    << 64 |
                __wire_load64(__bytes() + 18);
    }
    break;
  }
  }
  __n.__canonical();
  return __n;
}

template <class _Dp>
template <class _Tp> constexpr _Tp __wire_data<_Dp>::as() const {
  if constexpr (is_same_v<_Tp, ::std::string>) {
    return __string();
  } else {
    static_assert(__wire_arithmetic<_Tp>,
                  "'std::meta::wire_data::as<T>' requires 'T' to be an "
                  "arithmetic type or 'std::string'");
    __wire_number __n = __number();
    if constexpr (__is_floating_point(_Tp))
      return __float_of<_Tp>(__n);
    else if constexpr (sizeof(_Tp) > sizeof(__wire_u128))
      return __wide_int_of<_Tp>(__n);
    else
      return __int_of<_Tp>(__n);
  }
}

template <class _Dp>
constexpr ::std::string __wire_data<_Dp>::__string() const {
  if (__get_kind() != __kind::__str)
    __fail("cannot convert a 'std::meta::wire_data' that is not a "
           "string to 'std::string'");
  __wire_address __b = __bytes();
  ::std::size_t __n = __wire_load64(__b + 1);
  if consteval {
    // The characters in one copy: resize_and_overwrite allocates without
    // writing each character first, as std::string(__n, c) does in
    // constant evaluation.
    ::std::string __s;
    __s.resize_and_overwrite(__n, [&](char *__p, ::std::size_t __m) {
      __wire_load_range(__p, __b + 9, __m);
      return __m;
    });
    return __s;
  } else {
    return ::std::string(__wire_view(__b + 9, __n));
  }
}

/// Exact on the way to a value of _Tp; a value _Tp cannot hold ends as
/// another value, which the comparison at the end sees.
template <class _Dp>
template <class _Tp>
constexpr _Tp __wire_data<_Dp>::__float_of(const __wire_number &__n) {
  _Tp __t;
  // An odd part wider than 128 bits is in no floating-point type.
  if (__n.__cls == 3)
    __fail(__inexact);
  if (__n.__cls == 1) {
    __t = static_cast<_Tp>(__builtin_huge_vall());
  } else if (__n.__cls == 2) {
    __t = static_cast<_Tp>(__builtin_nanl(""));
  } else {
    // No floating-point type has an exponent this far out.
    if (__n.__e > 20000 || __n.__e < -20000)
      __fail(__inexact);
    constexpr int __k = __wire_step<_Tp>;
    const _Tp __pk = __wire_pow2<_Tp>(__k);
    __t = __wire_float_of<_Tp>(__n.__m);
    long long __e = __n.__e;
    for (; __e >= __k; __e -= __k)
      __t *= __pk;
    for (; __e > 0; --__e)
      __t *= 2;
    for (; __e <= -__k; __e += __k)
      __t /= __pk;
    for (; __e < 0; ++__e)
      __t /= 2;
  }
  if (__n.__neg)
    __t = -__t;
  __wire_number __r = __wire_number_of(__t);
  __r.__canonical();
  if (!(__r == __n))
    __fail(__inexact);
  return __t;
}

/// A _BitInt wider than 128 bits: the magnitude in the unsigned type of its
/// width (from the words of an 'I' value, else from the number), then in the
/// range of _Tp.
template <class _Dp>
template <class _Tp>
constexpr _Tp __wire_data<_Dp>::__wide_int_of(const __wire_number &__n) const {
  constexpr int __w = __wire_bitint_width<_Tp>;
  using _Up = unsigned _BitInt(__w);
  bool __neg = __n.__neg;
  _Up __u = 0;
  if (__get_kind() == __kind::__big) {
    for (unsigned long long __i = __wire_load64(__bytes() + 2); __i-- > 0;) {
      if (__u >> (__w - 64) != 0)
        __fail(__inexact);
      __u = __u << 64 | __wire_load64(__bytes() + 10 + 8 * __i);
    }
  } else {
    if (__n.__cls != 0 || __n.__e < 0 ||
        128 - __builtin_clzg(__n.__m, 128) + __n.__e > __w)
      __fail(__inexact);
    __u = static_cast<_Up>(__n.__m) << __n.__e;
  }
  constexpr _Up __lim = __is_signed(_Tp) ? ~_Up(0) >> 1 : ~_Up(0);
  if (__u == 0)
    return _Tp(0);
  if (__neg ? !__is_signed(_Tp) || __u > __lim + 1 : __u > __lim)
    __fail(__inexact);
  return __neg ? static_cast<_Tp>(-__u) : static_cast<_Tp>(__u);
}

/// An integer: __m * 2^__e in 128 bits, then in the range of _Tp.
template <class _Dp>
template <class _Tp>
constexpr _Tp __wire_data<_Dp>::__int_of(const __wire_number &__n) {
  if (__n.__cls != 0 || __n.__e < 0)
    __fail(__inexact);
  int __bits = 128 - __builtin_clzg(__n.__m, 128);
  if (__bits + __n.__e > 128)
    __fail(__inexact);
  __wire_u128 __u = __n.__m << __n.__e;
  if (__u == 0)
    return _Tp(0);
  if constexpr (__is_same(_Tp, bool)) {
    if (__n.__neg || __u != 1)
      __fail(__inexact);
    return true;
  } else {
    constexpr __wire_u128 __lim = __wire_max<_Tp>;
    if (__n.__neg ? !__is_signed(_Tp) || __u > __lim + 1 : __u > __lim)
      __fail(__inexact);
    if (!__n.__neg)
      return static_cast<_Tp>(__u);
    return static_cast<_Tp>(-static_cast<_Tp>(__u - 1) - 1);
  }
}

// Appends __v to __output as 8 little-endian bytes.
template <class _Sp>
constexpr void __wire_append64(_Sp &__output, unsigned long long __v) {
  for (int __i = 0; __i < 8; ++__i)
    __output.push_back(static_cast<char>((__v >> (8 * __i)) & 0xff));
}

template <class _Dp>
constexpr void __wire_data<_Dp>::__serialize(::std::string &__output) const {
  __get_kind();
  __output.append(__wire_view(__address(), __length()));
}

template <class _Dp>
constexpr __wire_data<_Dp> __wire_data<_Dp>::__parse(const char *&__p,
                                                     const char *__end) {
  ::std::size_t __n = __measure(__p, __end);
  __wire_address __h = __block(__n);
  __wire_copy_from(__h + 32, __p, __n);
  __p += __n;
  return __wire_data(__take{}, __h);
}

template <class _Dp>
__wire_data<_Dp> __wire_data<_Dp>::__view(const char *__p, ::std::size_t __n) {
  if (__measure(__p, __p + __n) != __n)
    __fail(__malformed);
  return __wire_data(__take{}, __header(reinterpret_cast<__UINTPTR_TYPE__>(__p),
                                        __n, __wire_alloc(32)));
}

/// How a value of type T crosses between the program and native code: a
/// specialization has static wire_data to(const T &) and, to be read back
/// as T, static T from(const wire_data &).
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
/// (wire<_Tp>::to) but not read back as itself;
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

// _Tp is not cv-qualified and not a reference.
template <class _Tp>
concept __wire_object = same_as<_Tp, remove_cvref_t<_Tp>>;

// The arithmetic types.
template <__wire_arithmetic _Tp> struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    return __lazy_t<_Tp, wire_data>(__v);
  }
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

// The views: written as what they show, read in the native code as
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
  static constexpr __lazy_t<_Tp, wire_data>
  to(const ::std::span<_Tp, _Ext> &__v) {
    if constexpr (__wire_packable<remove_cv_t<_Tp>>)
      return __lazy_t<_Tp, wire_data>::__packed(__v.data(), __v.size());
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

// Throws bad_wire unless the list __d has exactly __n elements (in
// wire<_Tp>::from).
template <class _Tp>
constexpr void __wire_check_size(const __lazy_t<_Tp, wire_data> &__d,
                                 ::std::size_t __n) {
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
    return __lazy_t<_Tp, wire_data>::list(
        ::std::span<const __lazy_t<_Tp, wire_data>>(&__x, 1));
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
    __lazy_t<_Tp, wire_data> __l[] = {
        __lazy_t<_Tp, wire_data>(__x.has_value()),
        __x.has_value() ? wire<__v>::to(*__x) : wire<__e>::to(__x.error())};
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
    if constexpr (__wire_packable<__e>)
      return __lazy_t<_Tp, wire_data>::__packed(__v.data(), __n);
    ::std::vector<__lazy_t<_Tp, wire_data>> __l;
    for (const __e &__x : __v)
      __l.push_back(wire<__e>::to(__x));
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    if constexpr (__wire_packable<__e>) {
      if (__d.template __packed_size<__e>() == __n) {
        _Tp __r{};
        __d.__unpack(__r.data(), __n);
        return __r;
      }
    }
    __wire_check_size<_Tp>(__d, __n);
    return [&]<::std::size_t... _Is>(index_sequence<_Is...>) {
      return _Tp{wire<__e>::from(__d[_Is])...};
    }(make_index_sequence<__n>());
  }
};

// Whether _Tp is one of the standard containers below.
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

// The element type of a container as it crosses: value_type, or
// pair<key, mapped> for a map (whose value_type has a const key).
template <class _Tp> struct __wire_element {
  using type = typename _Tp::value_type;
};
template <class _Tp>
  requires requires { typename _Tp::mapped_type; }
struct __wire_element<_Tp> {
  using type =
      pair<typename _Tp::key_type, typename _Tp::mapped_type>;
};

// The other standard containers: a list of the elements (for a map, each
// element is the list {key, value}).
template <class _Tp>
  requires __wire_object<_Tp> && (__wire_is_std_container<_Tp>()) &&
           __wire_crosses<typename __wire_element<_Tp>::type>
struct wire<_Tp> {
  using __e = typename __wire_element<_Tp>::type;
  // A vector of values stored as they are: one copy each way.
  static constexpr bool __contiguous = __wire_is_std<_Tp>("vector") &&
                                       __wire_packable<__e> &&
                                       !is_same_v<__e, bool>;
  static constexpr __lazy_t<_Tp, wire_data> to(const _Tp &__v) {
    if constexpr (__contiguous)
      return __lazy_t<_Tp, wire_data>::__packed(__v.data(), __v.size());
    ::std::vector<__lazy_t<_Tp, wire_data>> __l;
    for (const auto &__x : __v)
      __l.push_back(wire<__e>::to(__e(__x)));
    return __lazy_t<_Tp, wire_data>::list(__l);
  }
  static constexpr _Tp from(const __lazy_t<_Tp, wire_data> &__d) {
    if constexpr (__contiguous) {
      if (::std::size_t __n = __d.template __packed_size<__e>();
          __n != static_cast<::std::size_t>(-1)) {
        _Tp __r(__n);
        __d.__unpack(__r.data(), __n);
        return __r;
      }
    }
    if constexpr (__wire_is_std<_Tp>("vector")) {
      // The elements built in place (the other containers from a vector).
      _Tp __r;
      ::std::size_t __n = __d.size();
      __r.reserve(__n);
      for (::std::size_t __i = 0; __i != __n; ++__i)
        __r.push_back(wire<__e>::from(__d[__i]));
      return __r;
    } else {
      ::std::vector<__e> __l;
      for (::std::size_t __i = 0, __n = __d.size(); __i != __n; ++__i)
        __l.push_back(wire<__e>::from(__d[__i]));
      return _Tp(__l.begin(), __l.end());
    }
  }
};

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_WIRE_H
