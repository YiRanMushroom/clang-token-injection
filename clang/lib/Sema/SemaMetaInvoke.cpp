//===--- SemaMetaInvoke.cpp - Calls built from reflections ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// MetaSema::buildInvocation (NAT-INVOKE): the call of an overload set with
// arguments that are expressions or reflections, as written in source. Used
// by the invoke and invoke_info functions of the structured native interface
// (clang/lib/AST/Meta/MetaNative.cpp) and meant for the compile-time
// std::meta::invoke (NAT-INVOKE-CT). The rule for reflection arguments is the
// GCC implementation's (invoke_build_call). A member function is called on an
// object given as the first argument (the native invoke reads a
// std::source_location result through file_name(), line() and column()).
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"

using namespace clang;

namespace {
/// How the candidates take an argument (MetaSema::buildInvocation).
enum class ParamClass { Info, Other, Mixed };
} // namespace

static const FunctionDecl *candidateFunction(const NamedDecl *D) {
  D = D->getUnderlyingDecl();
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    return FTD->getTemplatedDecl();
  return dyn_cast<FunctionDecl>(D);
}

static ParamClass classifyParameter(ASTContext &C,
                                    ArrayRef<NamedDecl *> Callees,
                                    unsigned I) {
  bool AnyInfo = false, AnyOther = false;
  for (const NamedDecl *D : Callees) {
    const FunctionDecl *FD = candidateFunction(D);
    if (!FD)
      continue;
    unsigned N = FD->getNumParams();
    if (N && FD->getParamDecl(N - 1)->isParameterPack() && I >= N - 1)
      return ParamClass::Mixed;
    if (I >= N) {
      // Not viable, unless the ellipsis takes it.
      if (FD->isVariadic())
        return ParamClass::Mixed;
      continue;
    }
    QualType T = FD->getParamDecl(I)->getType();
    if (T->isDependentType())
      return ParamClass::Mixed;
    T = T.getNonReferenceType().getUnqualifiedType();
    if (C.hasSameType(T, C.MetaInfoTy))
      AnyInfo = true;
    else
      AnyOther = true;
  }
  if (AnyInfo == AnyOther)
    return ParamClass::Mixed;
  return AnyInfo ? ParamClass::Info : ParamClass::Other;
}

/// A constant of type \p T (a prvalue, or for an lvalue \p V the object it
/// designates).
static Expr *constantExpr(ASTContext &C, QualType T, const APValue &V,
                          ExprValueKind VK, SourceLocation Loc) {
  auto *OVE = new (C) OpaqueValueExpr(Loc, T, VK);
  return ConstantExpr::Create(C, OVE, V);
}

/// The value \p R reflects, as [: R :] gives it, or null.
static Expr *reflectedValue(Sema &S, ReflectionValue R, SourceLocation Loc) {
  ASTContext &C = S.Context;
  if (R.isValue()) {
    const ReflectedConstant *RC = R.castAsConstant();
    return constantExpr(C, RC->getType(), RC->getValue(), VK_PRValue, Loc);
  }
  if (R.isObject()) {
    const ReflectedConstant *RC = R.castAsConstant();
    return constantExpr(C, RC->getType(), RC->getValue(), VK_LValue, Loc);
  }
  if (!R.isDeclaration())
    return nullptr;
  auto *D = const_cast<ValueDecl *>(R.castAsDeclaration());
  if (auto *VD = dyn_cast<VarDecl>(D))
    return S.BuildDeclRefExpr(VD, VD->getType().getNonReferenceType(),
                              VK_LValue, Loc);
  if (auto *ECD = dyn_cast<EnumConstantDecl>(D))
    return S.BuildDeclRefExpr(ECD, ECD->getType(), VK_PRValue, Loc);
  return nullptr;
}

Expr *MetaSemaImpl::buildInvocation(ArrayRef<NamedDecl *> Callees,
                                    ArrayRef<InvokeArgument> Args,
                                    SourceLocation Loc,
                                    InvokeFailure &Failure) {
  ASTContext &C = S.Context;
  Failure = {InvokeFailure::NoMatch, 0};
  if (Callees.empty())
    return nullptr;

  // object.f(args...) for implicit object member functions: the first
  // argument is the object.
  Expr *Object = nullptr;
  unsigned Shift = 0;
  if (llvm::any_of(Callees, [](const NamedDecl *D) {
        const auto *MD = dyn_cast_if_present<CXXMethodDecl>(candidateFunction(D));
        return MD && MD->isImplicitObjectMemberFunction();
      })) {
    if (Args.empty() || Args[0].K != InvokeArgument::Expression || !Args[0].E)
      return nullptr;
    Object = Args[0].E;
    Args = Args.drop_front();
    Shift = 1;
  }

  SmallVector<Expr *, 8> ArgExprs;
  for (unsigned I = 0, N = Args.size(); I != N; ++I) {
    const InvokeArgument &A = Args[I];
    switch (A.K) {
    case InvokeArgument::Expression:
      ArgExprs.push_back(A.E);
      break;
    case InvokeArgument::Reflection: {
      ParamClass PC = classifyParameter(C, Callees, I);
      bool AsValue = PC == ParamClass::Other ||
                     (PC == ParamClass::Mixed &&
                      (A.R.isValue() || A.R.isObject()));
      if (!AsValue) {
        ArgExprs.push_back(
            constantExpr(C, C.MetaInfoTy, APValue(A.R), VK_PRValue, Loc));
        break;
      }
      Expr *E = reflectedValue(S, A.R, Loc);
      if (!E) {
        Failure = {InvokeFailure::NotAValue, I + Shift};
        return nullptr;
      }
      ArgExprs.push_back(E);
      break;
    }
    case InvokeArgument::ReflectionArray: {
      // A prvalue array A{r...} with A = info[N] (a temporary, a range of
      // info). Not a compound literal: built where Sema's context is a
      // namespace, that is an object of static storage duration, which a
      // constant expression cannot read.
      SmallVector<Expr *, 8> Elts;
      for (ReflectionValue R : A.Rs)
        Elts.push_back(
            constantExpr(C, C.MetaInfoTy, APValue(R), VK_PRValue, Loc));
      QualType ArrTy = C.getConstantArrayType(
          C.MetaInfoTy, llvm::APInt(32, Elts.size()), nullptr,
          ArraySizeModifier::Normal, 0);
      ExprResult Init = S.ActOnInitList(Loc, Elts, Loc);
      if (Init.isInvalid())
        return nullptr;
      Expr *InitE = Init.get();
      ExprResult Arr = S.BuildCXXTypeConstructExpr(
          C.getTrivialTypeSourceInfo(ArrTy, Loc), Loc, InitE, Loc,
          /*ListInitialization=*/true);
      if (Arr.isInvalid())
        return nullptr;
      ArgExprs.push_back(Arr.get());
      break;
    }
    }
  }

  // The overload set, as a name in source would find it (after "object."
  // for member functions).
  const NamedDecl *First = Callees.front()->getUnderlyingDecl();
  auto *NamingClass = const_cast<CXXRecordDecl *>(
      dyn_cast<CXXRecordDecl>(First->getDeclContext()->getRedeclContext()));
  DeclarationNameInfo NameInfo(First->getDeclName(), Loc);

  // As the GCC implementation: overload resolution and conversions as in
  // source, failures quiet; an immediate invocation is not evaluated while
  // it is built (the caller evaluates the call).
  Sema::SFINAETrap Trap(S);
  EnterExpressionEvaluationContext Immediate(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
  Expr *Fn;
  if (Object) {
    LookupResult R(S, NameInfo, Sema::LookupMemberName);
    for (NamedDecl *D : Callees)
      R.addDecl(D);
    R.resolveKind();
    R.setNamingClass(NamingClass);
    CXXScopeSpec SS;
    ExprResult Member = S.BuildMemberReferenceExpr(
        Object, Object->getType(), Loc, /*IsArrow=*/false, SS,
        /*TemplateKWLoc=*/SourceLocation(), /*FirstQualifierInScope=*/nullptr,
        R, /*TemplateArgs=*/nullptr, /*S=*/nullptr);
    if (Member.isInvalid() || Trap.hasErrorOccurred())
      return nullptr;
    Fn = Member.get();
  } else {
    UnresolvedSet<8> Set;
    for (NamedDecl *D : Callees)
      Set.addDecl(D);
    Fn = UnresolvedLookupExpr::Create(
        C, NamingClass, NestedNameSpecifierLoc(), NameInfo,
        /*RequiresADL=*/false, Set.begin(), Set.end(),
        /*KnownDependent=*/false, /*KnownInstantiationDependent=*/false);
  }
  ExprResult Call = S.BuildCallExpr(/*Scope=*/nullptr, Fn, Loc, ArgExprs, Loc);
  if (Call.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  return S.MaybeCreateExprWithCleanups(Call.get());
}
