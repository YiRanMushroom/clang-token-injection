/*===---- __meta/names.h - <meta>: names and source locations --------------===
 *
 * Copyright 2024 Bloomberg Finance L.P.
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * [meta.reflection.operators], [meta.reflection.names].
 *
 * Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942
 * (libcxx/include/meta: enum operators, operator_of, symbol_of, u8symbol_of,
 * source_location_of): on the __builtin_meta_* builtins, working with any
 * standard library (string_view and source_location only if it has them);
 * symbol_of gives "^=" and "co_await" as specified (bloomberg/clang-p2996 has
 * "^" and "coawait") and throws std::meta::exception for a value that is not an
 * enumerator (P3560R2).
 */

#ifndef __CLANG_META_NAMES_H
#define __CLANG_META_NAMES_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/operators.h>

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

/// The operators an operator function can be declared for (op_plus for
/// operator+, ...).
using operators = __operators;

using enum operators;

/// The operator that the operator function or operator function template
/// \p __r is declared for.
consteval operators operator_of(info __r) {
  return static_cast<operators>(__builtin_meta_operator_of(__r));
}

/// Whether the entity \p __r is named by an identifier: false for an
/// unnamed entity, a constructor, destructor, operator function or
/// conversion function.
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
      ">=", "<=>", "&&", "||", "<<", ">>", "<<=", ">>=", "++", "--", ",",
      "return void"};
};
template <> struct __operator_symbols<char8_t> {
  static constexpr const char8_t *__s[] = {
      u8"new", u8"delete", u8"new[]", u8"delete[]", u8"co_await", u8"()",
      u8"[]", u8"->", u8"->*", u8"~", u8"!", u8"+", u8"-", u8"*", u8"/",
      u8"%", u8"^", u8"&", u8"|", u8"=", u8"+=", u8"-=", u8"*=", u8"/=",
      u8"%=", u8"^=", u8"&=", u8"|=", u8"==", u8"!=", u8"<", u8">", u8"<=",
      u8">=", u8"<=>", u8"&&", u8"||", u8"<<", u8">>", u8"<<=", u8">>=",
      u8"++", u8"--", u8",", u8"return void"};
};

// Throws std::meta::exception (P3560R2) if __op is not an enumerator.
template <class _CharT>
consteval const _CharT *__symbol_of(operators __op) {
  __SIZE_TYPE__ __i = static_cast<__SIZE_TYPE__>(__op) - 1;
  if (__i >= sizeof(__operator_symbols<_CharT>::__s) /
                 sizeof(__operator_symbols<_CharT>::__s[0]))
    __library_error("the value is not an enumerator of std::meta::operators");
  return __operator_symbols<_CharT>::__s[__i];
}

// The NUL-terminated characters a builtin gives, as a view of known length:
// string_view(__s) counts them with char_traits::length, a loop over them in
// constant evaluation (about 800 steps for a name). A UTF-8 view has the
// length of the same text in the ordinary literal encoding, which is UTF-8
// in Clang.
consteval string_view __view_of(const char *__s) {
  return string_view(__s, __builtin_strlen(__s));
}
consteval u8string_view __u8view_of(const char8_t *__s, const char *__same) {
  return u8string_view(__s, __builtin_strlen(__same));
}

/// The spelling of the operator \p __op ("+" for op_plus).
// A template, so that in native code std::meta::native::symbol_of (found
// along with this one by argument-dependent lookup on the enumeration) is
// chosen.
template <class = void> consteval string_view symbol_of(operators __op) {
  return __view_of(__symbol_of<char>(__op));
}
/// The spelling of the operator \p __op, in UTF-8.
// A template for the reason symbol_of is.
template <class = void>
consteval u8string_view u8symbol_of(operators __op) {
  const char8_t *__s = __symbol_of<char8_t>(__op);
  return __u8view_of(__s, __symbol_of<char>(__op));
}

/// The identifier of the entity \p __r (has_identifier); throws if it has
/// none.
consteval string_view identifier_of(info __r) {
  return __view_of(__builtin_meta_identifier_of(__r));
}
/// The identifier of the entity \p __r, in UTF-8.
consteval u8string_view u8identifier_of(info __r) {
  const char8_t *__s = __builtin_meta_u8identifier_of(__r);
  return __u8view_of(__s, __builtin_meta_identifier_of(__r));
}

/// A description of \p __r for people (a name, a type, a value); the form
/// is not specified.
consteval string_view display_string_of(info __r) {
  return __view_of(__builtin_meta_display_string_of(__r));
}
/// display_string_of(\p __r), in UTF-8.
consteval u8string_view u8display_string_of(info __r) {
  const char8_t *__s = __builtin_meta_u8display_string_of(__r);
  return __u8view_of(__s, __builtin_meta_display_string_of(__r));
}

/// The name of the entity \p __r for the linker, under the target's ABI (a
/// class or enumeration: the name of its type_info); throws if it has none
/// (has_linkage_name).
consteval string_view linkage_name_of(info __r) {
  return __view_of(__builtin_meta_linkage_name_of(__r));
}
#endif // __cpp_lib_string_view

#if defined(__cpp_lib_source_location)
/// The place in the source of the latest declaration of \p __r;
/// source_location() for what has none (a value, the global namespace).
consteval source_location source_location_of(info __r) {
  return __make_location(__builtin_meta_source_location_of(__r));
}
#endif // __cpp_lib_source_location

} // namespace meta
} // namespace std

#endif // __CLANG_META_NAMES_H
