/*===---- __meta/members.h - <meta>: members, scopes and templates ---------===
 *
 * Copyright 2025 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_MEMBERS_H
#define __CLANG_META_MEMBERS_H

#include <__meta/access.h>
#include <__meta/core.h>

// [meta.reflection.queries] and [meta.reflection.member.queries]. The queries
// that return vector<info> need the standard library's <vector>; the others
// are always declared. Errors are the builtins' (thrown as
// std::meta::exception where C++26 exceptions are available).

namespace std {
namespace meta {

/// The type of the entity, value, object or data member description
/// \p __r.
consteval info type_of(info __r) { return __builtin_meta_type_of(__r); }

/// The type as written in the declaration of the variable, data member or
/// parameter \p __r: a type alias written as the whole type is kept
/// (dealias strips it); otherwise type_of(__r).
consteval info declared_type_of(info __r) {
  return __builtin_meta_declared_type_of(__r);
}

/// The class, namespace or function whose member \p __r is (for a direct
/// base relationship: the derived class).
consteval info parent_of(info __r) { return __builtin_meta_parent_of(__r); }

/// Whether parent_of(\p __r) is defined: false for the global namespace and
/// for reflections that are not of a declared entity (a value, an object).
consteval bool has_parent(info __r) { return __builtin_meta_has_parent(__r); }

/// \p __r with its aliases looked through: the entity a type or namespace
/// alias names; any other reflection unchanged.
consteval info dealias(info __r) { return __builtin_meta_dealias(__r); }

/// The template that the specialization \p __r is a specialization of.
consteval info template_of(info __r) { return __builtin_meta_template_of(__r); }

} // namespace meta
} // namespace std

#if __has_include(<vector>)
#include <vector>

namespace std {
namespace meta {

// The vector<info> queries are gathered natively (adapted from
// __gather_members of brevzin/llvm-project, branch compiler-explorer/barry,
// commit 954c3daea842, libcxx/include/meta, lines 1546-1562): the first call
// gives the count, the second writes the reflections into the vector. The
// query numbers are clang::meta::MemberQuery (clang/lib/AST/Meta/MetaEval.h).
consteval vector<info> __gather_members(info __r, unsigned __query,
                                        info __scope = info(),
                                        info __designating = info()) {
  __SIZE_TYPE__ __n = __builtin_meta_members_gather(nullptr, 0, __r, __query,
                                                     __scope, __designating);
  vector<info> __v(__n);
  if (__n)
    (void)__builtin_meta_members_gather(__v.data(), __n, __r, __query,
                                        __scope, __designating);
  return __v;
}

/// The members of the class or namespace \p __r that are accessible in
/// \p __ctx, in the order of their declarations.
consteval vector<info> members_of(info __r, access_context __ctx) {
  return __gather_members(__r, 0, __ctx.scope(), __ctx.designating_class());
}
/// The direct base class relationships of the class \p __r that are
/// accessible in \p __ctx, in declaration order.
consteval vector<info> bases_of(info __r, access_context __ctx) {
  return __gather_members(__r, 1, __ctx.scope(), __ctx.designating_class());
}
/// The static data members of the class \p __r accessible in \p __ctx.
consteval vector<info> static_data_members_of(info __r, access_context __ctx) {
  return __gather_members(__r, 2, __ctx.scope(), __ctx.designating_class());
}
/// The non-static data members of the class \p __r accessible in \p __ctx.
consteval vector<info> nonstatic_data_members_of(info __r,
                                                 access_context __ctx) {
  return __gather_members(__r, 3, __ctx.scope(), __ctx.designating_class());
}
/// The bases followed by the non-static data members of the class \p __r,
/// those accessible in \p __ctx.
consteval vector<info> subobjects_of(info __r, access_context __ctx) {
  return __gather_members(__r, 4, __ctx.scope(), __ctx.designating_class());
}
/// The enumerators of the enumeration \p __r, in declaration order.
consteval vector<info> enumerators_of(info __r) {
  return __gather_members(__r, 5);
}
/// The template arguments of the specialization \p __r.
consteval vector<info> template_arguments_of(info __r) {
  return __gather_members(__r, 6);
}

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_MEMBERS_H
