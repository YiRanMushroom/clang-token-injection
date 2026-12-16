/*===---- __meta/params.h - <meta>: function parameters (P3096) ---===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_PARAMS_H
#define __CLANG_META_PARAMS_H

#include <__meta/core.h>
#include <__meta/members.h>

// [meta.reflection.queries]: the function parameter queries (R8). Evaluated
// by clang/lib/AST/Meta/MetaParams.cpp. has_ellipsis_parameter is
// is_vararg_function (<__meta/predicates.h>) in C++26.

namespace std {
namespace meta {

/// \return \c true if \p __r represents a function parameter.
consteval bool is_function_parameter(info __r) {
  return __builtin_meta_is_function_parameter(__r);
}
/// \return \c true if \p __r represents an explicit object parameter.
consteval bool is_explicit_object_parameter(info __r) {
  return __builtin_meta_is_explicit_object_parameter(__r);
}
/// \return \c true if \p __r represents a function parameter for which a
/// declaration of its function (or of the templated function it is a
/// specialization of) specifies a default argument.
consteval bool has_default_argument(info __r) {
  return __builtin_meta_has_default_argument(__r);
}
/// \return the reflection of the return type of the function or function
/// type \p __r represents.
consteval info return_type_of(info __r) {
  return __builtin_meta_return_type_of(__r);
}
/// The return type as written in the declaration of the function \p __r: a
/// type alias written as the whole type is kept (dealias strips it);
/// otherwise return_type_of(__r) (spec 16e).
consteval info declared_return_type_of(info __r) {
  return __builtin_meta_declared_return_type_of(__r);
}
/// \return the reflection of the parameter variable that corresponds to the
/// function parameter \p __r; the evaluation must happen in the body of that
/// function.
consteval info variable_of(info __r) {
  return __builtin_meta_variable_of(__r);
}

} // namespace meta
} // namespace std

#if __has_include(<vector>)
namespace std {
namespace meta {

/// \return the parameters of the function \p __r represents, or the types in
/// the parameter-type-list of the function type \p __r represents (query 7 of
/// the native gather, clang::meta::MemberQuery::Parameters).
consteval vector<info> parameters_of(info __r) {
  return __gather_members(__r, 7);
}

} // namespace meta
} // namespace std
#endif

#endif // __CLANG_META_PARAMS_H
