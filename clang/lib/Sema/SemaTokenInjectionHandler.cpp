//===--- SemaTokenInjectionHandler.cpp - Sema side of parsing tokens ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Sema side of parsing injected tokens: injection
// sites, access to the parser's handler, and injection at template
// instantiation (T3-INST).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaInternal.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Template.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/DenseSet.h"
#include <algorithm>

using namespace clang;

sema::TokenInjectionHandler::~TokenInjectionHandler() = default;

InjectionSite InjectionSite::capture(Scope *S, DeclContext *Context,
                                     unsigned TemplateDepth,
                                     SourceLocation Loc) {
  InjectionSite Site;
  Site.Context = Context;
  Site.TemplateDepth = TemplateDepth;
  Site.Loc = Loc;

  // Scopes of classes and namespaces are rebuilt from the DeclContext chain;
  // the translation unit scope is shared.
  bool InsideFunction = true;
  for (; S && S->getParent(); S = S->getParent()) {
    Frame F;
    if (S->isTemplateParamScope()) {
      F.IsTemplateParams = true;
    } else {
      DeclContext *Entity = S->getEntity();
      if (Entity && !Entity->isFunctionOrMethod())
        continue;
      if (InsideFunction)
        F.Flags = S->getFlags() & (Scope::BreakScope | Scope::ContinueScope |
                                   Scope::SwitchScope);
    }
    for (Decl *D : S->decls())
      if (auto *ND = dyn_cast<NamedDecl>(D))
        if (ND->getDeclName())
          F.Decls.push_back(ND);
    // Scope::decls() is unordered: declaration order, so that the bindings
    // of a placeholder (its dump, its serialization) are deterministic.
    if (!F.Decls.empty()) {
      SourceManager &SM = F.Decls.front()->getASTContext().getSourceManager();
      llvm::stable_sort(F.Decls,
                        [&](const NamedDecl *A, const NamedDecl *B) -> bool {
                          return SM.isBeforeInTranslationUnit(
                              A->getLocation(), B->getLocation());
                        });
    }
    if (S->isFunctionScope())
      InsideFunction = false;
    if (!F.Decls.empty() || F.Flags)
      Site.Frames.push_back(std::move(F));
  }
  std::reverse(Site.Frames.begin(), Site.Frames.end());
  return Site;
}

sema::TokenInjectionHandler *
SemaTokenInjection::requireTokenInjectionHandler(SourceLocation Loc) {
  if (!Handler)
    Diag(Loc, diag::err_ti_no_parser);
  return Handler;
}

//===----------------------------------------------------------------------===//
// Injection at template instantiation (T3-INST)
//===----------------------------------------------------------------------===//

SemaTokenInjection::InstantiationScope::InstantiationScope(
    SemaTokenInjection &TI, CXXRecordDecl *Instantiation,
    const CXXRecordDecl *Pattern,
    const MultiLevelTemplateArgumentList &TemplateArgs)
    : TI(TI), Prev(TI.InnermostInstantiation), Context(Instantiation),
      Pattern(Pattern), TemplateArgs(&TemplateArgs),
      PatternAccess(Pattern->isClass() ? AS_private : AS_public) {
  TI.InnermostInstantiation = this;
}

SemaTokenInjection::InstantiationScope::InstantiationScope(
    SemaTokenInjection &TI, InjectionSite S, SmallVectorImpl<Stmt *> &Stmts)
    : TI(TI), Prev(TI.InnermostInstantiation),
      Context(TI.SemaRef.CurContext), Site(std::move(S)), Stmts(&Stmts) {
  // The declarations of the statements injected here, visible to the
  // statements injected after them.
  Site->Frames.emplace_back();
  TI.InnermostInstantiation = this;
}

SemaTokenInjection::InstantiationScope::~InstantiationScope() {
  assert(TI.InnermostInstantiation == this && "instantiation scopes nest");
  TI.InnermostInstantiation = Prev;
}

/// Appends the template parameter lists of \p D and of its enclosing
/// templates (also those written for an out-of-line definition) to
/// \p Lists.
static void
collectTemplateParameterLists(const Decl *D,
                              SmallVectorImpl<TemplateParameterList *> &Lists) {
  for (; D; D = dyn_cast_or_null<Decl>(D->getDeclContext())) {
    if (const auto *PS = dyn_cast<ClassTemplatePartialSpecializationDecl>(D))
      Lists.push_back(PS->getTemplateParameters());
    else if (const auto *RD = dyn_cast<CXXRecordDecl>(D)) {
      if (ClassTemplateDecl *CTD = RD->getDescribedClassTemplate())
        Lists.push_back(CTD->getTemplateParameters());
    } else if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
      if (FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate())
        Lists.push_back(FTD->getTemplateParameters());
    }
    if (const auto *TD = dyn_cast<TagDecl>(D))
      llvm::append_range(Lists, TD->getTemplateParameterLists());
    else if (const auto *DD = dyn_cast<DeclaratorDecl>(D))
      llvm::append_range(Lists, DD->getTemplateParameterLists());
    if (D->getDeclContext() && D->getDeclContext()->isFileContext())
      break;
  }
}

const InjectionSite &SemaTokenInjection::InstantiationScope::getSite() {
  if (Site)
    return *Site;
  // A class template specialization: one frame with the template
  // parameters of the pattern and of the templates enclosing it, outside the
  // class (GCC: a block scope around the class).
  Site.emplace();
  Site->Context = Context;
  Site->Loc = cast<Decl>(Context)->getLocation();
  InjectionSite::Frame F;
  F.IsTemplateParams = true;
  SmallVector<TemplateParameterList *, 4> Lists;
  collectTemplateParameterLists(Pattern, Lists);
  llvm::DenseSet<std::pair<unsigned, unsigned>> Seen;
  for (TemplateParameterList *L : Lists)
    for (NamedDecl *P : *L)
      if (P->getDeclName() && Seen.insert(getDepthAndIndex(P)).second)
        if (NamedDecl *B = TI.bindTemplateParameter(P, *TemplateArgs,
                                                    Site->Loc))
          F.Decls.push_back(B);
  if (!F.Decls.empty())
    Site->Frames.push_back(std::move(F));
  return *Site;
}

const InjectionSite *
SemaTokenInjection::getInstantiationSite(const CXXRecordDecl *RD) {
  for (InstantiationScope *IS = InnermostInstantiation; IS; IS = IS->Prev)
    if (IS->Context == RD)
      return IS->Pattern ? &IS->getSite() : nullptr;
  return nullptr;
}

void SemaTokenInjection::InstantiationScope::inject(Decl *Target,
                                                    const TokenSequence *Seq,
                                                    SourceRange At) {
  sema::TokenInjectionHandler *H =
      TI.requireTokenInjectionHandler(At.getBegin());
  if (!H)
    return;
  const InjectionSite &S = getSite();
  AccessSpecifier AtBlock =
      InjectedAccess != AS_none ? InjectedAccess : PatternAccess;
  AccessSpecifier Access = AtBlock;
  SmallVector<Stmt *, 8> Parsed;
  H->InjectAtInstantiation(Target, Seq, At, S, Access, Parsed);
  if (Access != AtBlock)
    InjectedAccess = Access;
  if (!Stmts)
    return;
  // Later injections here see the declarations of these statements.
  InjectionSite::Frame &Injected = Site->Frames.back();
  for (Stmt *St : Parsed)
    if (auto *DS = dyn_cast<DeclStmt>(St))
      for (Decl *D : DS->decls())
        if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getDeclName())
          Injected.Decls.push_back(ND);
  Stmts->append(Parsed.begin(), Parsed.end());
}

void SemaTokenInjection::InstantiationScope::noteInstantiatedMember(
    Decl *Member, Decl *NewMember) {
  if (auto *AS = dyn_cast<AccessSpecDecl>(Member)) {
    PatternAccess = AS->getAccess();
    InjectedAccess = AS_none;
    return;
  }
  if (InjectedAccess == AS_none || !NewMember ||
      isa<ConstevalBlockDecl>(Member))
    return;
  NewMember->setAccess(InjectedAccess);
  if (auto *TD = dyn_cast<TemplateDecl>(NewMember))
    if (NamedDecl *Templated = TD->getTemplatedDecl())
      Templated->setAccess(InjectedAccess);
}

Decl *SemaTokenInjection::InstantiateConstevalBlock(SourceLocation Loc,
                                                    Expr *Call) {
  InstantiationScope *IS = InnermostInstantiation;
  if (!IS || IS->Context != SemaRef.CurContext)
    return SemaRef.BuildConstevalBlockDeclaration(Loc, Call);
  IS->AwaitingBlock = true;
  Decl *D = SemaRef.BuildConstevalBlockDeclaration(Loc, Call);
  IS->AwaitingBlock = false;
  if (D && D == IS->Block)
    for (const sema::PendingInjection &E :
         getEffectJournal().takePendingInjections(IS->Block))
      IS->inject(E.Target, E.Seq, E.Site);
  IS->Block = nullptr;
  return D;
}

void SemaTokenInjection::noteConstevalBlock(const ConstevalBlockDecl *D) {
  if (InnermostInstantiation && InnermostInstantiation->AwaitingBlock) {
    InnermostInstantiation->Block = D;
    InnermostInstantiation->AwaitingBlock = false;
  }
}

bool SemaTokenInjection::injectAtInstantiation(const ConstevalBlockDecl *Block,
                                               const TokenSequence *Seq,
                                               SourceRange Site) {
  for (InstantiationScope *IS = InnermostInstantiation; IS; IS = IS->Prev)
    if (IS->Block == Block) {
      IS->inject(/*Target=*/nullptr, Seq, Site);
      return true;
    }
  return false;
}

NamedDecl *SemaTokenInjection::bindTemplateParameter(
    const NamedDecl *Param, const MultiLevelTemplateArgumentList &Args,
    SourceLocation Loc) {
  if (Param->isTemplateParameterPack())
    return nullptr;
  auto [Depth, Index] = getDepthAndIndex(Param);
  if (Depth >= Args.getNumLevels() || !Args.hasTemplateArgument(Depth, Index))
    return nullptr;
  const TemplateArgument &Arg = Args(Depth, Index);
  if (Arg.isDependent())
    return nullptr;
  ASTContext &C = getASTContext();
  // Bindings belong to no class or function: they are found only through the
  // Scope of the site.
  DeclContext *DC = C.getTranslationUnitDecl();
  if (isa<TemplateTypeParmDecl>(Param)) {
    if (Arg.getKind() != TemplateArgument::Type)
      return nullptr;
    auto *TD = TypedefDecl::Create(
        C, DC, Loc, Param->getLocation(), Param->getIdentifier(),
        C.getTrivialTypeSourceInfo(Arg.getAsType(), Loc));
    TD->setImplicit();
    return TD;
  }
  if (isa<TemplateTemplateParmDecl>(Param)) {
    // A template template parameter: its name is a using-declaration of the
    // argument template (GCC binds the name to the TEMPLATE_DECL itself), so
    // TT<int> names the specialization of the argument and TT as a template
    // argument is the argument template.
    if (Arg.getKind() != TemplateArgument::Template)
      return nullptr;
    TemplateDecl *Target = Arg.getAsTemplate().getAsTemplateDecl();
    if (!Target)
      return nullptr;
    auto *Using = UsingDecl::Create(
        C, DC, Loc, NestedNameSpecifierLoc(),
        DeclarationNameInfo(Param->getDeclName(), Loc),
        /*HasTypenameKeyword=*/false);
    Using->setImplicit();
    auto *Shadow = UsingShadowDecl::Create(C, DC, Loc, Param->getDeclName(),
                                           Using, Target);
    Using->addShadowDecl(Shadow);
    return Shadow;
  }
  // A non-type parameter: a variable that only carries the name. A reference
  // to it is the argument (BuildBoundParameterRef), a prvalue as a reference
  // to the parameter is; it is never an object (spike S2: a constexpr
  // variable made the name an lvalue and was emitted without initializer).
  ExprResult E = SemaRef.BuildExpressionFromNonTypeTemplateArgument(Arg, Loc);
  if (E.isInvalid())
    return nullptr;
  QualType T = E.get()->getType();
  auto *VD = VarDecl::Create(C, DC, Loc, Param->getLocation(),
                             Param->getIdentifier(), T,
                             C.getTrivialTypeSourceInfo(T, Loc), SC_None);
  VD->setImplicit();
  BoundParameters[VD] = Arg;
  return VD;
}

std::optional<ExprResult>
SemaTokenInjection::BuildBoundParameterRef(const NamedDecl *D,
                                           SourceLocation Loc) {
  auto It = BoundParameters.find(D);
  if (It == BoundParameters.end())
    return std::nullopt;
  return SemaRef.BuildExpressionFromNonTypeTemplateArgument(It->second, Loc);
}

InjectedTokensStmt *SemaTokenInjection::BuildInjectedTokensStmt(
    const InjectionSite &Site, Stmt *Generator, const TokenSequence *Tokens,
    SourceRange Range, InjectedTokensForm Form) {
  SmallVector<InjectedTokensBinding, 8> Bindings;
  SmallVector<InjectedTokensFrame, 4> Frames;
  for (const InjectionSite::Frame &F : Site.Frames) {
    unsigned Flags = 0;
    if (F.IsTemplateParams)
      Flags |= InjectedTokensFrame::TemplateParams;
    if (F.Flags & Scope::BreakScope)
      Flags |= InjectedTokensFrame::Break;
    if (F.Flags & Scope::ContinueScope)
      Flags |= InjectedTokensFrame::Continue;
    if (F.Flags & Scope::SwitchScope)
      Flags |= InjectedTokensFrame::Switch;
    Frames.push_back({unsigned(F.Decls.size()), Flags});
    for (NamedDecl *D : F.Decls)
      Bindings.push_back(
          {D, D->isTemplateParameter() ? InjectedTokensBindingKind::TemplateParameter
              : isa<BindingDecl>(D)    ? InjectedTokensBindingKind::StructuredBinding
                                       : InjectedTokensBindingKind::Local});
  }
  return InjectedTokensStmt::Create(getASTContext(), Form, Range, Site.Context,
                                    Generator, Tokens, Bindings, Frames);
}

ExprResult SemaTokenInjection::BuildInjectedTokensExpr(
    const InjectionSite &Site, const TokenSequence *Tokens,
    SourceRange Range) {
  return InjectedTokensExpr::Create(
      getASTContext(),
      BuildInjectedTokensStmt(Site, /*Generator=*/nullptr, Tokens, Range,
                              InjectedTokensForm::Expression));
}

ExprResult
SemaTokenInjection::InstantiateInjectedTokensExpr(InjectedTokensExpr *E,
                                                  const InjectionSite &Site) {
  sema::TokenInjectionHandler *H =
      requireTokenInjectionHandler(E->getBeginLoc());
  if (!H)
    return ExprError();
  return H->InjectExpressionAtInstantiation(
      E->getPlaceholder()->getTokens(),
      SourceRange(E->getBeginLoc(), E->getEndLoc()), Site);
}

