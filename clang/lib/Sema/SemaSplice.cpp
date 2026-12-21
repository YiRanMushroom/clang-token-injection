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
// it designates (its semantic form); the operand is evaluated with the
// bytecode interpreter through sema::evaluateMandated; the fork's overload-set
// and entity proxy kinds are not handled here. Base class subobject splices
// (P3293) are our own (buildBaseSubobject).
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
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"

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

// The operand is a constant expression the language requires:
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
  // Token reflections: a function body or class definition is a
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
/// it: a warning that the keyword is missing (in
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

/// A member removed from its class (a discarded data member or virtual
/// function) is not a member any more: a reflection taken before cannot be
/// spliced. An error at \p Loc if \p D is one.
static bool isRemovedMember(Sema &S, const ValueDecl *D, SourceLocation Loc,
                            SourceRange Range) {
  const auto *Cls = dyn_cast<RecordDecl>(D->getDeclContext());
  if (!Cls || !S.getLangOpts().TokenInjection ||
      !S.OpenEntity().isRemovedMember(D))
    return false;
  S.Diag(Loc, diag::err_splice_removed_member) << D << Cls << Range;
  return true;
}

/// A local variable may not be spliced across a lambda that does not see it
/// ([expr.prim.splice]); unevaluated operands are fine.
static bool checkSpliceVar(Sema &S, VarDecl *VD, SourceRange Range) {
  if (!VD->isLocalVarDeclOrParm() || VD->isStaticLocal())
    return false;
  // A variable usable in constant expressions is named across the lambda
  // without a capture, as by an id-expression.
  if (VD->isUsableInConstantExpressions(S.Context))
    return false;
  if (!S.currentEvaluationContext().isPotentiallyEvaluated())
    return false;
  for (DeclContext *DC = S.CurContext; DC && DC != VD->getDeclContext();
       DC = DC->getParent()) {
    if (auto *RD = dyn_cast<CXXRecordDecl>(DC); RD && RD->isLambda()) {
      S.Diag(Range.getBegin(), diag::err_splice_intervening_lambda)
          << VD << RD->isLambdaForConstevalBlock() << Range;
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
                                              bool AllowMemberReference,
                                              SpliceCallForm CallForm) {
  return BuildCXXSpliceExpr(TemplateKWLoc, Splice, AllowMemberReference,
                            CallForm);
}

// A non-dependent splice is kept as a transparent node around the expression
// it designates.
ExprResult SemaReflection::BuildCXXSpliceExpr(SourceLocation TemplateKWLoc,
                                              SpliceSpecifier *Splice,
                                              bool AllowMemberReference,
                                              SpliceCallForm CallForm) {
  ASTContext &Ctx = getASTContext();
  if (Splice->isDependent())
    return CXXSpliceExpr::Create(Ctx, TemplateKWLoc, Splice,
                                 AllowMemberReference, CallForm);
  ExprResult Semantic = buildSpliceSemantic(TemplateKWLoc, Splice,
                                            AllowMemberReference, CallForm);
  if (Semantic.isInvalid())
    return ExprError();
  return CXXSpliceExpr::Create(Ctx, TemplateKWLoc, Splice,
                               AllowMemberReference, CallForm, Semantic.get());
}

Expr *SemaReflection::RebuildSplice(CXXSpliceBaseExpr *E, Expr *Semantic) {
  ASTContext &Ctx = getASTContext();
  if (auto *SE = dyn_cast<CXXSpliceExpr>(E))
    return SE->isSynthetic()
               ? CXXSpliceExpr::CreateSynthetic(Ctx, Semantic)
               : CXXSpliceExpr::Create(Ctx, SE->getTemplateKWLoc(),
                                       SE->getSplice(),
                                       SE->allowMemberReference(),
                                       SE->getCallForm(), Semantic);
  auto *ME = cast<CXXMemberSpliceExpr>(E);
  return CXXMemberSpliceExpr::Create(Ctx, ME->getBase(), ME->getOperatorLoc(),
                                     ME->isArrow(), ME->getTemplateKWLoc(),
                                     ME->getSplice(), ME->getCallForm(),
                                     Semantic);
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

/// The constructor or destructor that \p R designates, or the one a
/// constructor template designated by \p R declares; null otherwise.
static CXXMethodDecl *designatedCDtor(ReflectionValue R) {
  const Decl *D = nullptr;
  if (R.isDeclaration())
    D = R.castAsDeclaration();
  else if (R.isTemplate())
    if (const TemplateDecl *TD = R.castAsTemplate().getAsTemplateDecl())
      D = TD->getTemplatedDecl();
  if (!isa_and_present<CXXConstructorDecl, CXXDestructorDecl>(D))
    return nullptr;
  return const_cast<CXXMethodDecl *>(cast<CXXMethodDecl>(D));
}

/// The template arguments written after the splice \p Splice.
static TemplateArgumentListInfo
spliceTemplateArguments(const SpliceSpecifier *Splice) {
  TemplateArgumentListInfo Args(Splice->getLAngleLoc(), Splice->getRAngleLoc());
  for (const TemplateArgumentLoc &Arg : Splice->template_arguments())
    Args.addArgument(Arg);
  return Args;
}

/// A splice of the constructor or destructor \p M (\p R: of a template of
/// it), with -fsplice-ctor-dtor: a constructor (template) only as the callee
/// of '[: c :](args)' or '[: c :]{args}'; a destructor only as the member of
/// 'obj.[: d :]()' (buildMemberSpliceSemantic). The semantic form of a
/// constructor splice is the lookup of that one declaration, which
/// BuildSplicedConstructorCall consumes.
static ExprResult
spliceConstructor(Sema &S, CXXMethodDecl *M, ReflectionValue R,
                  SourceLocation TemplateKWLoc, SpliceSpecifier *Splice,
                  bool AllowMemberReference, SpliceCallForm CallForm) {
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  NamedDecl *Designated = M;
  if (R.isTemplate())
    Designated = R.castAsTemplate().getAsTemplateDecl();
  if (!S.getLangOpts().SpliceCtorDtor) {
    S.Diag(Loc, diag::err_splice_cdtor_disabled) << Designated << Range;
    return ExprError();
  }
  if (isa<CXXDestructorDecl>(M)) {
    S.Diag(Loc, diag::err_splice_dtor_use) << 0 << Designated << Range;
    return ExprError();
  }
  if (CallForm == SpliceCallForm::None) {
    S.Diag(Loc, diag::err_splice_ctor_use)
        << (AllowMemberReference ? 1 : 0) << Designated << Range;
    return ExprError();
  }
  if (R.isTemplate() && TemplateKWLoc.isInvalid() &&
      Splice->isSpecialization() &&
      !checkMissingTemplateKeyword(S, Splice, cast<TemplateDecl>(Designated)))
    return ExprError();
  TemplateArgumentListInfo Args = spliceTemplateArguments(Splice);
  UnresolvedSet<1> Set;
  Set.addDecl(Designated, AS_public);
  return UnresolvedLookupExpr::Create(
      S.Context, /*NamingClass=*/M->getParent(), NestedNameSpecifierLoc(),
      TemplateKWLoc, DeclarationNameInfo(M->getDeclName(), Loc),
      /*RequiresADL=*/false, Splice->isSpecialization() ? &Args : nullptr,
      Set.begin(), Set.end(), /*KnownDependent=*/false,
      /*KnownInstantiationDependent=*/false);
}

/// A splice of the declaration \p D: the expression that names it.
static ExprResult spliceDeclaration(Sema &S, ValueDecl *D, SourceLocation Loc,
                                    SourceRange Range,
                                    bool AllowMemberReference) {
  if (auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isUnnamedBitField()) {
    S.Diag(Loc, diag::err_splice_unnamed_bit_field) << Range;
    return ExprError();
  }
  if (isRemovedMember(S, D, Loc, Range))
    return ExprError();
  // Such a member is not a member of a named class, nor a variable: it
  // cannot be spliced, also not as the operand of '&'.
  if (isAnonUnionMemberOutsideClass(D)) {
    S.Diag(Loc, diag::err_splice_anon_union_member) << D << Range;
    return ExprError();
  }
  D = normalizeSplicedMember(D);
  // A non-static member is designated only to form a pointer to member (no
  // implicit 'this->', and unlike an id-expression not even in an
  // unevaluated operand; as clang-p2996).
  if (isNonStaticMember(D) && !AllowMemberReference) {
    S.Diag(Loc, diag::err_splice_member_reference) << D << Range;
    return ExprError();
  }
  if (auto *VD = dyn_cast<VarDecl>(D); VD && checkSpliceVar(S, VD, Range))
    return ExprError();
  CXXScopeSpec SS;
  makeClassScope(S, D, Loc, SS);
  DeclarationNameInfo NameInfo(D->getDeclName(), Loc);
  return S.BuildDeclarationNameExpr(SS, NameInfo, D);
}

/// A splice of the template \p R reflects, with the template arguments
/// written after it: a variable template or concept specialization, or the
/// lookup set of exactly that function template.
static ExprResult spliceTemplate(Sema &S, ReflectionValue R,
                                 SourceLocation TemplateKWLoc,
                                 SpliceSpecifier *Splice,
                                 bool AllowMemberReference) {
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  TemplateDecl *TD = R.castAsTemplate().getAsTemplateDecl();
  if (!TD) {
    S.Diag(Loc, diag::err_splice_expr_kind) << kindName(R) << Range;
    return ExprError();
  }
  if (TemplateKWLoc.isInvalid() && !checkMissingTemplateKeyword(S, Splice, TD))
    return ExprError();
  if (isa<ClassTemplateDecl, TypeAliasTemplateDecl, TemplateTemplateParmDecl,
          BuiltinTemplateDecl>(TD)) {
    S.Diag(Loc, diag::err_splice_type_template_expr)
        << isa<TypeAliasTemplateDecl>(TD) << TD << Range;
    return ExprError();
  }
  TemplateArgumentListInfo Args = spliceTemplateArguments(Splice);
  const TemplateArgumentListInfo *ArgsPtr =
      Splice->isSpecialization() ? &Args : nullptr;
  CXXScopeSpec SS;
  makeClassScope(S, TD, Loc, SS);
  DeclarationNameInfo NameInfo(TD->getDeclName(), Loc);
  if (auto *VTD = dyn_cast<VarTemplateDecl>(TD))
    return S.CheckVarTemplateId(SS, NameInfo, VTD, VTD, TemplateKWLoc, ArgsPtr);
  if (auto *CD = dyn_cast<ConceptDecl>(TD))
    return S.CheckConceptTemplateId(SS, TemplateKWLoc, NameInfo, CD, CD,
                                    ArgsPtr);
  // A function template: the lookup set of exactly that template, without
  // argument-dependent lookup.
  if (isNonStaticMember(TD) && !AllowMemberReference) {
    S.Diag(Loc, diag::err_splice_member_reference) << TD << Range;
    return ExprError();
  }
  UnresolvedSet<1> Set;
  Set.addDecl(TD, AS_public);
  return UnresolvedLookupExpr::Create(
      S.Context, /*NamingClass=*/nullptr, SS.getWithLocInContext(S.Context),
      TemplateKWLoc, NameInfo, /*RequiresADL=*/false, ArgsPtr, Set.begin(),
      Set.end(), /*KnownDependent=*/false,
      /*KnownInstantiationDependent=*/false);
}

/// A splice of the parameter \p R reflects: in a body of the parameter's
/// function (any of its declarations; also inside a lambda there), the
/// parameter at the same position of the definition, also an unnamed one; in
/// template code read for a specialization, the pattern's parameter that
/// gives it.
static ExprResult spliceParameter(Sema &S, ReflectionValue R,
                                  SourceLocation Loc, SourceRange Range) {
  const ParmVarDecl *P = R.castAsParameter();
  if (ExprResult E = S.TokenInjection().parameterOfSpecialization(P, Loc);
      !E.isUnset())
    return E;
  const auto *Fn = dyn_cast<FunctionDecl>(P->getDeclContext());
  for (DeclContext *DC = S.CurContext; Fn && DC; DC = DC->getParent()) {
    auto *Cur = dyn_cast<FunctionDecl>(DC);
    if (!Cur || Cur->getCanonicalDecl() != Fn->getCanonicalDecl())
      continue;
    unsigned Index = P->getFunctionScopeIndex();
    if (Index >= Cur->getNumParams())
      break;
    ParmVarDecl *Param = Cur->getParamDecl(Index);
    DeclarationNameInfo NameInfo(Param->getDeclName(), Loc);
    CXXScopeSpec SS;
    return S.BuildDeclarationNameExpr(SS, NameInfo, Param);
  }
  S.Diag(Loc, diag::err_splice_expr_kind) << kindName(R) << Range;
  return ExprError();
}

ExprResult SemaReflection::buildSpliceSemantic(SourceLocation TemplateKWLoc,
                                               SpliceSpecifier *Splice,
                                               bool AllowMemberReference,
                                               SpliceCallForm CallForm) {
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
  if (CXXMethodDecl *M = designatedCDtor(R))
    return spliceConstructor(SemaRef, M, R, TemplateKWLoc, Splice,
                             AllowMemberReference, CallForm);

  switch (R.getKind()) {
  case ReflectionKind::Declaration:
    return spliceDeclaration(SemaRef,
                             const_cast<ValueDecl *>(R.castAsDeclaration()),
                             Loc, Range, AllowMemberReference);
  case ReflectionKind::Template:
    return spliceTemplate(SemaRef, R, TemplateKWLoc, Splice,
                          AllowMemberReference);
  case ReflectionKind::Parameter:
    return spliceParameter(SemaRef, R, Loc, Range);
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
/// is of class D or of a class unambiguously derived from D (member splices
/// accept derived classes, so base splices do too). As for member splices,
/// nothing is looked up, so nothing is access-checked. \p Base is the object
/// expression, or for '->' a pointer prvalue to it; \p ObjectType is the
/// (cv-qualified) class type.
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
                                                 SpliceSpecifier *Splice,
                                                 SpliceCallForm CallForm) {
  // '->' on a class without operator->: ActOnStartCXXMemberReference has
  // diagnosed it and recovers as '.'.
  if (IsArrow && !Base->isTypeDependent() && Base->getType()->isRecordType())
    IsArrow = false;
  return BuildMemberSpliceExpr(Base, OpLoc, IsArrow, TemplateKWLoc, Splice,
                               CallForm);
}

ExprResult SemaReflection::BuildMemberSpliceExpr(Expr *Base,
                                                 SourceLocation OpLoc,
                                                 bool IsArrow,
                                                 SourceLocation TemplateKWLoc,
                                                 SpliceSpecifier *Splice,
                                                 SpliceCallForm CallForm) {
  ASTContext &Ctx = getASTContext();
  if (Base->isTypeDependent() || Splice->isDependent())
    return CXXMemberSpliceExpr::Create(Ctx, Base, OpLoc, IsArrow,
                                       TemplateKWLoc, Splice, CallForm);
  ExprResult Semantic = buildMemberSpliceSemantic(Base, OpLoc, IsArrow,
                                                  TemplateKWLoc, Splice,
                                                  CallForm);
  if (Semantic.isInvalid())
    return ExprError();
  return CXXMemberSpliceExpr::Create(Ctx, Base, OpLoc, IsArrow, TemplateKWLoc,
                                     Splice, CallForm, Semantic.get());
}

/// What the member splice \p Splice of \p R designates: a member (into
/// \p Member) or a direct base class relationship (into \p BaseSpec, its
/// derived class into \p MemberRD); false after a diagnostic.
static bool designatedMember(Sema &S, ReflectionValue R,
                             SourceLocation TemplateKWLoc,
                             SpliceSpecifier *Splice, NamedDecl *&Member,
                             const CXXBaseSpecifier *&BaseSpec,
                             CXXRecordDecl *&MemberRD) {
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  bool WantsTemplate = TemplateKWLoc.isValid() || Splice->isSpecialization();
  if ((R.isBaseSpecifier() || R.isDeclaration()) && WantsTemplate) {
    S.Diag(Loc, diag::err_splice_template_requires_template)
        << Splice->isSpecialization() << Range;
    return false;
  }
  if (R.isBaseSpecifier()) {
    BaseSpec = R.castAsBaseSpecifier()->getBaseSpecifier();
    MemberRD =
        const_cast<CXXRecordDecl *>(R.castAsBaseSpecifier()->getDerived());
    return true;
  }
  if (R.isDeclaration()) {
    auto *D = const_cast<ValueDecl *>(R.castAsDeclaration());
    if (auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isUnnamedBitField()) {
      S.Diag(Loc, diag::err_splice_unnamed_bit_field) << Range;
      return false;
    }
    if (isRemovedMember(S, D, Loc, Range))
      return false;
    Member = normalizeSplicedMember(D);
    return true;
  }
  if (R.isTemplate() && R.castAsTemplate().getAsTemplateDecl()) {
    auto *TD = R.castAsTemplate().getAsTemplateDecl();
    Member = TD;
    return TemplateKWLoc.isValid() ||
           checkMissingTemplateKeyword(S, Splice, TD);
  }
  S.Diag(Loc, diag::err_member_splice_not_member)
      << ("a " + kindName(R) + " reflection").str() << Range;
  return false;
}

/// With -fsplice-ctor-dtor, only 'obj.[: d :]()' for a destructor d: whether
/// the member splice of \p R (designating \p Member) is not of a constructor
/// or destructor used otherwise; an error otherwise.
static bool checkMemberCDtor(Sema &S, ReflectionValue R, NamedDecl *Member,
                             SpliceCallForm CallForm, SourceLocation Loc,
                             SourceRange Range) {
  CXXMethodDecl *M = designatedCDtor(R);
  if (!M)
    return true;
  unsigned Error = 0;
  if (!S.getLangOpts().SpliceCtorDtor)
    Error = diag::err_splice_cdtor_disabled;
  else if (isa<CXXConstructorDecl>(M) || CallForm == SpliceCallForm::None)
    Error = isa<CXXConstructorDecl>(M) ? diag::err_splice_ctor_use
                                       : diag::err_splice_dtor_use;
  if (Error == diag::err_splice_cdtor_disabled) {
    S.Diag(Loc, Error) << Member << Range;
    return false;
  }
  if (Error) {
    S.Diag(Loc, Error) << (isa<CXXConstructorDecl>(M) ? 2 : 1) << Member
                       << Range;
    return false;
  }
  return true;
}

/// The object expression \p Base of a member splice: a complete class, or a
/// pointer to one for '->' (as LookupMemberExpr does for a named member:
/// '->' takes a pointer prvalue, so an array decays). Its class type into
/// \p ObjectType and \p ObjectRD; false after a diagnostic.
static bool memberSpliceObject(Sema &S, Expr *&Base, SourceLocation OpLoc,
                               bool IsArrow, SourceRange Range,
                               QualType &ObjectType, CXXRecordDecl *&ObjectRD) {
  if (IsArrow &&
      (Base->getType()->isPointerType() || Base->getType()->isArrayType())) {
    ExprResult Converted = S.PerformMemberExprBaseConversion(Base, true);
    if (Converted.isInvalid())
      return false;
    Base = Converted.get();
  }
  ObjectType = Base->getType();
  bool IsPointer = false;
  if (const auto *PT = ObjectType->getAs<PointerType>()) {
    IsPointer = true;
    ObjectType = PT->getPointeeType();
  }
  ObjectRD = ObjectType->getAsCXXRecordDecl();
  if (ObjectRD && IsPointer != IsArrow) {
    S.Diag(OpLoc, diag::err_typecheck_member_reference_suggestion)
        << Base->getType() << int(IsArrow) << Base->getSourceRange()
        << FixItHint::CreateReplacement(OpLoc, IsArrow ? "." : "->");
    return false;
  }
  if (!ObjectRD || IsPointer != IsArrow) {
    S.Diag(OpLoc, diag::err_typecheck_member_reference_struct_union)
        << Base->getType() << Base->getSourceRange() << Range;
    return false;
  }
  return !S.RequireCompleteType(OpLoc, ObjectType,
                                diag::err_incomplete_member_access);
}

ExprResult SemaReflection::buildMemberSpliceSemantic(
    Expr *Base, SourceLocation OpLoc, bool IsArrow,
    SourceLocation TemplateKWLoc, SpliceSpecifier *Splice,
    SpliceCallForm CallForm) {
  ReflectionValue R;
  if (!evaluateSpliceOperand(Splice, R))
    return ExprError();
  SourceLocation Loc = Splice->getBeginLoc();
  SourceRange Range = Splice->getSourceRange();
  // The member designated, or the direct base class relationship.
  NamedDecl *Member = nullptr;
  const CXXBaseSpecifier *BaseSpec = nullptr;
  CXXRecordDecl *MemberRD = nullptr;
  if (!designatedMember(SemaRef, R, TemplateKWLoc, Splice, Member, BaseSpec,
                        MemberRD) ||
      !checkMemberCDtor(SemaRef, R, Member, CallForm, Loc, Range))
    return ExprError();
  if (!BaseSpec) {
    MemberRD =
        dyn_cast<CXXRecordDecl>(Member->getDeclContext()->getRedeclContext());
    if (!MemberRD) {
      Diag(Loc, diag::err_member_splice_not_member) << Member << Range;
      return ExprError();
    }
  }
  QualType ObjectType;
  CXXRecordDecl *ObjectRD = nullptr;
  if (!memberSpliceObject(SemaRef, Base, OpLoc, IsArrow, Range, ObjectType,
                          ObjectRD))
    return ExprError();
  if (BaseSpec)
    return buildBaseSubobject(SemaRef, Base, IsArrow, ObjectType, ObjectRD,
                              MemberRD, BaseSpec, OpLoc, Range);
  if (ObjectRD->getCanonicalDecl() != MemberRD->getCanonicalDecl() &&
      !SemaRef.IsDerivedFrom(OpLoc, ObjectRD, MemberRD)) {
    Diag(Loc, diag::err_member_splice_not_derived)
        << Member << ObjectType
        << SourceRange(Base->getBeginLoc(), Range.getEnd());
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
  TemplateArgumentListInfo Args = spliceTemplateArguments(Splice);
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
// using-directive is ill-formed (the names it would make visible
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

bool SemaReflection::spliceDesignatesTemplate(SpliceSpecifier *Splice) {
  Expr *Operand = Splice->getOperand();
  ReflectionValue R;
  return !Operand->isTypeDependent() && !Operand->isValueDependent() &&
         !Splice->isSpecialization() && evaluateSpliceOperand(Splice, R) &&
         R.isTemplate() && R.castAsTemplate().getAsTemplateDecl();
}

// 'TT<[: r :]>': a non-dependent splice designating a template is accepted;
// every other unparenthesized splice as a template argument is rejected.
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

//===----------------------------------------------------------------------===//
// Constructor splices (-fsplice-ctor-dtor)
//===----------------------------------------------------------------------===//

UnresolvedLookupExpr *SemaReflection::getSplicedConstructor(const Expr *E) {
  const auto *SE = dyn_cast<CXXSpliceExpr>(E);
  if (!SE || !SE->isResolved())
    return nullptr;
  auto *ULE = dyn_cast<UnresolvedLookupExpr>(SE->getSemanticExpr());
  if (!ULE || ULE->getNumDecls() != 1)
    return nullptr;
  const NamedDecl *D = (*ULE->decls_begin())->getUnderlyingDecl();
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  return isa<CXXConstructorDecl>(D) ? ULE : nullptr;
}

bool SemaReflection::designatesConstructor(const SpliceSpecifier *Splice) {
  // Template arguments may be dependent ('new [: c :]<T>(args)').
  Expr *Operand = Splice->getOperand();
  if (!getLangOpts().SpliceCtorDtor || Operand->isTypeDependent() ||
      Operand->isValueDependent())
    return false;
  sema::MandatedEvaluationOptions Opts;
  Opts.KeepEffects = false;
  sema::MandatedEvaluation Eval = sema::evaluateMandated(
      SemaRef, Operand, ConstantExprKind::Normal, Opts);
  if (!Eval.isConstant() || !Eval.Val.isReflection())
    return false;
  return isa_and_present<CXXConstructorDecl>(
      designatedCDtor(Eval.Val.getReflection()));
}

/// The constructor (template) and explicit template arguments of the
/// resolved constructor splice \p ULE.
static NamedDecl *splicedConstructor(UnresolvedLookupExpr *ULE,
                                     TemplateArgumentListInfo &ExplicitArgs) {
  if (ULE->hasExplicitTemplateArgs())
    ULE->copyTemplateArgumentsInto(ExplicitArgs);
  return (*ULE->decls_begin())->getUnderlyingDecl();
}

static CXXRecordDecl *classOfConstructor(NamedDecl *Ctor) {
  return cast<CXXConstructorDecl>(Ctor->getAsFunction())->getParent();
}

ExprResult SemaReflection::BuildSplicedConstructorCall(
    Expr *Callee, SourceLocation LParenLoc, MultiExprArg Args,
    SourceLocation RParenLoc) {
  ASTContext &Ctx = getASTContext();
  UnresolvedLookupExpr *ULE = getSplicedConstructor(Callee);
  assert(ULE && "not a constructor splice");
  // Built again from the call when the arguments are known.
  if (Expr::hasAnyTypeDependentArguments(Args))
    return CallExpr::Create(Ctx, Callee, Args, Ctx.DependentTy, VK_PRValue,
                            RParenLoc, SemaRef.CurFPFeatureOverrides());
  TemplateArgumentListInfo ExplicitArgs;
  NamedDecl *Ctor = splicedConstructor(ULE, ExplicitArgs);
  QualType T = Ctx.getCanonicalTagType(classOfConstructor(Ctor));
  bool Braces =
      cast<CXXSpliceExpr>(Callee)->getCallForm() == SpliceCallForm::Braces;
  return BuildSplicedConstruction(
      Ctor, ULE->hasExplicitTemplateArgs() ? &ExplicitArgs : nullptr, T,
      Callee->getBeginLoc(), SourceRange(LParenLoc, RParenLoc), Args, Braces);
}

// Direct-initialization of a prvalue by
// that constructor alone. Overload resolution has the one candidate
// (deduction for a template), access is not checked, explicit constructors
// may be used, and '()' value-initializes, so that an implicit or defaulted
// default constructor zero-initializes first as T() does. A braced list is
// list-initialization with that constructor (an initializer-list
// constructor takes the list, any other one its elements, narrowing is
// ill-formed); an empty list, or a list for an aggregate class, gives its
// elements as plain arguments. All of it is InitializationSequence with a
// designated constructor (InitializationKind::withDesignatedConstructor).
ExprResult SemaReflection::BuildSplicedConstruction(
    NamedDecl *Ctor, TemplateArgumentListInfo *ExplicitArgs, QualType T,
    SourceLocation Loc, SourceRange ParenOrBraceRange, MultiExprArg Args,
    bool ListInit) {
  ASTContext &Ctx = getASTContext();
  QualType ClassTy = Ctx.getBaseElementType(T);
  if (SemaRef.RequireCompleteType(Loc, ClassTy,
                                  diag::err_incomplete_type) ||
      SemaRef.RequireNonAbstractType(Loc, ClassTy,
                                     diag::err_allocation_of_abstract_type))
    return ExprError();
  if (ListInit) {
    auto *ILE = cast<InitListExpr>(Args[0]);
    if (ILE->getNumInits() == 0 || ClassTy->isAggregateType()) {
      Args = MultiExprArg(ILE->getInits(), ILE->getNumInits());
      ParenOrBraceRange = SourceRange(ILE->getLBraceLoc(), ILE->getRBraceLoc());
      ListInit = false;
    }
  }
  InitializedEntity Entity =
      T->isArrayType()
          ? InitializedEntity::InitializeNew(
                Loc, T, InitializedEntity::NewArrayKind::UnknownLength)
          : InitializedEntity::InitializeTemporary(
                Ctx, Ctx.getTrivialTypeSourceInfo(T, Loc));
  SourceLocation L = ParenOrBraceRange.getBegin(),
                 R = ParenOrBraceRange.getEnd();
  InitializationKind Kind =
      (ListInit       ? InitializationKind::CreateDirectList(Loc, L, R)
       : Args.empty() ? InitializationKind::CreateValue(Loc, L, R)
                      : InitializationKind::CreateDirect(Loc, L, R))
          .withDesignatedConstructor(Ctor, ExplicitArgs);
  InitializationSequence Seq(SemaRef, Entity, Kind, Args);
  return Seq.Perform(SemaRef, Entity, Kind, Args);
}

ExprResult SemaReflection::RebuildSplicedConstruction(CXXConstructExpr *E,
                                                      CXXConstructorDecl *Ctor,
                                                      MultiExprArg Args) {
  return BuildSplicedConstruction(Ctor, /*ExplicitArgs=*/nullptr, E->getType(),
                                  E->getLocation(), E->getParenOrBraceRange(),
                                  Args, E->isListInitialization());
}

// 'new [: c :](args)' is 'new C(prvalue)',
// the prvalue being '[: c :](args)', so the object is initialized in place
// by that constructor; the allocation function is chosen as for 'new C'.
// 'new [: c :][n]' initializes every element as '[: c :]()' does, and needs
// a constructor without parameters (user decision: not one whose parameters
// all have default arguments).
ExprResult SemaReflection::BuildSplicedConstructorNew(
    SourceRange Range, bool UseGlobal, SourceLocation PlacementLParen,
    MultiExprArg PlacementArgs, SourceLocation PlacementRParen,
    SpliceSpecifier *Splice, Expr *ArraySize, bool IsArray,
    Expr *Initializer) {
  ASTContext &Ctx = getASTContext();
  // Dependent template arguments: the splice stays in the position of the
  // type, and instantiation comes back here (TransformCXXNewExpr).
  if (Splice->isDependent()) {
    QualType T = Ctx.getReflectionSpliceType(Splice, QualType());
    TypeLocBuilder TLB;
    TLB.push<ReflectionSpliceTypeLoc>(T).setTypenameKWLoc(SourceLocation());
    SourceRange DirectInitRange;
    if (auto *PLE = dyn_cast_or_null<ParenListExpr>(Initializer))
      DirectInitRange = SourceRange(PLE->getLParenLoc(), PLE->getRParenLoc());
    return SemaRef.BuildCXXNew(
        Range, UseGlobal, PlacementLParen, PlacementArgs, PlacementRParen,
        SourceRange(), T, TLB.getTypeSourceInfo(Ctx, T),
        IsArray ? std::optional<Expr *>(ArraySize) : std::nullopt,
        DirectInitRange, Initializer);
  }
  SpliceCallForm Form = isa_and_present<InitListExpr>(Initializer)
                            ? SpliceCallForm::Braces
                        : Initializer || IsArray ? SpliceCallForm::Parens
                                                 : SpliceCallForm::None;
  // In a new-expression a template argument list after the splice needs no
  // 'template': the splice is built as if it were written.
  ExprResult Callee = BuildCXXSpliceExpr(
      Splice->isSpecialization() ? Splice->getBeginLoc() : SourceLocation(),
      Splice, /*AllowMemberReference=*/false, Form);
  if (Callee.isInvalid())
    return ExprError();
  UnresolvedLookupExpr *ULE = getSplicedConstructor(Callee.get());
  assert(ULE && "not a constructor splice");
  TemplateArgumentListInfo ExplicitArgs;
  NamedDecl *Ctor = splicedConstructor(ULE, ExplicitArgs);
  SourceLocation Loc = Splice->getBeginLoc();
  if (isa<FunctionTemplateDecl>(Ctor) && !ULE->hasExplicitTemplateArgs()) {
    Diag(Loc, diag::err_splice_ctor_new) << 0 << Ctor << Splice->getSourceRange();
    return ExprError();
  }
  QualType T = Ctx.getCanonicalTagType(classOfConstructor(Ctor));
  TypeSourceInfo *TSI = Ctx.getTrivialTypeSourceInfo(T, Loc);

  if (IsArray) {
    if (Initializer || Ctor->getAsFunction()->getNumParams() != 0) {
      Diag(Loc, diag::err_splice_ctor_new)
          << (Initializer ? 1 : 2) << Ctor << Splice->getSourceRange();
      return ExprError();
    }
    ExprResult Init = BuildSplicedConstruction(
        Ctor, nullptr, Ctx.getIncompleteArrayType(T, ArraySizeModifier::Normal, 0),
        Loc, SourceRange(), {}, /*ListInit=*/false);
    if (Init.isInvalid())
      return ExprError();
    return SemaRef.BuildCXXNew(Range, UseGlobal, PlacementLParen,
                               PlacementArgs, PlacementRParen, SourceRange(),
                               T, TSI, std::optional<Expr *>(ArraySize),
                               SourceRange(), Init.get());
  }

  SourceRange InitRange;
  MultiExprArg Args;
  if (auto *PLE = dyn_cast<ParenListExpr>(Initializer)) {
    InitRange = SourceRange(PLE->getLParenLoc(), PLE->getRParenLoc());
    Args = MultiExprArg(PLE->getExprs(), PLE->getNumExprs());
  } else {
    auto *ILE = cast<InitListExpr>(Initializer);
    InitRange = SourceRange(ILE->getLBraceLoc(), ILE->getRBraceLoc());
    Args = MultiExprArg(&Initializer, 1);
  }
  ExprResult Obj = BuildSplicedConstructorCall(Callee.get(), InitRange.getBegin(),
                                               Args, InitRange.getEnd());
  if (Obj.isInvalid())
    return ExprError();
  Expr *ObjExpr = Obj.get();
  return SemaRef.BuildCXXNew(
      Range, UseGlobal, PlacementLParen, PlacementArgs, PlacementRParen,
      SourceRange(), T, TSI, std::nullopt, InitRange,
      ParenListExpr::Create(Ctx, InitRange.getBegin(), ObjExpr,
                            InitRange.getEnd()));
}
