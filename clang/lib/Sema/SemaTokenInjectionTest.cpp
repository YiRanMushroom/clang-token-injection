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

/// The position the parse test builtin \p BuiltinID parses at, and its
/// number of arguments.
static void testPosition(unsigned BuiltinID, InjectedPosition &Pos,
                         unsigned &NumArgs) {
  Pos = InjectedPosition::Expression;
  NumArgs = 1;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_test_parse_stmts:
    Pos = InjectedPosition::StatementSeq;
    return;
  case Builtin::BI__builtin_ti_test_parse_members:
    Pos = InjectedPosition::MemberSpecification;
    NumArgs = 2;
    return;
  case Builtin::BI__builtin_ti_test_parse_decls:
    Pos = InjectedPosition::DeclarationSeq;
    return;
  case Builtin::BI__builtin_ti_test_generic1:
    Pos = InjectedPosition::DeclarationSeq;
    NumArgs = 2;
    return;
  case Builtin::BI__builtin_ti_test_parse_expr:
    return;
  case Builtin::BI__builtin_ti_test_generic4:
    NumArgs = 3;
    return;
  default:
    llvm_unreachable("not a parse test builtin");
  }
}

/// Whether \p Mode is a mode of __builtin_ti_test_generic1: -1, or an
/// expansion kind, plus 16 to relocate twice.
static bool isLocationMode(int64_t Mode) {
  unsigned Kind = Mode & 15;
  return Mode == -1 || (Mode >= 0 && Mode < 32 &&
                        Kind <= unsigned(SrcMgr::ExpansionKind::LastKind));
}

/// Gives \p Toks the locations the mode \p Mode of __builtin_ti_test_generic1
/// says, at \p Loc (and again at \p RParenLoc), or lowers the injection
/// location limit to the space already used.
static void applyLocationMode(Sema &S, SmallVectorImpl<Token> &Toks,
                              int64_t Mode, SourceLocation Loc,
                              SourceLocation RParenLoc) {
  Preprocessor &PP = S.getPreprocessor();
  if (Mode == -1) {
    PP.setInjectionLocationLimit(S.getSourceManager().getNextLocalOffset());
    return;
  }
  auto Kind = static_cast<SrcMgr::ExpansionKind>(Mode & 15);
  PP.relocateInjectedTokens(Toks, Loc, Kind);
  if (Mode & 16)
    PP.relocateInjectedTokens(Toks, RParenLoc, Kind);
}

/// The function a FunctionBody target names: a function f or &C::f, or
/// (C *)0 for the first constructor of C that is not defined.
static FunctionDecl *targetFunction(const Expr *Target) {
  const Expr *E = Target->IgnoreParenImpCasts();
  if (const auto *UO = dyn_cast<UnaryOperator>(E);
      UO && UO->getOpcode() == UO_AddrOf)
    E = UO->getSubExpr()->IgnoreParens();
  if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
    return dyn_cast<FunctionDecl>(const_cast<ValueDecl *>(DRE->getDecl()));
  if (const CXXRecordDecl *RD = Target->getType()->getPointeeCXXRecordDecl())
    for (CXXConstructorDecl *Ctor : RD->ctors())
      if (!Ctor->isImplicit() && !Ctor->isDefined())
        return Ctor;
  return nullptr;
}

/// Adds the member declarations \p Toks to the class the MemberSpecification
/// target (C *)0 names, one being defined or a complete class members can be
/// added to. No value if the target names neither.
static std::optional<bool> addTestMembers(Sema &S, const Expr *Target,
                                          ArrayRef<Token> Toks,
                                          SourceLocation Loc) {
  auto *RD =
      const_cast<CXXRecordDecl *>(Target->getType()->getPointeeCXXRecordDecl());
  if (RD)
    RD = RD->getDefinition();
  sema::OpenClass *OC = RD ? S.OpenEntity().getOpenClass(RD) : nullptr;
  bool Complete = !OC && RD && SemaOpenEntity::canAddToCompleteClass(RD);
  if (!OC && !Complete)
    return std::nullopt;
  // The scopes of the class come from its context, and the class is not a
  // template: no frames.
  InjectionSite ClassSite;
  ClassSite.Context = RD;
  ClassSite.Loc = Loc;
  AccessSpecifier AS = RD->isClass() ? AS_private : AS_public;
  if (Complete)
    return S.OpenEntity().addMembersToCompleteClass(RD, Toks, ClassSite, AS);
  return S.OpenEntity().addMembers(*OC, Toks, ClassSite, AS);
}

/// Reports that the test hook called at \p Loc failed, with \p Message.
static ExprResult testHookFailed(Sema &S, SourceLocation Loc,
                                 StringRef Message) {
  S.Diag(Loc, diag::err_ti_test_hook_failed) << Message;
  return ExprError();
}

/// From the arguments of \p TheCall, the call of the test builtin
/// \p BuiltinID: the position its tokens are parsed at, the argument naming
/// what they belong to or the type built from what they produce, and the
/// location mode. The message of an error, or null.
static const char *readTestArguments(ASTContext &Ctx, unsigned BuiltinID,
                                     const CallExpr *TheCall,
                                     InjectedPosition &Pos, const Expr *&Target,
                                     std::optional<int64_t> &LocMode) {
  unsigned NumArgs;
  testPosition(BuiltinID, Pos, NumArgs);
  if (TheCall->getNumArgs() != NumArgs)
    return "wrong number of arguments";
  if (BuiltinID == Builtin::BI__builtin_ti_test_parse_members)
    Target = TheCall->getArg(0);

  // __builtin_ti_test_generic4(position, target, "tokens"): position is an
  // InjectedPosition.
  if (BuiltinID == Builtin::BI__builtin_ti_test_generic4) {
    std::optional<llvm::APSInt> P =
        TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
    if (!P || P->isNegative() ||
        P->getExtValue() > int64_t(InjectedPosition::ExpressionList))
      return "the position must be an integer constant naming one";
    Pos = static_cast<InjectedPosition>(P->getExtValue());
    Target = TheCall->getArg(1);
  }

  // __builtin_ti_test_generic1(mode, "declarations"): gives the tokens
  // expansion locations of the kind `mode` (SrcMgr::ExpansionKind) at the
  // start of the call, then parses them as declarations of the enclosing
  // namespace. (Not with the range of the call: the tokens are spelled in the
  // call's string literal, and relocateInjectedTokens leaves tokens written
  // inside the site where they are, like macro arguments.) 16 + kind
  // relocates them twice (the second time at the closing parenthesis; they
  // keep the first locations). -1 lowers the injection location limit to the
  // space already used (the guard).
  if (BuiltinID == Builtin::BI__builtin_ti_test_generic1) {
    std::optional<llvm::APSInt> Mode =
        TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
    if (!Mode)
      return "the mode must be an integer constant";
    LocMode = Mode->getExtValue();
    if (!isLocationMode(*LocMode))
      return "unknown mode";
  }
  return nullptr;
}

/// The target (T *)0 of MemInitializer and ExpressionList: what they
/// produce becomes T(...) or T{...}.
static ExprResult buildTestTarget(Sema &S, const Expr *Target,
                                  SourceLocation Loc, SourceLocation LParenLoc,
                                  MultiExprArg Args, SourceLocation RParenLoc,
                                  bool ListInit) {
  QualType T = Target->getType()->getPointeeType();
  if (T.isNull())
    return testHookFailed(S, Loc, "the target must be a pointer (T *)0");
  return S.BuildCXXTypeConstructExpr(S.Context.getTrivialTypeSourceInfo(T, Loc),
                                     LParenLoc, Args, RParenLoc, ListInit);
}

/// The target built from the mem-initializer \p Init: T(...) or T{...}.
static ExprResult buildFromMemInitializer(Sema &S, const Expr *Target,
                                          SourceLocation Loc, Expr *Init) {
  if (auto *PLE = dyn_cast<ParenListExpr>(Init))
    return buildTestTarget(S, Target, Loc, PLE->getLParenLoc(),
                           MultiExprArg(PLE->getExprs(), PLE->getNumExprs()),
                           PLE->getRParenLoc(), /*ListInit=*/false);
  auto *ILE = cast<InitListExpr>(Init);
  return buildTestTarget(S, Target, Loc, ILE->getLBraceLoc(), Init,
                         ILE->getRBraceLoc(), /*ListInit=*/true);
}

/// The variable an Initializer target names.
static VarDecl *targetVariable(const Expr *Target) {
  const auto *DRE = dyn_cast<DeclRefExpr>(Target->IgnoreParenImpCasts());
  return DRE ? dyn_cast<VarDecl>(const_cast<ValueDecl *>(DRE->getDecl()))
             : nullptr;
}

/// Parses the tokens \p Toks of the test call \p TheCall at \p Pos with
/// \p Handler, for \p Target; the value of the call.
static ExprResult parseAtTestPosition(Sema &S,
                                      sema::TokenInjectionHandler &Handler,
                                      InjectedPosition Pos, const Expr *Target,
                                      ArrayRef<Token> Toks, CallExpr *TheCall) {
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = TheCall->getBeginLoc();
  InjectionContext IC(InjectionSite::capture(S.getCurScope(), S.CurContext,
                                             /*TemplateDepth=*/0, Loc));
  InjectedResult Result;
  auto Parse = [&] { return Handler.ParseInjected(Pos, Toks, IC, Result); };
  auto Succeeded = [&](bool OK) -> ExprResult {
    return IntegerLiteral::Create(
        Ctx, llvm::APInt(Ctx.getIntWidth(Ctx.IntTy), OK), Ctx.IntTy, Loc);
  };

  switch (Pos) {
  case InjectedPosition::StatementSeq: {
    if (!S.CurContext->isFunctionOrMethod())
      return testHookFailed(S, Loc,
                            "statements can only be parsed in a function body");
    Parse();
    SourceLocation RParenLoc = TheCall->getRParenLoc();
    CompoundStmt *Body = CompoundStmt::Create(
        Ctx, Result.Stmts, FPOptionsOverride(), Loc, RParenLoc);
    return new (Ctx)
        StmtExpr(Body, Ctx.VoidTy, Loc, RParenLoc, /*TemplateDepth=*/0);
  }
  case InjectedPosition::MemberSpecification:
    if (std::optional<bool> OK = addTestMembers(S, Target, Toks, Loc))
      return Succeeded(*OK);
    return testHookFailed(
        S, Loc,
        "the target must be a pointer to a class that is being "
        "defined, or to a complete class members can be added to");
  case InjectedPosition::DeclarationSeq:
    IC.Owner =
        Decl::castFromDeclContext(S.CurContext->getEnclosingNamespaceContext());
    return Succeeded(Parse());
  case InjectedPosition::Expression:
    Parse();
    return Result.Expr;
  case InjectedPosition::FunctionBody: {
    FunctionDecl *FD = targetFunction(Target);
    if (!FD || FD->getDescribedFunctionTemplate() || FD->isDefined())
      return testHookFailed(
          S, Loc,
          "the target must name a function that is not defined and "
          "not a template, or be (C *)0 for a class C with an "
          "undefined constructor");
    IC.Owner = FD;
    return Succeeded(Parse());
  }
  case InjectedPosition::Initializer: {
    VarDecl *Var = targetVariable(Target);
    if (!Var || Var->isLocalVarDeclOrParm() || Var->hasInit())
      return testHookFailed(
          S, Loc,
          "the target must name a variable that is not local and "
          "has no initializer");
    IC.Owner = Var;
    return Succeeded(Parse());
  }
  case InjectedPosition::MemInitializer: {
    if (!Parse() || Result.Expr.isInvalid())
      return ExprError();
    return buildFromMemInitializer(S, Target, Loc, Result.Expr.get());
  }
  case InjectedPosition::ExpressionList:
    if (!Parse())
      return ExprError();
    return buildTestTarget(S, Target, Loc, Loc, Result.Exprs,
                           TheCall->getRParenLoc(),
                           /*ListInit=*/false);
  case InjectedPosition::Decorators:
  case InjectedPosition::ClassHead:
  case InjectedPosition::TypeId:
  case InjectedPosition::Enumerators:
  case InjectedPosition::StatementVariable:
  case InjectedPosition::Parameters:
    // Not a test position (the positions above ExpressionList are refused).
    break;
  }
  llvm_unreachable("unknown position");
}

ExprResult SemaTokenInjection::CheckParseTestBuiltinCall(unsigned BuiltinID,
                                                         CallExpr *TheCall) {
  SourceLocation Loc = TheCall->getBeginLoc();
  // At instantiation the call is rebuilt without the parser's scopes; only
  // member declarations, which need none, can be parsed there.
  if (SemaRef.CurContext->isDependentContext() ||
      (SemaRef.inTemplateInstantiation() &&
       BuiltinID != Builtin::BI__builtin_ti_test_parse_members))
    return testHookFailed(SemaRef, Loc,
                          "the parse hooks cannot be used in templates");
  InjectedPosition Pos;
  const Expr *Target = nullptr;
  std::optional<int64_t> LocMode;
  if (const char *Error = readTestArguments(getASTContext(), BuiltinID, TheCall,
                                            Pos, Target, LocMode))
    return testHookFailed(SemaRef, Loc, Error);
  SmallVector<Token, 32> Toks;
  if (!lexTestTokens(TheCall->getArg(TheCall->getNumArgs() - 1), Loc, Toks))
    return ExprError();
  if (LocMode)
    applyLocationMode(SemaRef, Toks, *LocMode, Loc, TheCall->getRParenLoc());
  sema::TokenInjectionHandler *Handler = requireTokenInjectionHandler(Loc);
  if (!Handler)
    return ExprError();
  return parseAtTestPosition(SemaRef, *Handler, Pos, Target, Toks, TheCall);
}
