/*===---- __meta/token-reflections.h - <meta>: token reflections -----------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Token reflections (-ftoken-reflections): the tokens of
 * parts of declarations as written in this translation unit (default
 * arguments, default member initializers, function bodies, mem-initializers,
 * class definitions), and the two reflections of parts (a function body, a
 * class definition) they are asked through. The builtins
 * __builtin_ti_token_reflection / _query take an operation number first
 * (clang/include/clang/Basic/BuiltinsTokenInjection.td; evaluated in
 * clang/lib/AST/Meta/MetaTokenReflections.cpp) and throw std::meta::exception
 * (what() texts: MetaContext::fail).
 */

#ifndef __CLANG_META_TOKEN_REFLECTIONS_H
#define __CLANG_META_TOKEN_REFLECTIONS_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/tokens.h>

#if defined(__cpp_impl_token_reflections)

namespace std {
namespace meta {

/// The tokens after the '=' of the default argument of the parameter \p __r.
consteval token_sequence default_argument_of(info __r) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(0, __r));
}

/// The default member initializer of the non-static data member \p __r:
/// '= e' gives e, '{ ... }' the braces and their contents.
consteval token_sequence default_initializer_of(info __r) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(1, __r));
}

/// The initializer of the variable, non-static data member or function
/// parameter \p __r as written after its declarator: '= e' with the '=',
/// '{ ... }' or '( ... )' (a default argument: '= e'); empty when it has none.
/// After std::meta::set_initializer, the initializer it gave.
consteval token_sequence initializer_tokens_of(info __r) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(10, __r));
}

/// A reflection of the function-body of the function \p __r.
consteval info function_body_of(info __r) {
  return __builtin_ti_token_reflection(2, __r);
}

/// Whether \p __r is a reflection of a function-body (function_body_of).
consteval bool is_function_body(info __r) {
  return __builtin_ti_token_reflection_query(0, __r);
}

/// The compound-statement of the function-body \p __b with its braces; for a
/// function-try-block 'try', the compound-statement and the handlers,
/// without the ctor-initializer.
consteval token_sequence body_tokens_of(info __b) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(3, __b));
}

/// A reflection of the definition of the class \p __r.
consteval info class_definition_of(info __r) {
  return __builtin_ti_token_reflection(6, __r);
}

/// Whether \p __r is a reflection of a class definition
/// (class_definition_of).
consteval bool is_class_definition(info __r) {
  return __builtin_ti_token_reflection_query(1, __r);
}

/// The tokens between the braces of the class definition \p __d.
consteval token_sequence member_specification_tokens_of(info __d) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(7, __d));
}

/// The base-clause of the class definition \p __d without the ':'; empty
/// when there is none.
consteval token_sequence base_clause_tokens_of(info __d) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(8, __d));
}

/// The keyword a class definition is written with: class, struct or union.
enum class class_key { class_, struct_, union_ };

/// The class-key the class definition \p __d was written with.
consteval class_key class_key_of(info __d) {
  return static_cast<class_key>(__builtin_ti_token_reflection_query(2, __d));
}

} // namespace meta
} // namespace std

#if __has_include(<vector>) && __has_include(<utility>)
#include <utility>
#include <vector>

namespace std {
namespace meta {

/// One entry per mem-initializer of the function-body \p __b, in source
/// order: what it initializes (the member, the base class type or the target
/// constructor of a delegation) and its initializer with its ( ) or { }.
consteval vector<pair<info, token_sequence>> member_initializers_of(info __b) {
  long __n = __builtin_ti_token_reflection_query(3, __b);
  vector<pair<info, token_sequence>> __v;
  for (long __i = 0; __i != __n; ++__i)
    __v.emplace_back(
        __builtin_ti_token_reflection(4, __b, __i),
        token_sequence(__token_tag(),
                       __builtin_ti_token_reflection(5, __b, __i)));
  return __v;
}

} // namespace meta
} // namespace std

#endif // __has_include(<vector>) && __has_include(<utility>)

#endif // defined(__cpp_impl_token_reflections)

#endif // __CLANG_META_TOKEN_REFLECTIONS_H
