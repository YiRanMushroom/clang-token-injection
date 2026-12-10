/*===---- __meta/inject.h - <meta>: injection (token injection) ------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Injection of token sequences (P4380R1 plus extensions,
 * clang/docs/TokenInjection.rst), with -ftoken-injection: queue_injection and
 * at_runtime, on the builtin __builtin_ti_inject, whose first argument is the operation (clang/include/clang/Basic/
 * BuiltinsTokenInjection.td; evaluated in clang/lib/AST/Meta/MetaTokens.cpp).
 * The declarations are those of the GCC implementation's <meta>.
 */

#ifndef __CLANG_META_INJECT_H
#define __CLANG_META_INJECT_H

#include <__meta/core.h>
#include <__meta/tokens.h>

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {


/// Queues the statements __stmts to run during the dynamic initialization of
/// this translation unit, after the variables declared before the end of the
/// translation unit (project extension). Names in them are looked up in the
/// namespace enclosing the consteval block, or the decorated declaration (for
/// a member: its outermost class). With __allow_duplicates false, a sequence
/// equal to one queued before in the translation unit is not queued again.
consteval void at_runtime(token_sequence __stmts,
                          bool __allow_duplicates = true) {
  __builtin_ti_inject(3, __stmts.__info(), __allow_duplicates ? 1 : 0);
}

/// Applies the metafunction __fn (one info parameter, returns
/// decorator_result) to the entity __r when the consteval block ends, as if
/// __r had been decorated with it, __r counting as complete
/// (recon/spec/behavior.md 15.3).
consteval void queue_meta_function(info __r, info __fn) {
  __builtin_ti_inject(4, __r, __fn);
}

/// Whether queue_injection(tokens), called here instead, would leave the
/// program well-formed up to the last of the tokens (recon/spec/
/// behavior.md 2.7). Nothing of the check stays, except the template
/// instantiations it causes.
consteval bool is_well_formed(token_sequence __tokens) {
  return __builtin_ti_token_query(9, __tokens.__info()) != 0;
}

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#if __has_include(<vector>)
#include <vector>
#if defined(__cpp_impl_token_injection)
namespace std {
namespace meta {

/// Queues each of the items that is well-formed, in order, each checked as
/// is_well_formed checks it with the items accepted before it in front of
/// it (recon/spec/behavior.md 2.8): true for the items queued.
consteval vector<bool> try_queue_injection(vector<token_sequence> __items) {
  vector<bool> __queued;
  __queued.reserve(__items.size());
  token_sequence __none;
  __builtin_ti_token_query(10, __none.__info());
  for (const token_sequence &__item : __items)
    __queued.push_back(__builtin_ti_token_query(11, __item.__info()) != 0);
  __builtin_ti_token_query(12, __none.__info());
  return __queued;
}

} // namespace meta
} // namespace std
#endif // defined(__cpp_impl_token_injection)
#endif // __has_include(<vector>)

#endif // __CLANG_META_INJECT_H
