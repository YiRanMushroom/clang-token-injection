/*===---- __meta/members.h - <meta>: members, scopes and templates ---===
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

consteval info type_of(info __r) { return __builtin_meta_type_of(__r); }
consteval info parent_of(info __r) { return __builtin_meta_parent_of(__r); }
consteval bool has_parent(info __r) { return __builtin_meta_has_parent(__r); }
consteval info dealias(info __r) { return __builtin_meta_dealias(__r); }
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

consteval vector<info> members_of(info __r, access_context __ctx) {
  return __gather_members(__r, 0, __ctx.scope(), __ctx.designating_class());
}
consteval vector<info> bases_of(info __r, access_context __ctx) {
  return __gather_members(__r, 1, __ctx.scope(), __ctx.designating_class());
}
consteval vector<info> static_data_members_of(info __r, access_context __ctx) {
  return __gather_members(__r, 2, __ctx.scope(), __ctx.designating_class());
}
consteval vector<info> nonstatic_data_members_of(info __r,
                                                 access_context __ctx) {
  return __gather_members(__r, 3, __ctx.scope(), __ctx.designating_class());
}
consteval vector<info> subobjects_of(info __r, access_context __ctx) {
  return __gather_members(__r, 4, __ctx.scope(), __ctx.designating_class());
}
consteval vector<info> enumerators_of(info __r) {
  return __gather_members(__r, 5);
}
consteval vector<info> template_arguments_of(info __r) {
  return __gather_members(__r, 6);
}

// Internal (share/gcpp/std.all.cppm; recon/spec/behavior.md 5.5): the
// entities that the using-declarations and using-enum-declarations of the
// namespace __ns name, in declaration order, each once. A function is given
// for each overload named. These are names of __ns that members_of does not
// list; those of an inline namespace of __ns are not included.
consteval vector<info> __using_declared_of(info __ns) {
  return __gather_members(__ns, 9);
}

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_MEMBERS_H
