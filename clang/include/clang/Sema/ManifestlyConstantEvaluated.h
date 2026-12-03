//===--- ManifestlyConstantEvaluated.h - Initializers known to be constant ===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// C++26 [expr.const]: the initializer of a variable that is usable in constant
// expressions or has constant initialization is manifestly constant-evaluated,
// and a subexpression of a manifestly constant-evaluated expression is in an
// immediate function context. So a consteval call inside such an initializer
// is not an immediate invocation of its own (it is evaluated as part of the
// variable's constant initialization: G().add(1).add(2).build() with
// consteval G &add() is fine), and it does not make the enclosing function an
// immediate function.
//
// Every place that builds or rebuilds such an initializer (a variable
// declaration, its instantiation, the expansion-initializer of a constexpr
// expansion statement when parsed, expanded or instantiated) asks the one
// predicate below and enters the context with the one helper, so the rule is
// written once.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_MANIFESTLYCONSTANTEVALUATED_H
#define LLVM_CLANG_SEMA_MANIFESTLYCONSTANTEVALUATED_H

namespace clang {
class DeclSpec;
class Sema;
class VarDecl;

namespace sema {

/// Whether the initializer of \p VD is manifestly constant-evaluated by its
/// declaration alone: \p VD is declared constexpr or constinit (or has
/// [[clang::require_constant_initialization]]). A const or static variable
/// whose initializer merely turns out to be constant is not known to be one
/// while the initializer is built.
bool hasManifestlyConstantEvaluatedInitializer(const VarDecl &VD);

/// The same for a declaration whose initializer is parsed before its VarDecl
/// exists (the for-range-declaration of an expansion statement).
bool hasManifestlyConstantEvaluatedInitializer(const DeclSpec &DS);

/// Make the evaluation context just pushed for such an initializer an
/// immediate function context. It stays potentially evaluated (odr-use,
/// reachability, lambda bodies are unaffected); nested contexts inherit it
/// (Sema::PushExpressionEvaluationContext), the call operator of a lambda in
/// it does not (Sema::PushExpressionEvaluationContextForFunction).
void enterManifestlyConstantEvaluatedInitializer(Sema &S);

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_MANIFESTLYCONSTANTEVALUATED_H
