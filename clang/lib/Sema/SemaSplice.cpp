//===--- SemaSplice.cpp - Semantic analysis for C++26 splices -------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements semantic analysis for C++26 splice-specifiers and
// splice-expressions ([expr.prim.splice]) and for class member access through
// a splice ([expr.ref]).
//
// Adapted from Bloomberg's clang-p2996 fork as rebased onto trunk by Barry
// Revzin (brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3dae): clang/lib/Sema/SemaReflect.cpp (BuildSpliceSpecifier,
// BuildReflectionSpliceExpr, CreateRefToDecl, CheckSpliceVar,
// normalizeSplicedMemberDecl) and clang/lib/Sema/SemaExprMember.cpp
// (BuildMemberReferenceExpr for a splice). Differences: a splice that does not
// depend on a template parameter is a transparent node around the expression
// it designates (its semantic form; splice-node-decision.md); the operand is
// evaluated with the bytecode interpreter through sema::evaluateMandated; the
// fork's overload-set and entity proxy kinds are not handled here. Base class subobject splices (P3293) are
// our own (buildBaseSubobject).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/SpliceSpecifier.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/SemaReflection.h"

#include "TypeLocBuilder.h"
using namespace clang;

//===----------------------------------------------------------------------===//
// Splice-specifiers
//===----------------------------------------------------------------------===//

bool SemaReflection::diagnoseProhibitedSplice(SourceLocation Loc) {
  if (!SpliceProhibition)
    return false;
  Diag(Loc, *SpliceProhibition);
  return true;
}

// The parser's entry points: a splice it reads inside a SpliceProhibitedScope
// is diagnosed here (template instantiation rebuilds splices through
// BuildSpliceSpecifier, outside any such scope).
SpliceSpecifier *SemaReflection::ActOnSpliceSpecifier(SourceLocation LSpliceLoc,
                                                      Expr *Operand,
                                                      SourceLocation RSpliceLoc) {
  if (diagnoseProhibitedSplice(LSpliceLoc))
    return nullptr;
  return BuildSpliceSpecifier(LSpliceLoc, Operand, RSpliceLoc, nullptr);
}

SpliceSpecifier *SemaReflection::ActOnSpliceSpecifier(
    SourceLocation LSpliceLoc, Expr *Operand, SourceLocation RSpliceLoc,
    SourceLocation LAngleLoc, ASTTemplateArgsPtr TemplateArgs,
    SourceLocation RAngleLoc) {
  if (diagnoseProhibitedSplice(LSpliceLoc))
    return nullptr;
  TemplateArgumentListInfo Args(LAngleLoc, RAngleLoc);
  SemaRef.translateTemplateArguments(TemplateArgs, Args);
  return BuildSpliceSpecifier(
      LSpliceLoc, Operand, RSpliceLoc,
      ASTTemplateArgumentListInfo::Create(getASTContext(), Args));
}

SpliceSpecifier *SemaReflection::BuildSpliceSpecifier(
    SourceLocation LSpliceLoc, Expr *Operand, SourceLocation RSpliceLoc,
    const ASTTemplateArgumentListInfo *TemplateArgs) {
  ASTContext &Ctx = getASTContext();
  if (Operand->containsErrors())
    return nullptr;
  if (!Operand->isTypeDependent()) {
    // A converted constant expression of type std::meta::info, and a
    // full-expression ([intro.execution]): the conversion (a consteval
    // conversion function of a temporary, say) is checked in a constant
    // context and its cleanups stay inside the operand. (Not
    // ActOnFinishFullExpr: the operand may name an unexpanded pack, as in
    // '[: Rs :]...'; the enclosing expansion expands it.)
    EnterExpressionEvaluationContext ConstantEvaluated(
        SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    QualType T = Operand->getType();
    if (!Ctx.hasSameUnqualifiedType(T, Ctx.MetaInfoTy)) {
      if (!T->isRecordType()) {
        Diag(Operand->getExprLoc(), diag::err_splice_operand_not_info)
            << T << Operand->getSourceRange();
        return nullptr;
      }
      ExprResult Converted = SemaRef.PerformImplicitConversion(
          Operand, Ctx.MetaInfoTy, AssignmentAction::Converting);
      if (Converted.isInvalid())
        return nullptr;
      Operand = Converted.get();
    }
    ExprResult R = SemaRef.DefaultLvalueConversion(Operand);
    if (!R.isInvalid())
      R = SemaRef.MaybeCreateExprWithCleanups(R);
    if (R.isInvalid())
      return nullptr;
    Operand = R.get();
  }
  return SpliceSpecifier::Create(Ctx, LSpliceLoc, Operand, RSpliceLoc,
                                 TemplateArgs);
}

// The operand is a constant expression the language requires (EVAL-HELPER):
// its effects are kept only when it is one and designates a reflection.
bool SemaReflection::evaluateSpliceOperand(const SpliceSpecifier *Splice,
                                           ReflectionValue &Result) {
  Expr *Operand = Splice->getOperand();
  sema::MandatedEvaluationOptions Opts;
  Opts.Accept = [](const sema::MandatedEvaluation &R) {
    return R.isConstant() && R.Val.isReflection();
  };
  sema::MandatedEvaluation Eval = sema::evaluateMandated(
      SemaRef, Operand, ConstantExprKind::Normal, Opts);
  if (!Eval.EffectsKept) {
    if (!Eval.alreadyDiagnosed()) {
      Diag(Operand->getExprLoc(), diag::err_splice_operand_not_constant)
          << Operand->getSourceRange();
      for (const PartialDiagnosticAt &Note : Eval.Notes)
        Diag(Note.first, Note.second);
    }
    return false;
  }
  Result = Eval.Val.getReflection();
  // Token reflections (as GCC): a function body or class definition is a
  // reflection of no entity, and no splice of any form designates it.
  if (Result.isFunctionBody() || Result.isClassDefinition()) {
    Diag(Operand->getExprLoc(), diag::err_ti_splice_token_reflection)
        << Result.isClassDefinition() << Operand->getSourceRange();
    return false;
  }
  return true;
}

bool SemaReflection::isExpressionTemplateSplice(const SpliceSpecifier *Splice) {
  if (Splice->isSpecialization())
    return false;
  Expr *Operand = Splice->getOperand();
  if (Operand->isTypeDependent() || Operand->isValueDependent())
    return false;
  sema::MandatedEvaluationOptions Opts;
  Opts.KeepEffects = false;
  sema::MandatedEvaluation Eval = sema::evaluateMandated(
      SemaRef, Operand, ConstantExprKind::Normal, Opts);
  if (!Eval.isConstant() || !Eval.Val.isReflection())
    return false;
  ReflectionValue R = Eval.Val.getReflection();
  return R.isTemplate() &&
         isa_and_present<FunctionTemplateDecl, VarTemplateDecl, ConceptDecl>(
             R.castAsTemplate().getAsTemplateDecl());
}

/// A splice of the template \p TD in an expression without 'template' before
/// it: as GCC, a warning that the keyword is missing (in
/// -Wmissing-template-keyword) if it has template arguments or designates a
/// function template, after which it is the splice with 'template' it would
/// be valid as; otherwise an error. Returns false after an error.
static bool checkMissingTemplateKeyword(Sema &S, const SpliceSpecifier *Splice,
                                        const TemplateDecl *TD) {
  SourceLocation Loc = Splice->getBeginLoc();
  if (!Splice->isSpecialization() && !isa<FunctionTemplateDecl>(TD)) {
    S.Diag(Loc, diag::err_splice_template_requires_kw)
        << TD << Splice->getSourceRange();
    return false;
  }
  S.Diag(Loc, diag::ext_splice_template_missing_kw)
      << TD << Splice->getSourceRange()
      << FixItHint::CreateInsertion(Loc, "template ");
  return true;
}

//===----------------------------------------------------------------------===//
// Splice-expressions
//===----------------------------------------------------------------------===//

/// The kind of a reflection, for diagnostics ("type", "null", ...).
static StringRef kindName(ReflectionValue R) {
  return R.isNull() ? StringRef("null") : getReflectionKindName(R.getKind());
}

/// Whether \p D is a non-static data member or an implicit object member
/// function: designating one needs an object or a pointer-to-member context.
static bool isNonStaticMember(const NamedDecl *D) {
  if (const auto *TD = dyn_cast<FunctionTemplateDecl>(D))
    D = TD->getTemplatedDecl();
  // (A member of an anonymous union at namespace scope is an IndirectFieldDecl
  // of the namespace: an object, as name lookup finds it.)
  if (isa<FieldDecl, IndirectFieldDecl>(D))
    return D->getDeclContext()->getRedeclContext()->isRecord();
  const auto *MD = dyn_cast<CXXMethodDecl>(D);
  return MD && MD->isImplicitObjectMemberFunction();
}

/// A member of an anonymous union that is not (transitively) a member of a
/// named class: one at namespace or block scope.
static bool isAnonUnionMemberOutsideClass(const ValueDecl *D) {
  if (const auto *IFD = dyn_cast<IndirectFieldDecl>(D))
    D = IFD->getAnonField();
  else if (!isa<FieldDecl>(D))
    return false;
  const auto *RD = dyn_cast<RecordDecl>(D->getDeclContext());
  if (!RD || !RD->isAnonymousStructOrUnion())
    return false;
  while (RD->isAnonymousStructOrUnion()) {
    RD = dyn_cast<RecordDecl>(RD->getDeclContext());
    if (!RD)
      return true;
  }
  return false;
}

/// A member of an anonymous struct or union is designated through the
/// IndirectFieldDecl of the enclosing non-anonymous class (or namespace), as
/// name lookup finds it.
static ValueDecl *normalizeSplicedMember(ValueDecl *D) {
  auto *FD = dyn_cast<FieldDecl>(D);
  if (!FD || !FD->getDeclName())
    return D;
  auto *RD = dyn_cast<RecordDecl>(FD->getDeclContext());
  if (!RD || !RD->isAnonymousStructOrUnion())
    return D;
  DeclContext *Outer = RD->getDeclContext();
  while (isa<RecordDecl>(Outer) &&
         cast<RecordDecl>(Outer)->isAnonymousStructOrUnion())
    Outer = Outer->getParent();
  for (NamedDecl *ND : Outer->getRedeclContext()->lookup(FD->getDeclName()))
    if (auto *IFD = dyn_cast<IndirectFieldDecl>(ND);
        IFD && IFD->getAnonField() == FD)
      return IFD;
  return D;
}

/// A local variable may not be spliced across a lambda that does not see it
/// ([expr.prim.splice]); unevaluated operands are fine.
static bool checkSpliceVar(Sema &S, VarDecl *VD, SourceRange Range) {
  if (!VD->isLocalVarDeclOrParm() || VD->isStaticLocal())
    return false;
  // A variable usable in constant expressions is named across the lambda
  // without a capture, as by an id-expression (and as GCC).
  if (VD->isUsableInConstantExpressions(S.Context))
    return false;
  if (!S.currentEvaluationContext().isPotentiallyEvaluated())
    return false;
  for (DeclContext *DC = S.CurContext; DC && DC != VD->getDeclContext();
       DC = DC->getParent()) {
    if (auto *RD = dyn_cast<CXXRecordDecl>(DC); RD && RD->isLambda()) {
      S.Diag(Range.getBegin(), diag::err_splice_intervening_lambda)
          << VD << Range;
      S.Diag(VD->getLocation(), diag::note_entity_declared_at) << VD;
      return true;
    }
  }
  return false;
}

/// The scope specifier naming the class of a class member (empty for other
/// declarations), so that '&[: ^^C::m :]' forms a pointer to member.
static void makeClassScope(Sema &S, const Decl *D, SourceLocation Loc,
                           CXXScopeSpec &SS) {
  auto *RD = dyn_cast<CXXRecordDecl>(D->getDeclContext());
  if (!RD)
    return;
  QualType T = S.Context.getCanonicalTagType(RD);
  SS.Make(S.Context, S.Context.getTrivialTypeSourceInfo(T, Loc)->getTypeLoc(),
          Loc);
}

ExprResult SemaReflection::ActOnCXXSpliceExpr(SourceLocation TemplateKWLoc,
                                              SpliceSpecifier *Splice,
                                              bool AllowMemberReference) {
  return BuildCXXSpliceExpr(TemplateKWLoc, Splice, AllowMemberReference);
}

// A non-dependent splice is kept as a transparent node around the expression
// it designates (splice-node-decision.md, "Refined design").
ExprResult SemaReflection::BuildCXXSpliceExpr(SourceLocation TemplateKWLoc,
                                              SpliceSpecifier *Splice,
                                              bool AllowMemberReference) {
  ASTContext &Ctx = getASTContext();
  if (Splice->isDependent())
    return CXXSpliceExpr::Create(Ctx, TemplateKWLoc, Splice,
                                 AllowMemberReference);
  ExprResult Semantic =
      buildSpliceSemantic(TemplateKWLoc, Splice, AllowMemberReference);
  if (Semantic.isInvalid())
    return ExprError();
  return CXXSpliceExpr::Create(Ctx, TemplateKWLoc, Splice,
                               AllowMemberReference, Semantic.get());
}

Expr *SemaReflection::RebuildSplice(CXXSpliceBaseExpr *E, Expr *Semantic) {
  ASTContext &Ctx = getASTContext();
  if (auto *SE = dyn_cast<CXXSpliceExpr>(E))
    return SE->isSynthetic()
               ? CXXSpliceExpr::CreateSynthetic(Ctx, Semantic)
               : CXXSpliceExpr::Create(Ctx, SE->getTemplateKWLoc(),
                                       SE->getSplice(),
                                       SE->allowMemberReference(), Semantic);
  auto *ME = cast<CXXMemberSpliceExpr>(E);
  return CXXMemberSpliceExpr::Create(Ctx, ME->getBase(), ME->getOperatorLoc(),
                                     ME->isArrow(), ME->getTemplateKWLoc(),
                                     ME->getSplice(), Semantic);
}

bool SemaReflection::canWriteSplice() const {
  return getLangOpts().CPlusPlus && !SpliceProhibition;
}

// The synthetic node is semantically the bare expression (same lookup,
// argument-dependent lookup and access), so a test whose result changes under
// -fsplice-wrap-stress shows code that does not look through splices. Only
// where a real splice could be written: elsewhere a changed result shows
// nothing about real code.
ExprResult SemaReflection::ActOnSpliceWrapStress(ExprResult E,
                                                 bool IsAddressOfOperand) {
  if (!getLangOpts().SpliceWrapStress || !canWriteSplice() || !E.isUsable() ||
      !isa<DeclRefExpr, MemberExpr, UnresolvedLookupExpr>(E.get()))
    return E;
  // '&' of an overload set or of a possible implicit member reference: the
  // target type or the class context decides from the bare name what the
  // address designates. A splice designates one entity and decides '&' when
  // it is built (BuildCXXSpliceExpr, AllowMemberReference), so no splice has
  // this form.
  if (IsAddressOfOperand && isa<UnresolvedLookupExpr>(E.get()))
    return E;
  return CXXSpliceExpr::CreateSynthetic(getASTContext(), E.get());
}

ExprResult SemaReflection::buildSpliceSemantic(SourceLocation TemplateKWLoc,
                                               SpliceSpecifier *Splice,
                                               bool AllowMemberReference) {
  ASTContext &Ctx = getASTContext();
  ReflectionValue R;
  if (!evaluateSpliceOperand(Splice, R))
    return ExprError();

  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  bool WantsTemplate = TemplateKWLoc.isValid() || Splice->isSpecialization();
  if (WantsTemplate && !R.isTemplate()) {
    Diag(Loc, diag::err_splice_template_requires_template)
        << Splice->isSpecialization() << Range;
    return ExprError();
  }

  switch (R.getKind()) {
  case ReflectionKind::Declaration: {
    auto *D = const_cast<ValueDecl *>(R.castAsDeclaration());
    if (auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isUnnamedBitField()) {
      Diag(Loc, diag::err_splice_unnamed_bit_field) << Range;
      return ExprError();
    }
    // Such a member is not a member of a named class, nor a variable: it
    // cannot be spliced, also not as the operand of '&' (as GCC).
    if (isAnonUnionMemberOutsideClass(D)) {
      Diag(Loc, diag::err_splice_anon_union_member) << D << Range;
      return ExprError();
    }
    D = normalizeSplicedMember(D);
    // A non-static member is designated only to form a pointer to member
    // (no implicit 'this->', and unlike an id-expression not even in an
    // unevaluated operand; as GCC and clang-p2996).
    if (isNonStaticMember(D) && !AllowMemberReference) {
      Diag(Loc, diag::err_splice_member_reference) << D << Range;
      return ExprError();
    }
    if (auto *VD = dyn_cast<VarDecl>(D); VD && checkSpliceVar(SemaRef, VD, Range))
      return ExprError();

    CXXScopeSpec SS;
    makeClassScope(SemaRef, D, Loc, SS);
    DeclarationNameInfo NameInfo(D->getDeclName(), Loc);
    return SemaRef.BuildDeclarationNameExpr(SS, NameInfo, D);
  }

  case ReflectionKind::Template: {
    TemplateDecl *TD = R.castAsTemplate().getAsTemplateDecl();
    if (!TD) {
      Diag(Loc, diag::err_splice_expr_kind) << kindName(R) << Range;
      return ExprError();
    }
    if (TemplateKWLoc.isInvalid() &&
        !checkMissingTemplateKeyword(SemaRef, Splice, TD))
      return ExprError();
    if (isa<ClassTemplateDecl, TypeAliasTemplateDecl, TemplateTemplateParmDecl,
            BuiltinTemplateDecl>(TD)) {
      Diag(Loc, diag::err_splice_type_template_expr)
          << isa<TypeAliasTemplateDecl>(TD) << TD << Range;
      return ExprError();
    }

    TemplateArgumentListInfo Args(Splice->getLAngleLoc(),
                                  Splice->getRAngleLoc());
    for (const TemplateArgumentLoc &Arg : Splice->template_arguments())
      Args.addArgument(Arg);
    const TemplateArgumentListInfo *ArgsPtr =
        Splice->isSpecialization() ? &Args : nullptr;

    CXXScopeSpec SS;
    makeClassScope(SemaRef, TD, Loc, SS);
    DeclarationNameInfo NameInfo(TD->getDeclName(), Loc);

    if (auto *VTD = dyn_cast<VarTemplateDecl>(TD))
      return SemaRef.CheckVarTemplateId(SS, NameInfo, VTD, VTD, TemplateKWLoc,
                                        ArgsPtr);
    if (auto *CD = dyn_cast<ConceptDecl>(TD))
      return SemaRef.CheckConceptTemplateId(SS, TemplateKWLoc, NameInfo, CD,
                                            CD, ArgsPtr);

    // A function template: the lookup set of exactly that template, without
    // argument-dependent lookup.
    if (isNonStaticMember(TD) && !AllowMemberReference) {
      Diag(Loc, diag::err_splice_member_reference) << TD << Range;
      return ExprError();
    }
    UnresolvedSet<1> Set;
    Set.addDecl(TD, AS_public);
    return UnresolvedLookupExpr::Create(
        Ctx, /*NamingClass=*/nullptr, SS.getWithLocInContext(Ctx),
        TemplateKWLoc, NameInfo, /*RequiresADL=*/false, ArgsPtr, Set.begin(),
        Set.end(), /*KnownDependent=*/false,
        /*KnownInstantiationDependent=*/false);
  }

  case ReflectionKind::Value:
  case ReflectionKind::Object: {
    // A value is spliced as a prvalue, an object as an lvalue designating it.
    const ReflectedConstant *C = R.castAsConstant();
    ExprValueKind VK = R.isObject() ? VK_LValue : VK_PRValue;
    auto *OVE = new (Ctx) OpaqueValueExpr(Loc, C->getType(), VK);
    return ConstantExpr::Create(Ctx, OVE, C->getValue());
  }

  default:
    // (A base-specifier is spliced only after '.' or '->': BuildMemberSpliceExpr.)
    Diag(Loc, diag::err_splice_expr_kind) << kindName(R) << Range;
    return ExprError();
  }
}

//===----------------------------------------------------------------------===//
// Class member access through a splice
//===----------------------------------------------------------------------===//

/// P3293: 'obj.[: b :]' where b designates the direct base class relationship
/// (D, B) is the B subobject of obj through exactly that base-specifier. obj
/// is of class D or of a class unambiguously derived from D (GCC accepts only
/// D, and crashes on a derived class; member splices accept derived classes,
/// so base splices do too). As for member splices, nothing is looked up, so
/// nothing is access-checked. \p Base is the object expression, or for '->' a
/// pointer prvalue to it; \p ObjectType is the (cv-qualified) class type.
static ExprResult buildBaseSubobject(Sema &S, Expr *Base, bool IsArrow,
                                     QualType ObjectType,
                                     CXXRecordDecl *ObjectRD,
                                     CXXRecordDecl *DerivedRD,
                                     const CXXBaseSpecifier *BaseSpec,
                                     SourceLocation OpLoc, SourceRange Range) {
  ASTContext &Ctx = S.Context;
  CXXCastPath Path;
  if (ObjectRD->getCanonicalDecl() != DerivedRD->getCanonicalDecl()) {
    QualType DerivedTy = Ctx.getCanonicalTagType(DerivedRD);
    if (!S.IsDerivedFrom(OpLoc, ObjectRD, DerivedRD)) {
      S.Diag(Range.getBegin(), diag::err_base_splice_not_derived)
          << DerivedTy << ObjectType
          << SourceRange(Base->getBeginLoc(), Range.getEnd());
      return ExprError();
    }
    if (S.CheckDerivedToBaseConversion(ObjectType, DerivedTy, OpLoc,
                                       SourceRange(Base->getBeginLoc(),
                                                   Range.getEnd()),
                                       &Path, /*IgnoreAccess=*/true))
      return ExprError();
  }
  Path.push_back(const_cast<CXXBaseSpecifier *>(BaseSpec));

  // The object as a glvalue: '->' designates the pointee (an lvalue), a
  // prvalue object is materialized (an xvalue, as for 'prvalue.member').
  ExprResult Obj = IsArrow ? S.CreateBuiltinUnaryOp(OpLoc, UO_Deref, Base)
                   : Base->isPRValue() ? S.TemporaryMaterializationConversion(Base)
                                       : ExprResult(Base);
  if (Obj.isInvalid())
    return ExprError();
  QualType BaseTy = Ctx.getQualifiedType(
      BaseSpec->getType().getUnqualifiedType(), ObjectType.getQualifiers());
  return S.ImpCastExprToType(Obj.get(), BaseTy, CK_UncheckedDerivedToBase,
                             Obj.get()->getValueKind(), &Path);
}

ExprResult SemaReflection::ActOnMemberSpliceExpr(Expr *Base,
                                                 SourceLocation OpLoc,
                                                 bool IsArrow,
                                                 SourceLocation TemplateKWLoc,
                                                 SpliceSpecifier *Splice) {
  // '->' on a class without operator->: ActOnStartCXXMemberReference has
  // diagnosed it and recovers as '.'.
  if (IsArrow && !Base->isTypeDependent() && Base->getType()->isRecordType())
    IsArrow = false;
  return BuildMemberSpliceExpr(Base, OpLoc, IsArrow, TemplateKWLoc, Splice);
}

ExprResult SemaReflection::BuildMemberSpliceExpr(Expr *Base,
                                                 SourceLocation OpLoc,
                                                 bool IsArrow,
                                                 SourceLocation TemplateKWLoc,
                                                 SpliceSpecifier *Splice) {
  ASTContext &Ctx = getASTContext();
  if (Base->isTypeDependent() || Splice->isDependent())
    return CXXMemberSpliceExpr::Create(Ctx, Base, OpLoc, IsArrow,
                                       TemplateKWLoc, Splice);
  ExprResult Semantic =
      buildMemberSpliceSemantic(Base, OpLoc, IsArrow, TemplateKWLoc, Splice);
  if (Semantic.isInvalid())
    return ExprError();
  return CXXMemberSpliceExpr::Create(Ctx, Base, OpLoc, IsArrow, TemplateKWLoc,
                                     Splice, Semantic.get());
}

ExprResult SemaReflection::buildMemberSpliceSemantic(
    Expr *Base, SourceLocation OpLoc, bool IsArrow,
    SourceLocation TemplateKWLoc, SpliceSpecifier *Splice) {
  ReflectionValue R;
  if (!evaluateSpliceOperand(Splice, R))
    return ExprError();

  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  bool WantsTemplate = TemplateKWLoc.isValid() || Splice->isSpecialization();

  // The member designated, or the direct base class relationship (P3293).
  NamedDecl *Member = nullptr;
  const CXXBaseSpecifier *BaseSpec = nullptr;
  CXXRecordDecl *MemberRD = nullptr;
  if (R.isBaseSpecifier()) {
    if (WantsTemplate) {
      Diag(Loc, diag::err_splice_template_requires_template)
          << Splice->isSpecialization() << Range;
      return ExprError();
    }
    BaseSpec = R.castAsBaseSpecifier()->getBaseSpecifier();
    MemberRD = const_cast<CXXRecordDecl *>(R.castAsBaseSpecifier()->getDerived());
  } else if (R.isDeclaration()) {
    if (WantsTemplate) {
      Diag(Loc, diag::err_splice_template_requires_template)
          << Splice->isSpecialization() << Range;
      return ExprError();
    }
    auto *D = const_cast<ValueDecl *>(R.castAsDeclaration());
    if (auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isUnnamedBitField()) {
      Diag(Loc, diag::err_splice_unnamed_bit_field) << Range;
      return ExprError();
    }
    Member = normalizeSplicedMember(D);
  } else if (R.isTemplate() && R.castAsTemplate().getAsTemplateDecl()) {
    auto *TD = R.castAsTemplate().getAsTemplateDecl();
    Member = TD;
    if (TemplateKWLoc.isInvalid() &&
        !checkMissingTemplateKeyword(SemaRef, Splice, TD))
      return ExprError();
  } else {
    Diag(Loc, diag::err_member_splice_not_member)
        << ("a " + kindName(R) + " reflection").str() << Range;
    return ExprError();
  }
  if (!BaseSpec) {
    MemberRD =
        dyn_cast<CXXRecordDecl>(Member->getDeclContext()->getRedeclContext());
    if (!MemberRD) {
      Diag(Loc, diag::err_member_splice_not_member) << Member << Range;
      return ExprError();
    }
  }

  // The object expression: a class, or a pointer to a class for '->' (as
  // LookupMemberExpr does for a named member: '->' takes a pointer prvalue,
  // so an array decays).
  if (IsArrow &&
      (Base->getType()->isPointerType() || Base->getType()->isArrayType())) {
    ExprResult Converted = SemaRef.PerformMemberExprBaseConversion(Base, true);
    if (Converted.isInvalid())
      return ExprError();
    Base = Converted.get();
  }
  QualType ObjectType = Base->getType();
  bool IsPointer = false;
  if (const auto *PT = ObjectType->getAs<PointerType>()) {
    IsPointer = true;
    ObjectType = PT->getPointeeType();
  }
  CXXRecordDecl *ObjectRD = ObjectType->getAsCXXRecordDecl();
  if (ObjectRD && IsPointer != IsArrow) {
    Diag(OpLoc, diag::err_typecheck_member_reference_suggestion)
        << Base->getType() << int(IsArrow) << Base->getSourceRange()
        << FixItHint::CreateReplacement(OpLoc, IsArrow ? "." : "->");
    return ExprError();
  }
  if (!ObjectRD || IsPointer != IsArrow) {
    Diag(OpLoc, diag::err_typecheck_member_reference_struct_union)
        << Base->getType() << Base->getSourceRange() << Range;
    return ExprError();
  }
  if (SemaRef.RequireCompleteType(OpLoc, ObjectType,
                                  diag::err_incomplete_member_access))
    return ExprError();
  if (BaseSpec)
    return buildBaseSubobject(SemaRef, Base, IsArrow, ObjectType, ObjectRD,
                              MemberRD, BaseSpec, OpLoc, Range);
  if (ObjectRD->getCanonicalDecl() != MemberRD->getCanonicalDecl() &&
      !SemaRef.IsDerivedFrom(OpLoc, ObjectRD, MemberRD)) {
    Diag(Loc, diag::err_member_splice_not_derived)
        << Member << ObjectType << SourceRange(Base->getBeginLoc(),
                                               Range.getEnd());
    return ExprError();
  }

  // A splice names the member directly: there is no lookup of its name here,
  // hence no access check (whoever formed the reflection had the access).
  // Record the member as found with public access so that no later step
  // (overload resolution over a member template) checks it again.
  DeclarationNameInfo NameInfo(Member->getDeclName(), Loc);
  LookupResult Found(SemaRef, NameInfo, Sema::LookupMemberName);
  Found.addDecl(Member, AS_public);
  Found.resolveKind();

  TemplateArgumentListInfo Args(Splice->getLAngleLoc(), Splice->getRAngleLoc());
  for (const TemplateArgumentLoc &Arg : Splice->template_arguments())
    Args.addArgument(Arg);

  CXXScopeSpec SS;
  return SemaRef.BuildMemberReferenceExpr(
      Base, Base->getType(), OpLoc, IsArrow, SS, TemplateKWLoc,
      /*FirstQualifierInScope=*/nullptr, Found,
      Splice->isSpecialization() ? &Args : nullptr, /*S=*/nullptr);
}

//===----------------------------------------------------------------------===//
// Type splices
//===----------------------------------------------------------------------===//

// The type a non-dependent splice designates, with its source information
// pushed onto \p TLB: a ReflectionSpliceType over the designated type, or for
// a class template designated without arguments the placeholder for class
// template argument deduction itself, as the template name written there
// would be (sugar over it would hide it from deduction). In a
// nested-name-specifier (\p ForNestedNameSpecifier) a template needs its
// arguments. Returns a null type on error (diagnosed).
static QualType buildDesignatedSpliceType(Sema &S, TypeLocBuilder &TLB,
                                          SourceLocation TypenameKWLoc,
                                          SpliceSpecifier *Splice,
                                          ReflectionValue R,
                                          bool ForNestedNameSpecifier) {
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  QualType T;
  if (R.isType()) {
    if (Splice->isSpecialization()) {
      S.Diag(Loc, diag::err_splice_template_requires_template)
          << /*specialization=*/1 << Range;
      return QualType();
    }
    T = R.castAsType();
  } else if (R.isTemplate() && R.castAsTemplate().getAsTemplateDecl() &&
             isa<ClassTemplateDecl, TypeAliasTemplateDecl,
                 TemplateTemplateParmDecl, BuiltinTemplateDecl>(
                 R.castAsTemplate().getAsTemplateDecl())) {
    TemplateName Name = R.castAsTemplate();
    if (Splice->isSpecialization()) {
      TemplateArgumentListInfo Args(Splice->getLAngleLoc(),
                                    Splice->getRAngleLoc());
      for (const TemplateArgumentLoc &Arg : Splice->template_arguments())
        Args.addArgument(Arg);
      T = S.CheckTemplateIdType(ElaboratedTypeKeyword::None, Name, Loc, Args,
                                /*Scope=*/nullptr, ForNestedNameSpecifier);
      if (T.isNull())
        return QualType();
    } else if (ForNestedNameSpecifier) {
      S.Diag(Loc, diag::err_splice_scope_kind) << kindName(R) << Range;
      return QualType();
    } else {
      T = Ctx.getDeducedTemplateSpecializationType(
          DeducedKind::Undeduced, QualType(), ElaboratedTypeKeyword::None,
          Name);
      auto TL = TLB.push<DeducedTemplateSpecializationTypeLoc>(T);
      TL.setElaboratedKeywordLoc(SourceLocation());
      TL.setQualifierLoc(NestedNameSpecifierLoc());
      TL.setTemplateNameLoc(Loc);
      return T;
    }
  } else {
    S.Diag(Loc, ForNestedNameSpecifier ? diag::err_splice_scope_kind
                                       : diag::err_splice_type_kind)
        << kindName(R) << Range;
    return QualType();
  }
  T = Ctx.getReflectionSpliceType(Splice, T);
  TLB.push<ReflectionSpliceTypeLoc>(T).setTypenameKWLoc(TypenameKWLoc);
  return T;
}

// 'typename [: r :]', '[: r :]' where only a type can appear, and
// 'typename [: r :]<args>'. The result is a ReflectionSpliceType: sugar for
// the designated type, or a dependent type uniqued by the splice while the
// operand is dependent.
QualType SemaReflection::BuildReflectionSpliceType(TypeLocBuilder &TLB,
                                                   SourceLocation TypenameKWLoc,
                                                   SpliceSpecifier *Splice) {
  Expr *Operand = Splice->getOperand();
  if (Operand->isTypeDependent() || Operand->isValueDependent()) {
    QualType T = getASTContext().getReflectionSpliceType(Splice, QualType());
    TLB.push<ReflectionSpliceTypeLoc>(T).setTypenameKWLoc(TypenameKWLoc);
    return T;
  }
  ReflectionValue R;
  if (!evaluateSpliceOperand(Splice, R))
    return QualType();
  return buildDesignatedSpliceType(SemaRef, TLB, TypenameKWLoc, Splice, R,
                                   /*ForNestedNameSpecifier=*/false);
}

TypeResult SemaReflection::ActOnReflectionSpliceType(SourceLocation TypenameKWLoc,
                                                     SpliceSpecifier *Splice) {
  TypeLocBuilder TLB;
  QualType T = BuildReflectionSpliceType(TLB, TypenameKWLoc, Splice);
  if (T.isNull())
    return TypeError();
  return SemaRef.CreateParsedType(T, TLB.getTypeSourceInfo(getASTContext(), T));
}

//===----------------------------------------------------------------------===//
// Splice scope specifiers
//===----------------------------------------------------------------------===//

bool SemaReflection::ActOnSpliceScopeSpecifier(CXXScopeSpec &SS,
                                               SourceLocation TemplateKWLoc,
                                               SpliceSpecifier *Splice,
                                               SourceLocation ColonColonLoc) {
  return BuildSpliceScopeSpecifier(SS, TemplateKWLoc, Splice, ColonColonLoc);
}

// '[: r :]::' and 'template [: r :]<args>::' ([basic.lookup.qual.general]).
// No nested-name-specifier kind of its own: a namespace (or namespace alias)
// is a namespace qualifier, the global namespace the global qualifier, a class
// or enumeration a type qualifier over the ReflectionSpliceType. A dependent
// splice is a type qualifier over the dependent ReflectionSpliceType;
// TreeTransform rebuilds it through this function once the operand is
// constant, so it may become a namespace qualifier then. Adapted from
// brevzin/llvm-project@954c3dae (clang/lib/Sema/SemaReflect.cpp,
// ActOnCXXSpliceScopeSpecifier), without its splice nested-name-specifier
// kind.
bool SemaReflection::BuildSpliceScopeSpecifier(CXXScopeSpec &SS,
                                               SourceLocation TemplateKWLoc,
                                               SpliceSpecifier *Splice,
                                               SourceLocation ColonColonLoc) {
  assert(SS.isEmpty() && "a splice-scope-specifier comes first");
  ASTContext &Ctx = getASTContext();
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  // The scope specifier covers the tokens from 'template' on (the parser
  // annotates from its begin location): the keyword location of the type
  // splice.
  TypeLocBuilder TLB;
  QualType T;

  Expr *Operand = Splice->getOperand();
  if (Operand->isTypeDependent() || Operand->isValueDependent()) {
    T = Ctx.getReflectionSpliceType(Splice, QualType());
    TLB.push<ReflectionSpliceTypeLoc>(T).setTypenameKWLoc(TemplateKWLoc);
  } else {
    ReflectionValue R;
    if (!evaluateSpliceOperand(Splice, R))
      return true;
    if ((TemplateKWLoc.isValid() || Splice->isSpecialization()) &&
        !R.isTemplate()) {
      Diag(Loc, diag::err_splice_template_requires_template)
          << Splice->isSpecialization() << Range;
      return true;
    }
    if (R.isNamespace()) {
      const Decl *D = R.castAsNamespace();
      // The global qualifier has one location, normally of its '::': here
      // the splice's, so that the qualifier covers the splice.
      if (isa<TranslationUnitDecl>(D))
        SS.MakeGlobal(Ctx, Loc);
      else
        SS.Extend(Ctx, const_cast<NamespaceBaseDecl *>(
                           cast<NamespaceBaseDecl>(D)),
                  Loc, ColonColonLoc);
      return false;
    }
    T = buildDesignatedSpliceType(SemaRef, TLB, TemplateKWLoc, Splice, R,
                                  /*ForNestedNameSpecifier=*/true);
    if (T.isNull())
      return true;
    if (!T->isDependentType() && !isa<TagType>(T.getCanonicalType())) {
      Diag(Loc, diag::err_expected_class_or_namespace)
          << T << getLangOpts().CPlusPlus;
      return true;
    }
  }
  SS.Make(Ctx, TLB.getTypeLocInContext(Ctx, T), ColonColonLoc);
  return false;
}

// 'namespace A = [: r :];' and 'using namespace [: r :];': the splice
// designates a namespace or namespace alias other than the global namespace
// ([namespace.alias], [namespace.udir]). A dependent splice in a
// using-directive is ill-formed, as in GCC (the names it would make visible
// are unknown while the template is parsed); in an alias it makes a
// dependent alias (Sema::ActOnNamespaceAliasDef), not handled here.
NamespaceBaseDecl *SemaReflection::BuildSpliceNamespace(SpliceSpecifier *Splice,
                                                        bool IsUsingDirective) {
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  Expr *Operand = Splice->getOperand();
  if (Operand->isTypeDependent() || Operand->isValueDependent()) {
    assert(IsUsingDirective && "a dependent alias has no namespace yet");
    Diag(Loc, diag::err_splice_dependent_using_directive) << Range;
    return nullptr;
  }
  ReflectionValue R;
  if (!evaluateSpliceOperand(Splice, R))
    return nullptr;
  if (!R.isNamespace()) {
    Diag(Loc, diag::err_splice_namespace_kind) << kindName(R) << Range;
    return nullptr;
  }
  const Decl *D = R.castAsNamespace();
  if (isa<TranslationUnitDecl>(D)) {
    Diag(Loc, diag::err_splice_global_namespace) << IsUsingDirective << Range;
    return nullptr;
  }
  return const_cast<NamespaceBaseDecl *>(cast<NamespaceBaseDecl>(D));
}

//===----------------------------------------------------------------------===//
// Splices as template template arguments
//===----------------------------------------------------------------------===//

// 'TT<[: r :]>': GCC accepts a non-dependent splice designating a template
// and rejects every other unparenthesized splice as a template argument.
TemplateName
SemaReflection::BuildSpliceTemplateArgument(SpliceSpecifier *Splice) {
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  Expr *Operand = Splice->getOperand();
  if (!Operand->isTypeDependent() && !Operand->isValueDependent() &&
      !Splice->isSpecialization()) {
    ReflectionValue R;
    if (!evaluateSpliceOperand(Splice, R))
      return TemplateName();
    if (R.isTemplate() && R.castAsTemplate().getAsTemplateDecl())
      return R.castAsTemplate();
  }
  Diag(Loc, diag::err_splice_template_argument) << Range;
  return TemplateName();
}
