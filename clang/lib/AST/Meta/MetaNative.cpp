//===--- MetaNative.cpp - Native compile-time code -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __builtin_ti_native (BuiltinsTokenInjection.td): the evaluator side of
// native compile-time code (recon/spec/behavior.md 4.3). Sema does the work
// (TokenInjectionSema::nativeDecorate / nativeCall, SemaNative.cpp).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"

using namespace clang;
using namespace clang::meta;

static bool readText(MetaContext &Ctx, unsigned PtrArg, ArrayRef<MetaArg> Args,
                     std::string &Text) {
  uint64_t N = Args[PtrArg + 1].getInt().getZExtValue();
  return N == 0 || Ctx.readString(PtrArg, N, Text);
}

bool meta::evaluateNative(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                          APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op == 3) {
    // Whether the declaration f is exported from its module: null if not.
    const APValue &F = Args[1].getValue();
    const Decl *D = nullptr;
    if (F.isReflection()) {
      const ReflectionValue &RV = F.getReflection();
      if (RV.isDeclaration())
        D = RV.castAsDeclaration();
      else if (RV.isTemplate())
        D = RV.castAsTemplate().getAsTemplateDecl();
      else if (RV.isType())
        D = RV.castAsType()->getAsTagDecl();
    }
    if (D && D->isInExportDeclContext()) {
      Result = Ctx.makeStaticString("", Ctx.getASTContext().CharTy);
    } else {
      Result = APValue(APValue::LValueBase(), CharUnits::Zero(),
                       APValue::NoLValuePath(), /*IsNullPtr=*/true);
    }
    return true;
  }
  if (Op < 0 || Op > 4)
  {
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
  // A native call and the record of a decoration are effects: only in an
  // evaluation the language requires.
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  if (Op == 2) {
    std::string In, Out;
    if (!readText(Ctx, 1, Args, In))
      return false;
    const FunctionDecl *FD = Ctx.getCallingFunction();
    SourceRange Call = Ctx.getCallingFunctionCallRange();
    if (Call.isInvalid())
      Call = Ctx.getMetafunctionCallRange();
    if (!FD || !TIS->nativeCall(FD, In, Out, Call.getBegin())) {
      Ctx.failHard(diag::note_ti_native_call_failed)
          << (FD ? FD->getQualifiedNameAsString() : std::string("?"));
      return false;
    }
    std::string R;
    uint64_t Len = Out.size();
    for (int I = 0; I < 8; ++I)
      R.push_back(static_cast<char>((Len >> (8 * I)) & 0xff));
    R += Out;
    Result = Ctx.makeStaticString(R, Ctx.getASTContext().CharTy);
    return true;
  }
  // Op 0, 1: the decorators; op 4: the name of a class.
  Decl *D = nullptr;
  const APValue &F = Args[1].getValue();
  if (F.isReflection()) {
    const ReflectionValue &RV = F.getReflection();
    if (Op == 4) {
      if (RV.isType())
        D = RV.castAsType()->getAsTagDecl();
    } else if (RV.isDeclaration()) {
      D = const_cast<ValueDecl *>(RV.castAsDeclaration());
    } else if (RV.isTemplate()) {
      D = RV.castAsTemplate().getAsTemplateDecl();
    }
  }
  std::string Name;
  if (!readText(Ctx, 2, Args, Name))
    return false;
  if (!TIS->nativeDecorate(/*Implementation=*/Op == 1, D, Name,
                           Ctx.getMetafunctionCallRange())) {
    Ctx.failHard(diag::note_ti_native_decorate_failed)
        << (Op == 4   ? "wire_as"
            : Op == 1 ? "native_consteval_implementation_as"
                      : "native_consteval_as");
    return false;
  }
  Result = Ctx.makeStaticString("", Ctx.getASTContext().CharTy);
  return true;
}
