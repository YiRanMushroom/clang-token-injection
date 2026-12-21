/*===---- __meta/define.h - <meta>: define_aggregate and define_static_* ---===
 *
 * Copyright 2024 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * [meta.reflection.define.aggregate] data_member_options, data_member_spec,
 * define_aggregate; [meta.string.literal] is_string_literal;
 * [meta.define.static] reflect_constant_string, reflect_constant_array,
 * define_static_string, define_static_array, define_static_object.
 *
 * Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942
 * (libcxx/include/meta:2335-2363 data_member_options, 2422-2516
 * data_member_spec and define_aggregate, 2603-2670 reflect_constant_array,
 * reflect_constant_string, define_static_*): on the __builtin_meta_*
 * builtins; the checks of the options are the builtin's; the arrays are the
 * template parameter objects of array type P3491 specifies (the builtin
 * reflect_constant_array) instead of variable template specializations; a
 * string literal loses its terminating null (is_string_literal);
 * define_static_object is new. Without a standard library, data_member_options
 * holds the name as a pointer to a NUL-terminated string, and the functions
 * that take a range take an array (or, for define_aggregate, an object with
 * data() and size()).
 */

#ifndef __CLANG_META_DEFINE_H
#define __CLANG_META_DEFINE_H

#include <__meta/core.h>
#include <__meta/substitute.h>
// is_array_type, extent (define_static_array); std::extent_v.
#include <__meta/types.h>

#if __has_include(<version>)
#include <version>
#endif
#if __has_include(<string_view>)
#include <string_view>
#endif

namespace std {

// [meta.string.literal]
/// Whether \p __p points into a string literal object.
template <class _CharT>
  requires(__is_same(_CharT, char) || __is_same(_CharT, wchar_t) ||
           __is_same(_CharT, char8_t) || __is_same(_CharT, char16_t) ||
           __is_same(_CharT, char32_t))
consteval bool is_string_literal(const _CharT *__p) {
  return __builtin_meta_is_string_literal(__p);
}

namespace meta {

// The types of the members of data_member_options (__dmo_*): the standard
// library's optional and vector, if it has them; otherwise just what
// designated initializers of data_member_options need.
#if __has_include(<optional>) && __has_include(<string>) &&                    \
    __has_include(<vector>)
} // namespace meta
} // namespace std
#include <optional>
#include <string>
#include <vector>
namespace std {
namespace meta {
#define __CLANG_META_DEFINE_STD 1
template <class _Tp> using __dmo_optional = optional<_Tp>;
using __dmo_infos = vector<info>;
#else
#define __CLANG_META_DEFINE_STD 0
template <class _Tp> struct __dmo_optional {
  bool __has_ = false;
  _Tp __v_ = _Tp();
  constexpr __dmo_optional() = default;
  template <class _Up>
    requires(__is_constructible(_Tp, _Up &&))
  constexpr __dmo_optional(_Up &&__u)
      : __has_(true), __v_(static_cast<_Up &&>(__u)) {}
  constexpr bool has_value() const { return __has_; }
  constexpr const _Tp &operator*() const { return __v_; }
  constexpr const _Tp *operator->() const { return &__v_; }
};
// Up to 16 annotations, from a braced list: .annotations = {r1, r2}.
struct __dmo_infos {
  info __v_[16] = {};
  __SIZE_TYPE__ __n_ = 0;
  constexpr __dmo_infos() = default;
  template <class... _Ts>
    requires(sizeof...(_Ts) <= 16 && (__is_same(_Ts, info) && ...))
  consteval __dmo_infos(_Ts... __ts) : __v_{__ts...}, __n_(sizeof...(_Ts)) {}
  constexpr const info *data() const { return __v_; }
  constexpr __SIZE_TYPE__ size() const { return __n_; }
};
#endif

/// The options of a data member that data_member_spec describes; a name
/// may be given as a string or a UTF-8 string.
struct data_member_options {
  struct __name_type {
#if __CLANG_META_DEFINE_STD
    bool __is_u8_;
    u8string __u8_;
    string __s_;

    template <class _Tp>
      requires constructible_from<u8string, _Tp>
    consteval __name_type(_Tp &&__input)
        : __is_u8_(true), __u8_(static_cast<_Tp &&>(__input)) {}
    template <class _Tp>
      requires constructible_from<string, _Tp>
    consteval __name_type(_Tp &&__input)
        : __is_u8_(false), __s_(static_cast<_Tp &&>(__input)) {}

    consteval const char8_t *__u8_data() const { return __u8_.data(); }
    consteval const char *__data() const { return __s_.data(); }
    consteval __SIZE_TYPE__ __size() const {
      return __is_u8_ ? __u8_.size() : __s_.size();
    }
#else
    bool __is_u8_ = false;
    const char8_t *__u8_ = nullptr;
    const char *__s_ = nullptr;

    constexpr __name_type() = default;
    consteval __name_type(const char8_t *__input)
        : __is_u8_(true), __u8_(__input) {}
    consteval __name_type(const char *__input) : __s_(__input) {}

    consteval const char8_t *__u8_data() const { return __u8_; }
    consteval const char *__data() const { return __s_; }
    consteval __SIZE_TYPE__ __size() const {
      if (!__is_u8_)
        return __builtin_strlen(__s_);
      __SIZE_TYPE__ __n = 0;
      while (__u8_[__n])
        ++__n;
      return __n;
    }
#endif
  };

  __dmo_optional<__name_type> name;
  __dmo_optional<int> alignment;
  __dmo_optional<int> bit_width;
  bool no_unique_address = false;
  __dmo_infos annotations = {};
};

/// A description of a data member of type \p __type with the name,
/// alignment, bit width, [[no_unique_address]] and annotations of
/// \p __options, for define_aggregate.
// The checks of the options are the builtin's (std::meta::exception).
consteval info data_member_spec(info __type,
                                data_member_options __options = {}) {
  bool __has_align = __options.alignment.has_value();
  int __align = __has_align ? *__options.alignment : 0;
  bool __has_width = __options.bit_width.has_value();
  int __width = __has_width ? *__options.bit_width : 0;
  bool __nua = __options.no_unique_address;
  const info *__ann = __options.annotations.data();
  __SIZE_TYPE__ __n_ann = __options.annotations.size();
  if (__options.name.has_value() && __options.name->__is_u8_)
    return __builtin_meta_data_member_spec(
        __type, __options.name->__u8_data(), __options.name->__size(), true,
        __has_align, __align, __has_width, __width, __nua, __ann, __n_ann);
  if (__options.name.has_value())
    return __builtin_meta_data_member_spec(
        __type, __options.name->__data(), __options.name->__size(), true,
        __has_align, __align, __has_width, __width, __nua, __ann, __n_ann);
  return __builtin_meta_data_member_spec(__type, "", 0, false, __has_align,
                                         __align, __has_width, __width, __nua,
                                         __ann, __n_ann);
}

#if __has_include(<ranges>) && __has_include(<vector>) &&                      \
    __has_include(<initializer_list>)
/// Completes the incomplete class \p __class_type with the non-static data
/// members that the data member descriptions \p __mdescrs describe, in
/// order; returns \p __class_type.
template <reflection_range _Rp = initializer_list<info>>
consteval info define_aggregate(info __class_type, _Rp &&__mdescrs) {
  if constexpr (ranges::contiguous_range<_Rp> && ranges::sized_range<_Rp>) {
    return __builtin_meta_define_aggregate(
        __class_type, ranges::data(__mdescrs), ranges::size(__mdescrs));
  } else {
    vector<info> __v;
    for (info __r : __mdescrs)
      __v.push_back(__r);
    return __builtin_meta_define_aggregate(__class_type, __v.data(),
                                           __v.size());
  }
}
#else
template <__SIZE_TYPE__ _Np>
consteval info define_aggregate(info __class_type,
                                const info (&__mdescrs)[_Np]) {
  return __builtin_meta_define_aggregate(__class_type, __mdescrs, _Np);
}
template <class _Rp>
  requires requires(const _Rp &__r) {
    static_cast<const info *>(__r.data());
    static_cast<__SIZE_TYPE__>(__r.size());
  }
consteval info define_aggregate(info __class_type, const _Rp &__mdescrs) {
  return __builtin_meta_define_aggregate(__class_type, __mdescrs.data(),
                                         __mdescrs.size());
}
#endif

#undef __CLANG_META_DEFINE_STD

// [meta.define.static]: reflect_constant_string and reflect_constant_array
// on an array of reflections of the values.
template <class _Tp>
consteval info __reflect_constant_array_of(const info *__vals,
                                           __SIZE_TYPE__ __n) {
  return __builtin_meta_reflect_constant_array(^^_Tp, __vals, __n);
}

#if __has_include(<ranges>) && __has_include(<vector>) &&                      \
    __has_include(<array>) && __has_include(<span>)
} // namespace meta
} // namespace std
#include <array>
#include <ranges>
#include <span>
#include <vector>
namespace std {
namespace meta {

// The reflections of the elements of a range whose size is known go into
// an array of that size: a vector's checks on each push_back are steps of
// constant evaluation. _Terminate: append _Tp() (a string's terminating
// null).
template <class _Tp, bool _Terminate, class _Rp>
consteval info __reflect_constant_sized(_Rp &&__r, __SIZE_TYPE__ __n) {
  // Numbers in contiguous memory: read in one go.
  if constexpr (ranges::contiguous_range<_Rp> &&
                is_same_v<remove_cv_t<ranges::range_value_t<_Rp>>, _Tp> &&
                (is_arithmetic_v<_Tp> || is_enum_v<_Tp>))
    return __builtin_meta_reflect_constant_array_of(^^_Tp, ranges::data(__r),
                                                    __n, _Terminate);
  info *__v = new info[__n + _Terminate];
  __SIZE_TYPE__ __i = 0;
  // An array is read up to __n, which leaves out a string literal's
  // terminating null; any other range is read to its end.
  if constexpr (is_array_v<remove_reference_t<_Rp>>) {
    for (; __i != __n; ++__i)
      __v[__i] = meta::reflect_constant(static_cast<_Tp>(__r[__i]));
  } else {
    for (auto &&__e : __r)
      __v[__i++] = meta::reflect_constant(_Tp(static_cast<decltype(__e)>(__e)));
  }
  if constexpr (_Terminate)
    __v[__i++] = meta::reflect_constant(_Tp());
  info __res = meta::__reflect_constant_array_of<_Tp>(__v, __i);
  delete[] __v;
  return __res;
}

/// A reflection of a constant array (a template parameter object) holding
/// the characters of \p __r followed by a terminating null; a string
/// literal's own null is not repeated.
template <ranges::input_range _Rp>
consteval info reflect_constant_string(_Rp &&__r) {
  using _CharT = remove_cvref_t<ranges::range_value_t<_Rp>>;
  if constexpr (is_array_v<remove_reference_t<_Rp>>) {
    // A string literal object without its terminating null.
    __SIZE_TYPE__ __n = extent_v<remove_reference_t<_Rp>>;
    if (__n && std::is_string_literal(__r))
      --__n;
    return meta::__reflect_constant_sized<_CharT, true>(__r, __n);
  } else if constexpr (ranges::sized_range<_Rp>) {
    return meta::__reflect_constant_sized<_CharT, true>(
        __r, static_cast<__SIZE_TYPE__>(ranges::size(__r)));
  } else {
    vector<info> __v;
    for (auto &&__c : __r)
      __v.push_back(meta::reflect_constant(static_cast<_CharT>(__c)));
    __v.push_back(meta::reflect_constant(_CharT()));
    return meta::__reflect_constant_array_of<_CharT>(__v.data(), __v.size());
  }
}

/// A reflection of a constant array (a template parameter object) holding
/// the elements of \p __r; for an empty range, of an empty std::array.
template <ranges::input_range _Rp>
consteval info reflect_constant_array(_Rp &&__r) {
  using _Tp = ranges::range_value_t<_Rp>;
  if constexpr (ranges::sized_range<_Rp>) {
    __SIZE_TYPE__ __n = static_cast<__SIZE_TYPE__>(ranges::size(__r));
    if (__n == 0)
      return meta::reflect_constant(array<_Tp, 0>{});
    return meta::__reflect_constant_sized<_Tp, false>(__r, __n);
  } else {
    vector<info> __v;
    for (auto &&__e : __r)
      __v.push_back(
          meta::reflect_constant(_Tp(static_cast<decltype(__e)>(__e))));
    if (__v.empty())
      return meta::reflect_constant(array<_Tp, 0>{});
    return meta::__reflect_constant_array_of<_Tp>(__v.data(), __v.size());
  }
}

} // namespace meta

/// A pointer to the first character of a static, NUL-terminated copy of
/// the string \p __r (reflect_constant_string).
template <ranges::input_range _Rp>
consteval const ranges::range_value_t<_Rp> *define_static_string(_Rp &&__r) {
  using _CharT = ranges::range_value_t<_Rp>;
  return meta::extract<const _CharT *>(meta::reflect_constant_string(__r));
}

/// A span over a static copy of the elements of \p __r
/// (reflect_constant_array); empty for an empty range.
template <ranges::input_range _Rp>
consteval span<const ranges::range_value_t<_Rp>>
define_static_array(_Rp &&__r) {
  using _Tp = ranges::range_value_t<_Rp>;
  meta::info __array = meta::reflect_constant_array(__r);
  if (meta::is_array_type(meta::type_of(__array)))
    return span<const _Tp>(meta::extract<const _Tp *>(__array),
                           meta::extent(meta::type_of(__array)));
  return span<const _Tp>();
}

/// A pointer to a static constant copy of \p __t (for a class: a template
/// parameter object).
template <class _Tp>
consteval const remove_cvref_t<_Tp> *define_static_object(_Tp &&__t) {
  using _Up = remove_cvref_t<_Tp>;
  if constexpr (is_class_v<_Up>)
    return addressof(meta::extract<const _Up &>(
        meta::reflect_constant(static_cast<_Tp &&>(__t))));
  else
    return std::define_static_array(span(addressof(__t), 1)).data();
}

#else
// Without the standard library's ranges: arrays; each function is the one
// of the same name above, for an array.
template <class _CharT, __SIZE_TYPE__ _Np>
consteval info reflect_constant_string(const _CharT (&__r)[_Np]) {
  info __v[_Np + 1];
  __SIZE_TYPE__ __n = std::is_string_literal(__r) ? _Np - 1 : _Np;
  for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i)
    __v[__i] = meta::reflect_constant(__r[__i]);
  __v[__n] = meta::reflect_constant(_CharT());
  return meta::__reflect_constant_array_of<_CharT>(__v, __n + 1);
}

template <class _Tp, __SIZE_TYPE__ _Np>
consteval info reflect_constant_array(const _Tp (&__r)[_Np]) {
  info __v[_Np];
  for (__SIZE_TYPE__ __i = 0; __i != _Np; ++__i)
    __v[__i] = meta::reflect_constant(__r[__i]);
  return meta::__reflect_constant_array_of<_Tp>(__v, _Np);
}

} // namespace meta

template <class _CharT, __SIZE_TYPE__ _Np>
consteval const _CharT *define_static_string(const _CharT (&__r)[_Np]) {
  return meta::extract<const _CharT *>(meta::reflect_constant_string(__r));
}

template <class _Tp>
  requires(__is_class(__remove_cvref(_Tp)))
consteval const __remove_cvref(_Tp) *define_static_object(_Tp &&__t) {
  using _Up = __remove_cvref(_Tp);
  return __builtin_addressof(meta::extract<const _Up &>(
      meta::reflect_constant(static_cast<_Tp &&>(__t))));
}
#endif

} // namespace std

#endif // __CLANG_META_DEFINE_H
