//===--- SemaTokenInjection.cpp - Semantic analysis for token injection ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Sema part of the token injection extension.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/Lex/Preprocessor.h"
#include "SemaMetaImpl.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/NativeMacroLibraries.h"
#include "clang/Sema/Sema.h"

using namespace clang;

SemaTokenInjection::SemaTokenInjection(Sema &S) : SemaBase(S) {
  // Token reflections record every token the parser receives the first time
  // (clang/AST/TokenRecorder.h); so do receiver macro calls, whose receiver
  // is the tokens as written (ParseMacroCall.cpp).
  if (S.getLangOpts().TokenReflections || S.getLangOpts().ProcMacro) {
    Recorder = std::make_shared<TokenRecorder>();
    S.getPreprocessor().addTokenWatcher(
        [R = Recorder](const Token &Tok) { R->record(Tok); });
  }
  // The dumps (clang/AST/TokenInjectionDump.h).
  const LangOptions &LO = S.getLangOpts();
  if (LO.TokenInjection && !LO.TokenInjectionDumpFile.empty())
    InjectionDump = TokenInjectionDump::create(
        S.getASTContext(), LO.TokenInjectionDumpFile, "injection");
  if (LO.TokenInjection && !LO.TokenInjectionClassDumpFile.empty())
    ClassFinalDump = TokenInjectionDump::create(
        S.getASTContext(), LO.TokenInjectionClassDumpFile, "class-final");
}

SemaTokenInjection::~SemaTokenInjection() = default;

sema::EffectJournal &SemaTokenInjection::getEffectJournal() {
  if (!Journal)
    Journal = std::make_unique<sema::EffectJournal>(SemaRef);
  return *Journal;
}

namespace clang {
// __builtin_ti_test_generic0 (TokenInjectionNodeTest.cpp).
ExprResult checkTokenInjectionNodeTestHook(Sema &S, CallExpr *Call);
} // namespace clang

ExprResult SemaTokenInjection::CheckBuiltinFunctionCall(unsigned BuiltinID,
                                                        CallExpr *TheCall) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_seq:
  case Builtin::BI__builtin_ti_token_query:
  case Builtin::BI__builtin_ti_token_text:
  case Builtin::BI__builtin_ti_inject:
  case Builtin::BI__builtin_ti_token_reflection:
  case Builtin::BI__builtin_ti_token_reflection_query:
  case Builtin::BI__builtin_ti_macro_query: {
    // The token sequence builtins (SemaMetaTokens.cpp).
    bool Handled = false;
    if (checkMetaTokenInjectionCall(SemaRef, BuiltinID, TheCall, Handled))
      return ExprError();
    return TheCall;
  }
  case Builtin::BI__builtin_ti_test_native_require:
  case Builtin::BI__builtin_ti_test_native_call_text:
  case Builtin::BI__builtin_ti_test_native_call_seq:
    return CheckNativeTestBuiltinCall(BuiltinID, TheCall);
  case Builtin::BI__builtin_ti_test_parse_stmts:
  case Builtin::BI__builtin_ti_test_parse_members:
  case Builtin::BI__builtin_ti_test_parse_decls:
  case Builtin::BI__builtin_ti_test_parse_expr:
  case Builtin::BI__builtin_ti_test_generic1:
  case Builtin::BI__builtin_ti_test_generic4:
    return CheckParseTestBuiltinCall(BuiltinID, TheCall);
  case Builtin::BI__builtin_ti_test_generic0:
  case Builtin::BI__builtin_ti_test_generic2:
    return checkTokenInjectionNodeTestHook(SemaRef, TheCall);
  case Builtin::BI__builtin_ti_test_generic3:
    return CheckClassMutationTestBuiltinCall(TheCall);
  default:
    return TheCall;
  }
}
