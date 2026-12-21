//===--- ParseReflect.cpp - C++26 Reflection Parsing ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file implements parsing for reflection facilities.
//
//  The operand disambiguation follows Bloomberg's clang-p2996 fork
//  (clang/lib/Parse/ParseReflect.cpp, ParseCXXReflectExpression), Copyright
//  2024 Bloomberg Finance L.P.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Parse/Parser.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/SemaReflection.h"
using namespace clang;

/// Parses the operand of '^^' after its nested-name-specifier \p SS as a
/// reflection-name or id-expression: '^^x', '^^ns::f', '^^C', '^^T::m',
/// '^^vt<int>', '^^template X'. Returns std::nullopt, with no token consumed,
/// when the operand continues like a type ('^^S*', '^^C<int>') and is to be
/// read as a type-id.
///
/// The lookup of the operand does not ignore functions, so a nested-name-
/// specifier nominating a class C followed by the injected-class-name of C
/// names the constructors of C ([class.qual]/2): '^^S::S' reflects the
/// constructor, or is an overload set. Unqualified, '^^S' is the class.
std::optional<ExprResult>
Parser::TryParseCXXReflectIdExpression(SourceLocation CaretCaretLoc,
                                       CXXScopeSpec &SS) {
  if (!Tok.isOneOf(tok::identifier, tok::kw_operator, tok::kw_template,
                   tok::tilde, tok::annot_template_id))
    return std::nullopt;
  TentativeParsingAction TPA(*this);
  SourceLocation TemplateKWLoc;
  UnqualifiedId Name;
  if (ParseUnqualifiedId(SS, /*ObjectType=*/nullptr,
                         /*ObjectHadErrors=*/false,
                         /*EnteringContext=*/false,
                         /*AllowDestructorName=*/true,
                         /*AllowConstructorName=*/SS.isNotEmpty(),
                         /*AllowDeductionGuide=*/false, &TemplateKWLoc, Name)) {
    TPA.Revert();
    return std::nullopt;
  }
  // A following '*', '&' or '&&' is no type hint: names that denote types
  // are found by the template-id kind or the lookup below, and after any
  // other name they are binary operators ('^^v == ^^v && b', '^^v & m').
  bool AssumeType =
      (Name.getKind() == UnqualifiedIdKind::IK_TemplateId &&
       Name.TemplateId->Kind == TNK_Type_template) ||
      Tok.isOneOf(tok::l_square, tok::l_paren, tok::kw_const, tok::kw_volatile,
                  tok::kw_restrict, tok::coloncolon);
  // A name that denotes a type is parsed as a type-id, so that
  // '^^T const' and '^^T __attribute__((...))' work and aliases keep
  // their sugar.
  if (!AssumeType && Name.getKind() == UnqualifiedIdKind::IK_Identifier &&
      Actions.getTypeName(*Name.Identifier, Name.StartLocation, getCurScope(),
                          &SS, /*isClassName=*/false,
                          /*HasTrailingDot=*/false,
                          /*ObjectType=*/nullptr,
                          /*IsCtorOrDtorName=*/false,
                          /*WantNontrivialTypeSourceInfo=*/false,
                          /*IsClassTemplateDeductionContext=*/false))
    AssumeType = true;
  if (AssumeType) {
    TPA.Revert();
    return std::nullopt;
  }
  TPA.Commit();
  return Actions.Reflection().ActOnCXXReflectExpr(CaretCaretLoc, TemplateKWLoc,
                                                  SS, Name);
}

/// Parses the operand of '^^' when it is the global namespace, a
/// reflection-name or an id-expression. Returns std::nullopt, with the
/// operand's tokens (after an annotated nested-name-specifier) ahead, when
/// the operand is to be read as a type-id.
std::optional<ExprResult>
Parser::ParseCXXReflectNameOperand(SourceLocation CaretCaretLoc) {
  // '^^::' reflects the global namespace.
  if (Tok.is(tok::coloncolon) &&
      !NextToken().isOneOf(tok::identifier, tok::kw_template,
                           tok::kw_operator, tok::tilde,
                           tok::annot_template_id, tok::kw_new,
                           tok::kw_delete)) {
    SourceLocation ColonColonLoc = ConsumeToken();
    return Actions.Reflection().ActOnCXXReflectGlobalNamespace(CaretCaretLoc,
                                                               ColonColonLoc);
  }

  CXXScopeSpec SS;
  if (ParseOptionalCXXScopeSpecifier(SS, /*ObjectType=*/nullptr,
                                     /*ObjectHasErrors=*/false,
                                     /*EnteringContext=*/false))
    return ExprError();

  // '^^T::template X' and '^^ns::template X' name the template itself.
  // ParseUnqualifiedId would require a template argument list after
  // 'template' for function, variable and dependent templates.
  if (SS.isSet() && Tok.is(tok::kw_template) &&
      NextToken().is(tok::identifier) &&
      GetLookAheadToken(2).isNot(tok::less) &&
      GetLookAheadToken(2).isNot(tok::coloncolon)) {
    SourceLocation TemplateKWLoc = ConsumeToken();
    UnqualifiedId Name;
    Name.setIdentifier(Tok.getIdentifierInfo(), Tok.getLocation());
    ConsumeToken();
    return Actions.Reflection().ActOnCXXReflectExpr(CaretCaretLoc,
                                                    TemplateKWLoc, SS, Name);
  }

  if (std::optional<ExprResult> Named =
          TryParseCXXReflectIdExpression(CaretCaretLoc, SS))
    return Named;

  if (SS.isSet() &&
      TryAnnotateTypeOrScopeTokenAfterScopeSpec(SS, /*IsNewScope=*/true,
                                                ImplicitTypenameContext::No))
    return ExprError();
  return std::nullopt;
}

ExprResult Parser::ParseCXXReflectExpression() {
  // '^^{ ... }' is a token sequence literal (token injection), a primary
  // expression of class type: '^^{ a }.size()'.
  if (getLangOpts().TokenInjection && NextToken().is(tok::l_brace)) {
    SourceLocation OpLoc = ConsumeToken();
    ExprResult Res = TokenInjection->ParseTokenSequenceLiteral(OpLoc);
    if (Res.isInvalid())
      return Res;
    return ParsePostfixExpressionSuffix(Res);
  }

  EnterExpressionEvaluationContext Unevaluated(
      Actions, Sema::ExpressionEvaluationContext::Unevaluated);
  assert(Tok.is(tok::caretcaret));
  SourceLocation CaretCaretLoc = ConsumeToken();
  // Token injection: a macro call where the operand starts is expanded
  // first, as where a type starts ('^^typ!(x)' reflects the type it expands
  // to; a waiting call in a type position is read so). A macro declared
  // without '!' is no call here: '^^X' reflects it.
  while (TokenInjection->trySpliceReflectOperandCall())
    ;
  SourceLocation OperandLoc = Tok.getLocation();

  if (std::optional<ExprResult> Named =
          ParseCXXReflectNameOperand(CaretCaretLoc))
    return *Named;

  if (isCXXTypeId(TentativeCXXTypeIdContext::AsReflectionOperand)) {
    TypeResult TR = ParseTypeName(/*TypeOf=*/nullptr);
    if (TR.isInvalid())
      return ExprError();

    TypeSourceInfo *TSI = nullptr;
    QualType QT = Actions.GetTypeFromParser(TR.get(), &TSI);

    if (QT.isNull())
      return ExprError();

    if (!TSI)
      TSI = Actions.getASTContext().getTrivialTypeSourceInfo(QT, OperandLoc);

    return Actions.ActOnCXXReflectExpr(CaretCaretLoc, TSI);
  }

  Diag(OperandLoc, diag::err_cannot_reflect_operand);
  return ExprError();
}
