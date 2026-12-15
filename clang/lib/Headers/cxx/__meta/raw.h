/*===---- __meta/raw.h - <meta>: unchecked memory for constant evaluation --===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * std::meta::raw (recon/spec/behavior.md 17.6): memory outside the evaluator's
 * object model, for library code (std::meta::wire_data, gtl::string,
 * gtl::vector). An address is a real address of the compiler, 64 bits on every
 * target; nothing is checked and nothing is tracked: whoever calls these
 * guarantees their use. A wrong address reads or overwrites the compiler's own
 * memory. Memory from alloc must be freed before the outermost evaluation that
 * allocated it ends: an evaluation that succeeds with memory still allocated is
 * an error. The compiler releases it either way.
 *
 * The builtins are clang/include/clang/Basic/BuiltinsMetaRaw.td; the bytecode
 * interpreter evaluates them.
 */

#ifndef __CLANG_META_RAW_H
#define __CLANG_META_RAW_H

#include <__meta/core.h>
#include <__meta/access.h>
#include <__meta/members.h>
#include <__meta/predicates.h>
#include <__meta/types.h>

// Library code on the standard library: without it, nothing (as wire.h).
#if __has_include(<bit>) && __has_include(<string_view>) &&                   \
    __has_include(<type_traits>)

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace std {
namespace meta {
namespace raw {

using address = std::uint64_t;

namespace __detail {
consteval bool __storable(::std::meta::info __t) {
  using namespace std::meta;
  __t = remove_cv(dealias(__t));
  if (is_integral_type(__t) || is_enum_type(__t) ||
      is_floating_point_type(__t) || __t == dealias(^^::std::meta::info))
    return true;
  if (is_array_type(__t))
    return __storable(remove_all_extents(__t));
  if (!is_class_type(__t) || is_union_type(__t) ||
      !is_trivially_copyable_type(__t))
    return false;
  auto __ctx = access_context::unchecked();
  for (info __b : bases_of(__t, __ctx))
    if (!__storable(type_of(__b)))
      return false;
  for (info __m : nonstatic_data_members_of(__t, __ctx))
    if (!__storable(type_of(__m)))
      return false;
  return true;
}
} // namespace __detail

/// The raw-storable types, which load and store accept: integer, character,
/// bool, enumeration and floating-point types, ::std::meta::info, address,
/// arrays of them, and trivially copyable classes, not unions, whose bases and
/// non-static data members are all raw-storable. A value
/// takes sizeof(_Tp) bytes in raw memory, members at their offsets as for the
/// target; padding is unspecified.
template <class _Tp>
concept storable = __detail::__storable(^^_Tp);

/// New memory of \p __bytes bytes; its contents are unspecified.
consteval address alloc(std::size_t __bytes) {
  return __builtin_meta_raw_alloc(__bytes);
}
/// Frees memory from alloc. An address alloc did not give in this evaluation
/// is an error.
consteval void free(address __a) { __builtin_meta_raw_free(__a); }

namespace __detail {
template <std::size_t _Np> consteval auto __load_bits(address __a) {
  if constexpr (_Np == 1)
    return __builtin_meta_raw_load8(__a);
  else if constexpr (_Np == 2)
    return __builtin_meta_raw_load16(__a);
  else if constexpr (_Np == 4)
    return __builtin_meta_raw_load32(__a);
  else
    return __builtin_meta_raw_load64(__a);
}
template <std::size_t _Np, class _Up>
consteval void __store_bits(address __a, _Up __v) {
  if constexpr (_Np == 1)
    __builtin_meta_raw_store8(__a, static_cast<unsigned char>(__v));
  else if constexpr (_Np == 2)
    __builtin_meta_raw_store16(__a, static_cast<unsigned short>(__v));
  else if constexpr (_Np == 4)
    __builtin_meta_raw_store32(__a, static_cast<unsigned int>(__v));
  else
    __builtin_meta_raw_store64(__a, static_cast<unsigned long long>(__v));
}
} // namespace __detail

/// The value of type _Tp at \p __a.
template <storable _Tp>
  requires(!std::is_array_v<_Tp>)
consteval _Tp load(address __a) {
  if constexpr (std::is_same_v<_Tp, ::std::meta::info>) {
    return __builtin_meta_raw_load_info(__a);
  } else if constexpr (std::is_same_v<_Tp, bool>) {
    return __builtin_meta_raw_load8(__a) != 0;
  } else if constexpr (__is_floating_point(_Tp) &&
                       (sizeof(_Tp) == 2 || sizeof(_Tp) == 4 ||
                        sizeof(_Tp) == 8)) {
    // The bits (_Float16 and __bf16 too), not the value converted.
    return __builtin_bit_cast(_Tp, __detail::__load_bits<sizeof(_Tp)>(__a));
  } else if constexpr (!std::is_class_v<_Tp> &&
                       (sizeof(_Tp) == 1 || sizeof(_Tp) == 2 ||
                        sizeof(_Tp) == 4 || sizeof(_Tp) == 8)) {
    return static_cast<_Tp>(__detail::__load_bits<sizeof(_Tp)>(__a));
  } else if constexpr (!std::is_class_v<_Tp>) {
    // Another size (a 128-bit integer, long double with its padding): the
    // value as the evaluator stores it.
    _Tp __v{};
    __builtin_meta_raw_load_object(__a, &__v);
    return __v;
  } else {
    // An object to initialize without running a constructor of _Tp.
    union __object {
      _Tp __v;
      char __none;
      constexpr __object() : __none() {}
    } __o;
    __builtin_meta_raw_load_object(__a, &__o.__v);
    return __o.__v;
  }
}

/// Stores \p __v at \p __a. A class or an array is taken by reference.
template <storable _Tp>
  requires(std::is_class_v<_Tp> || std::is_array_v<_Tp>)
consteval void store(address __a, const _Tp &__v) {
  __builtin_meta_raw_store_object(__a, &__v);
}
template <storable _Tp>
  requires(!std::is_class_v<_Tp> && !std::is_array_v<_Tp>)
consteval void store(address __a, _Tp __v) {
  if constexpr (std::is_same_v<_Tp, ::std::meta::info>) {
    __builtin_meta_raw_store_info(__a, __v);
  } else if constexpr (sizeof(_Tp) != 1 && sizeof(_Tp) != 2 &&
                       sizeof(_Tp) != 4 && sizeof(_Tp) != 8) {
    // Another size (a 128-bit integer, long double with its padding): the
    // value as the evaluator stores it.
    __builtin_meta_raw_store_object(__a, &__v);
  } else if constexpr (__is_floating_point(_Tp)) {
    if constexpr (sizeof(_Tp) == 2)
      __builtin_meta_raw_store16(__a, __builtin_bit_cast(unsigned short, __v));
    else if constexpr (sizeof(_Tp) == 4)
      __builtin_meta_raw_store32(__a, __builtin_bit_cast(unsigned int, __v));
    else
      __builtin_meta_raw_store64(__a,
                                 __builtin_bit_cast(unsigned long long, __v));
  } else if constexpr (std::is_enum_v<_Tp>) {
    __detail::__store_bits<sizeof(_Tp)>(
        __a, static_cast<std::underlying_type_t<_Tp>>(__v));
  } else {
    __detail::__store_bits<sizeof(_Tp)>(__a, __v);
  }
}

/// Stores the \p __n values [__first, __first + __n) (the evaluator's) at
/// \p __dst, one after another: what store does for each, in one call.
template <storable _Tp>
  requires(!std::is_array_v<_Tp>)
consteval void store_range(address __dst, const _Tp *__first, std::size_t __n) {
  __builtin_meta_raw_store_range(__dst, __first, __n);
}
/// The reverse: the \p __n values at \p __src into [__first, __first + __n).
template <storable _Tp>
  requires(!std::is_array_v<_Tp>)
consteval void load_range(_Tp *__first, address __src, std::size_t __n) {
  __builtin_meta_raw_load_range(__first, __src, __n);
}

/// Copies \p __bytes bytes from \p __src to \p __dst; they may overlap.
consteval void copy(address __dst, address __src, std::size_t __bytes) {
  __builtin_meta_raw_copy(__dst, __src, __bytes);
}
/// Sets \p __bytes bytes at \p __dst to \p __value.
consteval void set(address __dst, unsigned char __value, std::size_t __bytes) {
  __builtin_meta_raw_set(__dst, __value, __bytes);
}
/// Compares \p __bytes bytes as memcmp: negative, zero or positive.
consteval int compare(address __a, address __b, std::size_t __bytes) {
  return __builtin_meta_raw_compare(__a, __b, __bytes);
}
/// The offset of the first byte equal to \p __value in [__a, __a + __bytes),
/// or \p __bytes if there is none.
consteval std::size_t find(address __a, std::size_t __bytes,
                           unsigned char __value) {
  return __builtin_meta_raw_find(__a, __bytes, __value);
}
/// The offset of the last byte equal to \p __value in [__a, __a + __bytes),
/// or \p __bytes if there is none (a primitive: a loop over load<char> takes
/// about 1.5 us a byte, Linux x86_64 Release+asserts, 2026-12-15).
consteval std::size_t rfind(address __a, std::size_t __bytes,
                            unsigned char __value) {
  return __builtin_meta_raw_rfind(__a, __bytes, __value);
}
/// The offset of the first occurrence of [__b, __b + __bn) in
/// [__a + __pos, __a + __an), or std::size_t(-1). A primitive: the library
/// search (raw::find for the first byte, then raw::compare) takes about 1 ms
/// for 20000 bytes of text and 16 ms when every place starts like the needle;
/// this one, nothing measurable (Linux x86_64 Release+asserts, 2026-12-15).
consteval std::size_t search(address __a, std::size_t __an, address __b,
                             std::size_t __bn, std::size_t __pos = 0) {
  return __builtin_meta_raw_search(__a, __an, __b, __bn, __pos);
}

/// Copies the characters of \p __text (the evaluator's) to \p __dst.
consteval void copy_from(address __dst, std::string_view __text) {
  __builtin_meta_raw_copy_from(__dst, __text.data(), __text.size());
}
/// Compares the first __text.size() bytes at \p __a with \p __text, as
/// memcmp.
consteval int compare(address __a, std::string_view __text) {
  return __builtin_meta_raw_compare_text(__a, __text.data(), __text.size());
}
/// A new string literal holding the \p __bytes bytes at \p __a (and a NUL):
/// a string of the evaluator that no longer depends on the raw memory.
consteval std::string_view view(address __a, std::size_t __bytes) {
  return std::string_view(__builtin_meta_raw_view(__a, __bytes), __bytes);
}

/// Which list gather writes: the query numbers of the std::meta functions.
enum class list : unsigned {
  members = 0,
  bases = 1,
  static_data_members = 2,
  nonstatic_data_members = 3,
  enumerators = 5,
  template_arguments = 6,
  parameters = 7,
  annotations = 8,
};

/// Writes the reflections the std::meta function \p __which returns for
/// \p __r (in the access context of \p __ctx for the member and base lists) to
/// \p __dst, sizeof(::std::meta::info) bytes each, if they are at most
/// \p __capacity;
/// returns their number either way.
consteval std::size_t
gather(address __dst, std::size_t __capacity, ::std::meta::info __r, list __which,
       ::std::meta::access_context __ctx = ::std::meta::access_context::unchecked()) {
  // Only the member and base lists take an access context.
  bool __access = __which <= list::nonstatic_data_members;
  return __builtin_meta_raw_gather(
      __dst, __capacity, __r, static_cast<unsigned>(__which),
      __access ? __ctx.scope() : ::std::meta::info(),
      __access ? __ctx.designating_class() : ::std::meta::info());
}
/// The annotations of \p __r whose type is \p __type: gather's list of
/// annotations with the type filter <meta>'s annotations_of_with_type has (the
/// type in the scope argument). The library filter (all the annotations, then
/// type_of compared) takes about 1.2 ms for 200 annotations, this one 0.2 ms
/// (Linux x86_64 Release+asserts, 2026-12-15).
consteval std::size_t gather_annotations(address __dst, std::size_t __capacity,
                                         ::std::meta::info __r,
                                         ::std::meta::info __type) {
  return __builtin_meta_raw_gather(__dst, __capacity, __r,
                                   static_cast<unsigned>(list::annotations),
                                   __type, ::std::meta::info());
}

/// Moves the object at \p __src to \p __dst bit for bit, running no move
/// constructor and no destructor: afterwards \p __dst holds it, \p __src
/// holds none, and every pointer into it points into \p __dst, those from
/// inside it included. \p __dst is storage for a _Tp (from
/// std::allocator<_Tp>) holding no object; nothing is checked.
template <class _Tp> consteval void relocate(_Tp *__dst, _Tp *__src) {
  __builtin_meta_raw_relocate(__dst, __src, 1);
}
/// relocate for the \p __n objects at \p __src, to \p __dst; the ranges
/// may overlap, as with memmove.
template <class _Tp>
consteval void relocate_range(_Tp *__dst, _Tp *__src, std::size_t __n) {
  __builtin_meta_raw_relocate(__dst, __src, __n);
}

} // namespace raw
} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_RAW_H
