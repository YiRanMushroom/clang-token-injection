//===--- SemaReflect.cpp - Semantic analysis for C++26 reflection ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements semantic analysis for C++26 reflection: the operands of
// '^^' other than type-ids.
//
// The operand classification follows Bloomberg's clang-p2996 fork
// (clang/lib/Sema/SemaReflect.cpp, ActOnCXXReflectExpr and
// BuildCXXReflectExpr; CheckReflectVar), Copyright 2024 Bloomberg Finance L.P.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/ParsedTemplate.h"
#include "clang/Sema/Sema.h"

using namespace clang;

SemaReflection::SemaReflection(Sema &S) : SemaBase(S) {}

/// A reflection-name is an identifier (possibly qualified) without template
/// arguments ([expr.reflect]).
static bool isReflectionNameForm(DeclarationName Name, bool HasTemplateArgs) {
  return Name.getNameKind() == DeclarationName::Identifier && !HasTemplateArgs;
}

/// Diagnoses an id-expression naming \p D for which '&id-expression' would be
/// ill-formed ([expr.reflect]/7.2), and returns whether it did. A
/// reflection-name naming a function template is not an id-expression: it
/// represents the template. A non-static member function named without
/// qualification inside its class is reflected (as GCC): the rule that '&'
/// needs a qualified-id is about forming a pointer to member, not about the
/// entity (coordinator decision 2026-12-03, FIX-REFLECT-UNQUAL-MEMBER).
///
/// A qualified destructor name (^^C::~C) is not an overload set and
/// represents the destructor, although its address cannot be taken (as the
/// GCC fork does; clang-p2996 rejects it, but its own libc++ test is-final.cpp
/// reflects destructors this way).
static bool diagnoseIllFormedAddressOfFunction(Sema &S, SourceLocation Loc,
                                               const NamedDecl *D,
                                               DeclarationName Name,
                                               bool IsQualified,
                                               bool HasTemplateArgs) {
  if (isa<FunctionTemplateDecl>(D) && !HasTemplateArgs &&
      !isReflectionNameForm(Name, /*HasTemplateArgs=*/false)) {
    S.Diag(Loc, diag::err_reflect_overload_set);
    return true;
  }
  return false;
}

/// Diagnoses a reflection of a local variable that cannot be reflected
/// ([expr.reflect]/8), and returns whether it did.
static bool diagnoseUnreflectableVar(Sema &S, const VarDecl *VD,
                                     SourceRange Range) {
  if (VD->isInitCapture()) {
    S.Diag(Range.getBegin(), diag::err_reflect_init_capture) << Range;
    return true;
  }

  if (isa<RequiresExprBodyDecl>(VD->getDeclContext())) {
    S.Diag(Range.getBegin(), diag::err_reflect_local_requires_param) << Range;
    return true;
  }

  if (!VD->isLocalVarDeclOrParm() || VD->isStaticLocal())
    return false;

  // A local entity with an intervening lambda scope.
  for (const DeclContext *DC = S.CurContext;
       DC && DC != VD->getDeclContext(); DC = DC->getParent()) {
    if (const auto *RD = dyn_cast<CXXRecordDecl>(DC); RD && RD->isLambda()) {
      S.Diag(Range.getBegin(), diag::err_reflect_intervening_lambda) << Range;
      return true;
    }
  }
  return false;
}

/// Diagnoses a reflection of a block-scope extern declaration, and returns
/// whether it did. The declaration it names is local and has no reflection of
/// its own (its parameters may differ in default arguments); [expr.reflect],
/// as the GCC fork (pr123612).
static bool diagnoseLocalExtern(Sema &S, const NamedDecl *D,
                                SourceRange Range) {
  if (!D->isLocalExternDecl())
    return false;
  S.Diag(Range.getBegin(), diag::err_reflect_block_scope_extern) << D << Range;
  return true;
}

ExprResult
SemaReflection::ActOnCXXReflectGlobalNamespace(SourceLocation CaretCaretLoc,
                                               SourceLocation ColonColonLoc) {
  return CXXReflectExpr::Create(
      getASTContext(), CaretCaretLoc, SourceRange(ColonColonLoc),
      ReflectionValue::makeNamespace(
          getASTContext().getTranslationUnitDecl()));
}

ExprResult SemaReflection::ActOnCXXReflectExpr(SourceLocation CaretCaretLoc,
                                               SourceLocation TemplateKWLoc,
                                               CXXScopeSpec &SS,
                                               UnqualifiedId &Id) {
  Sema &S = SemaRef;
  TemplateArgumentListInfo TArgBuffer;
  DeclarationNameInfo NameInfo;
  const TemplateArgumentListInfo *TArgs;
  S.DecomposeUnqualifiedId(Id, TArgBuffer, NameInfo, TArgs);
  SourceRange Range(SS.isSet() ? SS.getBeginLoc() : Id.getBeginLoc(),
                    Id.getEndLoc());
  bool IsName = isReflectionNameForm(NameInfo.getName(), TArgs);

  // '^^T::template X' and '^^ns::template X'.
  if (TemplateKWLoc.isValid() && !TArgs) {
    Sema::TemplateTy Template;
    TemplateNameKind TNK =
        S.ActOnTemplateName(S.getCurScope(), SS, TemplateKWLoc, Id,
                            ParsedType(), /*EnteringContext=*/false, Template);
    if (TNK == TNK_Non_template || !Template)
      return ExprError();
    return BuildCXXReflectExpr(CaretCaretLoc, Range, Template.get());
  }

  // A name in a dependent scope: keep it until instantiation.
  if (SS.isSet() && SS.getScopeRep().isDependent()) {
    ExprResult E =
        S.BuildDependentDeclRefExpr(SS, TemplateKWLoc, NameInfo, TArgs);
    if (E.isInvalid())
      return ExprError();
    return BuildCXXReflectExpr(CaretCaretLoc, E.get());
  }

  LookupResult Found(S, NameInfo, Sema::LookupReflectOperandName);
  if (Id.getKind() == UnqualifiedIdKind::IK_TemplateId &&
      Id.TemplateId->Template.get().getKind() == TemplateName::Template) {
    Found.addDecl(Id.TemplateId->Template.get().getAsTemplateDecl());
    Found.resolveKind();
  } else if (!S.LookupParsedName(Found, S.getCurScope(), &SS, QualType()) ||
             Found.empty()) {
    if (!Found.isAmbiguous()) {
      if (SS.isSet() && S.computeDeclContext(SS))
        Diag(NameInfo.getLoc(), diag::err_no_member)
            << NameInfo.getName() << S.computeDeclContext(SS)
            << SS.getRange();
      else
        Diag(NameInfo.getLoc(), diag::err_undeclared_var_use)
            << NameInfo.getName();
      // 3.3: a macro of that name exists, but macros cannot be reflected.
      if (S.getLangOpts().TokenInjection)
        S.TokenInjection().noteMacroOfName(S.getCurScope(), SS, NameInfo);
    }
    return ExprError();
  }

  if (Found.isAmbiguous())
    return ExprError();

  // The name of an expression or operator macro reflects its implementation
  // (token injection, T2-OPER).
  if (!TArgs)
    if (std::optional<ExprResult> Macro =
            S.TokenInjection().reflectMacroName(CaretCaretLoc, Range, Found))
      return *Macro;

  // Overload sets, operator names and template-ids of function templates are
  // resolved like the operand of '&': exactly one function must remain.
  if (Found.isOverloadedResult() ||
      (TArgs && isa<FunctionTemplateDecl>(
                    Found.getRepresentativeDecl()->getUnderlyingDecl()))) {
    UnresolvedLookupExpr *ULE = UnresolvedLookupExpr::Create(
        getASTContext(), /*NamingClass=*/nullptr,
        SS.getWithLocInContext(getASTContext()), TemplateKWLoc, NameInfo,
        /*RequiresADL=*/false, TArgs, Found.begin(), Found.end(),
        /*KnownDependent=*/false, /*KnownInstantiationDependent=*/false);
    return BuildCXXReflectExpr(CaretCaretLoc, ULE);
  }

  // Keep namespace aliases and using-declarations (getFoundDecl strips them).
  NamedDecl *ND = Found.getRepresentativeDecl();

  // Variable template specializations and concept-ids.
  if (TArgs && isa<TemplateDecl>(ND->getUnderlyingDecl())) {
    ExprResult E = S.BuildTemplateIdExpr(SS, TemplateKWLoc, Found,
                                         /*RequiresADL=*/false, TArgs);
    if (E.isInvalid())
      return ExprError();
    return BuildCXXReflectExpr(CaretCaretLoc, E.get());
  }

  return BuildCXXReflectExpr(CaretCaretLoc, Range, ND, IsName,
                             SS.isNotEmpty());
}

bool SemaReflection::isSameNamespaceUsing(const UsingShadowDecl *USD) {
  const DeclContext *Using = USD->getDeclContext()->getRedeclContext();
  const DeclContext *Target =
      USD->getTargetDecl()->getDeclContext()->getRedeclContext();
  return Using->isFileContext() && Using->InEnclosingNamespaceSetOf(Target);
}

ExprResult SemaReflection::BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                               SourceRange OperandRange,
                                               NamedDecl *D,
                                               bool IsReflectionName,
                                               bool IsQualified) {
  ASTContext &Ctx = getASTContext();
  SourceLocation Loc = OperandRange.getBegin();

  // [expr.reflect]/5.1: a reflection-name found through a using-declarator
  // is ill-formed; an id-expression names the entity it introduced. A
  // using-enum-declaration is equivalent to a using-declaration for each
  // enumerator ([enum.udecl]), so the same holds for it (the GCC fork accepts
  // and reflects a separate entity, ^^S::R != ^^Color::R; recorded in
  // gcc-divergences.md).
  if (auto *USD = dyn_cast<UsingShadowDecl>(D)) {
    if (IsReflectionName && !isSameNamespaceUsing(USD)) {
      Diag(Loc, diag::err_reflect_using_declaration);
      Diag(USD->getIntroducer()->getLocation(), diag::note_using_decl) << 0;
      return ExprError();
    }
    D = USD->getTargetDecl();
  }
  if (isa<UsingDecl, UsingPackDecl, UnresolvedUsingValueDecl>(D)) {
    Diag(Loc, diag::err_reflect_using_declaration);
    return ExprError();
  }

  if (diagnoseIllFormedAddressOfFunction(SemaRef, Loc, D, D->getDeclName(),
                                         IsQualified,
                                         /*HasTemplateArgs=*/false))
    return ExprError();

  if (auto *TD = dyn_cast<TypeDecl>(D)) {
    QualType T = Ctx.getTypeDeclType(ElaboratedTypeKeyword::None,
                                     /*Qualifier=*/std::nullopt, TD);
    return SemaRef.BuildCXXReflectExpr(CaretCaretLoc,
                                       Ctx.getTrivialTypeSourceInfo(T, Loc));
  }

  if (isa<NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl>(D))
    return CXXReflectExpr::Create(Ctx, CaretCaretLoc, OperandRange,
                                  ReflectionValue::makeNamespace(D));

  if (auto *TD = dyn_cast<TemplateDecl>(D))
    return BuildCXXReflectExpr(CaretCaretLoc, OperandRange, TemplateName(TD));

  if (auto *IFD = dyn_cast<IndirectFieldDecl>(D))
    D = IFD->getAnonField();

  if (isa<NonTypeTemplateParmDecl>(D)) {
    Diag(Loc, diag::err_reflect_nttp) << OperandRange;
    return ExprError();
  }

  if (auto *VD = dyn_cast<VarDecl>(D)) {
    if (diagnoseUnreflectableVar(SemaRef, VD, OperandRange))
      return ExprError();
    // Reflecting a variable counts as reading it for
    // -Wunused-but-set-variable, as in GCC (it is not an odr-use).
    // (The variables tracked as in DoMarkVarDeclReferenced.)
    const VarDecl *Canon = VD->getCanonicalDecl();
    if ((Canon->isLocalVarDeclOrParm() || Canon->isInternalLinkageFileVar()) &&
        !Canon->hasExternalStorage())
      ++SemaRef.RefsMinusAssignments.insert({Canon, 0}).first->second;
  }

  if (diagnoseLocalExtern(SemaRef, D, OperandRange))
    return ExprError();

  // A function parameter pack or structured binding pack is reflected element
  // by element: '(^^xs, ...)' expands the operand (GCC expr17). Keep the
  // reference to the pack as a dependent operand; instantiation names each
  // element.
  if (auto *VD = dyn_cast<ValueDecl>(D); VD && VD->isParameterPack()) {
    ExprResult E = SemaRef.BuildDeclarationNameExpr(
        CXXScopeSpec(), DeclarationNameInfo(VD->getDeclName(), Loc), VD);
    if (E.isInvalid())
      return ExprError();
    return BuildCXXReflectExpr(CaretCaretLoc, E.get());
  }

  if (isa<VarDecl, BindingDecl, FunctionDecl, FieldDecl, EnumConstantDecl>(D))
    return CXXReflectExpr::Create(
        Ctx, CaretCaretLoc, OperandRange,
        ReflectionValue::makeDeclaration(cast<ValueDecl>(D)));

  Diag(Loc, diag::err_reflect_general_expression) << OperandRange;
  return ExprError();
}

ExprResult SemaReflection::BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                               SourceRange OperandRange,
                                               TemplateName Name) {
  if (UsingShadowDecl *USD = Name.getAsUsingShadowDecl()) {
    if (!isSameNamespaceUsing(USD)) {
      Diag(OperandRange.getBegin(), diag::err_reflect_using_declaration);
      return ExprError();
    }
    Name = TemplateName(cast<TemplateDecl>(USD->getTargetDecl()));
  }
  if (Name.getKind() == TemplateName::OverloadedTemplate ||
      Name.getKind() == TemplateName::AssumedTemplate) {
    Diag(OperandRange.getBegin(), diag::err_reflect_overload_set);
    return ExprError();
  }
  return CXXReflectExpr::Create(getASTContext(), CaretCaretLoc, OperandRange,
                                ReflectionValue::makeTemplate(Name));
}

ExprResult SemaReflection::BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                               Expr *E) {
  if (E->isTypeDependent() || E->isValueDependent()) {
    if (auto *DRE = dyn_cast<DeclRefExpr>(E);
        DRE && isa<NonTypeTemplateParmDecl>(DRE->getDecl())) {
      Diag(E->getExprLoc(), diag::err_reflect_nttp) << E->getSourceRange();
      return ExprError();
    }
    return CXXReflectExpr::CreateDependent(getASTContext(), CaretCaretLoc, E);
  }

  if (auto *DRE = dyn_cast<DeclRefExpr>(E)) {
    bool IsName = isReflectionNameForm(DRE->getNameInfo().getName(),
                                       DRE->hasExplicitTemplateArgs());
    NamedDecl *D = DRE->getDecl();
    if (isa<UsingShadowDecl>(DRE->getFoundDecl()) && IsName)
      D = DRE->getFoundDecl();
    else if (diagnoseIllFormedAddressOfFunction(
                 SemaRef, DRE->getExprLoc(), DRE->getDecl(),
                 DRE->getNameInfo().getName(), DRE->hasQualifier(),
                 DRE->hasExplicitTemplateArgs()))
      return ExprError();
    return BuildCXXReflectExpr(CaretCaretLoc, DRE->getSourceRange(), D, IsName,
                               DRE->hasQualifier());
  }

  if (auto *ULE = dyn_cast<UnresolvedLookupExpr>(E))
    return BuildCXXReflectExpr(CaretCaretLoc, ULE);

  Diag(E->getExprLoc(), diag::err_reflect_general_expression)
      << E->getSourceRange();
  return ExprError();
}

ExprResult SemaReflection::BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                               UnresolvedLookupExpr *ULE) {
  // A template-id naming member templates of a dependent context (e.g.
  // '^^visit<0>' inside a class template) is type-dependent
  // ([temp.dep.expr]/3: declared with a dependent type), although an overload
  // set does not say so: which specialization it names is known only after
  // instantiation, and only of the instantiated member template. Resolve it
  // then (TransformCXXReflectExpr rebuilds a dependent operand). Likewise a
  // template-id with dependent template arguments ('^^f<N>' in a template):
  // the specialization is chosen per instantiation.
  if (ULE->hasExplicitTemplateArgs() &&
      (llvm::any_of(ULE->decls(),
                    [](const NamedDecl *D) {
                      return D->getUnderlyingDecl()
                          ->getDeclContext()
                          ->isDependentContext();
                    }) ||
       llvm::any_of(ULE->template_arguments(),
                    [](const TemplateArgumentLoc &A) {
                      return A.getArgument().isDependent();
                    })))
    return CXXReflectExpr::CreateDependent(getASTContext(), CaretCaretLoc, ULE);

  FunctionDecl *FD = nullptr;
  DeclAccessPair Found;
  if (ULE->hasExplicitTemplateArgs()) {
    FD = SemaRef.ResolveSingleFunctionTemplateSpecialization(
        ULE, /*Complain=*/false, &Found);
  } else if (ULE->getNumDecls() == 1) {
    Found = ULE->decls_begin().getPair();
    if (isa<UsingShadowDecl>(Found.getDecl()) &&
        isReflectionNameForm(ULE->getName(), /*HasTemplateArgs=*/false))
      return BuildCXXReflectExpr(
          CaretCaretLoc, ULE->getSourceRange(), Found.getDecl(),
          /*IsReflectionName=*/true,
          ULE->getQualifier().getKind() != NestedNameSpecifier::Kind::Null);
    FD = dyn_cast<FunctionDecl>(Found->getUnderlyingDecl());
    if (!FD) {
      if (auto *FTD =
              dyn_cast<FunctionTemplateDecl>(Found->getUnderlyingDecl()))
        return BuildCXXReflectExpr(CaretCaretLoc, ULE->getSourceRange(),
                                   TemplateName(FTD));
    }
  }
  if (!FD) {
    Diag(ULE->getExprLoc(), diag::err_reflect_overload_set)
        << ULE->getSourceRange();
    return ExprError();
  }
  if (diagnoseIllFormedAddressOfFunction(
          SemaRef, ULE->getNameLoc(), FD, ULE->getName(),
          ULE->getQualifier().getKind() != NestedNameSpecifier::Kind::Null,
          ULE->hasExplicitTemplateArgs()))
    return ExprError();
  if (diagnoseLocalExtern(SemaRef, FD, ULE->getSourceRange()))
    return ExprError();
  return CXXReflectExpr::Create(getASTContext(), CaretCaretLoc,
                                ULE->getSourceRange(),
                                ReflectionValue::makeDeclaration(FD));
}
