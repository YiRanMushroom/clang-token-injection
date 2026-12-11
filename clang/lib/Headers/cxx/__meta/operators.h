/*===---- __meta/operators.h - <meta>: the operators enumeration -------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * std::meta::operators under a reserved name, for <meta> (<__meta/names.h>
 * names it operators) and for the built-in token sequence type
 * (<__meta/token_sequence.h>: an operator is a token to interpolate).
 */

#ifndef __CLANG_META_OPERATORS_H
#define __CLANG_META_OPERATORS_H

// A system header also where the compiler includes it by its path (not
// through the include path): diagnostics name the program's line.
#pragma GCC system_header

namespace std {
namespace meta {

// The enumerators are in the order of OperatorIndices in
// clang/lib/AST/Meta/MetaNames.cpp.
enum class __operators {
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
  op_return_void, // -ftoken-injection, spec 16c
};

} // namespace meta
} // namespace std

#endif // __CLANG_META_OPERATORS_H
