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
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

/// What a missing <meta> is reported as.
static constexpr llvm::StringLiteral MetaTypeName = "std::meta::token_sequence";

void SemaTokenInjection::literalLibraryDecls(
    SmallVectorImpl<const NamedDecl *> &Decls) {
  NamespaceDecl *Meta = literalMetaNamespace();
  if (!Meta)
    return;
  for (StringRef Name :
       {"token_sequence", "__tokens_literal", "__interp", "__interp_comma",
        "__interp_list", "__interpolable", "__queue_injection"}) {
    LookupResult R(SemaRef, &getASTContext().Idents.get(Name),
                   SourceLocation(), Sema::LookupOrdinaryName);
    R.setAllowHidden(true);
    SemaRef.LookupQualifiedName(R, Meta);
    llvm::append_range(Decls, R);
    R.suppressDiagnostics();
  }
}

NamespaceDecl *SemaTokenInjection::literalMetaNamespace() {
  Sema &S = SemaRef;
  NamespaceDecl *Meta = S.lookupStdMetaNamespace();
  if (Meta)
    return Meta;
  NamespaceDecl *Std = S.getStdNamespace();
  if (!Std)
    return nullptr;
  LookupResult R(S, &getASTContext().Idents.get("meta"), SourceLocation(),
                 Sema::LookupNamespaceName);
  R.setAllowHidden(true);
  if (!S.LookupQualifiedName(R, Std))
    return nullptr;
  R.suppressDiagnostics();
  return R.getAsSingle<NamespaceDecl>();
}

ExprResult SemaTokenInjection::buildStdMetaCall(StringRef Name,
                                                SourceLocation Loc,
                                                MultiExprArg Args,
                                                SourceLocation End) {
  Sema &S = SemaRef;
  // An operand with errors has been diagnosed. Build no reference to the
  // consteval function: one that ends up in no call is diagnosed as taking
  // its address.
  if (llvm::any_of(Args, [](Expr *E) { return !E || E->containsErrors(); }))
    return ExprError();
  LookupResult R(S, &getASTContext().Idents.get(Name), Loc,
                 Sema::LookupOrdinaryName);
  R.setAllowHidden(true);
  NamespaceDecl *Meta = literalMetaNamespace();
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
      S.BuildCallExpr(/*Scope=*/nullptr, Fn.get(), Loc, Args,
                      End.isValid() ? End : Loc);
  if (Call.isInvalid() || Call.get()->containsErrors()) {
    // The call has been diagnosed; the reference is not an escaping one.
    if (auto *DRE = dyn_cast<DeclRefExpr>(Fn.get()->IgnoreImplicit()))
      S.ExprEvalContexts.back().ReferenceToConsteval.erase(DRE);
    return ExprError();
  }
  return Call;
}

ExprResult SemaTokenInjection::CheckInterpolationOperand(Expr *E) {
  Sema &S = SemaRef;
  ASTContext &C = getASTContext();
  SourceLocation Loc = E->getExprLoc();
  // An operand naming a pack not expanded inside it (\(Is)... in a literal,
  // or a literal in a fold expression) is checked element by element where
  // the instantiation rebuilds the call; an unexpanded pack is diagnosed by
  // its own rules.
  if (E->containsUnexpandedParameterPack())
    return S.CheckConstantValueOperand(E);
  // The rule is the concept std::meta::__interpolable of <meta>, asked of
  // the type a forwarding reference deduces for the operand.
  LookupResult R(S, &C.Idents.get("__interpolable"), Loc,
                 Sema::LookupOrdinaryName);
  R.setAllowHidden(true);
  NamespaceDecl *Meta = literalMetaNamespace();
  ConceptDecl *Concept = nullptr;
  if (Meta && S.LookupQualifiedName(R, Meta))
    Concept = R.getAsSingle<ConceptDecl>();
  R.suppressDiagnostics();
  if (!Concept) {
    Diag(Loc, diag::err_ti_literal_requires_meta) << MetaTypeName;
    return ExprError();
  }
  QualType T = E->getType();
  if (E->isLValue())
    T = C.getLValueReferenceType(T);
  TemplateArgumentListInfo TArgs(Loc, Loc);
  TArgs.addArgument(TemplateArgumentLoc(TemplateArgument(T),
                                        C.getTrivialTypeSourceInfo(T, Loc)));
  CXXScopeSpec SS;
  DeclarationNameInfo Name(Concept->getDeclName(), Loc);
  ExprResult Check = S.CheckConceptTemplateId(SS, SourceLocation(), Name,
                                              Concept, Concept, &TArgs);
  if (Check.isInvalid())
    return ExprError();
  if (!cast<ConceptSpecializationExpr>(Check.get())->isSatisfied()) {
    Diag(Loc, diag::err_ti_interp_not_interpolable)
        << E->getType() << E->getSourceRange();
    Diag(Loc, diag::note_ti_interp_reflect_constant);
    return ExprError();
  }
  return S.CheckConstantValueOperand(E);
}

ExprResult SemaTokenInjection::BuildTokenInterpolation(InterpolationKind K,
                                                       SourceLocation Loc,
                                                       MultiExprArg Args) {
  // The parameters of the __interp functions carry
  // __attribute__((__ti_constant_value)): Sema::GatherArgumentsForCall checks
  // their arguments with CheckInterpolationOperand where the call is built
  // and again when an instantiation rebuilds it, so an operand that is no
  // token sequence, token or reflection is an error in both, and naming a
  // constexpr local there is not an odr-use (it can be interpolated in a
  // lambda or consteval block that does not capture it).
  // The call spans the interpolation up to its operands (tools select an
  // operand through it).
  SourceLocation End;
  for (Expr *E : Args)
    if (E && E->getEndLoc().isValid())
      End = E->getEndLoc();
  switch (K) {
  case InterpolationKind::Value:
    assert(Args.size() == 1 && "\\(e) has one operand");
    return buildStdMetaCall("__interp", Loc, Args, End);
  case InterpolationKind::Comma:
    assert(Args.size() == 1 && "\\(p...) has one operand");
    return buildStdMetaCall("__interp_comma", Loc, Args, End);
  case InterpolationKind::List:
    assert(Args.size() == 2 && "\\(p...; sep) has two operands");
    return buildStdMetaCall("__interp_list", Loc, Args, End);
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
  NamespaceDecl *Meta = literalMetaNamespace();
  LookupResult Check(S, &C.Idents.get("__tokens_literal"), OpLoc,
                     Sema::LookupOrdinaryName);
  Check.setAllowHidden(true);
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
      S.BuildCallExpr(/*Scope=*/nullptr, Fn.get(), OpLoc, Args,
                      Braces.getEnd());
  if (Seq.isInvalid() || Seq.get()->containsErrors()) {
    if (auto *DRE = dyn_cast<DeclRefExpr>(Fn.get()->IgnoreImplicit()))
      S.ExprEvalContexts.back().ReferenceToConsteval.erase(DRE);
    return ExprError();
  }
  Expr *SeqArg = Seq.get();
  return buildStdMetaCall("__tokens_literal", OpLoc, SeqArg,
                          Braces.getEnd());
}
