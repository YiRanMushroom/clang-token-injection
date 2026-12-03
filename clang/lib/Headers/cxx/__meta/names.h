/*===---- __meta/names.h - <meta>: names and source locations ---===
 *
 * Copyright 2024 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * [meta.reflection.operators], [meta.reflection.names] (G1).
 *
 * Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942
 * (libcxx/include/meta: enum operators, operator_of, symbol_of, u8symbol_of,
 * source_location_of): on the __builtin_meta_* builtins, working with any
 * standard library (string_view and source_location only if it has them);
 * symbol_of gives "^=" and "co_await" as specified (the fork has "^" and
 * "coawait") and throws std::meta::exception for a value that is not an
 * enumerator (P3560R2).
 */

#ifndef __CLANG_META_NAMES_H
#define __CLANG_META_NAMES_H

#include <__meta/core.h>
#include <__meta/exception.h>

#if __has_include(<version>)
#include <version>
#endif
#if __has_include(<string_view>)
#include <string_view>
#endif
#if __has_include(<source_location>)
#include <source_location>
#endif

namespace std {
namespace meta {

// The enumerators are in the order of OperatorIndices in
// clang/lib/AST/Meta/MetaNames.cpp.
enum class operators {
  op_new = 1, op_delete, op_array_new, op_array_delete, op_co_await,
  op_parentheses, op_square_brackets, op_arrow, op_arrow_star, op_tilde,
  op_exclamation, op_plus, op_minus, op_star, op_slash, op_percent, op_caret,
  op_ampersand, op_pipe, op_equals, op_plus_equals, op_minus_equals,
  op_star_equals, op_slash_equals, op_percent_equals, op_caret_equals,
  op_ampersand_equals, op_pipe_equals, op_equals_equals, op_exclamation_equals,
  op_less, op_greater, op_less_equals, op_greater_equals, op_spaceship,
  op_ampersand_ampersand, op_pipe_pipe, op_less_less, op_greater_greater,
  op_less_less_equals, op_greater_greater_equals, op_plus_plus, op_minus_minus,
  op_comma,
};
using enum operators;

consteval operators operator_of(info __r) {
  return static_cast<operators>(__builtin_meta_operator_of(__r));
}

consteval bool has_identifier(info __r) {
  return __builtin_meta_has_identifier(__r);
}

#if defined(__cpp_lib_string_view)
// The symbols of the operators, indexed by enumerator - 1.
template <class _CharT> struct __operator_symbols;
template <> struct __operator_symbols<char> {
  static constexpr const char *__s[] = {
      "new", "delete", "new[]", "delete[]", "co_await", "()", "[]", "->",
      "->*", "~", "!", "+", "-", "*", "/", "%", "^", "&", "|", "=", "+=",
      "-=", "*=", "/=", "%=", "^=", "&=", "|=", "==", "!=", "<", ">", "<=",
      ">=", "<=>", "&&", "||", "<<", ">>", "<<=", ">>=", "++", "--", ","};
};
template <> struct __operator_symbols<char8_t> {
  static constexpr const char8_t *__s[] = {
      u8"new", u8"delete", u8"new[]", u8"delete[]", u8"co_await", u8"()",
      u8"[]", u8"->", u8"->*", u8"~", u8"!", u8"+", u8"-", u8"*", u8"/",
      u8"%", u8"^", u8"&", u8"|", u8"=", u8"+=", u8"-=", u8"*=", u8"/=",
      u8"%=", u8"^=", u8"&=", u8"|=", u8"==", u8"!=", u8"<", u8">", u8"<=",
      u8">=", u8"<=>", u8"&&", u8"||", u8"<<", u8">>", u8"<<=", u8">>=",
      u8"++", u8"--", u8","};
};

#if !__has_feature(cxx_exceptions)
// Called only when the value is not an enumerator, without exceptions: not
// constexpr, so the evaluation stops at the call with a note naming it.
void __symbol_of_requires_an_enumerator_of_operators();
#endif

// Throws std::meta::exception (P3560R2) if __op is not an enumerator.
template <class _CharT>
consteval const _CharT *__symbol_of(operators __op, info __from) {
  __SIZE_TYPE__ __i = static_cast<__SIZE_TYPE__>(__op) - 1;
  if (__i >= sizeof(__operator_symbols<_CharT>::__s) /
                 sizeof(__operator_symbols<_CharT>::__s[0])) {
#if __has_feature(cxx_exceptions)
    throw std::meta::exception(
        u8"the value is not an enumerator of std::meta::operators", __from);
#else
    __symbol_of_requires_an_enumerator_of_operators();
#endif
  }
  return __operator_symbols<_CharT>::__s[__i];
}

// ^^symbol_of names this function alone: symbol_of(punctuator) of
// <__meta/tokens.h> is declared later (tokens.h includes this header).
consteval string_view symbol_of(operators __op) {
  return string_view(__symbol_of<char>(__op, ^^symbol_of));
}
consteval u8string_view u8symbol_of(operators __op) {
  return u8string_view(__symbol_of<char8_t>(__op, ^^u8symbol_of));
}

consteval string_view identifier_of(info __r) {
  return string_view(__builtin_meta_identifier_of(__r));
}
consteval u8string_view u8identifier_of(info __r) {
  return u8string_view(__builtin_meta_u8identifier_of(__r));
}

consteval string_view display_string_of(info __r) {
  return string_view(__builtin_meta_display_string_of(__r));
}
consteval u8string_view u8display_string_of(info __r) {
  return u8string_view(__builtin_meta_u8display_string_of(__r));
}
#endif // __cpp_lib_string_view

#if defined(__cpp_lib_source_location)
consteval source_location source_location_of(info __r) {
  return source_location::current(__builtin_meta_source_location_of(__r));
}
#endif // __cpp_lib_source_location

} // namespace meta
} // namespace std

#endif // __CLANG_META_NAMES_H
