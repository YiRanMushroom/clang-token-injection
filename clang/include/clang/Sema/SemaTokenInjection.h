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
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <memory>

namespace clang {
class NativeMacroLibraries;
class CallExpr;
class CXXScopeSpec;
class Expr;
class IdentifierInfo;
class Scope;
class Token;
class TokenSequence;
class TokenRecorder;
namespace sema {
class EffectJournal;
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

  /// The journal of the effects requested by the constant evaluator
  /// (SemaTokenInjectionEffects.cpp), created on first use.
  sema::EffectJournal &getEffectJournal();

  /// The tokens of the translation unit for token reflections (recorded from
  /// the creation of Sema on); null without -ftoken-reflections.
  TokenRecorder *getTokenRecorder() const { return Recorder.get(); }

  /// Test hooks: lexes the contents of the string literal \p Arg in place, so
  /// that the tokens have the locations of their characters in the source.
  /// Diagnoses at \p Loc and returns false if \p Arg is not a string literal
  /// without escape sequences (SemaTokenInjectionTest.cpp).
  bool lexTestTokens(const Expr *Arg, SourceLocation Loc,
                     SmallVectorImpl<Token> &Toks);

  /// \name Token sequence literals (SemaTokenSequence.cpp)
  /// ^^{ ... } is lowered to
  /// std::meta::__tokens_literal(__builtin_ti_token_seq(0, raw, piece...)):
  /// raw is a CXXTokenSequenceExpr of type std::meta::info without children
  /// whose slot tokens stand for the interpolations, and each piece is a call
  /// of a <meta> function that turns one interpolation into a token_sequence.
  ///@{

  /// The forms of an interpolation.
  enum class InterpolationKind {
    /// \\(e), ${e}, $name: __interp(e).
    Value,
    /// \\(p...): __interp_comma(p...); the argument is the pack expansion.
    Comma,
    /// \\(p...; sep): __interp_list(sep, p...); the arguments are the
    /// separator and the pack expansion.
    List,
    /// \\tokens(e): __interp_tokens(e).
    Tokens,
    /// \\id(args): __interp(std::meta::id(args)).
    Id,
  };

  /// Builds the piece of one interpolation written at \p Loc.
  ExprResult BuildTokenInterpolation(InterpolationKind K, SourceLocation Loc,
                                     MultiExprArg Args);

  /// Builds the literal from the tokens between its braces \p Toks, with one
  /// slot token per interpolation, and the pieces of the interpolations.
  ExprResult ActOnTokenSequenceLiteral(SourceLocation OpLoc,
                                       SourceRange Braces,
                                       ArrayRef<Token> Toks,
                                       ArrayRef<Expr *> Pieces);
  ///@}

  /// \name Raw-token macro calls name!(...) (SemaMacroCall.cpp)
  ///@{

  /// The call \p SS \p Name!(...) written at \p Site in the scope \p S, the
  /// name at \p NameLoc: looks up the macro (ordinary lookup; an unqualified
  /// name ignores what is not a function), calls it with the token sequences
  /// \p Receiver and \p Args as written, and evaluates the call. Returns the
  /// expansion, or null after a diagnostic.
  const TokenSequence *ActOnMacroCall(Scope *S, CXXScopeSpec &SS,
                                      IdentifierInfo *Name,
                                      SourceLocation NameLoc,
                                      ArrayRef<Token> Receiver,
                                      ArrayRef<Token> Args, SourceRange Site);
  ///@}

private:
  /// The test-only builtins that parse tokens (SemaTokenInjectionTest.cpp).
  ExprResult CheckParseTestBuiltinCall(unsigned BuiltinID, CallExpr *TheCall);

  /// The test-only builtin that edits the class being defined
  /// (__builtin_ti_test_generic3, SemaClassMutation.cpp).
  ExprResult CheckClassMutationTestBuiltinCall(CallExpr *TheCall);

  /// A call of std::meta::\p Name at \p Loc; diagnoses a missing <meta>.
  ExprResult buildStdMetaCall(StringRef Name, SourceLocation Loc,
                              MultiExprArg Args);

  sema::TokenInjectionHandler *Handler = nullptr;
  std::unique_ptr<sema::EffectJournal> Journal;
  /// Shared with the token watcher of the preprocessor, which may outlive
  /// Sema.
  std::shared_ptr<TokenRecorder> Recorder;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMATOKENINJECTION_H
