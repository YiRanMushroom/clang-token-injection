//===--- MetaDispatch.cpp - Dispatch of metafunction builtins -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// meta::evaluate, which hands a metafunction builtin call to its group, and
// the evaluator-independent parts of MetaContext.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "../ByteCode/State.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/SemaProxy.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

MetaSema::~MetaSema() = default;

QualType MetaArg::getType() const { return E->getType(); }
bool MetaArg::isGLValue() const { return E->isGLValue(); }

MetaContext::~MetaContext() = default;

ASTContext &MetaContext::getASTContext() const { return S.getASTContext(); }

const LangOptions &MetaContext::getLangOpts() const { return S.getLangOpts(); }

std::string MetaContext::getBuiltinName() const {
  return getASTContext().BuiltinInfo.getQuotedName(BuiltinID).str().str();
}

QualType MetaContext::getResultType() const {
  return QueryResultType.isNull() ? Call->getType() : QueryResultType;
}

namespace {
/// The context of a query run within another evaluation (runQuery): the same
/// evaluator state and call, another builtin and result type, failures
/// recorded instead of reported.
class QueryContext final : public MetaContext {
  MetaContext &Parent;

public:
  QueryContext(MetaContext &Parent, interp::State &S, unsigned BuiltinID,
               QualType ResultType)
      : MetaContext(S, Parent.getCall(), BuiltinID,
                    Parent.getEvaluatorKind()),
        Parent(Parent) {
    QueryResultType = ResultType;
    setThrowFailures();
  }

  bool evaluateNested(const Expr *E, ConstantExprKind Kind,
                      APValue &Result) override {
    return Parent.evaluateNested(E, Kind, Result);
  }
  const FunctionDecl *getCallingFunction() const override {
    return Parent.getCallingFunction();
  }
  RecoverableErrorMode getRecoverableErrorMode(SourceLocation &Loc) override {
    return Parent.getRecoverableErrorMode(Loc);
  }
  SourceRange getMetafunctionCallRange() const override {
    return Parent.getMetafunctionCallRange();
  }
  TokenInjectionSema *getEffectsHost() const override {
    return Parent.getEffectsHost();
  }
  // A query has no pointer arguments.
  bool readElement(unsigned, uint64_t, APValue &) override {
    return failUnsupported();
  }
};
} // namespace

bool MetaContext::runQuery(unsigned QueryBuiltinID, QualType ResultType,
                           llvm::function_ref<bool(MetaContext &)> F) {
  QueryContext Q(*this, S, QueryBuiltinID, ResultType);
  return F(Q);
}

SourceLocation MetaContext::getLoc() const { return Call->getExprLoc(); }

SemaProxy *MetaContext::getSemaProxy() const { return S.getSemaProxy(); }

MetaSema *MetaContext::getMetaSema() const {
  if (SemaProxy *SP = S.getSemaProxy())
    return SP->getMetaSema();
  return nullptr;
}

MetaSema *MetaContext::requireMetaSema() {
  if (MetaSema *MS = getMetaSema())
    return MS;
  failHard(diag::note_meta_requires_sema) << getBuiltinName();
  return nullptr;
}

OptionalDiagnostic MetaContext::fail(unsigned DiagID) {
  if (!ThrowFailures)
    return failHard(DiagID);
  // Only the first error of a call becomes the exception.
  if (Failure)
    return OptionalDiagnostic();
  Failure.emplace(DiagID, getASTContext().getDiagAllocator());
  return OptionalDiagnostic(&*Failure);
}

OptionalDiagnostic MetaContext::failHard(unsigned DiagID) {
  return S.FFDiag(Call, DiagID);
}

void MetaContext::reportThrownFailure() {
  assert(Failure && "no recorded failure");
  failHard(Failure->getDiagID());
  // State::diag puts the new note first; give it the recorded arguments.
  if (auto *Notes = S.getEvalStatus().Diag;
      Notes && !Notes->empty() &&
      (*Notes)[0].second.getDiagID() == Failure->getDiagID())
    (*Notes)[0].second = *Failure;
}

bool MetaContext::failNotImplemented() {
  failHard(diag::note_meta_not_implemented) << getBuiltinName();
  return false;
}

bool MetaContext::failUnsupported() {
  failHard(diag::note_meta_unsupported_by_evaluator)
      << getBuiltinName() << (Kind == EvaluatorKind::Bytecode);
  return false;
}

bool MetaContext::evaluateNested(const Expr *E, ConstantExprKind Kind,
                                 APValue &Result) {
  // The classic evaluator: a separate top-level evaluation (moved from
  // reflectTemplateArgument; no new classic work, G6-NESTED).
  Expr::EvalResult Eval;
  if (!E->EvaluateAsConstantExpr(Eval, getASTContext(), Kind))
    return failUnsupported();
  Result = std::move(Eval.Val);
  return true;
}

// G3: the classic evaluator does not write through pointer arguments (new
// work is bytecode only).
bool MetaContext::writeElement(unsigned ArgNo, uint64_t Index,
                               const APValue &V) {
  return failUnsupported();
}

// G4: the classic evaluator does not report its call stack (new work is
// bytecode only); the point of evaluation is then Sema's current context.
const FunctionDecl *MetaContext::getCallingFunction() const { return nullptr; }

MetaContext::RecoverableErrorMode
MetaContext::getRecoverableErrorMode(SourceLocation &) {
  return RecoverableErrorMode::Fail;
}

SourceRange MetaContext::getMetafunctionCallRange() const {
  return Call->getSourceRange();
}

// T1-INJECT: effects are bytecode only.
TokenInjectionSema *MetaContext::getEffectsHost() const { return nullptr; }

bool MetaContext::readArray(unsigned ArgNo, uint64_t Count,
                            SmallVectorImpl<APValue> &Result) {
  Result.reserve(Result.size() + Count);
  for (uint64_t I = 0; I != Count; ++I) {
    APValue Elem;
    if (!readElement(ArgNo, I, Elem))
      return false;
    Result.push_back(std::move(Elem));
  }
  return true;
}

bool MetaContext::readString(unsigned ArgNo, uint64_t Count,
                             std::string &Result) {
  Result.reserve(Result.size() + Count);
  for (uint64_t I = 0; I != Count; ++I) {
    APValue Elem;
    if (!readElement(ArgNo, I, Elem))
      return false;
    Result.push_back(static_cast<char>(Elem.getInt().getZExtValue()));
  }
  return true;
}

APValue MetaContext::makeInt(uint64_t V) const {
  return APValue(getASTContext().MakeIntValue(V, getResultType()));
}

APValue MetaContext::makeInt(const llvm::APSInt &V) const {
  QualType T = getResultType();
  llvm::APSInt R = V.extOrTrunc(getASTContext().getIntWidth(T));
  R.setIsUnsigned(T->isUnsignedIntegerOrEnumerationType());
  return APValue(R);
}

APValue MetaContext::makeStaticString(StringRef Str, QualType CharTy) const {
  ASTContext &C = getASTContext();
  StringLiteralKind Kind = CharTy->isChar8Type() ? StringLiteralKind::UTF8
                                                 : StringLiteralKind::Ordinary;
  QualType ArrTy = C.getStringLiteralArrayType(CharTy, Str.size());
  StringLiteral *SL = StringLiteral::Create(C, Str, Kind, /*Pascal=*/false,
                                            ArrTy, SourceLocation());
  APValue::LValuePathEntry Path[] = {APValue::LValuePathEntry::ArrayIndex(0)};
  return APValue(APValue::LValueBase(SL), CharUnits::Zero(), Path,
                 /*OnePastTheEnd=*/false);
}

bool meta::isMetaBuiltin(const ASTContext &C, unsigned BuiltinID) {
  // The token sequence builtins of token injection (MetaTokens.cpp).
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_seq:
  case Builtin::BI__builtin_ti_token_query:
  case Builtin::BI__builtin_ti_token_text:
  case Builtin::BI__builtin_ti_inject:
  case Builtin::BI__builtin_ti_macro_query:
  // Native metafunctions (MetaNative.cpp).
  case Builtin::BI__builtin_ti_native:
  case Builtin::BI__builtin_ti_native_query:
  // Token reflections (MetaTokenReflections.cpp).
  case Builtin::BI__builtin_ti_token_reflection:
  case Builtin::BI__builtin_ti_token_reflection_query:
    return true;
  default:
    break;
  }
  return C.BuiltinInfo.isReflectionMetafunctionBuiltin(BuiltinID);
}

bool meta::throwsMetaException(const ASTContext &C, unsigned BuiltinID) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_reflection:
  case Builtin::BI__builtin_ti_token_reflection_query:
  case Builtin::BI__builtin_ti_native:
    return true;
  default:
    return C.BuiltinInfo.isReflectionMetafunctionBuiltin(BuiltinID);
  }
}

bool meta::evaluate(unsigned BuiltinID, MetaContext &Ctx,
                    ArrayRef<MetaArg> Args, APValue &Result) {
  bool Handled = false;
#define META_GROUP(Name)                                                       \
  {                                                                            \
    bool Success =                                                             \
        evaluateMeta##Name(BuiltinID, Ctx, Args, Result, Handled);             \
    if (Handled)                                                               \
      return Success;                                                          \
  }
#include "clang/AST/MetaGroups.def"
  return Ctx.failNotImplemented();
}
