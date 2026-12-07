//===--- SemaStructuralInterface.cpp - std::meta::structural_interface ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  Template arguments of types that are not structural (recon/spec/behavior.md
//  chapter 16): a class with a specialization of
//  std::meta::structural_interface is structural if the return type R of its
//  to_structural is; the standard rule counts members and bases structural in
//  either way. A value v of a type that is structural only by its interface is
//  formed into a template argument as from_structural(to_structural(v)),
//  checked to round-trip; what the argument stands for (r and the text of the
//  optional display) is recorded in the ASTContext for printing.
//
//  Template arguments and template parameter objects hold the formed value
//  itself: two arguments are the same exactly when their r are, because
//  from_structural is a function of r and the round trip is checked. They are
//  mangled by that value too.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Sema.h"

using namespace clang;

/// The members and bases of \p RD are public, not mutable and of structural
/// types in either way, and \p RD is literal: the standard rule with
/// chapter 16's members.
static bool isStructuralByRule(Sema &S, const CXXRecordDecl *RD,
                               SourceLocation Loc) {
  if (!RD->isLiteral())
    return false;
  for (const CXXBaseSpecifier &B : RD->bases())
    if (B.getAccessSpecifier() != AS_public || B.isVirtual() ||
        !S.isStructuralTypeExt(B.getType(), Loc))
      return false;
  for (const FieldDecl *FD : RD->fields()) {
    if (FD->getAccess() != AS_public || FD->isMutable() ||
        FD->getType()->isRValueReferenceType())
      return false;
    if (!S.isStructuralTypeExt(S.Context.getBaseElementType(FD->getType()),
                               Loc))
      return false;
  }
  return true;
}

/// Calls the static function \p Name of the specialization \p Spec with
/// \p Arg, or returns null (diagnosing nothing) if it cannot be called.
static Expr *buildInterfaceCall(Sema &S, CXXRecordDecl *Spec, StringRef Name,
                                Expr *Arg, SourceLocation Loc) {
  LookupResult R(S, &S.Context.Idents.get(Name), Loc,
                 Sema::LookupOrdinaryName);
  S.LookupQualifiedName(R, Spec);
  if (R.empty())
    return nullptr;
  R.suppressDiagnostics();
  // The calls are only evaluated: a consteval function is no immediate
  // invocation here.
  EnterExpressionEvaluationContext Immediate(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
  Sema::SFINAETrap Trap(S);
  CXXScopeSpec SS;
  ExprResult Fn = S.BuildDeclarationNameExpr(SS, R, /*NeedsADL=*/false);
  if (Fn.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  ExprResult Call = S.BuildCallExpr(nullptr, Fn.get(), Loc, Arg, Loc);
  if (Call.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  return Call.get();
}

/// A prvalue of type \p T whose value is \p V.
static Expr *makeConstant(Sema &S, QualType T, const APValue &V,
                          SourceLocation Loc) {
  auto *OVE = new (S.Context) OpaqueValueExpr(Loc, T, VK_PRValue);
  return ConstantExpr::Create(S.Context, OVE, V);
}

const Sema::StructuralInterfaceInfo *
Sema::lookupStructuralInterface(QualType T, SourceLocation Loc) {
  T = Context.getCanonicalType(T).getUnqualifiedType();
  auto It = StructuralInterfaces.find(T.getTypePtr());
  if (It != StructuralInterfaces.end())
    return &It->second;

  // std::meta, also where it is not visible.
  auto FindNamespace = [&](DeclContext *DC, StringRef Name) -> NamespaceDecl * {
    LookupResult R(*this, &Context.Idents.get(Name), Loc,
                   LookupNamespaceName);
    R.setAllowHidden(true);
    LookupQualifiedName(R, DC);
    NamespaceDecl *NS = R.getAsSingle<NamespaceDecl>();
    R.suppressDiagnostics();
    return NS;
  };
  NamespaceDecl *Meta = lookupStdMetaNamespace();
  if (!Meta)
    if (NamespaceDecl *Std =
            FindNamespace(Context.getTranslationUnitDecl(), "std"))
      Meta = FindNamespace(Std, "meta");
  if (!Meta)
    return nullptr;
  LookupResult LR(*this, &Context.Idents.get("structural_interface"), Loc,
                  LookupOrdinaryName);
  // The interface goes with the type: it is found also where it is not
  // visible (a module that has it in its global module fragment).
  LR.setAllowHidden(true);
  LookupQualifiedName(LR, Meta);
  auto *CTD = LR.getAsSingle<ClassTemplateDecl>();
  if (!CTD)
    return nullptr;
  TemplateArgumentListInfo Args(Loc, Loc);
  Args.addArgument(TemplateArgumentLoc(TemplateArgument(T),
                                       Context.getTrivialTypeSourceInfo(T, Loc)));
  QualType SpecTy;
  {
    SFINAETrap Trap(*this);
    SpecTy = CheckTemplateIdType(ElaboratedTypeKeyword::None, TemplateName(CTD),
                                 Loc, Args, /*Scope=*/nullptr,
                                 /*ForNestedNameSpecifier=*/false);
    if (SpecTy.isNull() || Trap.hasErrorOccurred())
      return nullptr;
  }
  // Not defined: no interface (a specialization may still come later).
  if (!isCompleteType(Loc, SpecTy))
    return nullptr;

  StructuralInterfaceInfo &Info = StructuralInterfaces[T.getTypePtr()];
  Info.Spec = SpecTy->getAsCXXRecordDecl();
  // R is the return type of to_structural.
  auto *Obj = new (Context) OpaqueValueExpr(Loc, T.withConst(), VK_LValue);
  Expr *To = buildInterfaceCall(*this, Info.Spec, "to_structural", Obj, Loc);
  if (!To) {
    Diag(Loc, diag::err_structural_interface_bad) << SpecTy << 0 << T;
    return &Info;
  }
  Info.R = To->getType().getUnqualifiedType();
  auto *RV = new (Context) OpaqueValueExpr(Loc, Info.R, VK_PRValue);
  Expr *From = buildInterfaceCall(*this, Info.Spec, "from_structural", RV, Loc);
  if (!From) {
    Diag(Loc, diag::err_structural_interface_bad) << SpecTy << 1 << T << Info.R;
    return &Info;
  }
  if (!Context.hasSameUnqualifiedType(From->getType(), T)) {
    Diag(Loc, diag::err_structural_interface_bad)
        << SpecTy << 2 << T << From->getType();
    return &Info;
  }
  LookupResult D(*this, &Context.Idents.get("display"), Loc,
                 LookupOrdinaryName);
  LookupQualifiedName(D, Info.Spec);
  Info.HasDisplay = !D.empty();
  Info.Valid = true;
  return &Info;
}

bool Sema::usesStructuralInterface(QualType T) {
  return getLangOpts().Reflection && !T->isDependentType() &&
         (T->isRecordType() || T->isArrayType()) && !T->isStructuralType();
}

bool Sema::isStructuralTypeExt(QualType T, SourceLocation Loc) {
  if (T->isStructuralType())
    return true;
  if (!getLangOpts().Reflection || T->isDependentType())
    return false;
  const auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition() || RD->isDependentContext())
    return false;
  RD = RD->getDefinition();
  if (!StructuralInProgress.insert(RD).second)
    return false;
  bool Result = isStructuralByRule(*this, RD, Loc);
  if (!Result) {
    const StructuralInterfaceInfo *SI = lookupStructuralInterface(T, Loc);
    Result = SI && SI->Valid && isStructuralTypeExt(SI->R, Loc);
  }
  StructuralInProgress.erase(RD);
  return Result;
}

/// Whether \p A and \p B, values of type \p T, are the same template argument
/// value.
static bool isSameValue(QualType T, const APValue &A, const APValue &B) {
  llvm::FoldingSetNodeID IA, IB;
  A.Profile(IA);
  B.Profile(IB);
  return IA == IB;
}

/// The characters of the array a pointer \p P (the result of
/// define_static_string) points to, without the terminating null.
static bool readStaticString(const APValue &P, std::string &Out) {
  if (!P.isLValue())
    return false;
  const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
      P.getLValueBase().dyn_cast<const ValueDecl *>());
  if (!TPO || !TPO->getValue().isArray())
    return false;
  const APValue &A = TPO->getValue();
  unsigned N = A.getArraySize();
  for (unsigned I = 0; I + 1 < N; ++I) {
    const APValue &E = I < A.getArrayInitializedElts()
                           ? A.getArrayInitializedElt(I)
                           : A.getArrayFiller();
    if (!E.isInt())
      return false;
    Out.push_back(static_cast<char>(E.getInt().getExtValue()));
  }
  return true;
}

bool Sema::formStructuralValue(QualType T, APValue &V, SourceLocation Loc,
                               StructuralEvaluator Eval,
                               StructuralError Err) {
  T = Context.getCanonicalType(T).getUnqualifiedType();
  if (T->isStructuralType())
    return true;
  if (const ConstantArrayType *AT = Context.getAsConstantArrayType(T)) {
    if (!V.isArray())
      return true;
    QualType ET = AT->getElementType();
    for (unsigned I = 0, N = V.getArrayInitializedElts(); I != N; ++I)
      if (!formStructuralValue(ET, V.getArrayInitializedElt(I), Loc, Eval,
                               Err))
        return false;
    if (V.hasArrayFiller() &&
        !formStructuralValue(ET, V.getArrayFiller(), Loc, Eval, Err))
      return false;
    return true;
  }
  auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition())
    return true;
  RD = RD->getDefinition();

  if (isStructuralByRule(*this, RD, Loc)) {
    if (V.isUnion()) {
      if (const FieldDecl *FD = V.getUnionField())
        return formStructuralValue(FD->getType(), V.getUnionValue(), Loc, Eval,
                                   Err);
      return true;
    }
    if (!V.isStruct())
      return true;
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases())
      if (!formStructuralValue(B.getType(), V.getStructBase(I++), Loc, Eval,
                               Err))
        return false;
    for (const FieldDecl *FD : RD->fields())
      if (!formStructuralValue(FD->getType(),
                               V.getStructField(FD->getFieldIndex()), Loc, Eval,
                               Err))
        return false;
    return true;
  }

  const StructuralInterfaceInfo *SI = lookupStructuralInterface(T, Loc);
  if (!SI || !SI->Valid) {
    Err(0, T, "", "");
    return false;
  }
  auto Call = [&](StringRef Name, QualType ArgTy, const APValue &Arg,
                  APValue &Out) {
    Expr *E =
        buildInterfaceCall(*this, SI->Spec, Name, makeConstant(*this, ArgTy, Arg, Loc), Loc);
    return E && Eval(E, Out);
  };

  // r = to_structural(v), formed in its turn.
  APValue R;
  if (!Call("to_structural", T, V, R) ||
      !formStructuralValue(SI->R, R, Loc, Eval, Err))
    return false;
  // The parameter object: from_structural(r).
  APValue Obj;
  if (!Call("from_structural", SI->R, R, Obj))
    return false;
  // to_structural(from_structural(r)) must be r.
  APValue Back;
  if (!Call("to_structural", T, Obj, Back) ||
      !formStructuralValue(SI->R, Back, Loc, Eval, Err))
    return false;
  if (!isSameValue(SI->R, R, Back)) {
    Err(1, T, R.getAsString(Context, SI->R), Back.getAsString(Context, SI->R));
    return false;
  }

  if (!Context.getStructuralInterfaceValue(T, Obj)) {
    ASTContext::StructuralInterfaceValue Info;
    Info.Type = T;
    Info.Value = Obj;
    Info.StructuralType = SI->R;
    Info.Structural = R;
    if (SI->HasDisplay) {
      // display(obj), as a string in static storage.
      Expr *D = buildInterfaceCall(*this, SI->Spec, "display",
                                   makeConstant(*this, T, Obj, Loc), Loc);
      Expr *Str = nullptr;
      if (D) {
        LookupResult LR(*this, &Context.Idents.get("define_static_string"),
                        Loc, LookupOrdinaryName);
        LR.setAllowHidden(true);
        if (NamespaceDecl *Std = getStdNamespace())
          LookupQualifiedName(LR, Std);
        if (!LR.empty()) {
          LR.suppressDiagnostics();
          EnterExpressionEvaluationContext Immediate(
              *this, ExpressionEvaluationContext::ImmediateFunctionContext);
          SFINAETrap Trap(*this);
          CXXScopeSpec SS;
          ExprResult Fn = BuildDeclarationNameExpr(SS, LR, false);
          if (!Fn.isInvalid()) {
            ExprResult C = BuildCallExpr(nullptr, Fn.get(), Loc, D, Loc);
            if (!C.isInvalid() && !Trap.hasErrorOccurred())
              Str = C.get();
          }
        }
      }
      APValue P;
      if (!Str) {
        Err(2, T, "", "");
        return false;
      }
      if (!Eval(Str, P))
        return false;
      if (!readStaticString(P, Info.Display)) {
        Err(2, T, "", "");
        return false;
      }
      Info.HasDisplay = true;
    }
    Context.addStructuralInterfaceValue(std::move(Info));
  }
  V = std::move(Obj);
  return true;
}

bool Sema::formStructuralTemplateArgument(QualType T, APValue &V,
                                          SourceLocation Loc) {
  auto Eval = [&](const Expr *E, APValue &Out) {
    sema::MandatedEvaluation R =
        sema::evaluateMandated(*this, E, ConstantExprKind::Normal);
    if (R.isConstant()) {
      Out = std::move(R.Val);
      return true;
    }
    if (R.alreadyDiagnosed())
      return false;
    Diag(Loc, diag::err_structural_interface_not_constant);
    for (const PartialDiagnosticAt &N : R.Notes)
      Diag(N.first, N.second);
    return false;
  };
  auto Err = [&](unsigned Which, QualType Ty, StringRef A, StringRef B) {
    Diag(Loc, diag::err_structural_interface_value) << Which << Ty << A << B;
  };
  if (!formStructuralValue(T, V, Loc, Eval, Err))
    return false;
  // The value is a template argument: the usual rules apply to it now.
  Expr *E = new (Context)
      ParenExpr(Loc, Loc, makeConstant(*this, T, V, Loc));
  sema::MandatedEvaluation R = sema::evaluateMandated(
      *this, E,
      T->isRecordType() ? ConstantExprKind::ClassTemplateArgument
                        : ConstantExprKind::NonClassTemplateArgument);
  if (R.isConstant())
    return true;
  Diag(Loc, diag::err_structural_interface_not_template_argument) << T;
  for (const PartialDiagnosticAt &N : R.Notes)
    Diag(N.first, N.second);
  return false;
}

bool MetaSemaImpl::isStructuralType(SourceLocation Loc, QualType T) {
  return S.isStructuralTypeExt(T, Loc);
}

bool MetaSemaImpl::formStructuralValue(
    SourceLocation Loc, QualType T, APValue &V,
    llvm::function_ref<bool(const Expr *, APValue &)> Eval,
    llvm::function_ref<void(unsigned, QualType, StringRef, StringRef)> Err) {
  if (!S.usesStructuralInterface(T))
    return true;
  return S.formStructuralValue(T, V, Loc, Eval, Err);
}
