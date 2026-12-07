/*===---- __meta/access.h - <meta>: access contexts ---===
 *
 * Copyright 2025 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_ACCESS_H
#define __CLANG_META_ACCESS_H

#include <__meta/core.h>

namespace std {
namespace meta {

// [meta.reflection.access.context] and [meta.reflection.access.queries].
// Adapted from brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3daea842, libcxx/include/meta (access_context, lines 1499-1534;
// is_accessible, 1536-1544). An unchecked context has a null scope: the member
// queries then check nothing (the contract with __builtin_meta_members_gather
// and __builtin_meta_is_accessible).
class access_context {
  info __scope_;
  info __designating_class_;

  consteval access_context(info __scope, info __designating_class) noexcept
      : __scope_(__scope), __designating_class_(__designating_class) {}

  friend struct structural_interface<access_context>;

public:
  access_context() = delete;

  consteval info scope() const { return __scope_; }
  consteval info designating_class() const { return __designating_class_; }

  static consteval access_context unprivileged() noexcept {
    return access_context(^^::, info());
  }
  static consteval access_context unchecked() noexcept {
    return access_context(info(), info());
  }
  // The scope of the function, class or namespace the call of current()
  // appears in (also as a default argument: then the caller's).
  static consteval access_context current() noexcept {
    return access_context(__builtin_meta_access_context(), info());
  }

  consteval access_context via(info __cls) const {
    return access_context(__scope_,
                          __builtin_meta_check_designating_class(__cls));
  }
};

consteval bool is_accessible(info __r, access_context __ctx) {
  return __builtin_meta_is_accessible(__r, __ctx.scope(),
                                      __ctx.designating_class());
}

consteval bool is_public(info __r) { return __builtin_meta_is_public(__r); }
consteval bool is_protected(info __r) {
  return __builtin_meta_is_protected(__r);
}
consteval bool is_private(info __r) { return __builtin_meta_is_private(__r); }

// Whether a query in the context leaves something out that it lists
// unchecked (the counts of __builtin_meta_members_gather; queries 1 bases,
// 3 non-static data members, 4 subobjects: clang::meta::MemberQuery).
consteval bool __has_inaccessible(info __r, unsigned __query,
                                  access_context __ctx) {
  return __builtin_meta_members_gather(nullptr, 0, __r, __query, info(),
                                       info()) !=
         __builtin_meta_members_gather(nullptr, 0, __r, __query, __ctx.scope(),
                                       __ctx.designating_class());
}
consteval bool has_inaccessible_nonstatic_data_members(info __r,
                                                       access_context __ctx) {
  return __has_inaccessible(__r, 3, __ctx);
}
consteval bool has_inaccessible_bases(info __r, access_context __ctx) {
  return __has_inaccessible(__r, 1, __ctx);
}
consteval bool has_inaccessible_subobjects(info __r, access_context __ctx) {
  return __has_inaccessible(__r, 4, __ctx);
}

} // namespace meta
} // namespace std

#endif // __CLANG_META_ACCESS_H
