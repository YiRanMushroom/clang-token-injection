//===--- TokenInjectionNodeTest.cpp - Test hook for token injection nodes -===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __builtin_ti_test_generic0(mode, "text", args...): builds the token
// injection AST nodes (StmtTokenInjection.h) before the features that create
// them exist, for dump, printing and serialization tests (-fti-test-hooks).
// The text is lexed without preprocessing.
//
// mode 0: replaced by a CXXTokenSequenceExpr (of type int) of the tokens;
//         each identifier __interp is an interpolation slot, and args are
//         the interpolations, in order.
// mode 1: only in a template; replaced by ({ <InjectedTokensStmt> }): form
//         statements, the tokens as fixed tokens, no generator. Each arg
//         names a declaration (a template parameter, a variable or a
//         structured binding) that becomes a binding: template parameters in
//         a first frame (template-params), the others in a second frame
//         (break continue).
//
// __builtin_ti_test_generic2(^^e [, fallback]): the value of the
// initializer of the integer variable e, or of the call e() of the function e
// without parameters, evaluated as an evaluation nested in the running one
// (interp::evaluateNested); if that fails, fallback if given; bytecode
// interpreter only.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"

using namespace clang;

namespace clang {
ExprResult checkTokenInjectionNodeTestHook(Sema &S, CallExpr *Call);
} // namespace clang

static ExprResult hookFailed(Sema &S, SourceLocation Loc, const char *Msg) {
  S.Diag(Loc, diag::err_ti_test_hook_failed) << Msg;
  return ExprError();
}

/// __builtin_ti_test_generic2(^^e [, fallback]): evaluated by the bytecode
/// interpreter (interp::interpretNestedEvaluationTestHook); a reflection and
/// an optional integer.
static ExprResult checkNestedEvaluationHook(Sema &S, CallExpr *Call) {
  SourceLocation Loc = Call->getBeginLoc();
  if (S.checkArgCountRange(Call, 1, 2))
    return ExprError();
  if (!Call->getArg(0)->getType()->isMetaInfoType())
    return hookFailed(S, Loc, "generic2 takes a reflection");
  if (Call->getNumArgs() == 2) {
    ExprResult Fallback = S.DefaultLvalueConversion(Call->getArg(1));
    if (Fallback.isInvalid())
      return ExprError();
    if (!Fallback.get()->getType()->isIntegerType())
      return hookFailed(S, Loc, "generic2: the fallback is an integer");
    Call->setArg(1, Fallback.get());
  }
  return Call;
}

/// generic0(0, "text", args...): a token sequence whose __interp
/// identifiers are interpolation slots, one per argument.
static ExprResult buildSlotSequence(Sema &S, CallExpr *Call,
                                    SmallVectorImpl<Token> &Toks,
                                    ArrayRef<Expr *> Args) {
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = Call->getBeginLoc();
  IdentifierInfo *Slot = S.PP.getIdentifierInfo("__interp");
  unsigned NumSlots = 0;
  for (Token &T : Toks) {
    if (T.getIdentifierInfo() != Slot || T.isLiteral())
      continue;
    Token Marker = CXXTokenSequenceExpr::makeInterpolationSlot(T.getLocation());
    Marker.setFlagValue(Token::LeadingSpace, T.hasLeadingSpace());
    T = Marker;
    ++NumSlots;
  }
  if (NumSlots != Args.size())
    return hookFailed(S, Loc, "generic0(0, ...): one argument per __interp");
  return CXXTokenSequenceExpr::Create(
      Ctx, Call->getType(), Loc, SourceRange(Loc, Call->getRParenLoc()),
      TokenSequence::create(Ctx, Toks),
      SmallVector<Expr *, 4>(Args.begin(), Args.end()));
}

/// generic0(1, "text", names...) in a template: an injected-tokens
/// statement with the named template parameters and locals as bindings.
static ExprResult buildInjectedTokensPlaceholder(Sema &S, CallExpr *Call,
                                                 ArrayRef<Token> Toks,
                                                 ArrayRef<Expr *> Args) {
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = Call->getBeginLoc();
  if (!S.CurContext->isDependentContext())
    return hookFailed(S, Loc, "generic0(1, ...) is only allowed in a template");
  SmallVector<InjectedTokensBinding, 4> Params, Others;
  for (Expr *A : Args) {
    auto *DRE = dyn_cast<DeclRefExpr>(A->IgnoreParenImpCasts());
    if (!DRE)
      return hookFailed(S, Loc,
                        "generic0(1, ...): bindings must name declarations");
    NamedDecl *D = DRE->getDecl();
    if (isa<NonTypeTemplateParmDecl>(D))
      Params.push_back({D, InjectedTokensBindingKind::TemplateParameter});
    else if (isa<BindingDecl>(D))
      Others.push_back({D, InjectedTokensBindingKind::StructuredBinding});
    else
      Others.push_back({D, InjectedTokensBindingKind::Local});
  }
  InjectedTokensFrame Frames[] = {
      {unsigned(Params.size()), InjectedTokensFrame::TemplateParams},
      {unsigned(Others.size()),
       InjectedTokensFrame::Break | InjectedTokensFrame::Continue}};
  SmallVector<InjectedTokensBinding, 8> Bindings(Params.begin(), Params.end());
  Bindings.append(Others);
  Stmt *Placeholder = InjectedTokensStmt::Create(
      Ctx, InjectedTokensForm::Statements,
      SourceRange(Loc, Call->getRParenLoc()), S.CurContext,
      /*Generator=*/nullptr, TokenSequence::create(Ctx, Toks), Bindings,
      Frames);
  auto *Body = CompoundStmt::Create(Ctx, Placeholder, FPOptionsOverride(), Loc,
                                    Call->getRParenLoc());
  return new (Ctx) StmtExpr(Body, Ctx.VoidTy, Loc, Call->getRParenLoc(),
                            S.getTemplateDepth(S.getCurScope()));
}

ExprResult clang::checkTokenInjectionNodeTestHook(Sema &S, CallExpr *Call) {
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = Call->getBeginLoc();
  if (Call->getBuiltinCallee() == Builtin::BI__builtin_ti_test_generic2)
    return checkNestedEvaluationHook(S, Call);
  if (S.checkArgCountAtLeast(Call, 2))
    return ExprError();
  std::optional<llvm::APSInt> Mode =
      Call->getArg(0)->getIntegerConstantExpr(Ctx);
  auto *Text = dyn_cast<StringLiteral>(Call->getArg(1)->IgnoreParenImpCasts());
  if (!Mode || !Text)
    return hookFailed(S, Loc, "generic0 takes (mode, \"text\", ...)");
  ArrayRef<Expr *> Args(Call->getArgs() + 2, Call->getNumArgs() - 2);

  SmallVector<Token, 16> Toks;
  // Lexed like tokenize (clang/AST/TokenSequenceLexing.h); a stray token is
  // an error at the call.
  lexTokenText(Ctx, Text->getString(), "<generic0 text>", Loc, Toks,
               [&](const StrayToken &Stray) {
                 S.Diag(Loc, diag::err_ti_stray_token)
                     << Stray.Unterminated << Stray.Text;
                 return true;
               });
  if (*Mode == 0)
    return buildSlotSequence(S, Call, Toks, Args);
  if (*Mode == 1)
    return buildInjectedTokensPlaceholder(S, Call, Toks, Args);
  return hookFailed(S, Loc, "generic0: mode must be 0 or 1");
}
