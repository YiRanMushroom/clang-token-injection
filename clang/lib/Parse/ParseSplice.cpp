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
// read the same tok::annot_splice token (R2B).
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
  // constructor c; a brace counts only after a splice known to designate one
  // (as GCC).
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
