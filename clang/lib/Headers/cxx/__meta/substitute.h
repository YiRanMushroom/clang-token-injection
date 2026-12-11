/*===---- __meta/substitute.h - <meta>: substitute, extract and reflect_constant ---===
 *
 * Copyright 2024 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * [meta.reflection.substitute], [meta.reflection.result],
 * [meta.reflection.extract], constant_of and object_of (G6).
 *
 * Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942
 * (libcxx/include/meta: can_substitute, substitute, extract,
 * reflect_constant, reflect_object, reflect_function): on the
 * __builtin_meta_* builtins; substitute and can_substitute are separate
 * builtins; extract passes its type as 'T (*)()' so that T may be a reference
 * and copies a class object the builtin designates; reflection_range is new
 * ([meta.reflection.substitute]).
 */

#ifndef __CLANG_META_SUBSTITUTE_H
#define __CLANG_META_SUBSTITUTE_H

#include <__meta/core.h>

namespace std {
namespace meta {

template <class _Tp>
  requires(!__is_rvalue_reference(_Tp))
consteval _Tp extract(info __r) {
  // For a class type the builtin designates the object; the return copies it.
  return __builtin_meta_extract(static_cast<_Tp (*)()>(nullptr), __r);
}

template <class _Tp>
consteval info reflect_constant(_Tp __expr) {
  return __builtin_meta_reflect_constant(__expr);
}

template <class _Tp>
  requires(!__is_function(_Tp))
consteval info reflect_object(_Tp &__expr) {
  return __builtin_meta_reflect_object(__expr);
}

template <class _Tp>
  requires(__is_function(_Tp))
consteval info reflect_function(_Tp &__fn) {
  return __builtin_meta_reflect_function(__fn);
}

consteval info constant_of(info __r) {
  return __builtin_meta_constant_of(__r);
}

consteval info object_of(info __r) { return __builtin_meta_object_of(__r); }

} // namespace meta
} // namespace std

// substitute and can_substitute take a range of reflections: they need the
// standard library's <ranges> and <vector>.
#if __has_include(<ranges>) && __has_include(<vector>) &&                      \
    __has_include(<initializer_list>)
#include <__meta/std_parts.h>
#include <initializer_list>
#include <vector>

namespace std {
namespace meta {

template <class _Rp>
concept reflection_range =
    ranges::input_range<_Rp> && same_as<ranges::range_value_t<_Rp>, info> &&
    same_as<remove_cvref_t<ranges::range_reference_t<_Rp>>, info>;

template <reflection_range _Rp = initializer_list<info>>
consteval bool can_substitute(info __templ, _Rp &&__args) {
  if constexpr (ranges::contiguous_range<_Rp> && ranges::sized_range<_Rp>) {
    return __builtin_meta_can_substitute(__templ, ranges::data(__args),
                                         ranges::size(__args));
  } else {
    vector<info> __v;
    for (info __r : __args)
      __v.push_back(__r);
    return __builtin_meta_can_substitute(__templ, __v.data(), __v.size());
  }
}

template <reflection_range _Rp = initializer_list<info>>
consteval info substitute(info __templ, _Rp &&__args) {
  if constexpr (ranges::contiguous_range<_Rp> && ranges::sized_range<_Rp>) {
    return __builtin_meta_substitute(__templ, ranges::data(__args),
                                     ranges::size(__args));
  } else {
    vector<info> __v;
    for (info __r : __args)
      __v.push_back(__r);
    return __builtin_meta_substitute(__templ, __v.data(), __v.size());
  }
}

} // namespace meta
} // namespace std
#endif

#endif // __CLANG_META_SUBSTITUTE_H
