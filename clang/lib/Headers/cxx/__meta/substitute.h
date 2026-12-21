/*===---- __meta/substitute.h - <meta>: substitute and extract -------------===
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
 * [meta.reflection.extract], constant_of and object_of.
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

/// The value, object, function or member \p __r reflects, as a _Tp: a value
/// for a non-reference _Tp, a reference to the object or function for a
/// reference _Tp, a pointer (to member) for a pointer _Tp.
template <class _Tp>
  requires(!__is_rvalue_reference(_Tp))
consteval _Tp extract(info __r) {
  // For a class type the builtin designates the object; the return copies it.
  return __builtin_meta_extract(static_cast<_Tp (*)()>(nullptr), __r);
}

/// A reflection of the value \p __value as a template argument would hold
/// it: a value, or for a class type a template parameter object.
template <class _Tp>
consteval info reflect_constant(_Tp __value) {
  return __builtin_meta_reflect_constant(__value);
}

/// A reflection of the object \p __obj (one that a reference template
/// argument could refer to).
template <class _Tp>
  requires(!__is_function(_Tp))
consteval info reflect_object(_Tp &__obj) {
  return __builtin_meta_reflect_object(__obj);
}

/// A reflection of the function \p __fn.
template <class _Tp>
  requires(__is_function(_Tp))
consteval info reflect_function(_Tp &__fn) {
  return __builtin_meta_reflect_function(__fn);
}

/// A reflection of the value of the constant \p __r reflects (a variable
/// usable in constant expressions, an enumerator, a template parameter
/// object...): what reflect_constant gives for that value.
consteval info constant_of(info __r) {
  return __builtin_meta_constant_of(__r);
}

/// A reflection of the object the variable \p __r reflects (for a
/// reference: the object it refers to).
consteval info object_of(info __r) { return __builtin_meta_object_of(__r); }

} // namespace meta
} // namespace std

// substitute and can_substitute take a range of reflections: they need the
// standard library's <ranges> and <vector>.
#if __has_include(<ranges>) && __has_include(<vector>) &&                      \
    __has_include(<initializer_list>)
#include <initializer_list>
#include <ranges>
#include <vector>

namespace std {
namespace meta {

/// An input range whose elements are info.
template <class _Rp>
concept reflection_range =
    ranges::input_range<_Rp> && same_as<ranges::range_value_t<_Rp>, info> &&
    same_as<remove_cvref_t<ranges::range_reference_t<_Rp>>, info>;

/// Whether the template \p __templ can be substituted with the template
/// arguments \p __args (reflections), as substitute would.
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

/// A reflection of the template \p __templ specialized with the template
/// arguments \p __args (reflections).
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
