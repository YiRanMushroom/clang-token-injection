//===--- SemaTokenInjectionTest.cpp - Test-only token injection hooks -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the test-only builtins of token injection
// (-fti-test-hooks) that drive the parser's token injection handler before
// the features that use it exist.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Stmt.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/TokenInjectionHandler.h"

using namespace clang;

// The literal is made of ordinary or raw string literal pieces without escape
// sequences.
bool SemaTokenInjection::lexTestTokens(const Expr *Arg, SourceLocation Loc,
                                       SmallVectorImpl<Token> &Toks) {
  Sema &S = SemaRef;
  auto Fail = [&](StringRef Message) {
    S.Diag(Loc, diag::err_ti_test_hook_failed) << Message;
    return false;
  };
  const auto *SL = dyn_cast<StringLiteral>(Arg->IgnoreParenImpCasts());
  if (!SL || !SL->isOrdinary())
    return Fail("the tokens must be given as a string literal");

  SourceManager &SM = S.getSourceManager();
  std::string Contents;
  for (unsigned I = 0, N = SL->getNumConcatenated(); I != N; ++I) {
    SourceLocation PieceLoc = SM.getSpellingLoc(SL->getStrTokenLoc(I));
    auto [FID, Offset] = SM.getDecomposedLoc(PieceLoc);
    bool Invalid = false;
    StringRef Buffer = SM.getBufferData(FID, &Invalid);
    if (Invalid)
      return false;
    StringRef Piece = Buffer.substr(Offset);
    size_t Begin, End;
    if (Piece.starts_with("R\"")) {
      size_t Paren = Piece.find('(');
      std::string Close = (")" + Piece.substr(2, Paren - 2) + "\"").str();
      Begin = Paren + 1;
      End = Piece.find(Close, Begin);
    } else {
      Begin = 1;
      End = Piece.find('"', Begin);
      if (Piece.substr(Begin, End - Begin).contains('\\'))
        return Fail("escape sequences are not supported in the tokens");
    }
    Contents += Piece.substr(Begin, End - Begin);
    unsigned EndOffset = Offset + End;

    Lexer L(SM.getLocForStartOfFile(FID), S.getLangOpts(), Buffer.begin(),
            Piece.data() + Begin, Buffer.end());
    while (true) {
      Token T;
      L.LexFromRawLexer(T);
      if (T.is(tok::eof) || SM.getFileOffset(T.getLocation()) >= EndOffset)
        break;
      if (T.is(tok::raw_identifier))
        S.getPreprocessor().LookUpIdentifierInfo(T);
      Toks.push_back(T);
    }
  }
  if (Contents != SL->getString())
    return Fail("the tokens could not be read from the string literal");
  return true;
}

ExprResult SemaTokenInjection::CheckParseTestBuiltinCall(unsigned BuiltinID,
                                                         CallExpr *TheCall) {
  ASTContext &Ctx = getASTContext();
  SourceLocation Loc = TheCall->getBeginLoc();
  auto Fail = [&](StringRef Message) {
    Diag(Loc, diag::err_ti_test_hook_failed) << Message;
    return ExprError();
  };
  // At instantiation the call is rebuilt without the parser's scopes; only
  // member declarations, which need none, can be parsed there.
  if (SemaRef.CurContext->isDependentContext() ||
      (SemaRef.inTemplateInstantiation() &&
       BuiltinID != Builtin::BI__builtin_ti_test_parse_members))
    return Fail("the parse hooks cannot be used in templates");

  // The position, and the argument naming what the tokens belong to or the
  // type built from what they produce.
  InjectedPosition Pos = InjectedPosition::Expression;
  unsigned NumArgs = 1;
  const Expr *Target = nullptr;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_test_parse_stmts:
    Pos = InjectedPosition::StatementSeq;
    break;
  case Builtin::BI__builtin_ti_test_parse_members:
    Pos = InjectedPosition::MemberSpecification;
    NumArgs = 2;
    break;
  case Builtin::BI__builtin_ti_test_parse_decls:
    Pos = InjectedPosition::DeclarationSeq;
    break;
  case Builtin::BI__builtin_ti_test_generic1:
    Pos = InjectedPosition::DeclarationSeq;
    NumArgs = 2;
    break;
  case Builtin::BI__builtin_ti_test_parse_expr:
    Pos = InjectedPosition::Expression;
    break;
  case Builtin::BI__builtin_ti_test_generic4:
    NumArgs = 3;
    break;
  default:
    llvm_unreachable("not a parse test builtin");
  }
  if (TheCall->getNumArgs() != NumArgs)
    return Fail("wrong number of arguments");
  if (BuiltinID == Builtin::BI__builtin_ti_test_parse_members)
    Target = TheCall->getArg(0);

  // __builtin_ti_test_generic4(position, target, "tokens") (INJ-PARSE):
  // position is an InjectedPosition.
  if (BuiltinID == Builtin::BI__builtin_ti_test_generic4) {
    std::optional<llvm::APSInt> P =
        TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
    if (!P || P->isNegative() ||
        P->getExtValue() > int64_t(InjectedPosition::ExpressionList))
      return Fail("the position must be an integer constant naming one");
    Pos = static_cast<InjectedPosition>(P->getExtValue());
    Target = TheCall->getArg(1);
  }

  // __builtin_ti_test_generic1(mode, "declarations") (INF-LOC): gives the
  // tokens expansion locations of the kind `mode` (SrcMgr::ExpansionKind)
  // at the start of the call, then parses them as declarations of the
  // enclosing namespace. (Not with the range of the call: the tokens are
  // spelled in the call's string literal, and relocateInjectedTokens leaves
  // tokens written inside the site where they are, like macro arguments.) 16 + kind relocates them twice (the second time at
  // the closing parenthesis; they keep the first locations). -1 lowers the
  // injection location limit to the space already used (the guard).
  std::optional<int64_t> LocMode;
  if (BuiltinID == Builtin::BI__builtin_ti_test_generic1) {
    std::optional<llvm::APSInt> Mode =
        TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
    if (!Mode)
      return Fail("the mode must be an integer constant");
    LocMode = Mode->getExtValue();
    unsigned Kind = *LocMode & 15;
    bool Valid = *LocMode == -1 ||
                 (*LocMode >= 0 && *LocMode < 32 &&
                  Kind <= unsigned(SrcMgr::ExpansionKind::LastKind));
    if (!Valid)
      return Fail("unknown mode");
  }

  SmallVector<Token, 32> Toks;
  if (!lexTestTokens(TheCall->getArg(NumArgs - 1), Loc, Toks))
    return ExprError();
  if (LocMode) {
    Preprocessor &PP = SemaRef.getPreprocessor();
    if (*LocMode == -1) {
      PP.setInjectionLocationLimit(
          SemaRef.getSourceManager().getNextLocalOffset());
    } else {
      auto Kind = static_cast<SrcMgr::ExpansionKind>(*LocMode & 15);
      PP.relocateInjectedTokens(Toks, Loc, Kind);
      if (*LocMode & 16)
        PP.relocateInjectedTokens(Toks, TheCall->getRParenLoc(), Kind);
    }
  }
  sema::TokenInjectionHandler *Handler = requireTokenInjectionHandler(Loc);
  if (!Handler)
    return ExprError();
  InjectionContext IC(InjectionSite::capture(
      SemaRef.getCurScope(), SemaRef.CurContext, /*TemplateDepth=*/0, Loc));
  InjectedResult Result;
  auto Parse = [&] { return Handler->ParseInjected(Pos, Toks, IC, Result); };
  auto Succeeded = [&](bool OK) -> ExprResult {
    return IntegerLiteral::Create(
        Ctx, llvm::APInt(Ctx.getIntWidth(Ctx.IntTy), OK), Ctx.IntTy, Loc);
  };
  // The target (T *)0 of MemInitializer and ExpressionList: what they
  // produce becomes T(...) or T{...}.
  auto BuildTarget = [&](SourceLocation LParenLoc, MultiExprArg Args,
                         SourceLocation RParenLoc,
                         bool ListInit) -> ExprResult {
    QualType T = Target->getType()->getPointeeType();
    if (T.isNull())
      return Fail("the target must be a pointer (T *)0");
    return SemaRef.BuildCXXTypeConstructExpr(
        Ctx.getTrivialTypeSourceInfo(T, Loc), LParenLoc, Args, RParenLoc,
        ListInit);
  };

  switch (Pos) {
  case InjectedPosition::StatementSeq: {
    if (!SemaRef.CurContext->isFunctionOrMethod())
      return Fail("statements can only be parsed in a function body");
    Parse();
    SourceLocation RParenLoc = TheCall->getRParenLoc();
    CompoundStmt *Body = CompoundStmt::Create(
        Ctx, Result.Stmts, FPOptionsOverride(), Loc, RParenLoc);
    return new (Ctx)
        StmtExpr(Body, Ctx.VoidTy, Loc, RParenLoc, /*TemplateDepth=*/0);
  }
  case InjectedPosition::MemberSpecification: {
    auto *RD = const_cast<CXXRecordDecl *>(
        Target->getType()->getPointeeCXXRecordDecl());
    if (RD)
      RD = RD->getDefinition();
    sema::OpenClass *OC = RD ? SemaRef.OpenEntity().getOpenClass(RD) : nullptr;
    bool Complete = !OC && RD && SemaOpenEntity::canAddToCompleteClass(RD);
    if (!OC && !Complete)
      return Fail("the target must be a pointer to a class that is being "
                  "defined, or to a complete class members can be added to");
    // The scopes of the class come from its context, and the class is not a
    // template: no frames.
    InjectionSite ClassSite;
    ClassSite.Context = RD;
    ClassSite.Loc = Loc;
    AccessSpecifier AS = RD->isClass() ? AS_private : AS_public;
    if (Complete)
      return Succeeded(SemaRef.OpenEntity().addMembersToCompleteClass(
          RD, Toks, ClassSite, AS));
    return Succeeded(SemaRef.OpenEntity().addMembers(*OC, Toks, ClassSite, AS));
  }
  case InjectedPosition::DeclarationSeq:
    IC.Owner = Decl::castFromDeclContext(
        SemaRef.CurContext->getEnclosingNamespaceContext());
    return Succeeded(Parse());
  case InjectedPosition::Expression:
    Parse();
    return Result.Expr;
  case InjectedPosition::FunctionBody: {
    // A function f or &C::f, or (C *)0 for the first constructor of C that
    // is not defined.
    const Expr *E = Target->IgnoreParenImpCasts();
    if (const auto *UO = dyn_cast<UnaryOperator>(E);
        UO && UO->getOpcode() == UO_AddrOf)
      E = UO->getSubExpr()->IgnoreParens();
    FunctionDecl *FD = nullptr;
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
      FD = dyn_cast<FunctionDecl>(const_cast<ValueDecl *>(DRE->getDecl()));
    else if (const CXXRecordDecl *RD =
                 Target->getType()->getPointeeCXXRecordDecl())
      for (CXXConstructorDecl *Ctor : RD->ctors())
        if (!Ctor->isImplicit() && !Ctor->isDefined()) {
          FD = Ctor;
          break;
        }
    if (!FD || FD->getDescribedFunctionTemplate() || FD->isDefined())
      return Fail("the target must name a function that is not defined and "
                  "not a template, or be (C *)0 for a class C with an "
                  "undefined constructor");
    IC.Owner = FD;
    return Succeeded(Parse());
  }
  case InjectedPosition::Initializer: {
    const auto *DRE = dyn_cast<DeclRefExpr>(Target->IgnoreParenImpCasts());
    auto *Var = DRE ? dyn_cast<VarDecl>(const_cast<ValueDecl *>(DRE->getDecl()))
                    : nullptr;
    if (!Var || Var->isLocalVarDeclOrParm() || Var->hasInit())
      return Fail("the target must name a variable that is not local and "
                  "has no initializer");
    IC.Owner = Var;
    return Succeeded(Parse());
  }
  case InjectedPosition::MemInitializer: {
    if (!Parse() || Result.Expr.isInvalid())
      return ExprError();
    Expr *Init = Result.Expr.get();
    if (auto *PLE = dyn_cast<ParenListExpr>(Init))
      return BuildTarget(PLE->getLParenLoc(),
                         MultiExprArg(PLE->getExprs(), PLE->getNumExprs()),
                         PLE->getRParenLoc(), /*ListInit=*/false);
    auto *ILE = cast<InitListExpr>(Init);
    return BuildTarget(ILE->getLBraceLoc(), Init, ILE->getRBraceLoc(),
                       /*ListInit=*/true);
  }
  case InjectedPosition::ExpressionList:
    if (!Parse())
      return ExprError();
    return BuildTarget(Loc, Result.Exprs, TheCall->getRParenLoc(),
                       /*ListInit=*/false);
  case InjectedPosition::Decorators:
  case InjectedPosition::ClassHead:
  case InjectedPosition::TypeId:
    // Not a test position (the positions above ExpressionList are refused).
    break;
  }
  llvm_unreachable("unknown position");
}
