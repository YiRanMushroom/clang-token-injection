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
// its own). Behaviour and messages as the GCC fork.
// FIXME: these errors are thrown by <meta> itself (as symbol_of's), so
// where() is the throw below, not the program's call as for the errors of the
// builtins; a builtin raising them through the evaluator's thrower would make
// it one path.

#if !__has_feature(cxx_exceptions)
// Called only on the error, without exceptions: not constexpr, so the
// evaluation stops at the call with a note naming it.
void __current_scope_does_not_represent_a_function();
void __current_scope_does_not_represent_a_class_nor_a_member_function();
#endif

consteval info current_function() {
  info __s = __builtin_meta_access_context();
  if (!is_function(__s)) {
#if __has_feature(cxx_exceptions)
    throw std::meta::exception(u8"current scope does not represent a function",
                               ^^current_function);
#else
    __current_scope_does_not_represent_a_function();
#endif
  }
  return __s;
}

consteval info current_class() {
  info __s = __builtin_meta_access_context();
  if (is_function(__s) && is_class_member(__s))
    __s = parent_of(__s);
  if (!is_type(__s) || !is_class_type(__s)) {
#if __has_feature(cxx_exceptions)
    throw std::meta::exception(
        u8"current scope does not represent a class nor a member function",
        ^^current_class);
#else
    __current_scope_does_not_represent_a_class_nor_a_member_function();
#endif
  }
  return __s;
}

consteval info current_namespace() {
  info __s = __builtin_meta_access_context();
  while (!is_namespace(__s))
    __s = parent_of(__s);
  return __s;
}

} // namespace meta
} // namespace std

#endif // __CLANG_META_SCOPE_H
