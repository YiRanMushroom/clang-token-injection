//===--- MetaDirect.cpp - Metafunctions called without an evaluator -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  The third adapter of the metafunction core (MetaEval.h): the compiler
//  calls a builtin itself, with values it already has, and reads the result
//  (clang/AST/MetaDirect.h). No expression is evaluated: there is no frame,
//  and pointer arguments are arrays of the caller's.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/MetaDirect.h"
#include "MetaEval.h"
#include "../ByteCode/Frame.h"
#include "../ByteCode/State.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/SemaProxy.h"

using namespace clang;
using namespace clang::meta;

namespace {

/// The only frame of a direct call: no caller, so no call stack notes.
class BottomFrame final : public interp::Frame {
public:
  void describe(llvm::raw_ostream &) const override {}
  interp::Frame *getCaller() const override { return nullptr; }
  SourceRange getCallRange() const override { return {}; }
  const FunctionDecl *getCallee() const override { return nullptr; }
};

/// The state of a direct call: diagnostics only.
class DirectState final : public interp::State {
  BottomFrame Bottom;

public:
  DirectState(ASTContext &C, SemaProxy *SP, Expr::EvalStatus &Status)
      : State(C, SP, Status) {}
  const interp::Frame *getCurrentFrame() override { return &Bottom; }
  unsigned getCallStackDepth() override { return 1; }
  bool stepsLeft() const override { return true; }
};

class DirectMetaContext final : public MetaContext {
  ArrayRef<DirectArg> Args;
  SemaProxy &SP;
  SourceLocation Loc;

public:
  DirectMetaContext(interp::State &S, SemaProxy &SP, unsigned BuiltinID,
                    QualType ResultType, SourceLocation Loc,
                    ArrayRef<DirectArg> Args)
      : MetaContext(S, BuiltinID, ResultType, Loc, EvaluatorKind::Direct),
        Args(Args), SP(SP), Loc(Loc) {}

  bool readElement(unsigned ArgNo, uint64_t Index, APValue &Result) override {
    std::vector<APValue> *A = ArgNo < Args.size() ? Args[ArgNo].Array : nullptr;
    if (!A || Index >= A->size())
      return failUnsupported();
    Result = (*A)[Index];
    return true;
  }

  bool writeElement(unsigned ArgNo, uint64_t Index,
                    const APValue &V) override {
    std::vector<APValue> *A = ArgNo < Args.size() ? Args[ArgNo].Array : nullptr;
    if (!A || Index >= A->size())
      return failUnsupported();
    (*A)[Index] = V;
    return true;
  }

  SourceLocation getEvaluationLoc() const override { return Loc; }
  // A native call is made only by an evaluation that reports (its result
  // is kept), so diagnostics the native code asks for are emitted at once.
  RecoverableErrorMode getRecoverableErrorMode(SourceLocation &L) override {
    L = Loc;
    return RecoverableErrorMode::Report;
  }
  TokenInjectionSema *getEffectsHost() const override {
    return SP.getTokenInjectionSema();
  }
  // A query of native code: access_context::current() is the scope of the
  // function that called the native function (4.4).
  const FunctionDecl *getCallingFunction() const override {
    TokenInjectionSema *TIS = SP.getTokenInjectionSema();
    return TIS ? TIS->nativeCallCaller() : nullptr;
  }
};

std::string notesText(ASTContext &C, ArrayRef<PartialDiagnosticAt> Notes) {
  std::string Text;
  for (const PartialDiagnosticAt &N : Notes) {
    SmallString<128> Buf;
    N.second.EmitToString(C.getDiagnostics(), Buf);
    if (!Text.empty())
      Text += "; ";
    Text += Buf.str();
  }
  return Text;
}

} // namespace

bool meta::evaluateDirect(ASTContext &C, SemaProxy &SP, unsigned BuiltinID,
                          QualType ResultType, SourceLocation Loc,
                          ArrayRef<DirectArg> Args, APValue &Result,
                          std::string &Error) {
  SmallVector<PartialDiagnosticAt, 2> Notes;
  Expr::EvalStatus Status;
  Status.Diag = &Notes;
  DirectState S(C, &SP, Status);
  DirectMetaContext Ctx(S, SP, BuiltinID, ResultType, Loc, Args);
  Ctx.setThrowFailures();
  SmallVector<MetaArg, 6> MArgs;
  MArgs.reserve(Args.size());
  for (const DirectArg &A : Args)
    MArgs.emplace_back(A.E, A.Value);
  if (evaluate(BuiltinID, Ctx, MArgs, Result))
    return true;
  if (const PartialDiagnostic *F = Ctx.getThrownFailure()) {
    SmallString<128> Buf;
    F->EmitToString(C.getDiagnostics(), Buf);
    Error = Buf.str().str();
  } else {
    Error = notesText(C, Notes);
  }
  return false;
}

std::optional<std::string> meta::staticStringOf(const APValue &V) {
  if (!V.isLValue())
    return std::nullopt;
  const auto *SL =
      dyn_cast_if_present<StringLiteral>(V.getLValueBase().dyn_cast<const Expr *>());
  if (!SL)
    return std::nullopt;
  return SL->getBytes().str();
}
