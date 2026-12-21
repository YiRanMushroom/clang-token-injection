/*===---- __meta/annotations.h - <meta>: annotations (P3394) ---------------===
 *
 * Copyright 2026 Jump Trading LLC
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_ANNOTATIONS_H
#define __CLANG_META_ANNOTATIONS_H

#include <__meta/core.h>
#include <__meta/members.h>

// [meta.reflection.annotation]: annotation reflection. Evaluated by
// clang/lib/AST/Meta/MetaAnnotations.cpp. type_of, constant_of and extract of
// an annotation are those of its underlying constant (<__meta/members.h>,
// <__meta/substitute.h>).

namespace std {
namespace meta {

/// \return \c true if \p __r represents an annotation.
consteval bool is_annotation(info __r) {
  return __builtin_meta_is_annotation(__r);
}

} // namespace meta
} // namespace std

#if defined(__cpp_impl_token_injection)
namespace std {
namespace meta {

/// Adds the annotation whose value __value reflects (a value or an object,
/// as reflect_constant makes) to the entity __entity, as if [[=v]] had been
/// written on its latest declaration: annotations_of lists it after the
/// annotations the entity has (project extension, -ftoken-injection). Nothing
/// if an annotation of the same type and value is already there, unless
/// __allow_duplicates. Allowed where queue_injection is: a consteval block, a
/// decorator, a metafunction a decorator result runs. Evaluated by
/// clang/lib/AST/Meta/MetaTokens.cpp (__builtin_ti_edit).
consteval void annotate(info __entity, info __value,
                        bool __allow_duplicates = false) {
  __builtin_ti_edit(0, __entity, __value, __allow_duplicates ? 1 : 0);
}

/// Removes the annotation __r reflects (an element of annotations_of) from
/// its entity: annotations_of no longer lists it; the other annotations
/// keep their reflections. Allowed where annotate is. Evaluated by
/// clang/lib/AST/Meta/MetaTokens.cpp (__builtin_ti_edit).
consteval void remove(info __r) { __builtin_ti_edit(3, __r); }

/// Whether the entity __r reflects may still be changed by its own
/// decorators: a class being defined; a function without a body, a variable
/// or data member without an initializer, while its decorators run or its
/// class is being defined. Allowed in any constant evaluation.
consteval bool is_open(info __r) {
  return __builtin_ti_edit_query(0, __r) != 0;
}

} // namespace meta
} // namespace std
#endif // defined(__cpp_impl_token_injection)

#if __has_include(<vector>)
namespace std {
namespace meta {

/// \return the annotations of every declaration of the entity \p __r
/// represents, in the order of their declarations (query 8 of the native
/// gather, clang::meta::MemberQuery::Annotations).
consteval vector<info> annotations_of(info __r) {
  return __gather_members(__r, 8);
}

// Adapted from annotations_of_with_type of brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3daea842, libcxx/include/meta: the
// filter by type is done natively by the gather.

/// \return the annotations of \p __r whose type is the type \p __type
/// represents, cv-qualifiers ignored (query 8 with the type in the scope
/// argument).
consteval vector<info> annotations_of_with_type(info __r, info __type) {
  return __gather_members(__r, 8, __type);
}

} // namespace meta
} // namespace std
#endif

#endif // __CLANG_META_ANNOTATIONS_H
