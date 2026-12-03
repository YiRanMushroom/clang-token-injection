//===--- SemaTokenInjection.h - Semantic analysis for token injection -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares the Sema part of the token injection extension
/// (clang/docs/TokenInjection.rst), reached as Sema::TokenInjection(). The
/// features of the extension keep their Sema state and entry points here.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMATOKENINJECTION_H
#define LLVM_CLANG_SEMA_SEMATOKENINJECTION_H

#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include <memory>

namespace clang {
class NativeMacroLibraries;
class CallExpr;
namespace sema {
class TokenInjectionHandler;
} // namespace sema

class SemaTokenInjection : public SemaBase {
  /// The test-only builtins of native macro libraries
  /// (NativeMacroLibraries.cpp).
  ExprResult CheckNativeTestBuiltinCall(unsigned BuiltinID, CallExpr *TheCall);

  std::unique_ptr<NativeMacroLibraries> NativeLibs;

public:
  SemaTokenInjection(Sema &S);
  ~SemaTokenInjection();

  /// The native macro libraries of this compilation, created on first use.
  NativeMacroLibraries &nativeLibraries();

  /// Checks a call of a token injection builtin (including the test-only
  /// ones); called from Sema::CheckBuiltinFunctionCall after the checks of
  /// integer-constant arguments.
  ExprResult CheckBuiltinFunctionCall(unsigned BuiltinID, CallExpr *TheCall);

  /// The parser, which parses injected tokens. Set by the parser for its
  /// lifetime; null without a parser (AST input, after the parser is gone).
  sema::TokenInjectionHandler *getTokenInjectionHandler() const {
    return Handler;
  }
  void setTokenInjectionHandler(sema::TokenInjectionHandler *H) { Handler = H; }

  /// Returns the parser, or diagnoses at \p Loc that no parser is available
  /// and returns null.
  sema::TokenInjectionHandler *requireTokenInjectionHandler(SourceLocation Loc);

private:
  /// The test-only builtins that parse tokens (SemaTokenInjectionTest.cpp).
  ExprResult CheckParseTestBuiltinCall(unsigned BuiltinID, CallExpr *TheCall);

  sema::TokenInjectionHandler *Handler = nullptr;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMATOKENINJECTION_H
