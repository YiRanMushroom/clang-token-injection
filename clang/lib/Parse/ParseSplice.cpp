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
  assert(Tok.is(tok::l_splice) && "expected '[:'");
  SourceLocation LSpliceLoc = ConsumeToken();

  // The operand is a constant-expression; '>' may appear in it (the splice
  // delimiters bracket it).
  ExprResult Operand;
  {
    GreaterThanIsOperatorScope G(GreaterThanIsOperator, true);
    Operand = ParseConstantExpression();
  }
  if (Operand.isInvalid() || Tok.isNot(tok::r_splice)) {
    if (!Operand.isInvalid()) {
      Diag(Tok, diag::err_expected) << tok::r_splice;
      Diag(LSpliceLoc, diag::note_matching) << tok::l_splice;
    }
    SkipUntil(tok::r_splice, StopAtSemi | StopBeforeMatch);
    TryConsumeToken(tok::r_splice);
    return true;
  }
  SourceLocation RSpliceLoc = ConsumeToken();

  SpliceSpecifier *Splice;
  if (TryParseSpecialization && Tok.is(tok::less)) {
    TemplateArgList TemplateArgs;
    SourceLocation LAngleLoc, RAngleLoc;
    if (ParseTemplateIdAfterTemplateName(/*ConsumeLastToken=*/true, LAngleLoc,
                                         TemplateArgs, RAngleLoc))
      return true;
    ASTTemplateArgsPtr TemplateArgsPtr(TemplateArgs);
    Splice = Actions.Reflection().ActOnSpliceSpecifier(
        LSpliceLoc, Operand.get(), RSpliceLoc, LAngleLoc, TemplateArgsPtr,
        RAngleLoc);
  } else {
    Splice = Actions.Reflection().ActOnSpliceSpecifier(
        LSpliceLoc, Operand.get(), RSpliceLoc);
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

ExprResult Parser::ParseCXXSpliceAsExpr(SourceLocation TemplateKWLoc,
                                        bool AllowMemberReference) {
  assert(Tok.is(tok::annot_splice) && "expected a splice annotation");
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  ConsumeAnnotationToken();
  if (!Splice)
    return ExprError();
  return Actions.Reflection().ActOnCXXSpliceExpr(TemplateKWLoc, Splice,
                                                 AllowMemberReference);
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
  SpliceSpecifier *Splice = getSpliceAnnotation(Tok);
  ConsumeAnnotationToken();
  if (!Splice || !Base)
    return ExprError();
  return Actions.Reflection().ActOnMemberSpliceExpr(Base, OpLoc, IsArrow,
                                                    TemplateKWLoc, Splice);
}
