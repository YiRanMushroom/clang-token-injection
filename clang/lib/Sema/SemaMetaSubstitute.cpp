//===--- SemaMetaSubstitute.cpp - Sema for metafunctions: Substitute ------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the substitute, extract and reflect_constant metafunction builtins
// (G6): the checks of their calls and the MetaSemaImpl services the group
// uses.
//
// The MetaSemaImpl substitution services are adapted from bloomberg/clang-p2996,
// branch p2996, commit 562409c7942 (clang/lib/Sema/SemaReflect.cpp:186-201
// populateTemplateArgumentListInfo, 350-374 CheckTemplateArgumentList, 391-452
// Substitute). Changes: every substitution runs under a SFINAE trap and
// reports a failure as a null result (an invalid template-id) instead of
// diagnosing it; class templates are substituted through
// Sema::CheckTemplateIdType instead of creating the specialization directly;
// packs in the converted arguments are expanded wherever the arguments are
// checked again.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Sema.h"

using namespace clang;

//===----------------------------------------------------------------------===//
// Checks of the calls
//===----------------------------------------------------------------------===//

/// reflect_constant(v): converts the argument to a prvalue of its type. A
/// class value is copied into a temporary, which the evaluator reads.
static bool checkReflectConstant(Sema &S, CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 1))
    return true;
  Expr *Arg = TheCall->getArg(0);
  ExprResult R;
  if (Arg->getType()->isRecordType()) {
    R = S.PerformCopyInitialization(
        InitializedEntity::InitializeTemporary(Arg->getType().getUnqualifiedType()),
        Arg->getExprLoc(), Arg);
  } else {
    R = S.DefaultFunctionArrayLvalueConversion(Arg);
  }
  if (R.isInvalid())
    return true;
  TheCall->setArg(0, R.get());
  return false;
}

/// reflect_object(o), reflect_function(f): the argument is an lvalue, passed
/// as is.
static bool checkReflectLValue(Sema &S, CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 1))
    return true;
  Expr *Arg = TheCall->getArg(0);
  if (!Arg->isGLValue())
    return S.Diag(Arg->getExprLoc(), diag::err_typecheck_invalid_lvalue_addrof)
           << Arg->getType() << Arg->getSourceRange();
  return false;
}

/// extract(static_cast<T (*)()>(nullptr), r): the call has type T, an lvalue
/// for a reference to an lvalue and for a class type T ('const T', which
/// <meta> copies).
static bool checkExtract(Sema &S, unsigned BuiltinID, CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 2))
    return true;
  ExprResult Dummy = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(0));
  if (Dummy.isInvalid())
    return true;
  const FunctionProtoType *FPT = nullptr;
  if (const auto *PT = Dummy.get()->getType()->getAs<PointerType>())
    FPT = PT->getPointeeType()->getAs<FunctionProtoType>();
  if (!FPT || FPT->getNumParams() != 0)
    return S.Diag(Dummy.get()->getExprLoc(),
                  diag::err_meta_builtin_requires_pointer_argument)
           << 1 << S.Context.BuiltinInfo.getQuotedName(BuiltinID)
           << Dummy.get()->getType();
  ExprResult R = S.DefaultLvalueConversion(TheCall->getArg(1));
  if (R.isInvalid())
    return true;
  TheCall->setArg(0, Dummy.get());
  TheCall->setArg(1, R.get());

  // A glvalue call needs a callee returning a reference: the value category
  // of a call is computed from the return type of its callee.
  auto SetGLValue = [&](QualType RefTy) {
    Expr *Callee = TheCall->getCallee();
    if (const auto *PT = Callee->getType()->getAs<PointerType>())
      if (const auto *CalleeFPT =
              PT->getPointeeType()->getAs<FunctionProtoType>())
        Callee->setType(S.Context.getPointerType(S.Context.getFunctionType(
            RefTy, CalleeFPT->getParamTypes(), CalleeFPT->getExtProtoInfo())));
    TheCall->setType(RefTy.getNonReferenceType());
    TheCall->setValueKind(RefTy->isLValueReferenceType() ? VK_LValue
                                                         : VK_XValue);
  };
  QualType T = FPT->getReturnType();
  if (T->isReferenceType()) {
    SetGLValue(T);
  } else if (T->isRecordType()) {
    SetGLValue(S.Context.getLValueReferenceType(T.withConst()));
  } else {
    TheCall->setType(T.getUnqualifiedType());
    TheCall->setValueKind(VK_PRValue);
  }
  return false;
}

bool clang::checkMetaSubstituteCall(Sema &S, unsigned BuiltinID,
                                    CallExpr *TheCall, bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_reflect_constant:
    Handled = true;
    return checkReflectConstant(S, TheCall);
  case Builtin::BI__builtin_meta_reflect_object:
  case Builtin::BI__builtin_meta_reflect_function:
    Handled = true;
    return checkReflectLValue(S, TheCall);
  case Builtin::BI__builtin_meta_extract:
    Handled = true;
    return checkExtract(S, BuiltinID, TheCall);
  default:
    return false;
  }
}

//===----------------------------------------------------------------------===//
// MetaSemaImpl services
//===----------------------------------------------------------------------===//

/// Appends \p Args to \p Out with every pack expanded into its elements.
static void expandPacks(ArrayRef<TemplateArgument> Args,
                        SmallVectorImpl<TemplateArgument> &Out) {
  for (const TemplateArgument &Arg : Args) {
    if (Arg.getKind() == TemplateArgument::Pack)
      expandPacks(Arg.pack_elements(), Out);
    else
      Out.push_back(Arg);
  }
}

/// Builds the template argument list as written for \p TArgs (packs
/// expanded): non-type arguments become expressions.
static void populateTemplateArgumentListInfo(Sema &S,
                                             TemplateArgumentListInfo &Info,
                                             ArrayRef<TemplateArgument> TArgs,
                                             SourceLocation Loc) {
  // Non-type template arguments are constant expressions: form their
  // expressions in an immediate function context.
  EnterExpressionEvaluationContext Ctx(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
  SmallVector<TemplateArgument, 8> Expanded;
  expandPacks(TArgs, Expanded);
  for (const TemplateArgument &Arg : Expanded)
    Info.addArgument(S.getTrivialTemplateArgumentLoc(
        Arg, Arg.getNonTypeTemplateArgumentType(), Loc));
  Info.setLAngleLoc(Loc);
  Info.setRAngleLoc(Loc);
}

bool MetaSemaImpl::checkTemplateArgumentList(
    TemplateDecl *TD, SmallVectorImpl<TemplateArgument> &TArgs,
    bool SuppressDiagnostics, SourceLocation InstantiateLoc) {
  TemplateArgumentListInfo Info;
  populateTemplateArgumentListInfo(S, Info, TArgs, InstantiateLoc);

  DefaultArguments DefaultArgs;
  Sema::CheckTemplateArgumentInfo CTAI;
  std::optional<Sema::SFINAETrap> Trap;
  if (SuppressDiagnostics)
    Trap.emplace(S);
  bool Invalid = S.CheckTemplateArgumentList(
      TD, InstantiateLoc, Info, DefaultArgs, /*PartialTemplateArgs=*/false,
      CTAI, /*UpdateArgsWithConversions=*/true);
  if (Invalid || (Trap && Trap->hasErrorOccurred()))
    return false;
  TArgs.assign(CTAI.CanonicalConverted.begin(), CTAI.CanonicalConverted.end());
  return true;
}

/// The type of the class or alias template specialization TD<TArgs...>, or a
/// null type if it is not valid.
static QualType substituteType(Sema &S, TemplateDecl *TD,
                               ArrayRef<TemplateArgument> TArgs,
                               SourceLocation Loc) {
  TemplateArgumentListInfo Info;
  populateTemplateArgumentListInfo(S, Info, TArgs, Loc);
  Sema::SFINAETrap Trap(S);
  QualType T = S.CheckTemplateIdType(ElaboratedTypeKeyword::None,
                                     TemplateName(TD), Loc, Info,
                                     /*Scope=*/nullptr,
                                     /*ForNestedNameSpecifier=*/false);
  if (Trap.hasErrorOccurred())
    return QualType();
  return T;
}

QualType MetaSemaImpl::substitute(TypeAliasTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return substituteType(S, TD, TArgs, InstantiateLoc);
}

QualType MetaSemaImpl::substitute(ClassTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return substituteType(S, TD, TArgs, InstantiateLoc);
}

QualType MetaSemaImpl::substitute(BuiltinTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return substituteType(S, TD, TArgs, InstantiateLoc);
}

FunctionDecl *MetaSemaImpl::substitute(FunctionTemplateDecl *TD,
                                       ArrayRef<TemplateArgument> TArgs,
                                       SourceLocation InstantiateLoc) {
  llvm::FoldingSetInsertToken InsertPos;
  if (FunctionDecl *Spec = TD->findSpecialization(TArgs, InsertPos))
    return Spec;

  FunctionDecl *Spec;
  {
    Sema::SFINAETrap Trap(S);
    auto *TArgsCopy = TemplateArgumentList::CreateCopy(S.Context, TArgs);
    Spec = S.InstantiateFunctionDeclaration(TD, TArgsCopy, InstantiateLoc);
    if (!Spec || Trap.hasErrorOccurred())
      return nullptr;
  }
  // The body is needed to deduce a placeholder return type; errors in it are
  // not in the immediate context.
  if (Spec->getType()->isUndeducedType())
    S.InstantiateFunctionDefinition(InstantiateLoc, Spec);
  return Spec;
}

VarDecl *MetaSemaImpl::substitute(VarTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  llvm::FoldingSetInsertToken InsertPos;
  if (VarDecl *Spec = TD->findSpecialization(TArgs, InsertPos))
    return Spec;

  TemplateArgumentListInfo Info;
  populateTemplateArgumentListInfo(S, Info, TArgs, InstantiateLoc);
  Sema::SFINAETrap Trap(S);
  DeclResult Result = S.CheckVarTemplateId(TD, InstantiateLoc, InstantiateLoc,
                                           Info, /*SetWrittenArgs=*/false);
  if (Result.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  auto *Spec = cast<VarTemplateSpecializationDecl>(Result.get());
  if (!Spec->getTemplateSpecializationKind())
    Spec->setTemplateSpecializationKind(TSK_ImplicitInstantiation);
  return Spec;
}

Expr *MetaSemaImpl::substitute(ConceptDecl *TD,
                               ArrayRef<TemplateArgument> TArgs,
                               SourceLocation InstantiateLoc) {
  TemplateArgumentListInfo Info;
  populateTemplateArgumentListInfo(S, Info, TArgs, InstantiateLoc);
  CXXScopeSpec SS;
  DeclarationNameInfo DNI(TD->getDeclName(), InstantiateLoc);
  Sema::SFINAETrap Trap(S);
  ExprResult Result =
      S.CheckConceptTemplateId(SS, InstantiateLoc, DNI, TD, TD, &Info);
  if (Result.isInvalid() || Trap.hasErrorOccurred())
    return nullptr;
  return Result.get();
}
