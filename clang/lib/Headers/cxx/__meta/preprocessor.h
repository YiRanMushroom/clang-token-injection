/*===---- __meta/preprocessor.h - <meta>: preprocessor macros from code ----===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Preprocessor macros from code (recon/spec/behavior.md 3.9): preprocessor
 * contexts and their parts, preprocessor_definitions and preprocess, on
 * __builtin_ti_preprocessor, __builtin_ti_preprocessor_query and
 * __builtin_ti_preprocessor_text (clang/include/clang/Basic/
 * BuiltinsTokenInjection.td; evaluated in clang/lib/AST/Meta/
 * MetaPreprocessor.cpp).
 */

#ifndef __CLANG_META_PREPROCESSOR_H
#define __CLANG_META_PREPROCESSOR_H

#include <__meta/core.h>
#include <__meta/tokens.h>

// preprocessor_definitions needs the standard library (as members_of);
// the rest does not.
#if __has_include(<string_view>) && __has_include(<utility>) &&                \
    __has_include(<vector>)
#define __CLANG_META_PP_DEFINITIONS 1
#include <string_view>
#include <utility>
#include <vector>
#endif

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {

/// The preprocessor context of the point of the program where the evaluation
/// that calls it takes place.
consteval info current_preprocessor_context() {
  return __builtin_ti_preprocessor(0);
}

/// The preprocessor macros defined at the point of the context __c.
consteval info macro_definitions_of(info __c) {
  return __builtin_ti_preprocessor(1, __c);
}

/// The translation unit of the point of the context __c: its __COUNTER__.
consteval info translation_unit_of(info __c) {
  return __builtin_ti_preprocessor(2, __c);
}

/// The file and line of the point of the context __c.
consteval info evaluation_place_of(info __c) {
  return __builtin_ti_preprocessor(3, __c);
}

#ifdef __CLANG_META_PP_DEFINITIONS
/// One pair per macro of __d: the name (with the parameter list of a
/// function-like macro) and the replacement list, its tokens separated by
/// single spaces.
consteval vector<pair<string_view, string_view>>
preprocessor_definitions(info __d) {
  long __n = __builtin_ti_preprocessor_query(0, __d);
  vector<pair<string_view, string_view>> __r;
  __r.reserve(static_cast<__SIZE_TYPE__>(__n));
  for (long __i = 0; __i < __n; ++__i)
    __r.emplace_back(string_view(__builtin_ti_preprocessor_text(0, __d, __i)),
                     string_view(__builtin_ti_preprocessor_text(1, __d, __i)));
  return __r;
}
#endif

/// The tokens __s after macro replacement with the macros of __d; __LINE__
/// and __FILE__ from the place __pl, __COUNTER__ from the translation unit
/// __tu.
consteval token_sequence preprocess(info __d, info __tu, info __pl,
                                    token_sequence __s) {
  return token_sequence(__token_tag(),
                        __builtin_ti_preprocessor(4, __d, __tu, __pl,
                                                  __s.__info()));
}

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#undef __CLANG_META_PP_DEFINITIONS

#endif // __CLANG_META_PREPROCESSOR_H
