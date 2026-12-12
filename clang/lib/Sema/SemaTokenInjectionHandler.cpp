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
#include "clang/AST/ASTLambda.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/SpliceSpecifier.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/Basic/DiagnosticAST.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaInternal.h"
#include "clang/Sema/SemaReflection.h"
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
    } else if (const auto *VPS =
                   dyn_cast<VarTemplatePartialSpecializationDecl>(D)) {
      Lists.push_back(VPS->getTemplateParameters());
    } else if (const auto *VD = dyn_cast<VarDecl>(D)) {
      if (VarTemplateDecl *VTD = VD->getDescribedVarTemplate())
        Lists.push_back(VTD->getTemplateParameters());
    }
    if (const auto *TD = dyn_cast<TagDecl>(D))
      llvm::append_range(Lists, TD->getTemplateParameterLists());
    else if (const auto *DD = dyn_cast<DeclaratorDecl>(D))
      llvm::append_range(Lists, DD->getTemplateParameterLists());
    if (D->getDeclContext() && D->getDeclContext()->isFileContext())
      break;
  }
}

/// The position of \p P, allocated by \p C, in the order of allocation
/// (negative for an object of a slab of its own, which no declaration
/// needs).
static int64_t allocationPoint(const ASTContext &C, const void *P) {
  return C.getAllocator().identifyKnownObject(P);
}

const InjectionSite &SemaTokenInjection::InstantiationScope::getSite() {
  if (Site)
    return *Site;
  // A class template specialization: one frame with the template
  // parameters of the pattern and of the templates enclosing it, outside the
  // class (GCC: a block scope around the class).
  Site.emplace(TI.makeSpecializationSite(Pattern, Context, *TemplateArgs,
                                         cast<Decl>(Context)->getLocation()));
  // Spec 2.4: names are looked up as in any template, from the definition
  // of the template (argument-dependent lookup is not limited).
  // The definition of the outermost templated class enclosing the pattern
  // (a member class of a class template sees the whole enclosing
  // definition). A pattern read from an AST file has no end recorded: its
  // own position.
  uint64_t End = 0;
  for (const Decl *D = Pattern;;) {
    if (auto It = TI.TemplatedClassEnds.find(D);
        It != TI.TemplatedClassEnds.end())
      End = std::max(End, It->second);
    const auto *Parent = dyn_cast<CXXRecordDecl>(D->getDeclContext());
    if (!Parent)
      break;
    D = Parent;
  }
  if (End)
    Site->LookupMark = End;
  else if (int64_t At = allocationPoint(TI.getASTContext(), Pattern); At >= 0)
    Site->LookupMark = At + 1;
  return *Site;
}

InjectionSite SemaTokenInjection::makeSpecializationSite(
    const Decl *Pattern, DeclContext *Context,
    const MultiLevelTemplateArgumentList &Args, SourceLocation Loc) {
  InjectionSite Site;
  Site.Context = Context;
  Site.Loc = Loc;
  InjectionSite::Frame F;
  F.IsTemplateParams = true;
  SmallVector<TemplateParameterList *, 4> Lists;
  collectTemplateParameterLists(Pattern, Lists);
  llvm::DenseSet<std::pair<unsigned, unsigned>> Seen;
  for (TemplateParameterList *L : Lists)
    for (NamedDecl *P : *L)
      if (P->getDeclName() && Seen.insert(getDepthAndIndex(P)).second)
        if (NamedDecl *B = bindTemplateParameter(P, Args, Loc))
          F.Decls.push_back(B);
  if (!F.Decls.empty())
    Site.Frames.push_back(std::move(F));
  return Site;
}

bool SemaTokenInjection::injectIntoInstantiatedClass(const CXXRecordDecl *RD,
                                                     const TokenSequence *Seq,
                                                     SourceRange Site) {
  for (InstantiationScope *IS = InnermostInstantiation; IS; IS = IS->Prev)
    if (IS->Context == RD && IS->Pattern) {
      IS->inject(/*Target=*/nullptr, Seq, Site);
      return true;
    }
  return false;
}

bool SemaTokenInjection::injectIntoInstantiatedBlock(
    const TokenSequence *Seq, SourceRange Site,
    SmallVectorImpl<Decl *> &Declared) {
  // The block, also from the instantiation of a local class in it.
  InstantiationScope *IS = InnermostInstantiation;
  while (IS && !IS->Stmts)
    IS = IS->Prev;
  if (!IS)
    return false;
  size_t Before = IS->Stmts->size();
  IS->inject(/*Target=*/nullptr, Seq, Site);
  for (Stmt *St : llvm::drop_begin(*IS->Stmts, Before))
    if (auto *DS = dyn_cast<DeclStmt>(St))
      Declared.append(DS->decl_begin(), DS->decl_end());
  return true;
}

const InjectionSite *
SemaTokenInjection::getInstantiationSite(const DeclContext *DC) {
  for (InstantiationScope *IS = InnermostInstantiation; IS; IS = IS->Prev)
    if (IS->Context == DC)
      return IS->Pattern || IS->Site ? &IS->getSite() : nullptr;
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
  H->InjectAtInstantiation(
      Target, Seq, At, S, Access,
      [&](ArrayRef<Stmt *> St) { Parsed.append(St.begin(), St.end()); });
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
                                                    Expr *Call,
                                                    AccessSpecifier AS) {
  InstantiationScope *IS = InnermostInstantiation;
  if (!IS || IS->Context != SemaRef.CurContext)
    return SemaRef.BuildConstevalBlockDeclaration(Loc, Call, AS);
  IS->AwaitingBlock = true;
  Decl *D = SemaRef.BuildConstevalBlockDeclaration(Loc, Call, AS);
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
                                    Generator, Tokens, Bindings, Frames,
                                    Site.LookupMark);
}

ExprResult SemaTokenInjection::BuildInjectedTokensExpr(
    const InjectionSite &Site, const TokenSequence *Tokens, SourceRange Range,
    ArrayRef<Expr *> Operands, const InjectedTokensCall &Call) {
  return InjectedTokensExpr::Create(
      getASTContext(),
      BuildInjectedTokensStmt(Site, /*Generator=*/nullptr, Tokens, Range,
                              InjectedTokensForm::Expression),
      Operands, Call);
}

//===----------------------------------------------------------------------===//
// Lookup in template code that waits (T3-DEPMAC R2)
//===----------------------------------------------------------------------===//


uint64_t SemaTokenInjection::getLookupMarkNow() {
  if (hasActiveLookupMark())
    return ActiveLookupMark;
  // Every declaration made from now on is allocated after this byte. The
  // mark is its position + 1, so that 0 means no mark and 1 (a mark read
  // from an AST file) is before every declaration of this translation unit.
  ASTContext &C = getASTContext();
  return allocationPoint(C, C.Allocate(1, alignof(Decl))) + 1;
}

/// The text of a call in the call stack of an escaped std::meta::exception,
/// \p Call ("f(arg, ...)"), with each argument longer than a few words
/// (such as the message being built, a std::string object) shown as "...".
static std::string capCallArguments(StringRef Call) {
  constexpr size_t MaxArgument = 32;
  size_t Open = Call.find('(');
  if (Open == StringRef::npos || !Call.ends_with(")"))
    return Call.str();
  std::string Out = Call.take_front(Open + 1).str();
  StringRef Args = Call.drop_front(Open + 1).drop_back();
  unsigned Depth = 0;
  char Quote = 0;
  size_t Start = 0;
  auto Flush = [&](size_t End) {
    StringRef Arg = Args.slice(Start, End).trim();
    if (Start)
      Out += ", ";
    Out += Arg.size() > MaxArgument ? StringRef("...") : Arg;
  };
  for (size_t I = 0, N = Args.size(); I != N; ++I) {
    char C = Args[I];
    if (Quote) {
      if (C == '\\')
        ++I;
      else if (C == Quote)
        Quote = 0;
    } else if (C == '"' || C == '\'') {
      Quote = C;
    } else if (C == '(' || C == '[' || C == '{' || C == '<') {
      ++Depth;
    } else if ((C == ')' || C == ']' || C == '}' || C == '>') && Depth) {
      --Depth;
    } else if (C == ',' && !Depth) {
      Flush(I);
      Start = I + 1;
    }
  }
  if (!Args.trim().empty())
    Flush(Args.size());
  return Out + ")";
}

bool SemaTokenInjection::diagnoseEscapedMetaException(
    ArrayRef<PartialDiagnosticAt> Notes, SourceLocation Fallback) {
  const auto *It = llvm::find_if(Notes, [](const PartialDiagnosticAt &N) {
    return N.second.getDiagID() == diag::note_ti_uncaught_meta_exception;
  });
  if (It == Notes.end())
    return false;
  const DiagnosticStorage *St = It->second.getStorage();
  if (St->NumDiagArgs < 3 ||
      St->DiagArgumentsKind[1] != DiagnosticsEngine::ak_std_string)
    return false;
  // The entity the exception carries; one declared in a system header (the
  // library function that threw, such as std::meta::__token_error) says
  // nothing about the code being compiled: the fallback.
  SourceManager &SM = SemaRef.getSourceManager();
  SourceLocation From = SourceLocation::getFromRawEncoding(
      static_cast<SourceLocation::UIntTy>(St->DiagArgumentsVal[2]));
  bool HasFrom =
      From.isValid() && !SM.isInSystemHeader(SM.getExpansionLoc(From));
  SemaRef.Diag(HasFrom ? From : Fallback,
               diag::err_ti_meta_exception_escaped)
      << St->DiagArgumentsStr[1];
  // The call stack: each call at its caret only, its long arguments capped
  // (the message it was building is the error above).
  for (const PartialDiagnosticAt &N : Notes) {
    if (&N == It)
      continue;
    const DiagnosticStorage *NS = N.second.getStorage();
    if (N.second.getDiagID() == diag::note_constexpr_call_here && NS &&
        NS->NumDiagArgs == 1 &&
        NS->DiagArgumentsKind[0] == DiagnosticsEngine::ak_std_string) {
      SemaRef.Diag(N.first, diag::note_constexpr_call_here)
          << capCallArguments(NS->DiagArgumentsStr[0]);
      continue;
    }
    SemaRef.Diag(N.first, N.second);
  }
  return true;
}

void SemaTokenInjection::noteTemplatedClassEnd(const CXXRecordDecl *RD) {
  if (!RD->isDependentContext())
    return;
  ASTContext &C = getASTContext();
  if (int64_t At = allocationPoint(C, C.Allocate(1, alignof(Decl))); At >= 0)
    TemplatedClassEnds[RD] = At + 1;
}

InjectionSite SemaTokenInjection::captureWaitingSite(Scope *S,
                                                     DeclContext *Context,
                                                     unsigned TemplateDepth,
                                                     SourceLocation Loc) {
  InjectionSite Site = InjectionSite::capture(S, Context, TemplateDepth, Loc);
  Site.LookupMark = getLookupMarkNow();
  return Site;
}

SemaTokenInjection::LookupMarkScope::LookupMarkScope(SemaTokenInjection &TI,
                                                     uint64_t Mark)
    : TI(TI), SavedMark(TI.ActiveLookupMark),
      SavedLevel(TI.LookupMarkLevel), SavedStart(TI.LookupMarkStart) {
  TI.ActiveLookupMark = Mark;
  TI.LookupMarkLevel = TI.SemaRef.CodeSynthesisContexts.size();
  if (Mark) {
    ASTContext &C = TI.getASTContext();
    TI.LookupMarkStart = allocationPoint(C, C.Allocate(1, alignof(Decl)));
  }
}

SemaTokenInjection::LookupMarkScope::~LookupMarkScope() {
  TI.ActiveLookupMark = SavedMark;
  TI.LookupMarkLevel = SavedLevel;
  TI.LookupMarkStart = SavedStart;
}

bool SemaTokenInjection::hasActiveLookupMark() const {
  return ActiveLookupMark &&
         SemaRef.CodeSynthesisContexts.size() == LookupMarkLevel;
}

namespace {
/// The template parameter that a type or an expression names, if any.
class NamedParameterFinder : public RecursiveASTVisitor<NamedParameterFinder> {
public:
  const NamedDecl *Param = nullptr;
  bool VisitTemplateTypeParmType(TemplateTypeParmType *T) {
    Param = T->getDecl();
    return !Param;
  }
  bool VisitDeclRefExpr(DeclRefExpr *E) {
    if (E->getDecl()->isTemplateParameter())
      Param = E->getDecl();
    return !Param;
  }
  bool VisitTemplateSpecializationType(TemplateSpecializationType *T) {
    if (TemplateDecl *TD = T->getTemplateName().getAsTemplateDecl())
      if (TD->isTemplateParameter())
        Param = TD;
    return !Param;
  }
};

/// The first expression, variable or type of a statement, in the order of
/// the source, that depends on a template parameter.
class FirstDependenceFinder
    : public RecursiveASTVisitor<FirstDependenceFinder> {
  using Base = RecursiveASTVisitor<FirstDependenceFinder>;

public:
  bool Found = false;
  SourceRange Range;
  const NamedDecl *Param = nullptr;

  bool TraverseStmt(Stmt *S) {
    auto *E = dyn_cast_or_null<Expr>(S);
    if (!E || !E->isInstantiationDependent())
      return Base::TraverseStmt(S);
    Found = true;
    Range = E->getSourceRange();
    NamedParameterFinder P;
    P.TraverseStmt(E);
    Param = P.Param;
    return false;
  }
  bool VisitValueDecl(ValueDecl *D) {
    if (D->getType().isNull() || !D->getType()->isInstantiationDependentType())
      return true;
    Found = true;
    Range = D->getSourceRange();
    NamedParameterFinder P;
    P.TraverseType(D->getType());
    Param = P.Param;
    return false;
  }
  bool VisitTypeLoc(TypeLoc TL) {
    if (!TL.getType()->isInstantiationDependentType())
      return true;
    Found = true;
    Range = TL.getSourceRange();
    NamedParameterFinder P;
    P.TraverseType(TL.getType());
    Param = P.Param;
    return false;
  }
};
} // namespace

bool SemaTokenInjection::diagnoseDependentDefinitionBlock(const Expr *Call) {
  // The call of the block: its lambda is the object of the call, or the
  // callee names the call operator of a static lambda.
  const LambdaExpr *Lambda = nullptr;
  SmallVector<const Stmt *, 8> Work{Call};
  while (!Lambda && !Work.empty()) {
    const Stmt *S = Work.pop_back_val();
    if (!S)
      continue;
    if ((Lambda = dyn_cast<LambdaExpr>(S)))
      break;
    Work.append(S->child_begin(), S->child_end());
  }
  if (!Lambda)
    return false;
  FirstDependenceFinder F;
  F.TraverseStmt(const_cast<Stmt *>(Lambda->getBody()));
  if (!F.Found)
    return false;
  if (F.Param && F.Param->getIdentifier())
    Diag(F.Range.getBegin(), diag::err_ti_paren_block_dependent)
        << 0 << F.Param << F.Range;
  else
    Diag(F.Range.getBegin(), diag::err_ti_paren_block_dependent)
        << 1 << 0 << F.Range;
  return true;
}

SemaTokenInjection::OperatorDefinitionScope::OperatorDefinitionScope(
    SemaTokenInjection &TI, const Expr *Pattern)
    : TI(TI), SavedMark(TI.OperatorDefinitionMark),
      SavedLevel(TI.OperatorDefinitionLevel),
      SavedStart(TI.OperatorDefinitionStart) {
  // Nothing to order before an operator macro is declared.
  if (!TI.OperatorMacros)
    return;
  TI.OperatorDefinitionLevel = TI.SemaRef.CodeSynthesisContexts.size();
  if (TI.hasActiveLookupMark()) {
    // Template code parsed at this instantiation: its expressions are made
    // now; the definition is where the tokens started to wait.
    TI.OperatorDefinitionMark = TI.ActiveLookupMark;
    TI.OperatorDefinitionStart = TI.LookupMarkStart;
    return;
  }
  int64_t At = allocationPoint(TI.getASTContext(), Pattern);
  TI.OperatorDefinitionMark = At >= 0 ? At + 1 : 0;
  TI.OperatorDefinitionStart = -1;
}

SemaTokenInjection::OperatorDefinitionScope::~OperatorDefinitionScope() {
  TI.OperatorDefinitionMark = SavedMark;
  TI.OperatorDefinitionLevel = SavedLevel;
  TI.OperatorDefinitionStart = SavedStart;
}

uint64_t SemaTokenInjection::getOperatorDefinitionMark() const {
  return SemaRef.CodeSynthesisContexts.size() == OperatorDefinitionLevel
             ? OperatorDefinitionMark
             : 0;
}

bool SemaTokenInjection::isDeclaredAtOperatorDefinition(
    const FunctionDecl *FD, uint64_t Mark) const {
  // A specialization and a member or friend of one are made when they are
  // needed: what was declared is what they were instantiated from.
  const FunctionDecl *Pattern =
      FD->getTemplateInstantiationPattern(/*ForDefinition=*/false);
  if (!Pattern && FD->getTemplatedKind() == FunctionDecl::TK_DependentNonTemplate)
    Pattern = FD->getInstantiatedFromDecl();
  if (!Pattern)
    Pattern = FD;
  const ASTContext &C = getASTContext();
  int64_t Before = static_cast<int64_t>(Mark) - 1;
  for (const FunctionDecl *R : Pattern->redecls()) {
    if (R->isImplicit() || R->isFromASTFile())
      return true;
    int64_t At = allocationPoint(C, R);
    if (At < Before ||
        (OperatorDefinitionStart >= 0 && At >= OperatorDefinitionStart))
      return true;
  }
  return false;
}

bool SemaTokenInjection::isVisibleAtLookupMarkSlow(const NamedDecl *D) const {
  // Class and block scopes are not limited (block scope is rebuilt from the
  // names recorded at the site).
  if (!hasActiveLookupMark() ||
      !D->getDeclContext()->getRedeclContext()->isFileContext())
    return true;
  const ASTContext &C = getASTContext();
  int64_t Mark = static_cast<int64_t>(ActiveLookupMark) - 1;
  for (const Decl *R : D->redecls()) {
    // Builtins are declared before everything (Clang declares them when
    // they are first looked up), and so are the other implicit declarations
    // of namespaces, except the shadows of a using-declaration (implicit, but
    // made where the using-declaration is written). An entity of an AST
    // file: GCC decides by the position of the import; Clang finds it
    // (imports precede the templates that use them).
    if ((R->isImplicit() && !isa<UsingShadowDecl>(R)) || R->isFromASTFile())
      return true;
    // A friend or block-scope declaration does not make the name visible
    // to ordinary lookup.
    if (R->getFriendObjectKind() != Decl::FOK_None || R->isLocalExternDecl())
      continue;
    // Before the mark; or made by the code parsed under it (a class
    // declared by an elaborated-type-specifier of a member parsed at the
    // instantiation).
    int64_t At = allocationPoint(C, R);
    if (At < Mark || (LookupMarkStart >= 0 && At >= LookupMarkStart))
      return true;
  }
  return false;
}

//===----------------------------------------------------------------------===//
// Template code parsed at an instantiation (T3-DEPMAC)
//===----------------------------------------------------------------------===//

ExprResult SemaTokenInjection::parseTemplateCode(
    const InjectedTokensStmt *S, const InjectedTokensExpr *E,
    const InjectionSite &Site, const MultiLevelTemplateArgumentList &Args,
    llvm::function_ref<void(ArrayRef<Stmt *>)> Substitute) {
  Sema &SR = SemaRef;
  sema::TokenInjectionHandler *H =
      requireTokenInjectionHandler(S->getBeginLoc());
  if (!H)
    return ExprError();
  TemplateCodeParse State{&Args,
                          Site.Context,
                          SR.CurContext,
                          SR.CurrentInstantiationScope,
                          SR.ArgPackSubstIndex,
                          SR.CXXThisTypeOverride,
                          InnermostTemplateCode};
  InnermostTemplateCode = &State;
  // Names are looked up as of the point where the tokens started to wait
  // (R2), also in the substitution of each statement.
  LookupMarkScope Mark(*this, Site.LookupMark);
  ExprResult Result;
  {
    // The code of the pattern: its context, a function scope of its own
    // (what the statements record about the function is the pattern's; the
    // substitution records it for the instantiation; a lambda's is rebuilt
    // from its call operator), no pack element.
      sema::FunctionScopeInfo *Outer =
        SR.FunctionScopes.empty() ? nullptr : SR.getCurFunction();
    Sema::ContextRAII InPattern(SR, Site.Context);
    Sema::ArgPackSubstIndexRAII NoElement(SR, std::nullopt);
    // A default member initializer: 'this' of the pattern class.
    auto *Class = dyn_cast<CXXRecordDecl>(Site.Context);
    Sema::CXXThisScopeRAII This(
        SR, Class,
        State.ThisType.isNull()
            ? Qualifiers()
            : State.ThisType->getPointeeType().getQualifiers(),
        Class && !State.ThisType.isNull());
    bool InFunction = Site.Context->isFunctionOrMethod();
    if (isLambdaCallOperator(Site.Context))
      SR.RebuildLambdaScopeInfo(cast<CXXMethodDecl>(Site.Context));
    else if (InFunction)
      SR.PushFunctionScope();
    // The switch statements around the tokens: labels parsed in them belong
    // to a switch statement of their own, which is dropped (the
    // substitution adds them to the switch statement being instantiated).
    if (InFunction && Outer)
      for (const sema::FunctionScopeInfo::SwitchInfo &SI :
           Outer->SwitchStack) {
        sema::FunctionScopeInfo::SwitchInfo Own(
            SwitchStmt::Create(SR.Context, /*Init=*/nullptr, /*Var=*/nullptr,
                               SI.getPointer()->getCond(), SourceLocation(),
                               SourceLocation()),
            Site.Context);
        Own.setInt(SI.getInt());
        SR.getCurFunction()->SwitchStack.push_back(Own);
      }
    SourceRange Range(S->getBeginLoc(), S->getEndLoc());
    if (E) {
      Result = H->InjectExpressionAtInstantiation(S->getTokens(), Range, Site);
    } else {
      // Each statement is substituted as soon as it is parsed, in Sema's
      // state at the instantiation: the function scope of the instantiation
      // (the scratch one of the pattern is set aside), its context, 'this'
      // and pack element. The locals it declares are then instantiated, so
      // that the macro calls of the next statement can be decided with them
      // (substituteKnown); GCC uses stand-in declarations instead.
      AccessSpecifier Access = AS_none;
      H->InjectAtInstantiation(
          /*Target=*/nullptr, S->getTokens(), Range, Site, Access,
          [&](ArrayRef<Stmt *> Pattern) {
            sema::FunctionScopeInfo *PatternScope =
                SR.FunctionScopes.pop_back_val();
            {
              Sema::ContextRAII AtInstantiation(SR, State.Instantiation,
                                                /*NewThisContext=*/false);
              QualType SavedThis =
                  std::exchange(SR.CXXThisTypeOverride, State.ThisType);
              Sema::ArgPackSubstIndexRAII Element(SR, State.PackIndex);
              Substitute(Pattern);
              SR.CXXThisTypeOverride = SavedThis;
            }
            SR.FunctionScopes.push_back(PatternScope);
          });
    }
    if (InFunction)
      SR.PopFunctionScopeInfo();
  }
  InnermostTemplateCode = State.Prev;
  return Result;
}

void SemaTokenInjection::ParseTemplateCodeAtInstantiation(
    const InjectedTokensStmt *S, const InjectionSite &Site,
    const MultiLevelTemplateArgumentList &Args,
    llvm::function_ref<void(ArrayRef<Stmt *>)> Substitute) {
  parseTemplateCode(S, /*E=*/nullptr, Site, Args, Substitute);
}

ExprResult SemaTokenInjection::ParseTemplateCodeAtInstantiation(
    const InjectedTokensExpr *E, const InjectionSite &Site,
    const MultiLevelTemplateArgumentList &Args) {
  return parseTemplateCode(E->getPlaceholder(), E, Site, Args,
                           /*Substitute=*/nullptr);
}

bool SemaTokenInjection::isKnownTypeName(const CXXScopeSpec &SS,
                                         const IdentifierInfo &II,
                                         SourceLocation NameLoc) {
  CXXScopeSpec Known(SS);
  if (!substituteKnown(Known))
    return false;
  bool IsType = false;
  withKnownArguments([&] {
    DeclContext *DC = SemaRef.computeDeclContext(Known);
    if (!DC || SemaRef.RequireCompleteDeclContext(Known, DC))
      return false;
    LookupResult R(SemaRef, &II, NameLoc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    SemaRef.LookupQualifiedName(R, DC);
    IsType = R.getAsSingle<TypeDecl>();
    return true;
  });
  return IsType;
}

bool SemaTokenInjection::isParsingTemplateCode() const {
  const TemplateCodeParse *T = InnermostTemplateCode;
  return T && SemaRef.CurrentInstantiationScope == T->Locals &&
         T->Pattern->Encloses(SemaRef.CurContext);
}

namespace {
/// Whether template code can be substituted now: the locals of the pattern
/// it names (variables, local classes and type aliases) are instantiated.
/// (A local class instantiated on demand before its declaration statement
/// would be instantiated twice.)
class KnownChecker : public RecursiveASTVisitor<KnownChecker> {
public:
  explicit KnownChecker(LocalInstantiationScope *Locals) : Locals(Locals) {}
  bool Known = true;

  bool VisitDeclRefExpr(DeclRefExpr *E) {
    if (isa<VarDecl, BindingDecl>(E->getDecl()))
      check(E->getDecl());
    return Known;
  }
  bool VisitTagType(TagType *T) {
    check(T->getDecl());
    return Known;
  }
  bool VisitTypedefType(TypedefType *T) {
    check(T->getDecl());
    return Known;
  }

private:
  void check(const Decl *D) {
    const DeclContext *DC = D->getDeclContext();
    if (DC->isFunctionOrMethod() && DC->isDependentContext() &&
        !(Locals && Locals->getInstantiationOfIfExists(D)))
      Known = false;
  }
  LocalInstantiationScope *Locals;
};
} // namespace

/// Whether \p E can be substituted with what is known: the packs it names
/// are expanded in it (\p Expands) or their element is known, and the
/// locals it names are instantiated.
static bool isKnown(const Expr *E, bool Expands, UnsignedOrNone PackIndex,
                    LocalInstantiationScope *Locals) {
  if (!Expands && E->containsUnexpandedParameterPack() && !PackIndex)
    return false;
  KnownChecker C(Locals);
  C.TraverseStmt(const_cast<Expr *>(E));
  return C.Known;
}

bool SemaTokenInjection::withKnownArguments(llvm::function_ref<bool()> Subst,
                                            bool Evaluated) {
  Sema &SR = SemaRef;
  TemplateCodeParse *T = InnermostTemplateCode;
  Sema::ContextRAII AtInstantiation(SR, T->Instantiation,
                                    /*NewThisContext=*/false);
  QualType SavedThis = std::exchange(SR.CXXThisTypeOverride, T->ThisType);
  Sema::ArgPackSubstIndexRAII Element(SR, T->PackIndex);
  EnterExpressionEvaluationContext Unevaluated(
      SR, Evaluated ? Sema::ExpressionEvaluationContext::PotentiallyEvaluated
                    : Sema::ExpressionEvaluationContext::Unevaluated);
  Sema::SFINAETrap Trap(SR);
  bool Done = Subst() && !Trap.hasErrorOccurred();
  SR.CXXThisTypeOverride = SavedThis;
  return Done;
}

Expr *SemaTokenInjection::substituteKnown(Expr *E) {
  if (!isParsingTemplateCode() ||
      !isKnown(E, /*Expands=*/false, InnermostTemplateCode->PackIndex,
               InnermostTemplateCode->Locals))
    return nullptr;
  ExprResult R;
  if (!withKnownArguments([&] {
        R = SemaRef.SubstExpr(E, *InnermostTemplateCode->Args);
        return R.isUsable() && !R.get()->isTypeDependent();
      }))
    return nullptr;
  return R.get();
}

Decl *SemaTokenInjection::buildKnownConstevalBlock(SourceLocation Loc,
                                                   Expr *Call,
                                                   AccessSpecifier AS) {
  if (!isParsingTemplateCode())
    return nullptr;
  SmallVector<Expr *, 1> Out;
  if (!substituteKnown(Call, Out, /*Evaluated=*/true))
    return nullptr;
  TemplateCodeParse *T = InnermostTemplateCode;
  Sema::ContextRAII AtInstantiation(SemaRef, T->Instantiation,
                                    /*NewThisContext=*/false);
  QualType SavedThis = std::exchange(SemaRef.CXXThisTypeOverride, T->ThisType);
  Sema::ArgPackSubstIndexRAII Element(SemaRef, T->PackIndex);
  EnterExpressionEvaluationContext Evaluated(
      SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  Decl *D = SemaRef.BuildConstevalBlockDeclaration(Loc, Out.front(), AS);
  SemaRef.CXXThisTypeOverride = SavedThis;
  return D;
}

bool SemaTokenInjection::substituteKnown(ArrayRef<Expr *> Exprs,
                                         SmallVectorImpl<Expr *> &Out,
                                         bool Evaluated) {
  if (!isParsingTemplateCode())
    return false;
  for (const Expr *E : Exprs)
    if (!isKnown(E, isa<PackExpansionExpr>(E),
                 InnermostTemplateCode->PackIndex,
                 InnermostTemplateCode->Locals))
      return false;
  SmallVector<Expr *, 4> Result;
  if (!withKnownArguments([&] {
        return !SemaRef.SubstExprs(Exprs, /*IsCall=*/true,
                                   *InnermostTemplateCode->Args, Result) &&
               llvm::none_of(Result, [](const Expr *E) {
                 return E->isTypeDependent();
               });
      }, Evaluated))
    return false;
  Out.assign(Result.begin(), Result.end());
  return true;
}

bool SemaTokenInjection::substituteKnown(CXXScopeSpec &SS) {
  if (!isParsingTemplateCode())
    return false;
  KnownChecker C(InnermostTemplateCode->Locals);
  C.TraverseNestedNameSpecifierLoc(SS.getWithLocInContext(getASTContext()));
  if (!C.Known)
    return false;
  NestedNameSpecifierLoc Result;
  if (!withKnownArguments([&] {
        Result = SemaRef.SubstNestedNameSpecifierLoc(
            SS.getWithLocInContext(getASTContext()),
            *InnermostTemplateCode->Args);
        return bool(Result) && !Result.getNestedNameSpecifier().isDependent();
      }))
    return false;
  SS.Adopt(Result);
  return true;
}

bool SemaTokenInjection::substituteKnown(const TemplateArgumentListInfo &In,
                                         TemplateArgumentListInfo &Out) {
  if (!isParsingTemplateCode())
    return false;
  TemplateArgumentListInfo Result(In.getLAngleLoc(), In.getRAngleLoc());
  if (!withKnownArguments([&] {
        return !SemaRef.SubstTemplateArguments(
                   In.arguments(), *InnermostTemplateCode->Args, Result) &&
               llvm::none_of(Result.arguments(),
                             [](const TemplateArgumentLoc &A) {
                               return A.getArgument()
                                   .isInstantiationDependent();
                             });
      }))
    return false;
  Out = std::move(Result);
  return true;
}

void SemaTokenInjection::selectKnownOperator(Expr *E) {
  // The substitution rebuilds the operator expression: an operator macro
  // chosen for it is recorded by diagnoseMacroUse in the innermost
  // OperatorMacroScope (the rebuilt expression itself is not used). Its
  // operands were built before it, where their own operators selected no
  // macro, unless the substitution expands a pack expansion or a fold in
  // them: an operator macro that an operand selects then (T2-OPER-TMPL-PACK)
  // leaves the operator undecided; the substitution of the template code
  // expands both (substituteOperator). Otherwise any operator macro
  // selected here is its own. (The rebuilt expression does not always keep
  // the location of the operator: a[i] keeps no location of its '['.)
  OperatorMacroScope *Scope = InnermostOperatorMacro;
  if (!Scope || Scope->Selected)
    return;
  SourceLocation OpLoc = std::exchange(Scope->OpLoc, SourceLocation());
  // The operands: the callee and the argument list of a call, the children
  // of the other operator expressions.
  auto OperandSelects = [&](ArrayRef<Expr *> Operands) {
    SmallVector<Expr *, 4> Known;
    if (llvm::any_of(Operands,
                     [](const Expr *O) { return O->isTypeDependent(); }))
      substituteKnown(Operands, Known);
    return Scope->Selected != nullptr;
  };
  SmallVector<Expr *, 4> Operands;
  if (auto *Call = dyn_cast<CallExpr>(E);
      Call && !isa<CXXOperatorCallExpr>(E)) {
    Operands.push_back(Call->getCallee());
    if (!OperandSelects(Operands))
      OperandSelects(ArrayRef<Expr *>(Call->getArgs(), Call->getNumArgs()));
  } else {
    for (Stmt *Child : E->children())
      if (auto *Operand = dyn_cast_or_null<Expr>(Child))
        Operands.push_back(Operand);
    OperandSelects(Operands);
  }
  if (Scope->Selected) {
    Scope->Selected = nullptr;
    Scope->OpLoc = OpLoc;
    return;
  }
  substituteKnown(E);
  Scope->OpLoc = OpLoc;
}

namespace {
/// The outermost type-dependent operator expressions of a block-level
/// statement, outside of nested blocks and lambda bodies (they have marks of
/// their own); an operator macro can be selected for them at an
/// instantiation (T2-OPER-TMPL).
class DependentOperatorFinder
    : public RecursiveASTVisitor<DependentOperatorFinder> {
public:
  /// \p Sites: collect the sites (else only whether there is one) and the
  /// 'if constexpr' statements in \p ConstexprIfs, whose branches are not
  /// searched: only the branch that an instantiation keeps is substituted.
  explicit DependentOperatorFinder(SmallVectorImpl<Expr *> *Sites,
                                   SmallVectorImpl<IfStmt *> *ConstexprIfs =
                                       nullptr)
      : Sites(Sites), ConstexprIfs(ConstexprIfs) {}
  bool Found = false;

  bool TraverseIfStmt(IfStmt *S) {
    if (!S->isConstexpr() || !ConstexprIfs)
      return RecursiveASTVisitor::TraverseIfStmt(S);
    if (!TraverseStmt(S->getInit()) ||
        !TraverseStmt(S->getConditionVariableDeclStmt()) ||
        !TraverseStmt(S->getCond()))
      return false;
    ConstexprIfs->push_back(S);
    return true;
  }
  // Satisfied or not as the instantiation decides; never probed.
  bool TraverseRequiresExpr(RequiresExpr *) { return true; }

  bool TraverseStmt(Stmt *S) {
    if (auto *E = dyn_cast_or_null<Expr>(S); E && isSite(E)) {
      Found = true;
      if (Sites)
        Sites->push_back(E);
      return Sites != nullptr;
    }
    return RecursiveASTVisitor::TraverseStmt(S);
  }
  bool TraverseCompoundStmt(CompoundStmt *) { return true; }
  bool TraverseLambdaExpr(LambdaExpr *) { return true; }
  bool TraverseStmtExpr(StmtExpr *) { return true; }
  bool TraverseInjectedTokensStmt(InjectedTokensStmt *) { return true; }
  bool TraverseInjectedTokensExpr(InjectedTokensExpr *) { return true; }

private:
  static bool isSite(const Expr *E) {
    if (!E->isTypeDependent())
      return false;
    if (const auto *BO = dyn_cast<BinaryOperator>(E))
      return BinaryOperator::getOverloadedOperator(BO->getOpcode()) !=
                 OO_None &&
             (BO->getLHS()->isTypeDependent() ||
              BO->getRHS()->isTypeDependent());
    if (const auto *UO = dyn_cast<UnaryOperator>(E))
      return UnaryOperator::getOverloadedOperator(UO->getOpcode()) !=
                 OO_None &&
             UO->getSubExpr()->isTypeDependent();
    // a(...) with a variable a of a dependent type; a call of a function
    // found by name (qualified or not, a member function included) is not
    // an operator.
    if (const auto *CE = dyn_cast<CallExpr>(E);
        CE && !isa<CXXOperatorCallExpr>(E)) {
      const auto *Callee =
          dyn_cast<DeclRefExpr>(CE->getCallee()->IgnoreParenImpCasts());
      return Callee && Callee->isTypeDependent() &&
             isa<VarDecl, BindingDecl>(Callee->getDecl());
    }
    return isa<CXXOperatorCallExpr, ArraySubscriptExpr>(E);
  }
  SmallVectorImpl<Expr *> *Sites;
  SmallVectorImpl<IfStmt *> *ConstexprIfs;
};
} // namespace

bool SemaTokenInjection::hasDependentOperator(Stmt *S) {
  if (isa<CompoundStmt>(S))
    return false;
  DependentOperatorFinder F(/*Sites=*/nullptr);
  F.TraverseStmt(S);
  return F.Found;
}

bool SemaTokenInjection::selectsOperatorMacro(
    Stmt *S, const MultiLevelTemplateArgumentList &Args) {
  // Nothing can select an operator macro if none is declared.
  if (!S || isa<CompoundStmt>(S) || !OperatorMacros)
    return false;
  SmallVector<Expr *, 4> Sites;
  SmallVector<IfStmt *, 2> ConstexprIfs;
  DependentOperatorFinder F(&Sites, &ConstexprIfs);
  F.TraverseStmt(S);
  Sema &SR = SemaRef;
  // The branch of an 'if constexpr' that the instantiation keeps, if its
  // condition is known; the other one is never substituted.
  for (IfStmt *If : ConstexprIfs) {
    if (If->getInit() || If->getConditionVariable() ||
        !isKnown(If->getCond(), /*Expands=*/false, SR.ArgPackSubstIndex,
                 SR.CurrentInstantiationScope))
      continue;
    ExprResult Cond;
    {
      EnterExpressionEvaluationContext ConstantEvaluated(
          SR, Sema::ExpressionEvaluationContext::ConstantEvaluated);
      Sema::SFINAETrap Trap(SR);
      Cond = SR.SubstExpr(If->getCond(), Args);
      if (Trap.hasErrorOccurred())
        continue;
    }
    bool Value;
    if (!Cond.isUsable() || Cond.get()->isValueDependent() ||
        !Cond.get()->EvaluateAsBooleanCondition(Value, SR.Context))
      continue;
    if (Value ? selectsOperatorMacro(If->getThen(), Args)
              : selectsOperatorMacro(If->getElse(), Args))
      return true;
  }
  for (Expr *E : Sites) {
    if (!isKnown(E, /*Expands=*/false, SR.ArgPackSubstIndex,
                 SR.CurrentInstantiationScope))
      continue;
    OperatorMacroScope Scope(*this, /*OpLoc=*/SourceLocation());
    {
      EnterExpressionEvaluationContext Unevaluated(
          SR, Sema::ExpressionEvaluationContext::Unevaluated);
      Sema::SFINAETrap Trap(SR);
      (void)SR.SubstExpr(E, Args);
    }
    if (Scope.getSelected())
      return true;
  }
  return false;
}

SpliceSpecifier *
SemaTokenInjection::substituteKnown(const SpliceSpecifier *Splice) {
  if (Splice->isSpecialization())
    return nullptr;
  Expr *Operand = substituteKnown(Splice->getOperand());
  if (!Operand || Operand->isValueDependent())
    return nullptr;
  SpliceSpecifier *Result = nullptr;
  if (!withKnownArguments([&] {
        Result = SemaRef.Reflection().BuildSpliceSpecifier(
            Splice->getLSpliceLoc(), Operand, Splice->getRSpliceLoc(),
            /*TemplateArgs=*/nullptr);
        return Result && !Result->isDependent();
      }))
    return nullptr;
  return Result;
}

