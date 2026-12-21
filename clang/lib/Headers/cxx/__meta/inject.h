/*===---- __meta/inject.h - <meta>: injection (token injection) ------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Injection of token sequences (P4380R1 plus extensions,
 * clang/docs/TokenInjection.rst), with -ftoken-injection: at_runtime,
 * queue_meta_function, is_well_formed, try_queue_injection, the input
 * places and queue_resume_at (queue_injection itself is built in:
 * <__meta/token_sequence.h>). On the __builtin_ti_* builtins, whose first
 * argument is the operation (clang/include/clang/Basic/
 * BuiltinsTokenInjection.td; evaluated in clang/lib/AST/Meta/MetaTokens.cpp).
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
/// __r had been decorated with it, __r counting as complete.
consteval void queue_meta_function(info __r, info __fn) {
  __builtin_ti_inject(4, __r, __fn);
}

/// Whether queue_injection(tokens), called here instead, would leave the
/// program well-formed up to the last of the tokens. Nothing of the check
/// stays, except the template instantiations it causes.
consteval bool is_well_formed(token_sequence __tokens) {
  return __builtin_ti_token_query(9, __tokens.__info()) != 0;
}

//===--------------------------------------------------------------------===//
// Input places: the tokens after the consteval block or macro call being
// evaluated. A place is an info, usable only while the block or call is
// evaluated; places only go forward.
//===--------------------------------------------------------------------===//

/// The place right after the consteval block being evaluated, or, in a
/// macro's implementation, right after the macro call.
consteval info current_input() { return __builtin_ti_token_seq(15); }
/// The token at the place __p; at the end of the input (the closing bracket
/// around the call, or the end of the file), an empty token.
consteval token token_at(info __p) {
  return token(__token_tag(), __builtin_ti_token_seq(16, __p));
}
/// The place after the token at __p.
consteval info next_input(info __p) { return __builtin_ti_token_seq(17, __p); }
/// At an opening bracket: the place after its closing one.
consteval info skip_group(info __p) { return __builtin_ti_token_seq(18, __p); }
/// The tokens of [__from, __to).
consteval token_sequence tokens_between(info __from, info __to) {
  return token_sequence(__token_tag(),
                        __builtin_ti_token_seq(19, __from, __to));
}
/// The tokens that begin a declaration of the kind of __r, up to and
/// including its name: a class's class-key, an alias's 'using', a
/// variable's specifiers and type, a function's specifiers, return type,
/// parameters, qualifiers and noexcept. A specialization's name is an
/// entity token for it.
consteval token_sequence decl_of(info __r) {
  return token_sequence(__token_tag(), __builtin_ti_token_seq(20, __r));
}
/// Queued like queue_injection: when the queued tokens are put in, the
/// tokens from current_input() up to __p are removed (they must have paired
/// brackets). The last call counts.
consteval void queue_resume_at(info __p) { __builtin_ti_inject(5, __p); }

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
/// it: true for the items queued.
consteval vector<bool> try_queue_injection(vector<token_sequence> __items) {
  vector<bool> __queued;
  __queued.reserve(__items.size());
  // 10 starts the trial and 12 ends it (neither reads its sequence: an empty
  // one is passed); 11 checks one item after those accepted so far and
  // queues it if it is well-formed.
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
