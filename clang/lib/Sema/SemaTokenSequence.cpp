//===--- SemaTokenSequence.cpp - Token sequence literals ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The lowering of a token sequence literal ^^{ ... } (parsed in
// clang/lib/Parse/ParseTokenSequence.cpp):
//
//   std::meta::__tokens_literal(
//       __builtin_ti_token_seq(0, raw, piece1, ..., pieceN))
//
// raw is a CXXTokenSequenceExpr of type std::meta::info without children: the
// tokens as written, with one slot token per interpolation. The constant
// evaluator makes it a reflection of its tokens; operation 0 of the builtin
// replaces slot I by the tokens of piece I (clang/lib/AST/Meta/MetaTokens.cpp).
// A piece is a call of a function of <meta> (__meta/tokens.h) that turns the
// interpolated value into a token_sequence. Everything after the parser is
// ordinary calls, so templates, packs and constant evaluation need nothing
// of their own.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

/// What a missing <meta> is reported as.
static constexpr llvm::StringLiteral MetaTypeName = "std::meta::token_sequence";

ExprResult SemaTokenInjection::buildStdMetaCall(StringRef Name,
                                                SourceLocation Loc,
                                                MultiExprArg Args) {
  Sema &S = SemaRef;
  // An operand with errors has been diagnosed. Build no reference to the
  // consteval function: one that ends up in no call is diagnosed as taking
  // its address.
  if (llvm::any_of(Args, [](Expr *E) { return !E || E->containsErrors(); }))
    return ExprError();
  LookupResult R(S, &getASTContext().Idents.get(Name), Loc,
                 Sema::LookupOrdinaryName);
  NamespaceDecl *Meta = S.lookupStdMetaNamespace();
  if (!Meta || !S.LookupQualifiedName(R, Meta) || R.isAmbiguous()) {
    R.suppressDiagnostics();
    Diag(Loc, diag::err_ti_literal_requires_meta) << MetaTypeName;
    return ExprError();
  }
  CXXScopeSpec SS;
  ExprResult Fn = S.BuildDeclarationNameExpr(SS, R, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return ExprError();
  ExprResult Call =
      S.BuildCallExpr(/*Scope=*/nullptr, Fn.get(), Loc, Args, Loc);
  if (Call.isInvalid() || Call.get()->containsErrors()) {
    // The call has been diagnosed; the reference is not an escaping one.
    if (auto *DRE = dyn_cast<DeclRefExpr>(Fn.get()->IgnoreImplicit()))
      S.ExprEvalContexts.back().ReferenceToConsteval.erase(DRE);
    return ExprError();
  }
  return Call;
}

ExprResult SemaTokenInjection::BuildTokenInterpolation(InterpolationKind K,
                                                       SourceLocation Loc,
                                                       MultiExprArg Args) {
  // An interpolation takes the constant value of its operands, so naming a
  // constexpr local there is not an odr-use: it can be interpolated in a
  // lambda or consteval block that does not capture it (as in GCC). The
  // operands of \id(...) are ordinary arguments of std::meta::id.
  SmallVector<Expr *, 2> Operands;
  if (K != InterpolationKind::Id) {
    for (Expr *E : Args) {
      ExprResult R = SemaRef.CheckConstantValueOperand(E);
      if (R.isInvalid())
        return ExprError();
      Operands.push_back(R.get());
    }
    Args = Operands;
  }

  switch (K) {
  case InterpolationKind::Value:
    assert(Args.size() == 1 && "\\(e) has one operand");
    return buildStdMetaCall("__interp", Loc, Args);
  case InterpolationKind::Comma:
    assert(Args.size() == 1 && "\\(p...) has one operand");
    return buildStdMetaCall("__interp_comma", Loc, Args);
  case InterpolationKind::List:
    assert(Args.size() == 2 && "\\(p...; sep) has two operands");
    return buildStdMetaCall("__interp_list", Loc, Args);
  case InterpolationKind::Tokens:
    assert(Args.size() == 1 && "\\tokens(e) has one operand");
    return buildStdMetaCall("__interp_tokens", Loc, Args);
  case InterpolationKind::Id: {
    ExprResult Id = buildStdMetaCall("id", Loc, Args);
    if (Id.isInvalid())
      return ExprError();
    Expr *IdArg = Id.get();
    return buildStdMetaCall("__interp", Loc, IdArg);
  }
  }
  llvm_unreachable("unknown interpolation kind");
}

ExprResult SemaTokenInjection::ActOnTokenSequenceLiteral(
    SourceLocation OpLoc, SourceRange Braces, ArrayRef<Token> Toks,
    ArrayRef<Expr *> Pieces) {
  Sema &S = SemaRef;
  ASTContext &C = getASTContext();
  assert(llvm::count_if(Toks, CXXTokenSequenceExpr::isInterpolationSlot) ==
             (long)Pieces.size() &&
         "one piece per slot token");

  // Without <meta> there is no type for the literal.
  NamespaceDecl *Meta = S.lookupStdMetaNamespace();
  LookupResult Check(S, &C.Idents.get("__tokens_literal"), OpLoc,
                     Sema::LookupOrdinaryName);
  if (!Meta || !S.LookupQualifiedName(Check, Meta)) {
    Check.suppressDiagnostics();
    Diag(OpLoc, diag::err_ti_literal_requires_meta) << MetaTypeName;
    return ExprError();
  }
  Check.suppressDiagnostics();
  if (llvm::any_of(Pieces, [](Expr *E) { return !E || E->containsErrors(); }))
    return ExprError();

  LookupResult Builtin(S, &C.Idents.get("__builtin_ti_token_seq"), OpLoc,
                       Sema::LookupOrdinaryName);
  if (!S.LookupName(Builtin, S.TUScope, /*AllowBuiltinCreation=*/true))
    return ExprError();
  CXXScopeSpec SS;
  ExprResult Fn = S.BuildDeclarationNameExpr(SS, Builtin, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return ExprError();

  Expr *Raw = CXXTokenSequenceExpr::Create(
      C, C.MetaInfoTy, OpLoc, Braces, TokenSequence::create(C, Toks),
      /*Interpolations=*/{});
  SmallVector<Expr *, 8> Args;
  Args.push_back(IntegerLiteral::Create(
      C, llvm::APInt(C.getIntWidth(C.IntTy), 0), C.IntTy, OpLoc));
  Args.push_back(Raw);
  Args.append(Pieces.begin(), Pieces.end());
  ExprResult Seq =
      S.BuildCallExpr(/*Scope=*/nullptr, Fn.get(), OpLoc, Args, OpLoc);
  if (Seq.isInvalid() || Seq.get()->containsErrors()) {
    if (auto *DRE = dyn_cast<DeclRefExpr>(Fn.get()->IgnoreImplicit()))
      S.ExprEvalContexts.back().ReferenceToConsteval.erase(DRE);
    return ExprError();
  }
  Expr *SeqArg = Seq.get();
  return buildStdMetaCall("__tokens_literal", OpLoc, SeqArg);
}
