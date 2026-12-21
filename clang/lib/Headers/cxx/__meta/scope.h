/*===---- __meta/scope.h - <meta>: current scope (P3795) -------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_SCOPE_H
#define __CLANG_META_SCOPE_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/members.h>
#include <__meta/predicates.h>
#include <__meta/types.h>

namespace std {
namespace meta {

// [meta.reflection.scope] (P3795): the function, class or namespace of the
// point the call appears in, the scope of access_context::current() (also as
// a default argument: then the caller's; a consteval block is not a scope of
// its own).

/// The function the current scope is; throws if it is not a function.
consteval info current_function() {
  info __s = __builtin_meta_access_context();
  if (!is_function(__s))
    __library_error("current scope does not represent a function");
  return __s;
}

/// The class the current scope is, or the class of the member function it
/// is; throws otherwise.
consteval info current_class() {
  info __s = __builtin_meta_access_context();
  if (is_function(__s) && is_class_member(__s))
    __s = parent_of(__s);
  if (!is_type(__s) || !is_class_type(__s))
    __library_error(
        "current scope does not represent a class nor a member function");
  return __s;
}

/// The innermost namespace that encloses the current scope (or is it).
consteval info current_namespace() {
  info __s = __builtin_meta_access_context();
  while (!is_namespace(__s))
    __s = parent_of(__s);
  return __s;
}

} // namespace meta
} // namespace std

#endif // __CLANG_META_SCOPE_H
