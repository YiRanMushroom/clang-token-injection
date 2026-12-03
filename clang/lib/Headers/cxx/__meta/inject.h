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
 * immediate_injection (a project extension), on the builtin __builtin_ti_inject, whose first
 * argument is the operation (clang/include/clang/Basic/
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

/// Queues the token sequence __seq for injection after the enclosing
/// consteval block, in the context of that block: the tokens are parsed as
/// if they followed the block. Allowed only in the evaluation of a consteval
/// block.
consteval void queue_injection(token_sequence __seq) {
  __builtin_ti_inject(0, __seq.__info());
}

/// Likewise, as declarations of the namespace __ns (from a decorator of a
/// class: of the class __ns).
consteval void queue_injection(info __ns, token_sequence __seq) {
  __builtin_ti_inject(1, __ns, __seq.__info());
}

/// Parses the token sequence __seq now, where the consteval block being
/// evaluated was written, as if it had been queued (project extension): what
/// it declares is visible to the rest of the evaluation.
consteval void immediate_injection(token_sequence __seq) {
  __builtin_ti_inject(2, __seq.__info());
}

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_INJECT_H
