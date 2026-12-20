//===--- SemaStructuralInterface.cpp - std::meta::structural_interface ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  Template arguments of types that are not structural: a class with a
//  specialization of std::meta::structural_interface is structural if the
//  return type R of its to_structural is; the standard rule counts members and
//  bases structural in either way. A value v of a type that is structural only
//  by its interface is formed into a template argument as
//  from_structural(to_structural(v)), checked to round-trip; what the argument
//  stands for (r and the text of the optional display) is recorded in the
//  ASTContext for printing.
//
//  Template arguments and template parameter objects hold the formed value
//  itself: two arguments are the same exactly when their r are, because
//  from_structural is a function of r and the round trip is checked. They are
//  mangled by that value too.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/Sema/SemaProxy.h"
#include "SemaStructuralInterface.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"

#include <utility>

using namespace clang;

/// The members and bases of \p RD are public, not mutable and of structural
/// types in either way, and \p RD is literal: the standard rule with
/// chapter 16's members.
bool Sema::isStructuralClassShape(const CXXRecordDecl *RD) {
  if (!RD->isLiteral())
    return false;
  for (const CXXBaseSpecifier &B : RD->bases())
    if (B.getAccessSpecifier() != AS_public || B.isVirtual())
      return false;
  for (const FieldDecl *FD : RD->fields())
    if (FD->getAccess() != AS_public || FD->isMutable() ||
        FD->getType()->isRValueReferenceType())
      return false;
  return true;
}

static bool isStructuralByRule(Sema &S, const CXXRecordDecl *RD,
                               SourceLocation Loc) {
  if (!S.isStructuralClassShape(RD))
    return false;
  for (const CXXBaseSpecifier &B : RD->bases())
    if (!S.isStructuralTypeExt(B.getType(), Loc))
      return false;
  for (const FieldDecl *FD : RD->fields())
    if (!S.isStructuralTypeExt(S.Context.getBaseElementType(FD->getType()),
                               Loc))
      return false;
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

/// \p E converted to std::string_view, or null.
static Expr *convertToStringView(Sema &S, Expr *E, SourceLocation Loc) {
  NamespaceDecl *Std = S.getStdNamespace();
  if (!Std)
    return nullptr;
  LookupResult R(S, &S.Context.Idents.get("basic_string_view"), Loc,
                 Sema::LookupOrdinaryName);
  R.setAllowHidden(true);
  S.LookupQualifiedName(R, Std);
  auto *CTD = R.getAsSingle<ClassTemplateDecl>();
  R.suppressDiagnostics();
  if (!CTD)
    return nullptr;
  TemplateArgumentListInfo Args(Loc, Loc);
  Args.addArgument(TemplateArgumentLoc(
      TemplateArgument(S.Context.CharTy),
      S.Context.getTrivialTypeSourceInfo(S.Context.CharTy, Loc)));
  Sema::SFINAETrap Trap(S);
  QualType SV = S.CheckTemplateIdType(ElaboratedTypeKeyword::None,
                                      TemplateName(CTD), Loc, Args,
                                      /*Scope=*/nullptr,
                                      /*ForNestedNameSpecifier=*/false);
  if (SV.isNull() || Trap.hasErrorOccurred())
    return nullptr;
  ExprResult C = S.PerformCopyInitialization(
      InitializedEntity::InitializeTemporary(SV), Loc, E);
  if (C.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  return C.get();
}

/// An expression of type \p T whose value is \p V: a prvalue, or for a
/// reference type an lvalue (V is then the object it refers to).
static Expr *makeConstant(Sema &S, QualType T, const APValue &V,
                          SourceLocation Loc) {
  ExprValueKind VK = VK_PRValue;
  if (T->isReferenceType()) {
    VK = T->isRValueReferenceType() ? VK_XValue : VK_LValue;
    T = T.getNonReferenceType();
  }
  auto *OVE = new (S.Context) OpaqueValueExpr(Loc, T, VK);
  return ConstantExpr::Create(S.Context, OVE, V);
}

/// The namespace \p Name in \p DC, also where it is not visible.
static NamespaceDecl *findNamespace(Sema &S, DeclContext *DC, StringRef Name,
                                    SourceLocation Loc) {
  LookupResult R(S, &S.Context.Idents.get(Name), Loc,
                 Sema::LookupNamespaceName);
  R.setAllowHidden(true);
  S.LookupQualifiedName(R, DC);
  NamespaceDecl *NS = R.getAsSingle<NamespaceDecl>();
  R.suppressDiagnostics();
  return NS;
}

/// std::meta::structural_interface<T>, when it is defined; else null.
static QualType structuralInterfaceSpecialization(Sema &S, QualType T,
                                                  SourceLocation Loc) {
  // std::meta, also where it is not visible.
  NamespaceDecl *Meta = S.lookupStdMetaNamespace();
  if (!Meta)
    if (NamespaceDecl *Std =
            findNamespace(S, S.Context.getTranslationUnitDecl(), "std", Loc))
      Meta = findNamespace(S, Std, "meta", Loc);
  if (!Meta)
    return QualType();
  LookupResult LR(S, &S.Context.Idents.get("structural_interface"), Loc,
                  Sema::LookupOrdinaryName);
  // The interface goes with the type: it is found also where it is not
  // visible (a module that has it in its global module fragment).
  LR.setAllowHidden(true);
  S.LookupQualifiedName(LR, Meta);
  auto *CTD = LR.getAsSingle<ClassTemplateDecl>();
  if (!CTD)
    return QualType();
  TemplateArgumentListInfo Args(Loc, Loc);
  Args.addArgument(TemplateArgumentLoc(
      TemplateArgument(T), S.Context.getTrivialTypeSourceInfo(T, Loc)));
  QualType SpecTy;
  {
    Sema::SFINAETrap Trap(S);
    SpecTy = S.CheckTemplateIdType(ElaboratedTypeKeyword::None,
                                   TemplateName(CTD), Loc, Args,
                                   /*Scope=*/nullptr,
                                   /*ForNestedNameSpecifier=*/false);
    if (SpecTy.isNull() || Trap.hasErrorOccurred())
      return QualType();
  }
  // Not defined: no interface (a specialization may still come later).
  if (!S.isCompleteType(Loc, SpecTy))
    return QualType();
  return SpecTy;
}

/// The functions of the interface \p Info of \p T: R, the return type of
/// to_structural, and from_structural(R) returning T; the display.
static void checkInterfaceFunctions(Sema &S,
                                    Sema::StructuralInterfaceInfo &Info,
                                    QualType T, SourceLocation Loc) {
  ASTContext &Context = S.Context;
  // R is the return type of to_structural, a reference included.
  auto *Obj = new (Context) OpaqueValueExpr(Loc, T.withConst(), VK_LValue);
  Expr *To = buildInterfaceCall(S, Info.Spec, "to_structural", Obj, Loc);
  if (!To) {
    Info.Bad = 0;
    return;
  }
  Info.R = To->getType().getUnqualifiedType();
  if (const auto *CE = dyn_cast<CallExpr>(To->IgnoreImplicit()))
    if (QualType D = CE->getCallReturnType(Context); D->isReferenceType())
      Info.R = D;
  Expr *RV = new (Context) OpaqueValueExpr(
      Loc, Info.R.getNonReferenceType(),
      Info.R->isReferenceType() ? VK_LValue : VK_PRValue);
  Expr *From = buildInterfaceCall(S, Info.Spec, "from_structural", RV, Loc);
  if (!From) {
    Info.Bad = 1;
    Info.BadType = Info.R;
    return;
  }
  if (!Context.hasSameUnqualifiedType(From->getType(), T)) {
    Info.Bad = 2;
    Info.BadType = From->getType();
    return;
  }
  LookupResult D(S, &Context.Idents.get("display"), Loc,
                 Sema::LookupOrdinaryName);
  S.LookupQualifiedName(D, Info.Spec);
  Info.HasDisplay = !D.empty();
  Info.Valid = true;
}

const Sema::StructuralInterfaceInfo *
Sema::lookupStructuralInterface(QualType T, SourceLocation Loc) {
  T = Context.getCanonicalType(T).getUnqualifiedType();
  auto It = StructuralInterfaces.find(T.getTypePtr());
  if (It != StructuralInterfaces.end())
    return &It->second;
  QualType SpecTy = structuralInterfaceSpecialization(*this, T, Loc);
  if (SpecTy.isNull())
    return nullptr;
  StructuralInterfaceInfo &Info = StructuralInterfaces[T.getTypePtr()];
  Info.Spec = SpecTy->getAsCXXRecordDecl();
  Info.SpecType = SpecTy;
  checkInterfaceFunctions(*this, Info, T, Loc);
  return &Info;
}

void Sema::diagnoseStructuralInterface(QualType T, SourceLocation Loc) {
  if (!getLangOpts().Reflection || T->isDependentType() ||
      !T->isRecordType())
    return;
  T = Context.getCanonicalType(T).getUnqualifiedType();
  const StructuralInterfaceInfo *SI = lookupStructuralInterface(T, Loc);
  if (!SI || SI->Valid || SI->Bad < 0)
    return;
  auto D = Diag(Loc, diag::err_structural_interface_bad)
           << SI->SpecType << SI->Bad << T;
  if (SI->Bad != 0)
    D << SI->BadType;
}

bool Sema::usesStructuralInterface(QualType T) {
  return getLangOpts().Reflection && !T->isDependentType() &&
         (T->isRecordType() || T->isArrayType()) && !T->isStructuralType();
}

bool Sema::isStructuralClassByRule(QualType T, SourceLocation Loc) {
  if (T->isStructuralType())
    return true;
  const auto *RD = T->getAsCXXRecordDecl();
  if (!getLangOpts().Reflection || !RD || !RD->hasDefinition())
    return false;
  RD = RD->getDefinition();
  if (!StructuralInProgress.insert(RD).second)
    return false;
  bool Result = isStructuralByRule(*this, RD, Loc);
  StructuralInProgress.erase(RD);
  return Result;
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

/// The identifier of the object for the value \p R of the structural type
/// of \p T: the same in every translation unit.
static std::string structuralObjectName(ASTContext &C, QualType T, QualType RT,
                                        const APValue &R) {
  std::string Text = T.getAsString() + "|" + R.getAsString(C, RT), Name;
  Name = "__structural_object_";
  for (char Ch : Text)
    Name += isAlphanumeric(Ch) ? std::string(1, Ch)
                               : "_" + llvm::utohexstr((unsigned char)Ch) + "_";
  return Name;
}

/// Evaluates the initializer of the implicit constexpr variable \p VD as a
/// constant initializer (in a constant context, as a declared constexpr
/// variable's is); \p Notes: why not.
static bool evaluateConstantInitializer(Sema &S, VarDecl *VD,
                                        SmallVectorImpl<PartialDiagnosticAt> &Notes) {
  sema::EvalProxy SProxy(S);
  if (!VD->checkForConstantInitialization(Notes, SProxy))
    return false;
  SProxy.commitEffects();
  return true;
}

/// \p Obj: the value of the object of type \p T initialized by
/// from_structural(r), a constexpr variable (its pointers into itself point
/// into that variable).
static bool structuralObject(Sema &S, const Sema::StructuralInterfaceInfo *SI,
                             QualType T, const APValue &R, SourceLocation Loc,
                             Sema::StructuralEvaluator Eval, APValue &Obj,
                             VarDecl *&Object) {
  ASTContext &C = S.Context;
  std::string Name = structuralObjectName(C, T, SI->R, R);
  VarDecl *&X = S.StructuralObjects[Name];
  if (!X) {
    Expr *Init = buildInterfaceCall(S, SI->Spec, "from_structural",
                                    makeConstant(S, SI->R, R, Loc), Loc);
    if (!Init)
      return false;
    QualType VT = T.withConst();
    auto *VD = VarDecl::Create(C, C.getTranslationUnitDecl(), Loc, Loc,
                               &C.Idents.get(Name), VT,
                               C.getTrivialTypeSourceInfo(VT, Loc), SC_None);
    VD->setImplicit();
    VD->setConstexpr(true);
    VD->setInlineSpecified();
    VD->setInit(Init);
    SmallVector<PartialDiagnosticAt, 4> N;
    if (!evaluateConstantInitializer(S, VD, N)) {
      S.Diag(Loc, diag::err_structural_interface_not_constant);
      for (const PartialDiagnosticAt &D : N)
        S.Diag(D.first, D.second);
      return false;
    }
    X = VD;
  }
  Obj = *X->getEvaluatedValue();
  Object = X;
  return true;
}

/// An lvalue of type const \p T designating an object whose value is \p V,
/// a constexpr variable: what to_structural returns may point into its
/// argument (a std::string_view of its characters, say) while r is formed.
static Expr *argumentObject(Sema &S, QualType T, Expr *Init,
                            SourceLocation Loc, APValue *Value = nullptr,
                            SmallVectorImpl<PartialDiagnosticAt> *Notes =
                                nullptr) {
  ASTContext &C = S.Context;
  QualType VT = T.withConst();
  auto *VD = VarDecl::Create(C, C.getTranslationUnitDecl(), Loc, Loc,
                             &C.Idents.get("__structural_argument"), VT,
                             C.getTrivialTypeSourceInfo(VT, Loc), SC_Static);
  VD->setImplicit();
  VD->setConstexpr(true);
  VD->setInit(Init);
  SmallVector<PartialDiagnosticAt, 4> N;
  if (!evaluateConstantInitializer(S, VD, N)) {
    if (Notes)
      Notes->append(N.begin(), N.end());
    return nullptr;
  }
  if (Value)
    *Value = *VD->getEvaluatedValue();
  return DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(), VD,
                             /*RefersToEnclosingVariableOrCapture=*/false, Loc,
                             VT, VK_LValue);
}

/// An lvalue designating the variable \p VD.
static Expr *refTo(Sema &S, VarDecl *VD, SourceLocation Loc) {
  return DeclRefExpr::Create(S.Context, NestedNameSpecifierLoc(),
                             SourceLocation(), VD,
                             /*RefersToEnclosingVariableOrCapture=*/false, Loc,
                             VD->getType(), VK_LValue);
}

/// The object the template argument being formed was evaluated into (see
/// formStructuralTemplateArgumentFrom), taken by the next formStructuralValue.
static thread_local Expr *GivenArgumentObject = nullptr;

/// Whether \p T is or contains (as a base, member or array element) a
/// std::basic_string or std::vector: types whose objects own memory, which a
/// template parameter object (an object at run time) may not hold if it was
/// allocated at compile time.
static bool ownsLibraryMemory(ASTContext &C, QualType T,
                              llvm::SmallPtrSetImpl<const CXXRecordDecl *> &Seen) {
  T = C.getBaseElementType(T);
  const auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition())
    return false;
  RD = RD->getDefinition();
  if (!Seen.insert(RD).second)
    return false;
  if (RD->isInStdNamespace() && RD->getIdentifier() &&
      (RD->getName() == "basic_string" || RD->getName() == "vector"))
    return true;
  for (const CXXBaseSpecifier &B : RD->bases())
    if (ownsLibraryMemory(C, B.getType(), Seen))
      return true;
  for (const FieldDecl *FD : RD->fields())
    if (!FD->getType()->isReferenceType() &&
        ownsLibraryMemory(C, FD->getType(), Seen))
      return true;
  return false;
}

static bool ownsLibraryMemory(ASTContext &C, QualType T) {
  llvm::SmallPtrSet<const CXXRecordDecl *, 8> Seen;
  return ownsLibraryMemory(C, T, Seen);
}

/// Whether a value of \p T (canonical, unqualified) is formed by T's own
/// interface: a class that is not structural by the rule.
static bool formedByInterface(Sema &S, QualType T, SourceLocation Loc) {
  if (T->isStructuralType())
    return false;
  const auto *RD = T->getAsCXXRecordDecl();
  return RD && RD->hasDefinition() &&
         !isStructuralByRule(S, RD->getDefinition(), Loc);
}

/// std::define_static_string(\p D), or null when it cannot be called.
static Expr *defineStaticString(Sema &S, Expr *D, SourceLocation Loc) {
  LookupResult LR(S, &S.Context.Idents.get("define_static_string"), Loc,
                  Sema::LookupOrdinaryName);
  LR.setAllowHidden(true);
  if (NamespaceDecl *Std = S.getStdNamespace())
    S.LookupQualifiedName(LR, Std);
  if (LR.empty())
    return nullptr;
  LR.suppressDiagnostics();
  EnterExpressionEvaluationContext Immediate(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
  Sema::SFINAETrap Trap(S);
  CXXScopeSpec SS;
  ExprResult Fn = S.BuildDeclarationNameExpr(SS, LR, false);
  if (Fn.isInvalid())
    return nullptr;
  ExprResult C = S.BuildCallExpr(nullptr, Fn.get(), Loc, D, Loc);
  if (C.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  return C.get();
}

/// display(obj) of the parameter object \p Object of \p T, as a string in
/// static storage, into \p Out; false after an error.
static bool readDisplay(Sema &S, const Sema::StructuralInterfaceInfo *SI,
                        QualType T, VarDecl *Object, SourceLocation Loc,
                        Sema::StructuralEvaluator Eval,
                        Sema::StructuralError Err, std::string &Out) {
  Expr *D =
      buildInterfaceCall(S, SI->Spec, "display", refTo(S, Object, Loc), Loc);
  // Anything convertible to std::string_view (a const char *, say).
  if (D && !D->getType()->isRecordType())
    D = convertToStringView(S, D, Loc);
  Expr *Str = D ? defineStaticString(S, D, Loc) : nullptr;
  APValue P;
  if (!Str) {
    Err(2, T, "", "");
    return false;
  }
  if (!Eval(Str, P))
    return false;
  if (!readStaticString(P, Out)) {
    Err(2, T, "", "");
    return false;
  }
  return true;
}

/// The rest of forming a value of \p T once r (\p R, formed) is known: the
/// parameter object from_structural(r), the round trip, the recorded display.
/// \p V receives the parameter object's value.
static bool finishStructuralValue(Sema &S,
                                  const Sema::StructuralInterfaceInfo *SI,
                                  QualType T, const APValue &R,
                                  SourceLocation Loc,
                                  Sema::StructuralEvaluator Eval,
                                  Sema::StructuralError Err, APValue &V) {
  ASTContext &Context = S.Context;
  // The parameter object: initialized by from_structural(r) itself, so that
  // what it points into is its own (a constructor may store this). The
  // object is a constexpr variable, one for each type and r, whose value is
  // the template argument's.
  APValue Obj;
  VarDecl *Object = nullptr;
  if (!structuralObject(S, SI, T, R, Loc, Eval, Obj, Object))
    return false;

  if (!Context.getStructuralInterfaceValue(T, Obj)) {
    // to_structural(from_structural(r)) must be r: checked when the object
    // is first formed.
    APValue Back;
    Expr *BackE = buildInterfaceCall(S, SI->Spec, "to_structural",
                                     refTo(S, Object, Loc), Loc);
    if (!BackE || !Eval(BackE, Back) ||
        !S.formStructuralValue(SI->R, Back, Loc, Eval, Err))
      return false;
    if (!isSameValue(SI->R, R, Back)) {
      Err(1, T, R.getAsString(Context, SI->R),
          Back.getAsString(Context, SI->R));
      return false;
    }
    ASTContext::StructuralInterfaceValue Info;
    Info.Type = T;
    Info.Value = Obj;
    Info.StructuralType = SI->R;
    Info.Structural = R;
    if (SI->HasDisplay) {
      if (!readDisplay(S, SI, T, Object, Loc, Eval, Err, Info.Display))
        return false;
      Info.HasDisplay = true;
    }
    Context.addStructuralInterfaceValue(std::move(Info));
  }
  V = std::move(Obj);
  return true;
}

/// Forms the elements of the array value \p V, of type \p ET.
static bool formArrayElements(Sema &S, QualType ET, APValue &V,
                              SourceLocation Loc,
                              Sema::StructuralEvaluator Eval,
                              Sema::StructuralError Err) {
  if (!V.isArray())
    return true;
  for (unsigned I = 0, N = V.getArrayInitializedElts(); I != N; ++I)
    if (!S.formStructuralValue(ET, V.getArrayInitializedElt(I), Loc, Eval, Err))
      return false;
  return !V.hasArrayFiller() ||
         S.formStructuralValue(ET, V.getArrayFiller(), Loc, Eval, Err);
}

/// Forms the bases and members of the value \p V of the class \p RD,
/// structural by the standard rule.
static bool formSubobjects(Sema &S, const CXXRecordDecl *RD, APValue &V,
                           SourceLocation Loc, Sema::StructuralEvaluator Eval,
                           Sema::StructuralError Err) {
  if (V.isUnion()) {
    if (const FieldDecl *FD = V.getUnionField())
      return S.formStructuralValue(FD->getType(), V.getUnionValue(), Loc, Eval,
                                   Err);
    return true;
  }
  if (!V.isStruct())
    return true;
  unsigned I = 0;
  for (const CXXBaseSpecifier &B : RD->bases())
    if (!S.formStructuralValue(B.getType(), V.getStructBase(I++), Loc, Eval,
                               Err))
      return false;
  for (const FieldDecl *FD : RD->fields())
    if (!S.formStructuralValue(FD->getType(),
                               V.getStructField(FD->getFieldIndex()), Loc, Eval,
                               Err))
      return false;
  return true;
}

bool Sema::formStructuralValue(QualType T, APValue &V, SourceLocation Loc,
                               StructuralEvaluator Eval,
                               StructuralError Err) {
  T = Context.getCanonicalType(T).getUnqualifiedType();
  // The template argument's own object, when it was formed in one (the value
  // may point into itself): only for the value itself, not its subobjects.
  Expr *GivenObj = std::exchange(GivenArgumentObject, nullptr);
  if (T->isStructuralType())
    return true;
  if (const ConstantArrayType *AT = Context.getAsConstantArrayType(T))
    return formArrayElements(*this, AT->getElementType(), V, Loc, Eval, Err);
  auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition())
    return true;
  RD = RD->getDefinition();

  if (isStructuralByRule(*this, RD, Loc))
    return formSubobjects(*this, RD, V, Loc, Eval, Err);

  const StructuralInterfaceInfo *SI = lookupStructuralInterface(T, Loc);
  if (SI && !SI->Valid && SI->Bad >= 0) {
    diagnoseStructuralInterface(T, Loc);
    return false;
  }
  if (!SI || !SI->Valid) {
    Err(0, T, "", "");
    return false;
  }
  // The parameter object exists at run time: it may not own memory
  // allocated at compile time, whatever the value (a short string, say).
  if (ownsLibraryMemory(Context, T)) {
    Err(3, T, "", "");
    return false;
  }

  // A value formed already (a parameter object, or a value read from one)
  // is what a template argument holds.
  if (Context.getStructuralInterfaceValue(T, V))
    return true;

  // r = to_structural(v), formed in its turn; v is an object while r is
  // formed (r may point into it).
  APValue R;
  Expr *ArgObj = GivenObj;
  if (!ArgObj)
    ArgObj = argumentObject(*this, T, makeConstant(*this, T, V, Loc), Loc);
  Expr *To = ArgObj ? buildInterfaceCall(*this, SI->Spec, "to_structural",
                                         ArgObj, Loc)
                    : nullptr;
  if (!To || !Eval(To, R) || !formStructuralValue(SI->R, R, Loc, Eval, Err))
    return false;
  return finishStructuralValue(*this, SI, T, R, Loc, Eval, Err, V);
}

bool Sema::formStructuralValueFromStructural(QualType T, APValue R,
                                             SourceLocation Loc,
                                             StructuralEvaluator Eval,
                                             StructuralError Err,
                                             APValue &V) {
  T = Context.getCanonicalType(T).getUnqualifiedType();
  const StructuralInterfaceInfo *SI = lookupStructuralInterface(T, Loc);
  if (!SI || !SI->Valid) {
    Err(0, T, "", "");
    return false;
  }
  if (ownsLibraryMemory(Context, T)) {
    Err(3, T, "", "");
    return false;
  }
  if (!formStructuralValue(SI->R, R, Loc, Eval, Err))
    return false;
  return finishStructuralValue(*this, SI, T, R, Loc, Eval, Err, V);
}

namespace {
/// A level of a template argument whose r is computed in the same evaluation
/// as the argument itself (see formStructuralTemplateArgumentFrom).
struct ChainLevel {
  QualType T;
  const Sema::StructuralInterfaceInfo *SI;
};
} // namespace

/// Forms the template argument value \p V of type \p T. With \p Chain, \p V
/// is r of the innermost level instead, a value of type \p Inner evaluated
/// into \p ArgObj; the levels are then finished from the innermost out.
static bool formTemplateArgument(Sema &S, QualType T, APValue &V,
                                 SourceLocation Loc, Expr *ArgObj,
                                 QualType Inner, ArrayRef<ChainLevel> Chain) {
  auto Eval = [&](const Expr *E, APValue &Out) {
    sema::MandatedEvaluation R =
        sema::evaluateMandated(S, E, ConstantExprKind::Normal);
    if (R.isConstant()) {
      Out = std::move(R.Val);
      return true;
    }
    if (R.alreadyDiagnosed())
      return false;
    S.Diag(Loc, diag::err_structural_interface_not_constant);
    for (const PartialDiagnosticAt &N : R.Notes)
      S.Diag(N.first, N.second);
    return false;
  };
  auto Err = [&](unsigned Which, QualType Ty, StringRef A, StringRef B) {
    S.Diag(Loc, diag::err_structural_interface_value) << Which << Ty << A << B;
  };
  GivenArgumentObject = ArgObj;
  bool Ok =
      S.formStructuralValue(Chain.empty() ? T : Inner, V, Loc, Eval, Err);
  GivenArgumentObject = nullptr;
  if (!Ok)
    return false;
  for (const ChainLevel &L : llvm::reverse(Chain)) {
    APValue Obj;
    if (!finishStructuralValue(S, L.SI, L.T, V, Loc, Eval, Err, Obj))
      return false;
    V = std::move(Obj);
  }
  // The value is a template argument: the usual rules apply to it now. A
  // parameter object formed by an interface is a constexpr variable and was
  // checked as one; a class with a destructor is not checked again through a
  // copy, whose destructor would see the copy's address, not the object's.
  QualType CT = S.Context.getCanonicalType(T).getUnqualifiedType();
  if (formedByInterface(S, CT, Loc) &&
      !CT->getAsCXXRecordDecl()->getDefinition()->hasTrivialDestructor())
    return true;
  Expr *E = new (S.Context) ParenExpr(Loc, Loc, makeConstant(S, T, V, Loc));
  sema::MandatedEvaluation R = sema::evaluateMandated(
      S, E,
      T->isRecordType() ? ConstantExprKind::ClassTemplateArgument
                        : ConstantExprKind::NonClassTemplateArgument);
  if (R.isConstant())
    return true;
  S.Diag(Loc, diag::err_structural_interface_not_template_argument) << T;
  for (const PartialDiagnosticAt &N : R.Notes)
    S.Diag(N.first, N.second);
  return false;
}

bool Sema::formStructuralTemplateArgument(QualType T, APValue &V,
                                          SourceLocation Loc) {
  return formTemplateArgument(*this, T, V, Loc, nullptr, QualType(), {});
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

bool clang::formStructuralTemplateArgumentFrom(Sema &S, QualType T, Expr *Arg,
                                               APValue &Value,
                                               SourceLocation Loc) {
  // r = to_structural(v) is computed in the same evaluation as the argument
  // v itself: v may refer to temporaries of the argument (a std::string_view
  // converted from a std::string), which end with that evaluation; only r is
  // checked. When R is structural by its interface in its turn, the same is
  // done with r. A reference R stops the chain (r refers into v).
  SmallVector<ChainLevel, 2> Chain;
  QualType Ty = S.Context.getCanonicalType(T).getUnqualifiedType();
  // The temporaries of the argument end with the whole chain, not with the
  // argument's own full-expression.
  Expr *E = Arg;
  ExprWithCleanups *Cleanups = nullptr;
  for (;;) {
    if (auto *CE = dyn_cast<ConstantExpr>(E))
      E = CE->getSubExpr();
    else if (auto *EWC = dyn_cast<ExprWithCleanups>(E)) {
      Cleanups = EWC;
      E = EWC->getSubExpr();
    } else
      break;
  }
  Expr *Unwrapped = E;
  while (formedByInterface(S, Ty, Loc)) {
    const Sema::StructuralInterfaceInfo *SI = S.lookupStructuralInterface(Ty, Loc);
    if (!SI || !SI->Valid)
      break; // formStructuralValue diagnoses it
    // Whatever the value: the parameter object exists at run time.
    if (ownsLibraryMemory(S.Context, Ty)) {
      S.Diag(Loc, diag::err_structural_interface_value) << 3 << Ty << "" << "";
      return false;
    }
    if (SI->R->isReferenceType())
      break;
    Expr *To = buildInterfaceCall(S, SI->Spec, "to_structural", E, Loc);
    if (!To)
      break;
    Chain.push_back({Ty, SI});
    E = To;
    Ty = S.Context.getCanonicalType(SI->R).getUnqualifiedType();
  }
  if (E == Unwrapped)
    E = Arg;
  else
    E = ExprWithCleanups::Create(
        S.Context, E, Cleanups ? Cleanups->cleanupsHaveSideEffects() : true,
        Cleanups ? Cleanups->getObjects()
                 : ArrayRef<ExprWithCleanups::CleanupObject>());
  // The argument (or the innermost r) initializes an object, as a variable's
  // initializer does: what it points into is that object's own until it is
  // formed.
  SmallVector<PartialDiagnosticAt, 4> Notes;
  Expr *Obj = argumentObject(S, Ty, E, Loc, &Value, &Notes);
  if (!Obj) {
    S.Diag(Arg->getExprLoc(), diag::err_structural_interface_not_constant);
    for (const PartialDiagnosticAt &N : Notes)
      S.Diag(N.first, N.second);
    return false;
  }
  return formTemplateArgument(S, T, Value, Loc, Obj, Ty, Chain);
}
