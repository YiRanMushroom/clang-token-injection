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

// [meta.reflection.access.context]. G3 provides the shell the member queries
// take: the scope and designating class, unprivileged() and unchecked().
// G4 adds current() and via(). Adapted from the access_context of
// brevzin/llvm-project, branch compiler-explorer/barry, commit 954c3daea842,
// libcxx/include/meta (lines 1499-1526). An unchecked context has a null
// scope: the member queries then check nothing (the contract with
// __builtin_meta_members_gather).
class access_context {
  info __scope_;
  info __designating_class_;

  consteval access_context(info __scope, info __designating_class) noexcept
      : __scope_(__scope), __designating_class_(__designating_class) {}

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
};

} // namespace meta
} // namespace std

#endif // __CLANG_META_ACCESS_H
