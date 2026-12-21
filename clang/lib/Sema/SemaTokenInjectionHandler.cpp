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
// instantiation.
//
//===----------------------------------------------------------------------===//

#include "TypeLocBuilder.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/SpliceSpecifier.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Basic/DiagnosticAST.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/SemaInternal.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Template.h"
#include "clang/Sema/TemplateDeduction.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/SaveAndRestore.h"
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
// Injection at template instantiation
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
    SemaTokenInjection &TI, InjectionSite S, SmallVectorImpl<Stmt *> &Stmts,
    const MultiLevelTemplateArgumentList *CodeArgs, InjectionSite CodeSite)
    : TI(TI), Prev(TI.InnermostInstantiation), Context(TI.SemaRef.CurContext),
      Site(std::move(S)), Stmts(&Stmts), CodeArgs(CodeArgs),
      CodeSite(std::move(CodeSite)) {
  // The declarations of the statements injected here, visible to the
  // statements injected after them.
  Site->Frames.emplace_back();
  this->CodeSite.Frames.emplace_back();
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
    } else if (const auto *AD = dyn_cast<TypeAliasDecl>(D)) {
      if (TypeAliasTemplateDecl *ATD = AD->getDescribedAliasTemplate())
        Lists.push_back(ATD->getTemplateParameters());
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
  // class.
  Site.emplace(TI.makeSpecializationSite(Pattern, Context, *TemplateArgs,
                                         cast<Decl>(Context)->getLocation()));
  // Names are looked up as in any template, from the definition
  // of the template (argument-dependent lookup is not limited): the end of
  // the definition of the outermost templated class enclosing the pattern
  // (a member class of a class template sees the whole enclosing
  // definition).
  Site->LookupMark = TI.definitionMark(Pattern);
  return *Site;
}

InjectionSite SemaTokenInjection::makeSpecializationSite(
    const Decl *Pattern, DeclContext *Context,
    const MultiLevelTemplateArgumentList &Args, SourceLocation Loc) {
  InjectionSite Site;
  Site.Context = Context;
  Site.Loc = Loc;
  Site.AtInstantiation = true;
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

bool SemaTokenInjection::readsAsTemplateCode(const Decl *Pattern) const {
  SmallVector<TemplateParameterList *, 4> Lists;
  collectTemplateParameterLists(Pattern, Lists);
  return llvm::any_of(Lists, [](const TemplateParameterList *L) {
    return llvm::any_of(
        *L, [](const NamedDecl *P) { return P->isTemplateParameterPack(); });
  });
}

/// The site of code given to a specialization of \p Pattern read as template
/// code, in \p Context: the template parameters of \p Pattern and of the
/// templates enclosing it in scope.
static InjectionSite makeTemplateCodeSite(const Decl *Pattern,
                                          DeclContext *Context,
                                          SourceLocation Loc) {
  InjectionSite Site;
  Site.Context = Context;
  Site.Loc = Loc;
  SmallVector<TemplateParameterList *, 4> Lists;
  collectTemplateParameterLists(Pattern, Lists);
  Site.TemplateDepth = Lists.size();
  InjectionSite::Frame F;
  F.IsTemplateParams = true;
  for (TemplateParameterList *L : Lists)
    for (NamedDecl *P : *L)
      if (P->getDeclName())
        F.Decls.push_back(P);
  if (!F.Decls.empty())
    Site.Frames.push_back(std::move(F));
  return Site;
}

/// Adds the names \p D declares to \p Visible.
static void declareNames(const Decl *D,
                         SmallVectorImpl<const NamedDecl *> &Visible) {
  if (const auto *ND = dyn_cast<NamedDecl>(D);
      ND && ND->getDeclName() && !ND->isImplicit())
    Visible.push_back(ND);
  if (const auto *ED = dyn_cast<EnumDecl>(D); ED && !ED->isScoped())
    for (const EnumConstantDecl *EC : ED->enumerators())
      Visible.push_back(EC);
}

/// Whether \p S contains the declaration of \p Target, outside a lambda;
/// then \p Visible ends with the names visible there that \p S declares.
static bool namesVisibleAt(const Stmt *S, const VarDecl *Target,
                           SmallVectorImpl<const NamedDecl *> &Visible) {
  if (!S || isa<LambdaExpr>(S))
    return false;
  size_t Size = Visible.size();
  auto Declares = [&](const Stmt *Init) {
    if (const auto *DS = dyn_cast_or_null<DeclStmt>(Init))
      for (const Decl *D : DS->decls())
        declareNames(D, Visible);
  };
  auto Found = [&](const VarDecl *VD) {
    if (VD == Target)
      return true;
    if (VD)
      declareNames(VD, Visible);
    return false;
  };
  if (const auto *DS = dyn_cast<DeclStmt>(S)) {
    for (const Decl *D : DS->decls()) {
      if (D == Target)
        return true;
      declareNames(D, Visible);
    }
  } else if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
    for (const Stmt *Child : CS->body()) {
      if (namesVisibleAt(Child, Target, Visible))
        return true;
      if (isa<DeclStmt>(Child))
        Declares(Child);
    }
  } else if (const auto *If = dyn_cast<IfStmt>(S)) {
    if (namesVisibleAt(If->getInit(), Target, Visible))
      return true;
    Declares(If->getInit());
    if (Found(If->getConditionVariable()) ||
        namesVisibleAt(If->getThen(), Target, Visible) ||
        namesVisibleAt(If->getElse(), Target, Visible))
      return true;
  } else if (const auto *Sw = dyn_cast<SwitchStmt>(S)) {
    if (namesVisibleAt(Sw->getInit(), Target, Visible))
      return true;
    Declares(Sw->getInit());
    if (Found(Sw->getConditionVariable()) ||
        namesVisibleAt(Sw->getBody(), Target, Visible))
      return true;
  } else if (const auto *W = dyn_cast<WhileStmt>(S)) {
    if (Found(W->getConditionVariable()) ||
        namesVisibleAt(W->getBody(), Target, Visible))
      return true;
  } else if (const auto *F = dyn_cast<ForStmt>(S)) {
    if (namesVisibleAt(F->getInit(), Target, Visible))
      return true;
    Declares(F->getInit());
    if (Found(F->getConditionVariable()) ||
        namesVisibleAt(F->getBody(), Target, Visible))
      return true;
  } else if (const auto *R = dyn_cast<CXXForRangeStmt>(S)) {
    if (namesVisibleAt(R->getInit(), Target, Visible))
      return true;
    Declares(R->getInit());
    if (Found(R->getLoopVariable()) ||
        namesVisibleAt(R->getBody(), Target, Visible))
      return true;
  } else {
    for (const Stmt *Child : S->children())
      if (namesVisibleAt(Child, Target, Visible))
        return true;
  }
  Visible.resize(Size);
  return false;
}

/// The names visible at the local variable \p Var in the body of its
/// function, its parameters first.
static void localNamesVisibleAt(const VarDecl *Var,
                                SmallVectorImpl<const NamedDecl *> &Visible) {
  const Decl *Owner = Decl::castFromDeclContext(Var->getDeclContext());
  if (const FunctionDecl *FD = Owner->getAsFunction())
    for (const ParmVarDecl *P : FD->parameters())
      declareNames(P, Visible);
  namesVisibleAt(Owner->getBody(), Var, Visible);
}

void SemaTokenInjection::addLocalFrame(InjectionSite &Site,
                                       const VarDecl *Pattern, VarDecl *Inst,
                                       bool WithVariable) {
  SmallVector<const NamedDecl *, 8> Visible;
  localNamesVisibleAt(Pattern, Visible);
  InjectionSite::Frame F;
  for (const NamedDecl *D : Visible)
    if (auto *Found =
            SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(D))
      if (auto *ND = dyn_cast_if_present<NamedDecl>(
              dyn_cast_if_present<Decl *>(*Found)))
        F.Decls.push_back(ND);
  if (WithVariable)
    F.Decls.push_back(Inst);
  Site.Frames.push_back(std::move(F));
}

/// While it lives, template code of the context \p Pattern is parsed with the
/// arguments \p Args known (InnermostTemplateCode), names at namespace scope
/// looked up as of \p Mark, outside any pack element.
namespace {
/// The evaluation context of code parsed as a pattern's and then
/// substituted: the immediate invocations the parse registers are dropped,
/// and those the substitution rebuilds are evaluated, each once.
class PatternCodeEvaluation {
public:
  explicit PatternCodeEvaluation(Sema &S)
      : S(S), Context(S, S.currentEvaluationContext().Context,
                      Sema::ReuseLambdaContextDecl) {}
  ~PatternCodeEvaluation() {
    Sema::ExpressionEvaluationContextRecord &Rec = S.currentEvaluationContext();
    Rec.ImmediateInvocationCandidates.clear();
    Rec.ReferenceToConsteval.clear();
    Rec.ConstevalOnlyLeaves.clear();
  }

private:
  Sema &S;
  EnterExpressionEvaluationContext Context;
};
} // namespace

class SemaTokenInjection::TemplateCodeReadScope {
public:
  TemplateCodeReadScope(SemaTokenInjection &TI,
                        const MultiLevelTemplateArgumentList &Args,
                        DeclContext *Pattern, uint64_t Mark, bool RelaxedNames)
      : TI(TI), State{&Args,
                      Pattern,
                      TI.SemaRef.CurContext,
                      TI.SemaRef.CurrentInstantiationScope,
                      TI.SemaRef.ArgPackSubstIndex,
                      TI.SemaRef.CXXThisTypeOverride,
                      TI.InnermostTemplateCode},
        Mark(TI, Mark), NoElement(TI.SemaRef, std::nullopt) {
    State.RelaxedNames = RelaxedNames;
    TI.InnermostTemplateCode = &State;
  }
  ~TemplateCodeReadScope() { TI.InnermostTemplateCode = State.Prev; }

private:
  SemaTokenInjection &TI;
  TemplateCodeParse State;
  LookupMarkScope Mark;
  Sema::ArgPackSubstIndexRAII NoElement;
};

void SemaTokenInjection::injectStatementsAsTemplateCode(
    const TokenSequence *Seq, SourceRange Range, const InjectionSite &At,
    const MultiLevelTemplateArgumentList &Args, SmallVectorImpl<Stmt *> &Out) {
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(At.Loc);
  if (!H)
    return;
  SmallVector<Stmt *, 8> Pattern;
  {
    TemplateCodeReadScope Read(*this, Args, At.Context, At.LookupMark,
                               /*RelaxedNames=*/true);
    // The statements are the pattern's: parsed in it, in a function scope of
    // their own (the substitution records them for the instantiation).
    Sema::ContextRAII InPattern(SemaRef, At.Context);
    SemaRef.PushFunctionScope();
    PatternCodeEvaluation Evaluation(SemaRef);
    AccessSpecifier Access = AS_none;
    H->InjectAtInstantiation(
        /*Target=*/nullptr, Seq, Range, At, Access,
        [&](ArrayRef<Stmt *> St) { Pattern.append(St.begin(), St.end()); });
    SemaRef.PopFunctionScopeInfo();
  }
  for (Stmt *St : Pattern) {
    StmtResult R = SemaRef.SubstStmt(St, Args);
    if (R.isUsable())
      Out.push_back(R.get());
  }
}

bool SemaTokenInjection::parseAsTemplateCode(
    const Decl *Pattern, DeclContext *Context, InjectedPosition P,
    ArrayRef<Token> Toks, Decl *Owner,
    const MultiLevelTemplateArgumentList &Args, SourceLocation Loc,
    InjectedResult &Result) {
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(Loc);
  if (!H)
    return false;
  InjectionContext IC(makeTemplateCodeSite(Pattern, Context, Loc));
  IC.Owner = Owner;
  IC.LookupMark = definitionMark(Pattern);
  // A local variable's initializer: the names of the template visible at it.
  if (auto *Var = dyn_cast_or_null<VarDecl>(Owner);
      Var && Var->isLocalVarDecl()) {
    SmallVector<const NamedDecl *, 8> Visible;
    localNamesVisibleAt(Var, Visible);
    InjectionSite::Frame &F = IC.Frames.emplace_back();
    for (const NamedDecl *D : Visible)
      F.Decls.push_back(const_cast<NamedDecl *>(D));
  }
  TemplateCodeReadScope Read(*this, Args, Context, IC.LookupMark,
                             /*RelaxedNames=*/true);
  return H->ParseInjected(P, Toks, IC, Result);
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
  // Parsed in the function, also from a class nested in the local class,
  // instantiated while the local class is (Sema's context is that class).
  Sema::ContextRAII InFunction(SemaRef, IS->Context);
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
  if (CodeArgs && !Target)
    TI.injectStatementsAsTemplateCode(Seq, At, CodeSite, *CodeArgs, Parsed);
  else if (!Stmts && !Target && Pattern && TI.findPackName(Pattern, Seq)) {
    // Members that name a pack are template code of the class: read into a
    // copy of the pattern and instantiated.
    auto *Instantiation = cast<CXXRecordDecl>(Context);
    assert(InstantiateCopy && "a class's member walk instantiates a copy");
    if (CXXRecordDecl *Copy = TI.readMembersAsTemplateCode(
            Instantiation, Pattern, Seq, Access, *TemplateArgs, At))
      InstantiateCopy(Copy);
    return;
  } else
    H->InjectAtInstantiation(
        Target, Seq, At, S, Access,
        [&](ArrayRef<Stmt *> St) { Parsed.append(St.begin(), St.end()); });
  // An access-specifier that a consteval block of the class injects goes on
  // to the members written after it, as in a class that is not a template;
  // one that a decorator injects applies only to its tokens.
  if (Access != AtBlock && !TI.decorators().isRunningAny())
    InjectedAccess = Access;
  if (!Stmts)
    return;
  // Later injections here see the declarations of these statements (read as
  // the pattern's code too: a substitution keeps them).
  for (Stmt *St : Parsed)
    if (auto *DS = dyn_cast<DeclStmt>(St))
      for (Decl *D : DS->decls())
        if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getDeclName()) {
          Site->Frames.back().Decls.push_back(ND);
          CodeSite.Frames.back().Decls.push_back(ND);
        }
  Stmts->append(Parsed.begin(), Parsed.end());
}

void SemaTokenInjection::InstantiationScope::noteInstantiatedMember(
    Decl *Member, Decl *NewMember) {
  // A field of a copy: where its default member initializer is
  // instantiated from.
  if (auto *Field = dyn_cast_or_null<FieldDecl>(NewMember);
      Field &&
      TI.givenMembersClass(cast<CXXRecordDecl>(Member->getDeclContext())))
    TI.noteGivenFieldPattern(Field, cast<FieldDecl>(Member));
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

Decl *SemaTokenInjection::InstantiateConstevalBlock(
    SourceLocation Loc, Expr *Call, AccessSpecifier AS,
    const ConstevalBlockDecl *Pattern) {
  PatternBlocks.push_back(Pattern->getCallExpr());
  llvm::scope_exit PopPattern([&] { PatternBlocks.pop_back(); });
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

bool SemaTokenInjection::skipsBase(const CXXBaseSpecifier &Base) const {
  // Also in template code read with the arguments known: a base
  // that add_base added there depends on a template parameter as its
  // argument does.
  return (ParsesAtInstantiation || InnermostTemplateCode) &&
         Base.isTIDependentInTemplate();
}

NamedDecl *SemaTokenInjection::takeSkippedBaseMember(DeclarationName Name) {
  NamedDecl *D = SkippedBaseMember;
  if (D && D->getDeclName() == Name) {
    SkippedBaseMember = nullptr;
    return D;
  }
  // Template code read with the arguments known is looked up in the
  // pattern, whose dependent bases lookup does not look into: the member is
  // one of a base of the class being instantiated.
  if (!InnermostTemplateCode)
    return nullptr;
  NamedDecl *Found = nullptr;
  auto InBase = [&](const CXXBaseSpecifier *Base, CXXBasePath &) {
    const CXXRecordDecl *BaseRD = Base->getType()->getAsCXXRecordDecl();
    if (!BaseRD)
      return false;
    for (NamedDecl *ND : BaseRD->lookup(Name))
      if (ND->isInIdentifierNamespace(Decl::IDNS_Ordinary |
                                      Decl::IDNS_Member)) {
        Found = ND;
        return true;
      }
    return false;
  };
  for (DeclContext *DC = InnermostTemplateCode->Instantiation; DC;
       DC = DC->getParent()) {
    auto *RD = dyn_cast<CXXRecordDecl>(DC);
    CXXBasePaths Paths;
    if (RD && RD->hasDefinition() && RD->lookupInBases(InBase, Paths))
      return Found;
  }
  return nullptr;
}

/// The call in \p S (a statement of the pattern of a consteval block,
/// lambda bodies included) whose range is \p Range, if any.
static const CallExpr *findCall(const Stmt *S, SourceRange Range) {
  if (!S)
    return nullptr;
  if (const auto *CE = dyn_cast<CallExpr>(S);
      CE && CE->getSourceRange() == Range)
    return CE;
  if (const auto *L = dyn_cast<LambdaExpr>(S))
    return findCall(L->getBody(), Range);
  for (const Stmt *Child : S->children())
    if (const CallExpr *CE = findCall(Child, Range))
      return CE;
  return nullptr;
}

/// Whether \p E, in the pattern of a consteval block, depends on a template
/// parameter, also through the initializers of the local variables it reads
/// (`info b = ^^T; add_base(c, b);`).
static bool dependsInPattern(const Stmt *E,
                             llvm::SmallPtrSetImpl<const VarDecl *> &Seen) {
  if (!E)
    return false;
  if (const auto *X = dyn_cast<Expr>(E); X && X->isInstantiationDependent())
    return true;
  if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
    if (const auto *V = dyn_cast<VarDecl>(DRE->getDecl());
        V && V->isLocalVarDecl() && Seen.insert(V).second)
      return dependsInPattern(V->getInit(), Seen);
  for (const Stmt *Child : E->children())
    if (dependsInPattern(Child, Seen))
      return true;
  return false;
}

namespace {
/// What an expression in a function the block calls reads of that function:
/// the indices of its parameters, also through the initializers of its local
/// variables; Unknown when it reads a variable of another function (a
/// capture), which cannot be followed.
struct ParamReads {
  const FunctionDecl *F;
  llvm::SmallPtrSet<const VarDecl *, 8> Seen;
  SmallVector<unsigned, 4> Params;
  bool Unknown = false;

  void visit(const Stmt *E) {
    if (!E)
      return;
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
      if (const auto *V = dyn_cast<VarDecl>(DRE->getDecl());
          V && V->isLocalVarDeclOrParm() && Seen.insert(V).second) {
        if (V->getParentFunctionOrMethod() != F)
          Unknown = true;
        else if (const auto *P = dyn_cast<ParmVarDecl>(V))
          Params.push_back(P->getFunctionScopeIndex());
        else
          visit(V->getInit());
      }
    for (const Stmt *Child : E->children())
      visit(Child);
  }
};
} // namespace

bool SemaTokenInjection::hasAddedMember(const CXXRecordDecl *RD,
                                        const CXXRecordDecl *Pattern,
                                        DeclarationName Name) {
  // While the class is instantiated its members are still coming.
  if (RD->isBeingDefined())
    return !RD->lookup(Name).empty() && Pattern->lookup(Name).empty();
  auto [It, New] = AddedMemberNames.try_emplace(RD);
  if (New)
    for (const Decl *D : RD->decls())
      if (const auto *ND = dyn_cast<NamedDecl>(D);
          ND && ND->getIdentifier() &&
          !llvm::is_contained(It->second, ND->getDeclName()) &&
          Pattern->lookup(ND->getDeclName()).empty() &&
          !RD->lookup(ND->getDeclName()).empty())
        It->second.push_back(ND->getDeclName());
  return llvm::is_contained(It->second, Name);
}

const ClassTemplateSpecializationDecl *
SemaTokenInjection::addedMemberOwner(const CXXScopeSpec &SS,
                                     DeclarationName Name) {
  if (!SS.isSet() || !Name.getAsIdentifierInfo())
    return nullptr;
  const auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
      SemaRef.computeDeclContext(SS, /*EnteringContext=*/true));
  if (!Spec || !Spec->isCompleteDefinition() ||
      Spec->getSpecializationKind() == TSK_ExplicitSpecialization)
    return nullptr;
  // (A member list read for the specialization: the members are the copy's.)
  const CXXRecordDecl *Pattern = classMembersRead(Spec);
  if (!Pattern)
    Pattern = Spec->getTemplateInstantiationPattern();
  return Pattern && hasAddedMember(Spec, Pattern, Name) ? Spec : nullptr;
}

/// Whether one of the members \p Own overrides \p Bound, directly or
/// through others: a call of \p Bound then dispatches to it.
static bool overridesMethod(DeclContextLookupResult Own,
                            const CXXMethodDecl *Bound) {
  for (const NamedDecl *A : Own) {
    const auto *MD = dyn_cast<CXXMethodDecl>(A);
    if (!MD)
      continue;
    SmallVector<const CXXMethodDecl *, 4> Work{MD};
    while (!Work.empty()) {
      const CXXMethodDecl *M = Work.pop_back_val();
      if (M->getCanonicalDecl() == Bound->getCanonicalDecl())
        return true;
      Work.append(M->begin_overridden_methods(), M->end_overridden_methods());
    }
  }
  return false;
}

/// Who added the member \p Added of the specialization \p Spec of
/// \p Pattern, for warn_ti_hidden_by_added_member: 0, a decorator of the
/// class (its name in \p Decorator); 1, a consteval block of the class (of
/// the pattern, or of the member list read for this specialization); 2,
/// anything else (an on_derived hook of a base). Found from the site of the
/// injection of its tokens.
static unsigned whoAddedMember(SourceManager &SM, const NamedDecl *Added,
                               const CXXRecordDecl *Pattern,
                               const CXXRecordDecl *Spec,
                               std::string &Decorator) {
  for (SourceLocation L = Added->getLocation(); L.isMacroID();
       L = SM.getImmediateMacroCallerLoc(L)) {
    if (SM.isMacroArgExpansion(L))
      continue;
    const SrcMgr::ExpansionInfo &E =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (E.getKind() != SrcMgr::ExpansionKind::Injection)
      continue;
    SourceLocation Site = SM.getFileLoc(E.getExpansionLocStart());
    auto IsBlockAtSite = [&](const Decl *D) {
      return isa<ConstevalBlockDecl>(D) &&
             SM.getFileLoc(D->getLocation()) == Site;
    };
    if (llvm::any_of(Pattern->decls(), IsBlockAtSite) ||
        llvm::any_of(Spec->decls(), IsBlockAtSite))
      return 1;
    unsigned Who = 2;
    if (const auto *A = Pattern->getAttr<TIDecoratorsAttr>())
      for (const Expr *Dec : A->decorators())
        if (SM.getFileLoc(Dec->getBeginLoc()) == Site) {
          Who = 0;
          Decorator = TokenInjectionDump::calleeName(Dec);
        }
    return Who;
  }
  return 2;
}

void SemaTokenInjection::warnIfHiddenByAddedMember(const NamedDecl *Bound,
                                                   SourceLocation Loc) {
  Sema &SR = SemaRef;
  const DeclContext *BoundDC = Bound->getDeclContext()->getRedeclContext();
  if (!BoundDC->isRecord() && !BoundDC->isFileContext())
    return;
  // An unnamed member (an anonymous union) is not named, so not hidden.
  if (!Bound->getIdentifier())
    return;
  const auto *FD = dyn_cast_or_null<FunctionDecl>(SR.getFunctionLevelDeclContext());
  if (!FD)
    return;
  DeclarationName Name = Bound->getDeclName();
  const auto *BR = dyn_cast<CXXRecordDecl>(BoundDC);
  // The classes the name was looked up in before it was found, innermost
  // first: that of the member function being instantiated and those it is
  // nested in, up to the one whose base declares it.
  const CXXRecordDecl *Spec = nullptr, *Pattern = nullptr;
  for (const DeclContext *DC = FD->getParent(); DC->isRecord();
       DC = DC->getParent()) {
    const auto *RD = cast<CXXRecordDecl>(DC);
    if (RD == BoundDC)
      return;
    const CXXRecordDecl *P = RD->getTemplateInstantiationPattern();
    // A member of the class itself (its pattern: a partial specialization
    // too).
    if (!P || P == BoundDC)
      return;
    // A member of the class itself: of the copy of its member list read
    // for this specialization (-fexperimental-macro-support, where what a
    // block adds is a member before the bodies are read).
    if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(RD);
        CTS && BR && BR->getDescribedClassTemplate() &&
        BR->getDescribedClassTemplate()->getCanonicalDecl() ==
            CTS->getSpecializedTemplate()->getCanonicalDecl())
      return;
    if (hasAddedMember(RD, P, Name)) {
      Spec = RD;
      Pattern = P;
      break;
    }
    if (BR && RD->isDerivedFrom(BR))
      return;
  }
  if (!Spec)
    return;
  DeclContextLookupResult Own = Spec->lookup(Name);
  // A using-declaration of the bound member adds no other member.
  if (llvm::any_of(Own, [&](const NamedDecl *A) {
        return A->getUnderlyingDecl()->getCanonicalDecl() ==
               Bound->getCanonicalDecl();
      }))
    return;
  const NamedDecl *Added = Own.front();
  // A virtual function the added member overrides: the call dispatches to it.
  if (const auto *BoundMD = dyn_cast<CXXMethodDecl>(Bound);
      BoundMD && BoundMD->isVirtual() && overridesMethod(Own, BoundMD))
    return;
  std::string Decorator;
  unsigned Who =
      whoAddedMember(SR.getSourceManager(), Added, Pattern, Spec, Decorator);
  SR.Diag(Loc, diag::warn_ti_hidden_by_added_member)
      << Name.getAsString() << Bound->getQualifiedNameAsString() << Spec
      << Who << Decorator;
  SR.Diag(Added->getLocation(), diag::note_ti_added_member) << Added;
}

void SemaTokenInjection::readInjectedBody(FunctionDecl *FD) {
  // Only an injected member of a specialization has a kept body without
  // being templated (TokenInjectionParser::keepInjectedBody).
  if (FD->isTemplated() ||
      !isa<ClassTemplateSpecializationDecl>(FD->getDeclContext()))
    return;
  InjectedTokensStmt *Kept = keptTemplateBody(FD);
  if (!Kept)
    return;
  sema::TokenInjectionHandler *H =
      requireTokenInjectionHandler(FD->getLocation());
  if (!H)
    return;
  // The site of the injection, a specialization (makeSpecializationSite):
  // nothing to map; unqualified names do not find members of dependent bases.
  InjectionSite Site = keptSiteOutsideTemplates(Kept);
  Site.AtInstantiation = true;
  // Names at namespace scope as of the injection.
  LookupMarkScope Mark(*this, Site.LookupMark);
  // The function has no body while it is read (a call of itself in it is a
  // use of a function being defined).
  FD->setBody(nullptr);
  H->ReadInjectedBody(FD, Kept->getTokens()->tokens(), Site);
}

bool SemaTokenInjection::addedBaseIsDependent(
    const CXXRecordDecl *RD,
    ArrayRef<TokenInjectionSema::EvaluationCall> Calls) const {
  if (PatternBlocks.empty() || !RD->getTemplateInstantiationPattern())
    return false;
  const Expr *Block = PatternBlocks.back();
  // The arguments of the call at each level that matter, or the whole call:
  // first the base, the second argument of add_base(class, base, ...); then
  // the arguments the parameters the callee read are.
  SmallVector<unsigned, 4> Args = {1};
  bool Whole = false;
  const FunctionDecl *Callee = nullptr;
  for (const TokenInjectionSema::EvaluationCall &Call : Calls) {
    auto ArgsOf = [&](const CallExpr *CE) {
      SmallVector<const Expr *, 4> Es;
      if (Whole) {
        Es.push_back(CE);
        return Es;
      }
      // An operator call of a member function has the object first.
      unsigned Shift = isa<CXXOperatorCallExpr>(CE) && Callee &&
                               isa<CXXMethodDecl>(Callee) &&
                               cast<CXXMethodDecl>(Callee)->isInstance()
                           ? 1
                           : 0;
      for (unsigned I : Args)
        if (I + Shift < CE->getNumArgs())
          Es.push_back(CE->getArg(I + Shift));
      return Es;
    };
    // In the block: its pattern says.
    if (const CallExpr *CE = findCall(Block, Call.Range)) {
      llvm::SmallPtrSet<const VarDecl *, 8> Seen;
      return llvm::any_of(
          ArgsOf(CE), [&](const Expr *E) { return dependsInPattern(E, Seen); });
    }
    const FunctionDecl *F = Call.Function;
    const CallExpr *CE =
        F && F->getBody() ? findCall(F->getBody(), Call.Range) : nullptr;
    if (!CE)
      break;
    ParamReads Reads{F, {}, {}};
    for (const Expr *E : ArgsOf(CE))
      Reads.visit(E);
    if (Reads.Unknown)
      break;
    // A specialization of a function template: what it gives may depend on
    // its template arguments, so on the whole call of it.
    Whole = F->isTemplateInstantiation();
    if (Reads.Params.empty() && !Whole)
      return false;
    Args = std::move(Reads.Params);
    Callee = F;
  }
  return Block->isInstantiationDependent();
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
    // argument template, so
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
  InjectedTokensStmt *Placeholder =
      BuildInjectedTokensStmt(Site, /*Generator=*/nullptr, Tokens, Range,
                              InjectedTokensForm::Expression);
  // A waiting call (waitingCall) is read as the template code it is in; a
  // kept part sets its own (BuildKeptTemplateExpression).
  Placeholder->setRelaxedNames(isParsingTemplateCode() &&
                               InnermostTemplateCode->RelaxedNames);
  return InjectedTokensExpr::Create(getASTContext(), Placeholder, Operands,
                                    Call);
}

//===----------------------------------------------------------------------===//
// Lookup in template code that waits
//===----------------------------------------------------------------------===//

uint64_t SemaTokenInjection::getLookupMarkNow() {
  if (hasActiveLookupMark())
    return ActiveLookupMark;
  return makeLookupMark(0, getASTContext().getTINextDeclOrder());
}

void SemaTokenInjection::addImportedDeclOrders(
    unsigned File, ArrayRef<unsigned> Imports,
    ArrayRef<std::tuple<GlobalDeclID, uint64_t, bool>> Entries) {
  FileImports[File].assign(Imports.begin(), Imports.end());
  for (const auto &[ID, N, ClassEnd] : Entries)
    (ClassEnd ? ImportedClassEnds : ImportedDeclOrders)[ID.getRawValue()] = N;
}

void SemaTokenInjection::forEachTemplatedClassEnd(
    llvm::function_ref<void(const Decl *, uint64_t)> F) const {
  for (const auto &[D, Mark] : TemplatedClassEnds)
    F(D, Mark);
}

std::pair<unsigned, uint64_t>
SemaTokenInjection::declOrder(const Decl *D) const {
  if (!D->isFromASTFile())
    return {0, getASTContext().getTIDeclOrder(D)};
  GlobalDeclID ID = D->getGlobalID();
  return {ID.getModuleFileIndex(), ImportedDeclOrders.lookup(ID.getRawValue())};
}

bool SemaTokenInjection::isBeforeMark(std::pair<unsigned, uint64_t> At,
                                      uint64_t Mark) const {
  unsigned MarkFile = Mark >> 48;
  uint64_t MarkOrder = Mark & ((uint64_t(1) << 48) - 1);
  if (At.first == MarkFile)
    return At.second < MarkOrder;
  // A declaration of this translation unit comes after an AST file's mark;
  // one of an AST file before this translation unit's mark, and before the
  // mark of a file that imports it.
  if (At.first == 0)
    return false;
  if (MarkFile == 0)
    return true;
  auto It = FileImports.find(MarkFile);
  return It != FileImports.end() && llvm::is_contained(It->second, At.first);
}

uint64_t SemaTokenInjection::markAfter(const Decl *D) const {
  for (;;) {
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      if (const FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate())
        D = FTD;
    if (const auto *RD = dyn_cast<CXXRecordDecl>(D))
      if (const ClassTemplateDecl *CTD = RD->getDescribedClassTemplate())
        D = CTD;
    if (const auto *VD = dyn_cast<VarDecl>(D))
      if (const VarTemplateDecl *VTD = VD->getDescribedVarTemplate())
        D = VTD;
    const DeclContext *DC = D->getLexicalDeclContext();
    if (!DC || DC->getRedeclContext()->isFileContext())
      break;
    D = cast<Decl>(DC);
  }
  auto [File, Order] = declOrder(D);
  return makeLookupMark(File, Order + 1);
}

uint64_t SemaTokenInjection::definitionMark(const Decl *Pattern) const {
  uint64_t End = 0;
  for (const Decl *D = Pattern;;) {
    if (!D->isFromASTFile()) {
      if (auto It = TemplatedClassEnds.find(D); It != TemplatedClassEnds.end())
        End = std::max(End, It->second);
    } else if (uint64_t N = ImportedClassEnds.lookup(
                   D->getGlobalID().getRawValue())) {
      End = std::max(End,
                     makeLookupMark(D->getGlobalID().getModuleFileIndex(), N));
    }
    const auto *Parent = dyn_cast<CXXRecordDecl>(D->getDeclContext());
    if (!Parent)
      break;
    D = Parent;
  }
  return End ? End : markAfter(Pattern);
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
    ArrayRef<PartialDiagnosticAt> Notes, SourceLocation Fallback, bool AtCall) {
  const auto *It = llvm::find_if(Notes, [](const PartialDiagnosticAt &N) {
    return N.second.getDiagID() == diag::note_ti_uncaught_meta_exception;
  });
  if (It == Notes.end())
    return false;
  const DiagnosticStorage *St = It->second.getStorage();
  if (St->NumDiagArgs < 5 ||
      St->DiagArgumentsKind[1] != DiagnosticsEngine::ak_std_string ||
      St->DiagArgumentsKind[2] != DiagnosticsEngine::ak_nameddecl)
    return false;
  // The error is at the place its where() names, a note at the
  // entity its from() names. A place in a system header (a library function
  // that threw, such as std::meta::__token_error, or a where() it left at
  // its own throw) says nothing about the code being compiled: the entity,
  // then the fallback.
  SourceManager &SM = SemaRef.getSourceManager();
  auto InUserCode = [&](SourceLocation L) {
    return L.isValid() && !SM.isInSystemHeader(SM.getExpansionLoc(L));
  };
  const auto *From =
      reinterpret_cast<const NamedDecl *>(St->DiagArgumentsVal[2]);
  SourceLocation FromLoc = From ? From->getLocation() : SourceLocation();
  SourceLocation Where = SourceLocation::getFromRawEncoding(
      static_cast<SourceLocation::UIntTy>(St->DiagArgumentsVal[3]));
  // where() is rebuilt from its file, line and column; when they are those
  // of the from() entity (source_location_of(from())), the place is the
  // entity's own location, with its expansion (an injected member: the
  // levels of its injection), and no note repeats it. Those of another
  // entity in an expansion that source_location_of gave: that entity's
  // location (the latest one there).
  bool AtFrom = false;
  if (Where.isValid() && InUserCode(FromLoc)) {
    PresumedLoc W = SM.getPresumedLoc(Where), F = SM.getPresumedLoc(FromLoc);
    if (W.isValid() && F.isValid() && W.getLine() == F.getLine() &&
        W.getColumn() == F.getColumn() &&
        StringRef(W.getFilename()) == F.getFilename()) {
      Where = FromLoc;
      AtFrom = true;
    }
  }
  if (!AtFrom && Where.isValid())
    if (auto Known = ExpansionLocationsOf.find(Where);
        Known != ExpansionLocationsOf.end())
      Where = Known->second;
  // The user's call that reached the library: the innermost call in user
  // code.
  SourceLocation UserCall = Fallback;
  for (const PartialDiagnosticAt &N : Notes)
    if (N.second.getDiagID() == diag::note_constexpr_call_here &&
        InUserCode(N.first)) {
      UserCall = N.first;
      break;
    }
  // A macro's exception with the default where(): at the call, a note at
  // the throw.
  bool ThrowNote = AtCall && St->DiagArgumentsVal[4];
  SourceLocation At = ThrowNote             ? Fallback
                      : InUserCode(Where)   ? Where
                      : InUserCode(FromLoc) ? FromLoc
                                            : UserCall;
  if (reportedBefore(Fallback, It->first))
    return true;
  SemaRef.Diag(At, diag::err_ti_meta_exception_escaped)
      << St->DiagArgumentsStr[1];
  if (ThrowNote && InUserCode(It->first))
    SemaRef.Diag(It->first, diag::note_ti_meta_exception_thrown);
  if (InUserCode(FromLoc) && FromLoc != At)
    SemaRef.Diag(FromLoc, diag::note_ti_meta_exception_from) << From;
  noteUserCalls(Notes, It);
  return true;
}

bool SemaTokenInjection::diagnoseLibraryFailure(
    ArrayRef<PartialDiagnosticAt> Notes, SourceLocation At) {
  // The first note is the reason the library function gave, at its call in
  // a system header (std::meta::queue_resume_at), not a call frame.
  SourceManager &SM = SemaRef.getSourceManager();
  if (Notes.empty() ||
      Notes.front().second.getDiagID() == diag::note_constexpr_call_here ||
      !Notes.front().first.isValid() ||
      !SM.isInSystemHeader(SM.getExpansionLoc(Notes.front().first)))
    return false;
  if (reportedBefore(At, Notes.front().first))
    return true;
  SmallString<128> Reason;
  Notes.front().second.EmitToString(SemaRef.getDiagnostics(), Reason);
  SemaRef.Diag(At, diag::err_ti_meta_exception_escaped) << Reason.str();
  noteUserCalls(Notes, Notes.begin());
  return true;
}

bool SemaTokenInjection::reportedBefore(SourceLocation Evaluated,
                                        SourceLocation Thrown) {
  // An expression can be evaluated twice for one requirement: an array bound
  // that calls a consteval function is checked as a bound and as an
  // immediate invocation.
  SourceLocation Instantiation;
  if (!SemaRef.CodeSynthesisContexts.empty())
    Instantiation = SemaRef.CodeSynthesisContexts.back().PointOfInstantiation;
  return !ReportedEscapes
              .insert({Evaluated.getRawEncoding(), Thrown.getRawEncoding(),
                       Instantiation.getRawEncoding()})
              .second;
}

void SemaTokenInjection::noteUserCalls(ArrayRef<PartialDiagnosticAt> Notes,
                                       const PartialDiagnosticAt *Reported) {
  // The call stack: each call at its caret only, its long arguments capped
  // (the message it was building is the error); not the calls made in
  // system headers (<meta>, gtl): their internal helpers.
  SourceManager &SM = SemaRef.getSourceManager();
  for (const PartialDiagnosticAt &N : Notes) {
    if (&N == Reported)
      continue;
    const DiagnosticStorage *NS = N.second.getStorage();
    if (N.second.getDiagID() == diag::note_constexpr_call_here &&
        N.first.isValid() && SM.isInSystemHeader(SM.getExpansionLoc(N.first)))
      continue;
    if (N.second.getDiagID() == diag::note_constexpr_call_here && NS &&
        NS->NumDiagArgs == 1 &&
        NS->DiagArgumentsKind[0] == DiagnosticsEngine::ak_std_string) {
      SemaRef.Diag(N.first, diag::note_constexpr_call_here)
          << capCallArguments(NS->DiagArgumentsStr[0]);
      continue;
    }
    SemaRef.Diag(N.first, N.second);
  }
}

void SemaTokenInjection::noteTemplatedClassEnd(const CXXRecordDecl *RD) {
  if (!RD->isDependentContext())
    return;
  TemplatedClassEnds[RD] = getASTContext().getTINextDeclOrder();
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
  if (Mark)
    TI.LookupMarkStart = TI.getASTContext().getTINextDeclOrder();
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

/// The first expression or type of a statement, in the order of the source,
/// that depends on a template parameter: the innermost expression that names
/// the parameter, or else the innermost one that depends on one.
class FirstDependenceFinder
    : public RecursiveASTVisitor<FirstDependenceFinder> {
  using Base = RecursiveASTVisitor<FirstDependenceFinder>;

  static const NamedDecl *paramOf(Expr *E) {
    NamedParameterFinder P;
    P.TraverseStmt(E);
    return P.Param;
  }
  static bool isDependent(const Stmt *S) {
    const auto *E = dyn_cast_or_null<Expr>(S);
    return E && E->isInstantiationDependent();
  }

public:
  bool Found = false;
  SourceRange Range;
  const NamedDecl *Param = nullptr;
  /// The expression found (null for a type).
  const Expr *Dependent = nullptr;

  bool TraverseStmt(Stmt *S) {
    auto *E = dyn_cast_or_null<Expr>(S);
    if (!E || !E->isInstantiationDependent())
      return Base::TraverseStmt(S);
    Found = true;
    Param = paramOf(E);
    // Down to the innermost expression that still names the parameter (or,
    // if none is named, that still depends on one).
    for (bool Deeper = true; Deeper;) {
      Deeper = false;
      for (Stmt *C : E->children()) {
        if (!isDependent(C) || (Param && !paramOf(cast<Expr>(C))))
          continue;
        E = cast<Expr>(C);
        Deeper = true;
        break;
      }
    }
    Range = E->getSourceRange();
    Dependent = E;
    return false;
  }
  bool VisitTypeLoc(TypeLoc TL) {
    if (!TL.getType()->isInstantiationDependentType())
      return true;
    NamedParameterFinder P;
    P.TraverseType(TL.getType());
    // A type that names no parameter (auto before it is deduced): what
    // makes it dependent follows.
    if (!P.Param)
      return true;
    Found = true;
    Range = TL.getSourceRange();
    Param = P.Param;
    return false;
  }
};
} // namespace

const Token *SemaTokenInjection::findPackName(const Decl *Pattern,
                                              const TokenSequence *Seq) {
  SmallVector<TemplateParameterList *, 4> Lists;
  collectTemplateParameterLists(Pattern, Lists);
  llvm::SmallPtrSet<const IdentifierInfo *, 4> Packs;
  for (TemplateParameterList *L : Lists)
    for (NamedDecl *P : *L)
      if (P->isTemplateParameterPack() && P->getIdentifier())
        Packs.insert(P->getIdentifier());
  if (Packs.empty())
    return nullptr;
  // A template parameter cannot be redeclared in its scope, so the name
  // means the pack unless it names a member (x.Ts, p->Ts, N::Ts).
  ArrayRef<Token> Toks = Seq->tokens();
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    const Token &T = Toks[I];
    if (T.is(tok::identifier) && Packs.contains(T.getIdentifierInfo()) &&
        !(I && Toks[I - 1].isOneOf(tok::period, tok::arrow, tok::coloncolon)))
      return &T;
  }
  return nullptr;
}

bool SemaTokenInjection::diagnosePackInSpecializationMembers(
    const Decl *Pattern, const TokenSequence *Seq) {
  const Token *T = findPackName(Pattern, Seq);
  if (!T)
    return false;
  Diag(T->getLocation(), diag::err_ti_pack_in_specialization_members)
      << T->getIdentifierInfo();
  return true;
}

bool SemaTokenInjection::ranAtDefinition(
    const ConstevalBlockDecl *Block) const {
  return !getLangOpts().ExperimentalMacroSupport &&
         Block->getDeclContext()->isDependentContext() &&
         !Block->getCallExpr()->isInstantiationDependent();
}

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
  return Lambda && diagnoseFirstDependence(Lambda->getBody());
}

bool SemaTokenInjection::diagnoseFirstDependence(const Stmt *S0) {
  FirstDependenceFinder F;
  F.TraverseStmt(const_cast<Stmt *>(S0));
  if (!F.Found)
    return false;
  // The expression as written; in injected tokens, which have no source
  // text (a token spliced in by \( ) has the location of the splice), the
  // expression printed: the message names the expression.
  Sema &S = SemaRef;
  SourceManager &SM = S.getSourceManager();
  std::string Text;
  if (F.Range.getBegin().isFileID() && F.Range.getEnd().isFileID())
    Text = Lexer::getSourceText(CharSourceRange::getTokenRange(F.Range), SM,
                                S.getLangOpts())
               .str();
  if (Text.empty() && F.Dependent) {
    llvm::raw_string_ostream OS(Text);
    // An injected-class-name as it is written: History, not History<T>.
    PrintingPolicy Policy = S.getPrintingPolicy();
    Policy.PrintInjectedClassNameWithArguments = false;
    F.Dependent->printPretty(OS, nullptr, Policy);
  }
  for (char &C : Text)
    if (C == '\n' || C == '\r' || C == '\t')
      C = ' ';
  // A reflection of an entity that depends (the injected-class-name of a
  // class template): that entity; a name whose type depends keeps "its type".
  const NamedDecl *Entity = nullptr;
  if (const auto *R = dyn_cast_or_null<CXXReflectExpr>(F.Dependent))
    if (const TypeSourceInfo *TSI = R->getTypeSourceInfo())
      Entity = TSI->getType()->getAsTagDecl();
  Diag(F.Range.getBegin(), diag::err_ti_paren_block_dependent)
      << Text << F.Range;
  if (F.Param && F.Param->getIdentifier())
    Diag(F.Range.getBegin(), diag::note_ti_paren_block_dependent)
        << Text << F.Param << 0;
  else if (Entity && Entity->getIdentifier())
    Diag(F.Range.getBegin(), diag::note_ti_paren_block_dependent)
        << Text << Entity << 2;
  else
    Diag(F.Range.getBegin(), diag::note_ti_paren_block_dependent)
        << Text << 0 << 1;
  return true;
}


SemaTokenInjection::OperatorDefinitionScope::OperatorDefinitionScope(
    SemaTokenInjection &TI, const Expr *Pattern)
    : TI(TI), SavedMark(TI.OperatorDefinitionMark),
      SavedLevel(TI.OperatorDefinitionLevel) {
  // Nothing to order before an operator macro is declared.
  if (!TI.OperatorMacros)
    return;
  TI.OperatorDefinitionLevel = TI.SemaRef.CodeSynthesisContexts.size();
  if (TI.hasActiveLookupMark()) {
    // Template code parsed at this instantiation: its expressions are made
    // now; the definition is where the tokens started to wait.
    TI.OperatorDefinitionMark = TI.ActiveLookupMark;
    return;
  }
  // The definition of the template being instantiated.
  TI.OperatorDefinitionMark = 0;
  for (const DeclContext *DC = TI.SemaRef.CurContext; DC;
       DC = DC->getParent()) {
    const Decl *D = dyn_cast<Decl>(DC);
    const Decl *Of = nullptr;
    if (const auto *FD = dyn_cast_or_null<FunctionDecl>(D))
      Of = FD->getTemplateInstantiationPattern(/*ForDefinition=*/false);
    else if (const auto *RD = dyn_cast_or_null<CXXRecordDecl>(D))
      Of = RD->getTemplateInstantiationPattern();
    if (Of) {
      TI.OperatorDefinitionMark = TI.definitionMark(Of);
      break;
    }
  }
}

SemaTokenInjection::OperatorDefinitionScope::~OperatorDefinitionScope() {
  if (!TI.OperatorMacros)
    return;
  TI.OperatorDefinitionMark = SavedMark;
  TI.OperatorDefinitionLevel = SavedLevel;
}

uint64_t SemaTokenInjection::getOperatorDefinitionMark() const {
  return SemaRef.CodeSynthesisContexts.size() == OperatorDefinitionLevel
             ? OperatorDefinitionMark
             : 0;
}


void SemaTokenInjection::loadTemplateModuleNames(const DeclContext *DC,
                                                 DeclarationName Name) {
  if (!DC->isFileContext())
    return;
  const DeclContext *Primary = DC->getPrimaryContext();
  ExternalASTSource *Source = getASTContext().getExternalSource();
  if (!Source || !Primary->hasExternalVisibleStorage())
    return;
  // The outermost function or class of Sema's context, as its template's
  // pattern.
  const Decl *Pattern = nullptr;
  for (const DeclContext *C = SemaRef.CurContext; C && !C->isFileContext();
       C = C->getParent())
    if (C->isFunctionOrMethod() || C->isRecord())
      Pattern = cast<Decl>(C);
  if (const auto *FD = dyn_cast_or_null<FunctionDecl>(Pattern)) {
    if (const FunctionDecl *P = FD->getTemplateInstantiationPattern())
      Pattern = P;
  } else if (const auto *RD = dyn_cast_or_null<CXXRecordDecl>(Pattern)) {
    if (const CXXRecordDecl *P = RD->getTemplateInstantiationPattern())
      Pattern = P;
  }
  if (!Pattern || !Pattern->isFromASTFile() ||
      !cast<DeclContext>(Pattern)->isDependentContext())
    return;
  Module *M = Pattern->getTopLevelOwningNamedModule();
  if (!M || M == getASTContext().getCurrentNamedModule())
    return;
  Source->FindExternalVisibleDeclsByName(Primary, Name,
                                         cast<DeclContext>(Pattern));
}

bool SemaTokenInjection::isVisibleAtLookupMarkSlow(const NamedDecl *D) const {
  // Class and block scopes are not limited (block scope is rebuilt from the
  // names recorded at the site).
  if (!hasActiveLookupMark() ||
      !D->getDeclContext()->getRedeclContext()->isFileContext())
    return true;
  for (const Decl *R : D->redecls()) {
    // Builtins are declared before everything (Clang declares them when
    // they are first looked up), and so are the other implicit declarations
    // of namespaces, except the shadows of a using-declaration (implicit, but
    // made where the using-declaration is written).
    if (R->isImplicit() && !isa<UsingShadowDecl>(R))
      return true;
    // A friend or block-scope declaration does not make the name visible
    // to ordinary lookup.
    if (R->getFriendObjectKind() != Decl::FOK_None || R->isLocalExternDecl())
      continue;
    // Before the mark; or made by the code parsed under it (a class
    // declared by an elaborated-type-specifier of a member parsed at the
    // instantiation).
    std::pair<unsigned, uint64_t> At = declOrder(R);
    if (isBeforeMark(At, ActiveLookupMark) ||
        (LookupMarkStart && At.first == 0 && At.second >= LookupMarkStart))
      return true;
  }
  return false;
}

//===----------------------------------------------------------------------===//
// Template code parsed at an instantiation
//===----------------------------------------------------------------------===//

ExprResult SemaTokenInjection::ParseTemplateCodeAtInstantiation(
    const InjectedTokensExpr *E, const InjectionSite &Site,
    const MultiLevelTemplateArgumentList &Args) {
  Sema &SR = SemaRef;
  const InjectedTokensStmt *S = E->getPlaceholder();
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
  State.RelaxedNames = S->hasRelaxedNames();
  InnermostTemplateCode = &State;
  // Names are looked up as of the point where the tokens started to wait,
  // also in the substitution of each statement.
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
    {
      PatternCodeEvaluation Evaluation(SR);
      Result = H->InjectExpressionAtInstantiation(S->getTokens(), Range, Site);
    }
    if (InFunction)
      SR.PopFunctionScopeInfo();
  }
  InnermostTemplateCode = State.Prev;
  return Result;
}

bool SemaTokenInjection::isKnownTypeName(const CXXScopeSpec &SS,
                                         const IdentifierInfo &II,
                                         SourceLocation NameLoc) {
  if (!isParsingTemplateCode() || !InnermostTemplateCode->RelaxedNames)
    return false;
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

Stmt *SemaTokenInjection::BuildKeptTemplateBody(const InjectionSite &Site,
                                                ArrayRef<Token> Toks) {
  ASTContext &Ctx = getASTContext();
  SourceRange Range(Toks.front().getLocation(), Toks.back().getLocation());
  InjectedTokensStmt *Kept = BuildInjectedTokensStmt(
      Site, /*Generator=*/nullptr, TokenSequence::create(Ctx, Toks), Range,
      InjectedTokensForm::FunctionBody);
  Kept->setRelaxedNames(getLangOpts().RelaxedDependentNames);
  return CompoundStmt::Create(Ctx, Kept, FPOptionsOverride(), Range.getBegin(),
                              Range.getEnd());
}

ExprResult
SemaTokenInjection::BuildKeptTemplateExpression(const InjectionSite &Site,
                                                ArrayRef<Token> Toks) {
  ASTContext &Ctx = getASTContext();
  // An empty part (a member list kept for its base clause) is at the site.
  SourceRange Range = Toks.empty() ? SourceRange(Site.Loc)
                                   : SourceRange(Toks.front().getLocation(),
                                                 Toks.back().getLocation());
  ExprResult E = BuildInjectedTokensExpr(
      Site, TokenSequence::create(Ctx, Toks), Range,
      /*Operands=*/{}, InjectedTokensCall());
  cast<InjectedTokensExpr>(E.get())->getPlaceholder()->setRelaxedNames(
      getLangOpts().RelaxedDependentNames);
  return E;
}

InjectedTokensStmt *
SemaTokenInjection::keptTemplateBody(const FunctionDecl *FD) const {
  for (const TemplateBodyRead &R : TemplateBodyReads)
    if (R.FD == FD)
      return R.Kept;
  auto *Body = dyn_cast_or_null<CompoundStmt>(FD->getBody());
  if (!Body || Body->size() != 1)
    return nullptr;
  auto *Kept = dyn_cast<InjectedTokensStmt>(Body->body_front());
  return Kept && Kept->getForm() == InjectedTokensForm::FunctionBody ? Kept
                                                                     : nullptr;
}

bool SemaTokenInjection::isReadingTemplateBody(const FunctionDecl *FD) const {
  return !TemplateBodyReads.empty() && TemplateBodyReads.back().FD == FD;
}

bool SemaTokenInjection::readBodyAt(FunctionDecl *FD, InjectedTokensStmt *Kept,
                                    ArrayRef<Token> Toks,
                                    const InjectionSite &Site,
                                    const MultiLevelTemplateArgumentList &Args,
                                    bool RelaxedNames) {
  // Each read starts from the declaration alone: what another read made (its
  // body, its parameters and locals in the function) is set aside.
  TemplateBodyRead &Saved = TemplateBodyReads.emplace_back();
  Saved.FD = FD;
  Saved.Kept = Kept;
  Saved.Body = FD->getBody();
  FD->setBody(nullptr);
  Saved.Decls.assign(FD->decls_begin(), FD->decls_end());
  for (Decl *D : llvm::reverse(Saved.Decls))
    FD->removeDecl(D);
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(Site.Loc);
  if (!H)
    return false;
  // As ParseTemplateCodeAtInstantiation: macro calls and blocks that need a
  // template parameter are decided with the arguments of the instantiation;
  // names at namespace scope as of the definition.
  TemplateCodeReadScope Read(*this, Args, FD, Site.LookupMark, RelaxedNames);
  H->ReadTemplateBodyAtInstantiation(FD, Toks, Site);
  return true;
}

Stmt *SemaTokenInjection::readTemplateBodyAt(
    FunctionDecl *FD, const MultiLevelTemplateArgumentList &Args) {
  Sema &SR = SemaRef;
  InjectedTokensStmt *Kept = keptTemplateBody(FD);
  InjectionSite Site = keptCodeSite(Kept, Args, Kept->getBeginLoc());
  // The body read is the pattern's own: the function scope of the
  // specialization, already entered, is set aside while it lasts (a lambda's
  // captures are looked for in the scopes that enclose the pattern).
  sema::FunctionScopeInfo *Specialization = SR.FunctionScopes.pop_back_val();
  bool Read = readBodyAt(FD, Kept, Kept->getTokens()->tokens(), Site, Args,
                         Kept->hasRelaxedNames());
  SR.FunctionScopes.push_back(Specialization);
  return Read ? FD->getBody() : nullptr;
}

bool SemaTokenInjection::readGivenBodyAt(
    FunctionDecl *FD, ArrayRef<Token> Toks, SourceLocation Loc,
    const MultiLevelTemplateArgumentList &Args) {
  InjectionSite Site = makeTemplateCodeSite(FD, FD->getLexicalParent(), Loc);
  Site.LookupMark = definitionMark(FD);
  return readBodyAt(FD, /*Kept=*/nullptr, Toks, Site, Args,
                    /*RelaxedNames=*/true);
}

void SemaTokenInjection::completeInKeptBody() {
  FunctionDecl *FD = std::exchange(CompletionBody, nullptr);
  Sema &SR = SemaRef;
  if (!FD)
    return;
  for (const auto &[D, Loc] : SR.PendingInstantiations)
    if (auto *Spec = dyn_cast<FunctionDecl>(D)) {
      const FunctionDecl *Pattern = Spec->getTemplateInstantiationPattern();
      if (Pattern && Pattern->getCanonicalDecl() == FD->getCanonicalDecl()) {
        SR.InstantiateFunctionDefinition(Loc, Spec);
        return;
      }
    }
  InjectedTokensStmt *Kept = keptTemplateBody(FD);
  if (!Kept)
    return;
  sema::TokenInjectionHandler *H =
      requireTokenInjectionHandler(Kept->getBeginLoc());
  if (!H)
    return;
  // At the site of the definition, with the rules of a part read there (no
  // template code is being read at an instantiation).
  FD->setBody(nullptr);
  LookupMarkScope Mark(*this, CompletionSite.LookupMark);
  H->ReadTemplateBodyAtInstantiation(FD, Kept->getTokens()->tokens(),
                                     CompletionSite);
}

/// Attaches \p D and what it contains to \p M, as declarations injected at
/// an instantiation of a template of M are.
static void attachReadToModule(Decl *D, Module *M) {
  D->setModuleOwnershipKind(Decl::ModuleOwnershipKind::Visible);
  D->setLocalOwningModule(M);
  if (auto *TD = dyn_cast<TemplateDecl>(D))
    if (Decl *Templated = TD->getTemplatedDecl())
      attachReadToModule(Templated, M);
  if (auto *DC = dyn_cast<DeclContext>(D))
    for (Decl *Member : DC->decls())
      attachReadToModule(Member, M);
}

/// A class that lookup does not find, of the template \p Pattern belongs to,
/// being defined: what the members of \p Pattern are read into.
static CXXRecordDecl *createClassMemberCopy(ASTContext &C,
                                            CXXRecordDecl *Pattern) {
  auto *Copy = CXXRecordDecl::Create(
      C, Pattern->getTagKind(), Pattern->getDeclContext(),
      Pattern->getBeginLoc(), Pattern->getLocation(), Pattern->getIdentifier());
  // (A partial specialization's copy is described by the primary template:
  // what names it is mapped to the specialization all the same.)
  ClassTemplateDecl *Template = Pattern->getDescribedClassTemplate();
  if (auto *PS = dyn_cast<ClassTemplatePartialSpecializationDecl>(Pattern))
    Template = PS->getSpecializedTemplate();
  Copy->setDescribedClassTemplate(Template);
  Copy->setLexicalDeclContext(Pattern->getLexicalDeclContext());
  Copy->setAccess(Pattern->getAccess());
  Copy->setImplicit();
  // As Sema::ActOnTag starts a definition.
  Copy->startDefinition();
  return Copy;
}

/// What a read of the members of a class template of the module \p M made
/// in \p Copy belongs to \p M: its macros and names are visible to the later
/// reads of kept bodies, as at an instantiation of its own templates.
static void attachCopyToModule(CXXRecordDecl *Copy, Module *M) {
  attachReadToModule(Copy, M);
  // And the definitions read out of the class (redeclarations in the
  // namespace).
  for (Decl *D : Copy->decls()) {
    if (auto *TD = dyn_cast<TemplateDecl>(D))
      D = TD->getTemplatedDecl();
    if (!D)
      continue;
    for (Decl *Redecl : D->redecls())
      if (Redecl != D)
        attachReadToModule(Redecl, M);
  }
}

/// The constructors of \p RD, of constructor templates too.
static SmallVector<const CXXConstructorDecl *, 4>
constructorsOf(const CXXRecordDecl *RD) {
  SmallVector<const CXXConstructorDecl *, 4> Out;
  for (const Decl *D : RD->decls()) {
    if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
      D = FTD->getTemplatedDecl();
    if (const auto *CD = dyn_cast<CXXConstructorDecl>(D))
      Out.push_back(CD);
  }
  return Out;
}

/// Where the declaration of the constructor \p CD begins: at its
/// template-head, if it is a template.
static SourceLocation constructorStart(const CXXConstructorDecl *CD) {
  if (const FunctionTemplateDecl *FTD = CD->getDescribedFunctionTemplate())
    return FTD->getBeginLoc();
  return CD->getBeginLoc();
}

/// Diagnoses each constructor of \p Pattern that gave a deduction guide and
/// was not read in \p Copy as it was found, at the instantiation
/// \p Instantiation at \p Loc.
static void checkGuideConstructorsRead(Sema &S, const CXXRecordDecl *Copy,
                                       const CXXRecordDecl *Pattern,
                                       const CXXRecordDecl *Instantiation,
                                       SourceLocation Loc) {
  // Each constructor that gave a guide is read as it was found: it is a
  // constructor of the copy, its name where it was, and its declaration
  // begins where it began (an item before it that gives `explicit` or a
  // template-head changes it and keeps the name; a macro call in the
  // declaration gives at every read what it gave at the definition).
  llvm::SmallDenseMap<SourceLocation, SourceLocation, 4> ReadAt;
  for (const CXXConstructorDecl *CD : constructorsOf(Copy))
    ReadAt.try_emplace(CD->getLocation(), constructorStart(CD));
  for (const CXXConstructorDecl *CD : constructorsOf(Pattern)) {
    const auto *G = CD->getAttr<TIGuideConstructorAttr>();
    if (!G)
      continue;
    if (auto It = ReadAt.find(CD->getLocation());
        It != ReadAt.end() && It->second == constructorStart(CD))
      continue;
    S.Diag(Loc, diag::err_ti_guide_constructor_not_read)
        << G->getShown() << S.Context.getCanonicalTagType(Instantiation);
    S.Diag(CD->getLocation(), diag::note_ti_guide_constructor);
  }
}

CXXRecordDecl *SemaTokenInjection::readClassMembersAt(
    CXXRecordDecl *Instantiation, CXXRecordDecl *Pattern,
    const MultiLevelTemplateArgumentList &Args, SourceLocation Loc,
    llvm::function_ref<void(CXXRecordDecl *)> BeforeBlock) {
  Sema &SR = SemaRef;
  const auto *A = Pattern->getAttr<TIKeptMembersAttr>();
  InjectedTokensStmt *Kept =
      cast<InjectedTokensExpr>(A->getKept())->getPlaceholder();
  ArrayRef<Token> Bases;
  if (A->getBases())
    Bases = cast<InjectedTokensExpr>(A->getBases())
                ->getPlaceholder()
                ->getTokens()
                ->tokens();
  InjectionSite Site = keptCodeSite(Kept, Args, Loc);
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(Site.Loc);
  if (!H)
    return nullptr;
  // The copy: a class of the template that lookup does not find, so its
  // members are template code; the specialization is its instantiation as
  // it is the pattern's.
  CXXRecordDecl *Copy = createClassMemberCopy(getASTContext(), Pattern);
  ClassMemberCopies[Instantiation] = Copy;
  AllCopies.push_back({Copy, Pattern});
  ClassMemberRead &Read = ClassMemberReads.emplace_back();
  Read.Copy = Copy;
  Read.BeforeBlock = BeforeBlock;
  Read.Pattern = Pattern;
  Read.Instantiation = dyn_cast<CXXRecordDecl>(Instantiation);
  Read.Bound = keptCodeSite(Kept, Args, Loc, /*AsTemplateCode=*/false);
  for (Expr *E : A->once())
    Read.Once[E->getBeginLoc()] =
        cast<InjectedTokensExpr>(E)->getPlaceholder()->getTokens();
  llvm::scope_exit PopRead([&] { ClassMemberReads.pop_back(); });
  // As readTemplateBodyAt.
  TemplateCodeParse State{&Args,
                          Copy,
                          SR.CurContext,
                          SR.CurrentInstantiationScope,
                          SR.ArgPackSubstIndex,
                          SR.CXXThisTypeOverride,
                          InnermostTemplateCode};
  State.RelaxedNames = Kept->hasRelaxedNames();
  InnermostTemplateCode = &State;
  llvm::scope_exit Pop([&] { InnermostTemplateCode = State.Prev; });
  LookupMarkScope Mark(*this, Site.LookupMark);
  Sema::ArgPackSubstIndexRAII NoElement(SR, std::nullopt);
  H->ReadClassMembersAtInstantiation(Copy, Bases, Kept->getTokens()->tokens(),
                                     Site, Pattern->getBraceRange());
  // The out-of-class definitions of its members seen so far: each is a
  // template definition of its own (not template code with the arguments),
  // read where it stands, with the copy as its class.
  InnermostTemplateCode = nullptr;
  for (const auto *OC : Pattern->specific_attrs<TIKeptOutOfClassAttr>())
    readOutOfClassInto(Copy, Pattern, OC->getKept());
  InnermostTemplateCode = &State;
  // A class template of another module, read here.
  if (Module *M = Pattern->getOwningModule();
      M && M != SR.getCurrentModule() &&
      SR.getLangOpts().trackLocalOwningModule())
    attachCopyToModule(Copy, M);
  checkGuideConstructorsRead(SR, Copy, Pattern, Instantiation, Loc);
  return Copy;
}

CXXRecordDecl *SemaTokenInjection::readMembersAsTemplateCode(
    CXXRecordDecl *Instantiation, const CXXRecordDecl *Pattern,
    const TokenSequence *Seq, AccessSpecifier Access,
    const MultiLevelTemplateArgumentList &Args, SourceRange At) {
  Sema &SR = SemaRef;
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(At.getBegin());
  if (!H)
    return nullptr;
  auto *P = const_cast<CXXRecordDecl *>(Pattern);
  // As readClassMembersAt: a class of the template that lookup does not
  // find, so its members are template code.
  CXXRecordDecl *Copy = createClassMemberCopy(getASTContext(), P);
  GivenMemberCopies[Copy] = Instantiation;
  InjectionSite Site =
      makeTemplateCodeSite(Pattern, P->getDeclContext(), At.getBegin());
  Site.LookupMark = definitionMark(Pattern);
  // The members begin with the access in effect where they are added (none:
  // the default of the class-key).
  Preprocessor &PP = SR.getPreprocessor();
  SmallVector<Token, 32> Toks;
  auto Add = [&](tok::TokenKind K) {
    Token &T = Toks.emplace_back();
    T.startToken();
    T.setKind(K);
    T.setLocation(At.getBegin());
    if (K != tok::colon)
      T.setIdentifierInfo(PP.getIdentifierInfo(tok::getKeywordSpelling(K)));
  };
  if (Access != AS_none) {
    Add(Access == AS_public    ? tok::kw_public
        : Access == AS_private ? tok::kw_private
                               : tok::kw_protected);
    Add(tok::colon);
  }
  Toks.append(Seq->tokens().begin(), Seq->tokens().end());
  PP.relocateInjectedTokens(Toks, At, SrcMgr::ExpansionKind::Injection);
  Sema::ContextRAII InSpecialization(SR, Instantiation,
                                     /*NewThisContext=*/false);
  TemplateCodeReadScope Read(*this, Args, Copy, Site.LookupMark,
                             /*RelaxedNames=*/true);
  H->ReadClassMembersAtInstantiation(Copy, /*Bases=*/{}, Toks, Site,
                                     Pattern->getBraceRange());
  return Copy->isInvalidDecl() ? nullptr : Copy;
}

InjectionSite
SemaTokenInjection::keptSiteOutsideTemplates(const InjectedTokensStmt *S) {
  InjectionSite Site;
  Site.Context = S->getContext();
  Site.Loc = S->getBeginLoc();
  Site.LookupMark = S->getLookupMark();
  ArrayRef<InjectedTokensBinding> Bindings = S->getBindings();
  unsigned I = 0;
  for (const InjectedTokensFrame &F : S->getFrames()) {
    InjectionSite::Frame NF;
    NF.IsTemplateParams = F.Flags & InjectedTokensFrame::TemplateParams;
    for (unsigned E = I + F.NumBindings; I != E; ++I)
      NF.Decls.push_back(Bindings[I].Decl);
    Site.Frames.push_back(std::move(NF));
  }
  return Site;
}

void SemaTokenInjection::readOutOfClassInto(CXXRecordDecl *Copy,
                                            CXXRecordDecl *Pattern,
                                            Expr *Kept) {
  InjectedTokensStmt *P = cast<InjectedTokensExpr>(Kept)->getPlaceholder();
  // The site is a namespace, outside any template.
  InjectionSite Site = keptSiteOutsideTemplates(P);
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(Site.Loc);
  if (!H)
    return;
  bool Pushed = ClassMemberReads.empty() ||
                ClassMemberReads.back().Copy != Copy;
  if (Pushed) {
    ClassMemberRead &Read = ClassMemberReads.emplace_back();
    Read.Copy = Copy;
    Read.Pattern = Pattern;
  }
  // Names at namespace scope as of the definition itself.
  LookupMarkScope Mark(*this, Site.LookupMark);
  H->ReadOutOfClassDefinition(P->getTokens()->tokens(), Site);
  if (Pushed)
    ClassMemberReads.pop_back();
}

void SemaTokenInjection::readOutOfClassDefinitionForExisting(
    CXXRecordDecl *Pattern, Expr *Kept) {
  SmallVector<CXXRecordDecl *, 4> Copies;
  for (const auto &[Copy, P] : AllCopies)
    if (P == Pattern)
      Copies.push_back(Copy);
  for (CXXRecordDecl *Copy : Copies)
    readOutOfClassInto(Copy, Pattern, Kept);
}

UnsignedOrNone
SemaTokenInjection::packSizeAtInstantiation(const NamedDecl *Pack) const {
  const TemplateCodeParse *T = InnermostTemplateCode;
  if (!T || !T->Args)
    return std::nullopt;
  if (isa<VarDecl>(Pack)) {
    // A function parameter pack (or an init-capture pack): its elements.
    LocalInstantiationScope *Locals =
        T->Locals ? T->Locals : SemaRef.CurrentInstantiationScope;
    if (!Locals)
      return std::nullopt;
    auto *Found = Locals->getInstantiationOfIfExists(Pack);
    if (!Found)
      return std::nullopt;
    if (auto *Elements =
            dyn_cast<LocalInstantiationScope::DeclArgumentPack *>(*Found))
      return Elements->size();
    return std::nullopt;
  }
  if (!isa<TemplateTypeParmDecl, NonTypeTemplateParmDecl,
           TemplateTemplateParmDecl>(Pack))
    return std::nullopt;
  auto [Depth, Index] = getDepthAndIndex(Pack);
  if (!T->Args->hasTemplateArgument(Depth, Index))
    return std::nullopt;
  const TemplateArgument &A = (*T->Args)(Depth, Index);
  if (A.getKind() != TemplateArgument::Pack)
    return std::nullopt;
  return A.pack_size();
}

CXXRecordDecl *SemaTokenInjection::readCopyOf(CXXRecordDecl *RD) const {
  if (!RD)
    return RD;
  for (const ClassMemberRead &R : llvm::reverse(ClassMemberReads))
    if (R.Pattern->getCanonicalDecl() == RD->getCanonicalDecl())
      return const_cast<CXXRecordDecl *>(R.Copy);
  return RD;
}

CXXRecordDecl *
SemaTokenInjection::classMembersReadPattern(const CXXRecordDecl *Copy) const {
  for (const ClassMemberRead &R : ClassMemberReads)
    if (R.Copy == Copy)
      return R.Pattern;
  return nullptr;
}

Expr *SemaTokenInjection::BuildOnceExpansion(const InjectionSite &Site,
                                             const OnceExpansion &Once) {
  return BuildInjectedTokensExpr(Site, Once.second, SourceRange(Once.first),
                                 /*Operands=*/{}, InjectedTokensCall())
      .get();
}

CXXRecordDecl *
SemaTokenInjection::classMembersRead(const CXXRecordDecl *Instantiation) const {
  return ClassMemberCopies.lookup(Instantiation);
}

FunctionDecl *SemaTokenInjection::templateBodyBeingRead(
    const DeclContext *Instantiation) const {
  if (TemplateBodyReads.empty() || !InnermostTemplateCode ||
      InnermostTemplateCode->Instantiation != Instantiation ||
      InnermostTemplateCode->Pattern != TemplateBodyReads.back().FD)
    return nullptr;
  return const_cast<FunctionDecl *>(TemplateBodyReads.back().FD);
}

CXXRecordDecl *
SemaTokenInjection::classMembersBeingRead(const CXXRecordDecl *Instantiation,
                                          const InjectionSite *&Bound) const {
  for (const ClassMemberRead &R : llvm::reverse(ClassMemberReads))
    if (R.Instantiation == Instantiation) {
      Bound = &R.Bound;
      return const_cast<CXXRecordDecl *>(R.Copy);
    }
  return nullptr;
}

void SemaTokenInjection::endTemplateBodyRead(FunctionDecl *FD) {
  TemplateBodyRead Saved = TemplateBodyReads.pop_back_val();
  SmallVector<Decl *, 8> Made(FD->decls_begin(), FD->decls_end());
  for (Decl *D : llvm::reverse(Made))
    FD->removeDecl(D);
  for (Decl *D : Saved.Decls)
    FD->addDecl(D);
  FD->setBody(Saved.Body);
}

ExprResult SemaTokenInjection::parameterOfSpecialization(const ParmVarDecl *P,
                                                         SourceLocation Loc) {
  const TemplateCodeParse *T = InnermostTemplateCode;
  const auto *Fn = dyn_cast<FunctionDecl>(P->getDeclContext());
  auto *Pattern = T ? dyn_cast<FunctionDecl>(T->Pattern) : nullptr;
  if (!Fn || !Pattern || !T->Args || !isParsingTemplateCode())
    return ExprEmpty();
  const FunctionDecl *Of = Fn->getTemplateInstantiationPattern(
      /*ForDefinition=*/false);
  if (!Of || Of->getCanonicalDecl() != Pattern->getCanonicalDecl())
    return ExprEmpty();
  unsigned Index = P->getFunctionScopeIndex();
  for (ParmVarDecl *Param : Pattern->parameters()) {
    unsigned Count = 1;
    if (Param->isParameterPack()) {
      UnsignedOrNone N =
          SemaRef.getNumArgumentsInExpansion(Param->getType(), *T->Args);
      if (!N)
        return ExprEmpty();
      Count = *N;
    }
    if (Index >= Count) {
      Index -= Count;
      continue;
    }
    CXXScopeSpec SS;
    ExprResult Ref = SemaRef.BuildDeclarationNameExpr(
        SS, DeclarationNameInfo(Param->getDeclName(), Loc), Param);
    if (!Param->isParameterPack() || Ref.isInvalid())
      return Ref;
    ASTContext &Ctx = getASTContext();
    QualType Size = Ctx.getSizeType();
    Expr *I = IntegerLiteral::Create(
        Ctx, llvm::APInt(Ctx.getTypeSize(Size), Index), Size, Loc);
    return SemaRef.BuildPackIndexingExpr(Ref.get(), Loc, I, Loc);
  }
  return ExprEmpty();
}

bool SemaTokenInjection::isParsingTemplateCode() const {
  const TemplateCodeParse *T = InnermostTemplateCode;
  return T && SemaRef.CurrentInstantiationScope == T->Locals &&
         T->Pattern->Encloses(SemaRef.CurContext);
}

namespace {
/// Whether template code can be substituted now: the locals of the pattern
/// it names (variables, local classes and type aliases) are instantiated, or
/// declared in the code itself (the variables of a consteval block's body,
/// a loop's variable), which its substitution instantiates. (A local class
/// instantiated on demand before its declaration statement would be
/// instantiated twice.)
class KnownChecker : public RecursiveASTVisitor<KnownChecker> {
public:
  explicit KnownChecker(LocalInstantiationScope *Locals) : Locals(Locals) {}
  bool Known = true;

  bool VisitVarDecl(VarDecl *D) {
    Inner.insert(D);
    return true;
  }
  bool VisitBindingDecl(BindingDecl *D) {
    Inner.insert(D);
    return true;
  }
  bool VisitTagDecl(TagDecl *D) {
    Inner.insert(D);
    return true;
  }
  bool VisitTypedefNameDecl(TypedefNameDecl *D) {
    Inner.insert(D);
    return true;
  }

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
    if (Inner.contains(D))
      return;
    const DeclContext *DC = D->getDeclContext();
    if (DC->isFunctionOrMethod() && DC->isDependentContext() &&
        !(Locals && Locals->getInstantiationOfIfExists(D)))
      Known = false;
  }
  LocalInstantiationScope *Locals;
  llvm::SmallPtrSet<const Decl *, 8> Inner;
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

void SemaTokenInjection::instantiateDecoratedLocalInRead(CXXRecordDecl *RD) {
  TemplateCodeParse *T = InnermostTemplateCode;
  const auto *A = RD->getAttr<TIDecoratorsAttr>();
  if (!T || !T->Locals || !A || !A->getPerSpecialization() ||
      !RD->isCompleteDefinition() || RD->isInvalidDecl() ||
      !RD->getDeclContext()->isFunctionOrMethod())
    return;
  llvm::SaveAndRestore Early(EarlyRead, T);
  InstantiatedInRead.insert(RD);
  Sema &SR = SemaRef;
  Sema::ContextRAII AtInstantiation(SR, T->Instantiation,
                                    /*NewThisContext=*/false);
  llvm::SaveAndRestore Locals(SR.CurrentInstantiationScope, T->Locals);
  Sema::ArgPackSubstIndexRAII Element(SR, T->PackIndex);
  SR.SubstDecl(RD, T->Instantiation, *T->Args);
}

NamedDecl *SemaTokenInjection::instantiateLocalForRead(const Decl *D) {
  TemplateCodeParse *T = EarlyRead;
  if (!T || D->getDeclContext() != T->Pattern || isa<ParmVarDecl>(D) ||
      T->Locals->getInstantiationOfIfExists(D))
    return nullptr;
  Sema &SR = SemaRef;
  Sema::ContextRAII AtInstantiation(SR, T->Instantiation,
                                    /*NewThisContext=*/false);
  llvm::SaveAndRestore Locals(SR.CurrentInstantiationScope, T->Locals);
  Sema::ArgPackSubstIndexRAII Element(SR, T->PackIndex);
  auto *Inst = cast_or_null<NamedDecl>(
      SR.SubstDecl(const_cast<Decl *>(D), T->Instantiation, *T->Args));
  if (!Inst)
    return nullptr;
  InstantiatedInRead.insert(D);
  if (!T->Locals->getInstantiationOfIfExists(D))
    T->Locals->InstantiatedLocal(D, Inst);
  return Inst;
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

bool SemaTokenInjection::checkWithKnownArguments(ArrayRef<Stmt *> Stmts) {
  if (!isParsingTemplateCode())
    return true;
  TemplateCodeParse *T = InnermostTemplateCode;
  DeclContext *DC = T->Instantiation;
  Decl *LastBefore = nullptr;
  for (Decl *D : DC->noload_decls())
    LastBefore = D;
  bool OK = true;
  for (Stmt *St : Stmts) {
    KnownChecker C(T->Locals);
    C.TraverseStmt(St);
    if (!C.Known)
      continue;
    OK &= withKnownArguments(
        [&] {
          LocalInstantiationScope Scope(SemaRef, /*CombineWithOuterScope=*/true);
          return SemaRef.SubstStmt(St, *T->Args).isUsable();
        },
        /*Evaluated=*/true);
  }
  SmallVector<Decl *, 4> Added;
  for (Decl *D = LastBefore ? LastBefore->getNextDeclInContext()
                            : *DC->noload_decls().begin();
       D; D = D->getNextDeclInContext())
    Added.push_back(D);
  for (Decl *D : llvm::reverse(Added)) {
    D->setInvalidDecl();
    DC->removeDecl(D);
  }
  return OK;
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

Expr *SemaTokenInjection::knownReceiver(Expr *E) {
  if (Expr *Known = substituteKnown(E))
    return Known;
  if (!isParsingTemplateCode())
    return nullptr;
  auto *DRE = dyn_cast<DeclRefExpr>(E->IgnoreParens());
  auto *V = DRE ? dyn_cast<VarDecl>(DRE->getDecl()) : nullptr;
  QualType T = V ? knownTypeOf(V) : QualType();
  if (T.isNull())
    return nullptr;
  // The variable names an lvalue of the type it is declared with.
  return new (SemaRef.Context) OpaqueValueExpr(
      E->getBeginLoc(), T.getNonReferenceType(), VK_LValue);
}

void SemaTokenInjection::noteSourceLocationOf(SourceLocation Loc) {
  ExpansionLocationsOf[SemaRef.getSourceManager().getFileLoc(Loc)] = Loc;
}

QualType SemaTokenInjection::knownTypeOf(const ValueDecl *D) {
  if (!isParsingTemplateCode())
    return QualType();
  // A local of the code being read: in the pattern's body, not
  // instantiated (a local of the pattern that is would have been
  // substituted).
  auto *V = dyn_cast<VarDecl>(D);
  auto *F = dyn_cast<FunctionDecl>(D);
  const DeclContext *DC = D->getLexicalDeclContext();
  if (!(V ? V->isLocalVarDecl() : F && DC->isFunctionOrMethod()) ||
      !DC->isDependentContext() ||
      !InnermostTemplateCode->Pattern->Encloses(DC))
    return QualType();
  TypeSourceInfo *TSI = cast<DeclaratorDecl>(D)->getTypeSourceInfo();
  if (!TSI)
    return QualType();
  if (V && V->getType()->getContainedDeducedType()) {
    Expr *Init = const_cast<Expr *>(V->getInit());
    Expr *KnownInit = Init ? knownReceiver(Init) : nullptr;
    if (!KnownInit)
      return QualType();
    QualType Deduced;
    if (!withKnownArguments([&] {
          sema::TemplateDeductionInfo Info(V->getLocation());
          return SemaRef.DeduceAutoType(TSI->getTypeLoc(), KnownInit,
                                        Deduced, Info) ==
                     TemplateDeductionResult::Success &&
                 !Deduced->isDependentType();
        }))
      return QualType();
    return Deduced;
  }
  TypeSourceInfo *Known = nullptr;
  if (!withKnownArguments([&] {
        Known = SemaRef.SubstType(TSI, *InnermostTemplateCode->Args,
                                  D->getLocation(), D->getDeclName());
        return Known && !Known->getType()->isDependentType();
      }))
    return QualType();
  return Known->getType();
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
  // A block of a member list read for a specialization runs as
  // in the class's definition, the specialization open with the members
  // before the block. (A read of an out-of-class definition into the copy
  // has no member walk.)
  if (!ClassMemberReads.empty() &&
      ClassMemberReads.back().Copy == SemaRef.CurContext &&
      ClassMemberReads.back().BeforeBlock)
    ClassMemberReads.back().BeforeBlock(ClassMemberReads.back().Copy);
  Sema::ContextRAII AtInstantiation(SemaRef, T->Instantiation,
                                    /*NewThisContext=*/false);
  QualType SavedThis = std::exchange(SemaRef.CXXThisTypeOverride, T->ThisType);
  Sema::ArgPackSubstIndexRAII Element(SemaRef, T->PackIndex);
  EnterExpressionEvaluationContext Evaluated(
      SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  // A function scope of its own: the scope being read is the pattern's (a
  // generic lambda's, whose potential captures are not the block's).
  SemaRef.PushFunctionScope();
  // What its add_base adds depends on a template parameter as its call in
  // the pattern does.
  PatternBlocks.push_back(Call);
  Decl *D = SemaRef.BuildConstevalBlockDeclaration(Loc, Out.front(), AS);
  PatternBlocks.pop_back();
  SemaRef.PopFunctionScopeInfo();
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

std::optional<bool>
SemaTokenInjection::isKnownMemberTemplate(QualType ObjectType,
                                          DeclarationName Name,
                                          SourceLocation Loc) {
  if (!isParsingTemplateCode() || !InnermostTemplateCode->RelaxedNames)
    return std::nullopt;
  KnownChecker C(InnermostTemplateCode->Locals);
  C.TraverseType(ObjectType);
  if (!C.Known)
    return std::nullopt;
  std::optional<bool> IsTemplate;
  withKnownArguments([&] {
    QualType T = SemaRef.SubstType(ObjectType, *InnermostTemplateCode->Args,
                                   Loc, DeclarationName());
    if (T.isNull() || T->isDependentType())
      return false;
    if (const auto *PT = T->getAs<PointerType>())
      T = PT->getPointeeType();
    auto *RD = T->getAsCXXRecordDecl();
    if (!RD || !SemaRef.isCompleteType(Loc, T))
      return false;
    LookupResult R(SemaRef, Name, Loc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    SemaRef.LookupQualifiedName(R, RD);
    IsTemplate = llvm::any_of(R, [](const NamedDecl *D) {
      return isa<TemplateDecl>(D->getUnderlyingDecl());
    });
    return true;
  });
  return IsTemplate;
}

std::optional<bool>
SemaTokenInjection::isKnownTemplateName(const CXXScopeSpec &SS,
                                        DeclarationName Name,
                                        SourceLocation Loc,
                                        bool *IsTypeTemplate) {
  if (!isParsingTemplateCode() || !InnermostTemplateCode->RelaxedNames)
    return std::nullopt;
  CXXScopeSpec Known(SS);
  if (!substituteKnown(Known))
    return std::nullopt;
  std::optional<bool> IsTemplate;
  withKnownArguments([&] {
    DeclContext *DC = SemaRef.computeDeclContext(Known);
    if (!DC || SemaRef.RequireCompleteDeclContext(Known, DC))
      return false;
    LookupResult R(SemaRef, Name, Loc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    SemaRef.LookupQualifiedName(R, DC);
    IsTemplate = llvm::any_of(R, [](const NamedDecl *D) {
      return isa<TemplateDecl>(D->getUnderlyingDecl());
    });
    if (IsTypeTemplate)
      *IsTypeTemplate = R.isSingleResult() &&
                        isa<ClassTemplateDecl, TypeAliasTemplateDecl,
                            TemplateTemplateParmDecl>(
                            R.getFoundDecl()->getUnderlyingDecl());
    return true;
  });
  return IsTemplate;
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
  // them: an operator macro that an operand selects then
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

