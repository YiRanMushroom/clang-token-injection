//===--- ParseSplice.cpp - C++26 splice parsing ---------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements parsing of C++26 splice-specifiers ('[: r :]',
// '[: r :]<args>') and of the splice-expressions built from them. The other
// uses of a splice-specifier (types, nested-name-specifiers, namespace names)
// read the same tok::annot_splice token.
//
// Adapted from Bloomberg's clang-p2996 fork as rebased onto trunk by Barry
// Revzin (brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3dae, clang/lib/Parse/ParseReflect.cpp: ParseSpliceSpecifier,
// ParseCXXSpliceAsExpr; clang/lib/Parse/ParseExpr.cpp: the member access
// splice): the splice is annotated like a scope token instead of through a
// BalancedDelimiterTracker, and the interpolated-token operands of the token
// injection layer are left to that layer.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/SpliceSpecifier.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Parse/Parser.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Sema/SemaReflection.h"
using namespace clang;

bool Parser::ParseSpliceSpecifier(bool TryParseSpecialization) {
  SourceLocation LSpliceLoc, RSpliceLoc;
  Expr *Operand;
  if (Tok.is(tok::annot_splice)) {
    // Parsed before (e.g. while disambiguating, where a '<' after it was not
    // known to start a template argument list): only the template argument
    // list can be added.
    SpliceSpecifier *Parsed = getSpliceAnnotation(Tok);
    if (!TryParseSpecialization || Parsed->isSpecialization() ||
        NextToken().isNot(tok::less))
      return false;
    LSpliceLoc = Parsed->getLSpliceLoc();
    RSpliceLoc = Parsed->getRSpliceLoc();
    Operand = Parsed->getOperand();
    ConsumeAnnotationToken();
  } else {
    assert(Tok.is(tok::l_splice) && "expected '[:'");
    LSpliceLoc = ConsumeToken();

    // The operand is a constant-expression; '>' may appear in it (the splice
    // delimiters bracket it).
    ExprResult Result;
    {
      GreaterThanIsOperatorScope G(GreaterThanIsOperator, true);
      Result = ParseConstantExpression();
    }
    if (Result.isInvalid() || Tok.isNot(tok::r_splice)) {
      if (!Result.isInvalid()) {
        Diag(Tok, diag::err_expected) << tok::r_splice;
        Diag(LSpliceLoc, diag::note_matching) << tok::l_splice;
      }
      SkipUntil(tok::r_splice, StopAtSemi | StopBeforeMatch);
      TryConsumeToken(tok::r_splice);
      return true;
    }
    RSpliceLoc = ConsumeToken();
    Operand = Result.get();
  }

  SpliceSpecifier *Splice;
  if (TryParseSpecialization && Tok.is(tok::less)) {
    TemplateArgList TemplateArgs;
    SourceLocation LAngleLoc, RAngleLoc;
    if (ParseTemplateIdAfterTemplateName(/*ConsumeLastToken=*/true, LAngleLoc,
                                         TemplateArgs, RAngleLoc))
      return true;
    ASTTemplateArgsPtr TemplateArgsPtr(TemplateArgs);
    Splice = Actions.Reflection().ActOnSpliceSpecifier(
        LSpliceLoc, Operand, RSpliceLoc, LAngleLoc, TemplateArgsPtr,
        RAngleLoc);
  } else {
    Splice = Actions.Reflection().ActOnSpliceSpecifier(LSpliceLoc, Operand,
                                                       RSpliceLoc);
  }
  if (!Splice)
    return true;

  // Replace the splice by one annotation token, as AnnotateScopeToken does,
  // so that tentative parses and backtracking see it as one token.
  if (PP.isBacktrackEnabled())
    PP.RevertCachedTokens(1);
  else
    PP.EnterToken(Tok, /*IsReinject=*/true);
  Tok.setKind(tok::annot_splice);
  setSpliceAnnotation(Tok, Splice);
  Tok.setAnnotationRange(Splice->getSourceRange());
  PP.AnnotateCachedTokens(Tok);
  return false;
}

// A splice-type-specifier: the splice (with its template argument list, a
// '<' after it in a type being one) becomes a tok::annot_typename token,
// starting at 'typename' when that is written. As for a typename-specifier,
// an invalid type is annotated too, so that the tokens are consumed once.
bool Parser::AnnotateTypeSplice(SourceLocation TypenameKWLoc) {
  if (ParseSpliceSpecifier(/*TryParseSpecialization=*/true))
    return true;
  assert(Tok.is(tok::annot_splice) && "expected a splice");
  TypeResult Ty = Actions.Reflection().ActOnReflectionSpliceType(
      TypenameKWLoc, getSpliceAnnotation(Tok));
  SourceLocation EndLoc = Tok.getAnnotationEndLoc();
  Tok.setKind(tok::annot_typename);
  setTypeAnnotation(Tok, Ty);
  Tok.setAnnotationEndLoc(EndLoc);
  if (TypenameKWLoc.isValid())
    Tok.setLocation(TypenameKWLoc);
  PP.AnnotateCachedTokens(Tok);
  return false;
}

/// Parses a C++26 splice-scope-specifier ([basic.lookup.qual.general]) into
/// \p SS:
///   splice-specifier '::'
///   'template'[opt] splice-specialization-specifier '::'
/// A '<' after a splice starts a template argument list only after
/// 'template' or 'typename' ([temp.names]/3); a type splice in a type-only
/// context has its arguments parsed already (TryAnnotateTypeOrScopeToken).
/// Sets \p HasScopeSpecifier when the splice is followed by '::'; otherwise
/// the splice is left as a tok::annot_splice. Returns true on error.
///
/// Adapted from brevzin/llvm-project@954c3dae (branch compiler-explorer/barry,
/// clang/lib/Parse/ParseExprCXX.cpp, ParseOptionalCXXScopeSpecifier, the
/// 'template [:' and '[:' branches; Copyright 2024 Bloomberg Finance L.P.):
/// one function for both forms; the semantic side builds ordinary
/// nested-name-specifiers (SemaReflection::ActOnSpliceScopeSpecifier).
bool Parser::ParseSpliceScopeSpecifier(CXXScopeSpec &SS, bool IsTypename,
                                       bool &HasScopeSpecifier) {
  Token TemplateTok;
  SourceLocation TemplateKWLoc;
  if (Tok.is(tok::kw_template)) {
    TemplateTok = Tok;
    TemplateKWLoc = ConsumeToken();
  }
  if (ParseSpliceSpecifier(
          /*TryParseSpecialization=*/TemplateKWLoc.isValid() || IsTypename))
    return true;
  if (NextToken().isNot(tok::coloncolon)) {
    // Not a nested-name-specifier: a splice-expression or a type splice,
    // left as a tok::annot_splice (after 'template', which the caller sees
    // again).
    if (TemplateKWLoc.isValid())
      UnconsumeToken(TemplateTok);
    return false;
  }
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  SourceLocation BeginLoc =
      TemplateKWLoc.isValid() ? TemplateKWLoc : Tok.getLocation();
  ConsumeAnnotationToken();
  SourceLocation CCLoc = ConsumeToken();
  if (Actions.Reflection().ActOnSpliceScopeSpecifier(SS, TemplateKWLoc, Splice,
                                                     CCLoc))
    SS.SetInvalid(SourceRange(BeginLoc, CCLoc));
  HasScopeSpecifier = true;
  return false;
}

/// Parses what begins with 'template', '[:' or a splice where a
/// cast-expression is expected. A splice-expression ('[: r :]',
/// 'template [: r :]<args>') is parsed into \p Res; a splice-scope-specifier
/// is annotated for the caller to parse the expression again.
Parser::SplicePrimaryKind
Parser::ParseCXXSplicePrimaryExpression(bool IsAddressOfOperand,
                                        ExprResult &Res) {
  if (Tok.is(tok::kw_template)) {
    if (!getLangOpts().Reflection ||
        !NextToken().isOneOf(tok::l_splice, tok::annot_splice))
      return SplicePrimaryKind::NotExpression;
    SourceLocation TemplateKWLoc = ConsumeToken();
    if (ParseSpliceSpecifier(/*TryParseSpecialization=*/true))
      return SplicePrimaryKind::Invalid;
    if (NextToken().isNot(tok::coloncolon)) {
      Res = ParseCXXSpliceAsExpr(TemplateKWLoc, IsAddressOfOperand);
      return SplicePrimaryKind::Expression;
    }
    // 'template [: r :]<args>::': a splice-scope-specifier (below).
  }
  if (ParseSpliceSpecifier())
    return SplicePrimaryKind::Invalid;
  // A '<' after a splice of a function, variable or concept template starts
  // its template argument list also without 'template' (Sema warns that the
  // keyword is missing).
  if (NextToken().is(tok::less) &&
      Actions.Reflection().isExpressionTemplateSplice(
          getSpliceAnnotation(Tok)) &&
      ParseSpliceSpecifier(/*TryParseSpecialization=*/true))
    return SplicePrimaryKind::Invalid;
  if (NextToken().is(tok::coloncolon)) {
    // '[: r :]::': a qualified-id (or a type, for a functional cast).
    if (TryAnnotateTypeOrScopeToken())
      return SplicePrimaryKind::Invalid;
    if (Tok.is(tok::annot_splice)) {
      Diag(Tok, diag::err_expected_expression);
      return SplicePrimaryKind::Invalid;
    }
    return SplicePrimaryKind::ScopeSpecifier;
  }
  Res = ParseCXXSpliceAsExpr(SourceLocation(), IsAddressOfOperand);
  return SplicePrimaryKind::Expression;
}

ExprResult Parser::ParseCXXSpliceAsExpr(SourceLocation TemplateKWLoc,
                                        bool AllowMemberReference) {
  assert(Tok.is(tok::annot_splice) && "expected a splice annotation");
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  ConsumeAnnotationToken();
  if (!Splice)
    return ExprError();
  SpliceCallForm CallForm = Tok.is(tok::l_paren)   ? SpliceCallForm::Parens
                            : Tok.is(tok::l_brace) ? SpliceCallForm::Braces
                                                   : SpliceCallForm::None;
  ExprResult E = Actions.Reflection().ActOnCXXSpliceExpr(
      TemplateKWLoc, Splice, AllowMemberReference, CallForm);
  // X5 (-fsplice-ctor-dtor): '[: c :]{args}' is list-initialization by the
  // constructor c; a brace counts only after a splice known to designate
  // one.
  if (E.isUsable() && CallForm == SpliceCallForm::Braces &&
      SemaReflection::getSplicedConstructor(E.get())) {
    ExprResult List = ParseBraceInitializer();
    if (List.isInvalid())
      return ExprError();
    Expr *ListExpr = List.get();
    return Actions.Reflection().BuildSplicedConstructorCall(
        E.get(), ListExpr->getBeginLoc(), ListExpr, ListExpr->getEndLoc());
  }
  return E;
}

ExprResult Parser::ParseCXXMemberSpliceExpr(Expr *Base, SourceLocation OpLoc,
                                            bool IsArrow) {
  SourceLocation TemplateKWLoc;
  if (Tok.is(tok::kw_template))
    TemplateKWLoc = ConsumeToken();
  if (Tok.is(tok::l_splice) &&
      ParseSpliceSpecifier(/*TryParseSpecialization=*/TemplateKWLoc.isValid()))
    return ExprError();
  assert(Tok.is(tok::annot_splice) && "expected a splice");
  // As in a splice-expression (ParseCastExpression): a '<' after a splice of
  // a member function or variable template starts its template arguments.
  if (TemplateKWLoc.isInvalid() && NextToken().is(tok::less) &&
      Actions.Reflection().isExpressionTemplateSplice(
          getSpliceAnnotation(Tok)) &&
      ParseSpliceSpecifier(/*TryParseSpecialization=*/true))
    return ExprError();
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  ConsumeAnnotationToken();
  if (!Splice || !Base)
    return ExprError();
  return Actions.Reflection().ActOnMemberSpliceExpr(
      Base, OpLoc, IsArrow, TemplateKWLoc, Splice,
      Tok.is(tok::l_paren) ? SpliceCallForm::Parens : SpliceCallForm::None);
}

bool Parser::ParseSplicedClassHeadName() {
  TryConsumeToken(tok::kw_typename);
  if (Tok.is(tok::l_splice) && ParseSpliceSpecifier())
    return true;
  if (Tok.isNot(tok::annot_splice) || NextToken().isNot(tok::less))
    return false;
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  if (Splice->isDependent() || Splice->isSpecialization())
    return false;
  ReflectionValue R;
  if (!Actions.Reflection().evaluateSpliceOperand(Splice, R))
    return true;
  if (!R.isTemplate())
    return false;
  TemplateName Name = R.castAsTemplate();
  auto *Template =
      dyn_cast_or_null<ClassTemplateDecl>(Name.getAsTemplateDecl());
  if (!Template)
    return false;
  SourceLocation Loc = ConsumeAnnotationToken();
  UnqualifiedId Id;
  Id.setIdentifier(Template->getIdentifier(), Loc);
  CXXScopeSpec SS;
  return AnnotateTemplateIdToken(TemplateTy::make(Name), TNK_Type_template, SS,
                                 SourceLocation(), Id,
                                 /*AllowTypeAnnotation=*/false);
}
