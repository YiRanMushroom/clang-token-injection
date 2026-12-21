//===--- SemaDecorator.cpp - Decorators @d (token injection) --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Runs decorators and applies their std::meta::decorator_result (see
// SemaDecorator.h).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaDecorator.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTMutationListener.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclOfTokens.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/MangleNumberingContext.h"
#include "clang/AST/Reflection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Template.h"
#include "clang/Sema/TemplateDeduction.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/TimeProfiler.h"

using namespace clang;

namespace {
/// The values of std::meta::decorator_action (the protocol with <meta>).
enum DecoratorAction : int {
  Keep = 0,
  AddMembers = 2,
  DefineOutside = 3,
  OnFinalize = 4,
  OnInstantiation = 5,
  OnClassCompleting = 6,
  OnDefinition = 7,
  OnDerived = 8,
  OnSubstitution = 9,
  Replace = 10,
  Discard = 11,
  Then = 12,
};
} // namespace

/// What a decorator queued while it ran, in call order, comes
/// before what it returned: \p Queue appends the queued operations after
/// the returned ones, from \p Start on, and they are moved in front.
static bool queuedFirst(SmallVectorImpl<SemaDecorator::Operation> &Ops,
                        size_t Start, llvm::function_ref<bool()> Queue) {
  size_t Returned = Ops.size();
  bool OK = Queue();
  std::rotate(Ops.begin() + Start, Ops.begin() + Returned, Ops.end());
  return OK;
}

static const char *actionName(int Kind) {
  switch (Kind) {
  case AddMembers:
    return "add_members";
  case DefineOutside:
    return "define_outside";
  case OnFinalize:
    return "on_finalize";
  case OnInstantiation:
    return "on_instantiation";
  case OnClassCompleting:
    return "on_class_completing";
  case OnDefinition:
    return "on_definition";
  case OnDerived:
    return "on_derived";
  case OnSubstitution:
    return "on_substitution";
  case Replace:
    return "replace";
  case Discard:
    return "discard";
  case Then:
    return "then";
  }
  return "keep";
}

/// The expansion log (-fdump-lang-injection): a record for the run of the
/// decorator or hook \p Callable (\p Kind: "decorator", "hook:on_finalize",
/// ...) on \p Target at \p Loc; one level deeper, what it did while it ran
/// (written by the builtins) and then each operation of its result,
/// "op:<action>", with its tokens. Not for the library's own decorators (a
/// reserved name).
namespace {
class DumpedRun {
public:
  DumpedRun(TokenInjectionDump *Dump, StringRef Kind, const Expr *Callable,
            std::string Target, SourceLocation Loc, StringRef Extra)
      : Dump(Dump), Name(TokenInjectionDump::calleeName(Callable)),
        Target(std::move(Target)), Loc(Loc) {
    StringRef Last = StringRef(Name).rsplit("::").second;
    if (Last.empty())
      Last = Name;
    if (Dump && Last.starts_with("__"))
      this->Dump = nullptr;
    if (!this->Dump)
      return;
    Level = Dump->levelOf(Loc);
    Dump->record(Level, Kind, Name, this->Target, Loc, Extra,
                 /*Toks=*/nullptr);
    Dump->pushEvaluation(Level + 1);
  }
  ~DumpedRun() { finish(); }
  /// The evaluation has ended (what follows is the parse of its results).
  void finish() {
    if (Dump && !Finished)
      Dump->popEvaluation();
    Finished = true;
  }
  void operations(ArrayRef<SemaDecorator::Operation> Ops) {
    if (!Dump)
      return;
    for (const SemaDecorator::Operation &Op : Ops) {
      std::string Extra;
      if (Op.Namespace)
        Extra =
            "in " + TokenInjectionDump::entityName(cast<Decl>(Op.Namespace));
      Dump->record(Level + 1, std::string("op:") + actionName(Op.Kind),
                   Op.Metafn ? TokenInjectionDump::entityName(Op.Metafn) : Name,
                   Target, Loc, Extra, Op.Tokens);
    }
  }

private:
  TokenInjectionDump *Dump;
  std::string Name, Target;
  SourceLocation Loc;
  unsigned Level = 0;
  bool Finished = false;
};
} // namespace

bool SemaDecorator::attach(Decl *D, ArrayRef<Expr *> Decorators,
                           SourceLocation AtLoc, bool PerSpecialization,
                           bool AfterTemplateHead) {
  // A partial specialization may be decorated; its
  // decorators run once, at its declaration (an info decorator receives the
  // null reflection), not for each specialization made from it.
  if (isa<ClassTemplatePartialSpecializationDecl,
          VarTemplatePartialSpecializationDecl>(D)) {
    PerSpecialization = false;
    AfterTemplateHead = false;
    // Its own parameters are not known where they run.
    bool Dependent = false;
    for (Expr *E : Decorators)
      if (E->isInstantiationDependent())
        Dependent |= S.TokenInjection().diagnoseFirstDependence(E);
    if (Dependent)
      return false;
  }
  // A decorator before the head of a member template of a
  // templated class works on the template, a declaration of the class: it
  // runs once for each specialization of the class, on its member template,
  // when that is instantiated; one after the head runs on each
  // specialization of the member template.
  auto *A = TIDecoratorsAttr::CreateImplicit(
      S.Context, const_cast<Expr **>(Decorators.data()), Decorators.size(),
      PerSpecialization, AfterTemplateHead, SourceRange(AtLoc));
  D->addAttr(A);
  return true;
}

//===----------------------------------------------------------------------===//
// Specializations of decorated templates
//===----------------------------------------------------------------------===//

/// Whether the specialization \p Spec is made from a
/// partial specialization (the one chosen, or, before it is instantiated, one
/// that matches its arguments now): the primary template's decorators and
/// hooks for each specialization do not run for it.
bool SemaDecorator::madeFromPartial(const Decl *Spec) {
  if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(Spec)) {
    if (isa<ClassTemplatePartialSpecializationDecl *>(
            CTS->getSpecializedTemplateOrPartial()))
      return true;
    if (CTS->getSpecializationKind() == TSK_ExplicitSpecialization ||
        CTS->hasDefinition())
      return false;
    SmallVector<ClassTemplatePartialSpecializationDecl *, 4> Partials;
    CTS->getSpecializedTemplate()->getPartialSpecializations(Partials);
    for (ClassTemplatePartialSpecializationDecl *P : Partials) {
      Sema::SFINAETrap Trap(S);
      sema::TemplateDeductionInfo Info(CTS->getLocation());
      if (S.DeduceTemplateArguments(P, CTS->getTemplateArgs().asArray(),
                                    Info) == TemplateDeductionResult::Success)
        return true;
    }
    return false;
  }
  if (const auto *VTS = dyn_cast<VarTemplateSpecializationDecl>(Spec))
    return isa<VarTemplatePartialSpecializationDecl *>(
        VTS->getSpecializedTemplateOrPartial());
  return false;
}

SemaDecorator::ExplicitSpecializationScope::ExplicitSpecializationScope(
    SemaDecorator &SD)
    : SD(SD) {
  SD.ExplicitSpecializations.push_back({SD.S.getCurScope(), {}});
}

bool SemaDecorator::defersMemberDecorators() const {
  if (ExplicitSpecializations.empty())
    return false;
  // Not in a function body or a class definition of the declaration.
  const Scope *At = ExplicitSpecializations.back().At;
  for (const Scope *Sc = S.getCurScope(); Sc && Sc != At; Sc = Sc->getParent())
    if (Sc->getFlags() & (Scope::FnScope | Scope::ClassScope))
      return false;
  return true;
}

SemaDecorator::ExplicitSpecializationScope::~ExplicitSpecializationScope() {
  SmallVector<DeferredMembers, 1> Deferred =
      std::move(SD.ExplicitSpecializations.back().Deferred);
  SD.ExplicitSpecializations.pop_back();
  // The classes are complete by now: what waits for their completion runs
  // at once.
  for (DeferredMembers &M : Deferred) {
    if (M.Inst->isInvalidDecl())
      continue;
    MultiLevelTemplateArgumentList Args =
        SD.S.getTemplateInstantiationArgs(M.Inst);
    RunContext Ctx;
    Ctx.Instantiating = true;
    Ctx.Specialization = true;
    SD.runMemberDecorators(M.Members, Args, Ctx, /*SkipExplicit=*/true);
  }
  SD.flushFinal();
}

bool SemaDecorator::attachOnInstantiation(Decl *Entity, const Decl *Metafn,
                                          SourceLocation Loc,
                                          bool Specialization) {
  if (Specialization) {
    S.Diag(Loc, diag::err_ti_on_instantiation_misplaced) << 1;
    return false;
  }
  // Every kind of template: it runs where and when a decorator
  // after the head runs for that kind.
  auto *TD = dyn_cast<TemplateDecl>(Entity);
  if (!TD || !isa<ClassTemplateDecl, FunctionTemplateDecl, VarTemplateDecl,
                  TypeAliasTemplateDecl>(TD)) {
    S.Diag(Loc, diag::err_ti_on_instantiation_misplaced) << 0;
    return false;
  }
  // Also when a metafunction applied later attaches it: it runs on each
  // specialization instantiated from now on, while it is open; for one
  // instantiated before, its instantiation is over.
  const Decl *Pattern = TD->getTemplatedDecl()->getCanonicalDecl();
  InstantiationHooks[Pattern].push_back({Metafn, Loc});
  // A class template's members read after this (its member function
  // bodies) name what each specialization gets as members of a class that
  // gains members when it is instantiated
  // (CXXRecordDecl::hasAnyDependentBases): this->name is looked up there.
  if (auto *RD = dyn_cast<CXXRecordDecl>(TD->getTemplatedDecl());
      RD && !RD->hasAttr<TIGainsMembersAttr>())
    RD->addAttr(TIGainsMembersAttr::CreateImplicit(S.Context));
  return true;
}

/// The entity a decorator of the declaration \p D receives: the template
/// that \p D is the pattern of, or what \p D declares.
/// The function or variable a block-scope declaration \p D names, as ^^
/// names it at namespace scope: its declaration there, or \p D if it has
/// none.
template <class DeclT> static DeclT *namespaceScopeDeclaration(DeclT *D) {
  for (DeclT *R : D->redecls())
    if (!R->isLocalExternDecl())
      return R;
  return D;
}
static ValueDecl *namespaceScopeDeclaration(Decl *D) {
  if (auto *FD = dyn_cast<FunctionDecl>(D))
    return namespaceScopeDeclaration(FD);
  return namespaceScopeDeclaration(cast<VarDecl>(D));
}

static Decl *decoratedEntity(Decl *D) {
  if (auto *RD = dyn_cast<CXXRecordDecl>(D))
    if (ClassTemplateDecl *CT = RD->getDescribedClassTemplate())
      return CT;
  if (auto *FD = dyn_cast<FunctionDecl>(D))
    if (FunctionTemplateDecl *FT = FD->getDescribedFunctionTemplate())
      return FT;
  if (auto *VD = dyn_cast<VarDecl>(D))
    if (VarTemplateDecl *VT = VD->getDescribedVarTemplate())
      return VT;
  if (auto *TD = dyn_cast<TypeAliasDecl>(D))
    if (TypeAliasTemplateDecl *AT = TD->getDescribedAliasTemplate())
      return AT;
  return D;
}

/// Whether \p RD is std::meta::decorator_result (declared as
/// __decorator_result, <__meta/token_sequence.h>).
static bool isDecoratorResult(const CXXRecordDecl *RD) {
  if (!RD || !RD->getIdentifier() || RD->getName() != "__decorator_result")
    return false;
  const auto *Meta = dyn_cast<NamespaceDecl>(RD->getDeclContext());
  if (!Meta || !Meta->getIdentifier() || Meta->getName() != "meta")
    return false;
  const auto *Std = dyn_cast<NamespaceDecl>(Meta->getParent());
  return Std && Std->isStdNamespace();
}

/// Whether \p D is a friend declaration, decorated with \p Items, whose
/// entity and decorators do not depend on a template parameter.
static bool isIndependentFriend(const Decl *D, ArrayRef<Expr *> Items,
                                const DeclContext *CurContext) {
  if (llvm::any_of(Items,
                   [](const Expr *E) { return E->isInstantiationDependent(); }))
    return false;
  if (const auto *FrD = dyn_cast<FriendDecl>(D)) {
    if (const NamedDecl *F = FrD->getFriendDecl())
      D = F;
    else if (const TypeSourceInfo *TSI = FrD->getFriendType())
      return !TSI->getType()->isInstantiationDependentType();
    else
      return false;
  }
  // (A friend function's own decorators run before it is made a friend: it
  // is declared in the class, \p CurContext, and is not its member.)
  if (D->getFriendObjectKind() == Decl::FOK_None &&
      !(isa<FunctionDecl>(D) && CurContext->isRecord() &&
        D->getDeclContext() != CurContext))
    return false;
  if (const auto *TD = dyn_cast<TagDecl>(D))
    return !TD->isDependentContext();
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    return !FD->getType()->isInstantiationDependentType() &&
           !FD->getQualifier().isDependent();
  return false;
}

void SemaDecorator::run(Decl *D, RunContext &Ctx, Replacement *R,
                        ArrayRef<Operation> Before) {
  // The decorators that run here, once: not those after a template-head,
  // which the declaration may have too (they run on each specialization).
  const TIDecoratorsAttr *A = nullptr;
  for (const auto *Each : D->specific_attrs<TIDecoratorsAttr>())
    if (!Each->getPerSpecialization())
      A = Each;
  SmallVector<Expr *, 4> Items;
  if (A)
    Items.append(A->decorators_begin(), A->decorators_begin() + A->decorators_size());
  // On a friend that names an entity not depending on the
  // template's parameters, in a member list read at each instantiation, the
  // decorators run once, when the list is first read.
  // (One that replaces the friend gives each specialization what replaces
  // it: it runs at each read.)
  bool Once = A && !R && Before.empty() &&
              S.TokenInjection().isReadingKeptClassCode() &&
              isIndependentFriend(D, Items, S.CurContext);
  unsigned Key = Once ? A->getLocation().getRawEncoding() : 0;
  if (Once && !IndependentFriendsRun.insert(Key).second)
    return;
  if (!R) {
    size_t Replaced = Replacements.size();
    if (A || !Before.empty())
      runDecorators(D, decoratedEntity(D), Items, Ctx, Before);
    if (Once && Replacements.size() != Replaced)
      IndependentFriendsRun.erase(Key);
    return;
  }
  // The first declaration of a replacement: after what it inherits, the
  // decorators of the original that had not run, then its own (@a @b @c D,
  // b replacing D by @x D2, is @c @x D2).
  Items.insert(Items.begin(), R->Rest.begin(), R->Rest.end());
  llvm::SaveAndRestore Depth(ReplaceDepth, R->Depth);
  // Its tokens, for a token decorator brought in later.
  if (sema::TokenInjectionHandler *H =
          S.TokenInjection().requireTokenInjectionHandler(R->Site)) {
    ArrayRef<Token> T = R->Tokens->tokens();
    size_t Begin;
    size_t End = H->replacementDeclarationEnd(T, Begin);
    if (End > Begin)
      mark(definitionKey(D),
           TIReplacementTokensAttr::CreateImplicit(
               S.Context,
               TokenSequence::create(S.Context, T.slice(Begin, End - Begin)),
               SourceRange(R->Site)));
  }
  SmallVector<Operation, 4> Inherited(R->Inherited.begin(),
                                      R->Inherited.end());
  Inherited.append(Before.begin(), Before.end());
  runDecorators(D, decoratedEntity(D), Items, Ctx, Inherited);
}

void SemaDecorator::noteAddedBase(CXXRecordDecl *RD, QualType Base,
                                  AccessSpecifier Access, bool Virtual,
                                  const TokenSequence *Init,
                                  SourceRange Site) {
  if (!isRunning(RD->getCanonicalDecl()))
    return;
  AddedBases[RD->getCanonicalDecl()].push_back(
      {Base, Access, Virtual, Init, Site});
}

void SemaDecorator::applyOperations(Decl *D, RunContext &Ctx,
                                    ArrayRef<Operation> Ops) {
  if (!Ops.empty())
    runDecorators(D, decoratedEntity(D), {}, Ctx, Ops);
}

/// The function \p D is, or the pattern of the function template it is.
static const FunctionDecl *asFunction(const Decl *D) {
  if (const auto *FT = dyn_cast_or_null<FunctionTemplateDecl>(D))
    return FT->getTemplatedDecl();
  return dyn_cast_or_null<FunctionDecl>(D);
}

bool SemaDecorator::takesTokens(const Decl *Metafn) const {
  const FunctionDecl *FD = asFunction(Metafn);
  if (!FD || FD->getNumNonObjectParams() != 1)
    return false;
  QualType T = FD->getNonObjectParameter(0)->getType().getNonReferenceType();
  return S.TokenInjection().isTokenSequenceType(T.getUnqualifiedType());
}

SmallVector<const Decl *, 4>
SemaDecorator::candidatesOf(const Expr *Callable) const {
  SmallVector<const Decl *, 4> Out;
  Callable = Callable->IgnoreParenImpCasts();
  if (const auto *DRE = dyn_cast<DeclRefExpr>(Callable)) {
    if (isa<FunctionDecl, FunctionTemplateDecl>(DRE->getDecl())) {
      Out.push_back(DRE->getDecl());
      return Out;
    }
  }
  if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(Callable)) {
    for (const NamedDecl *ND : ULE->decls())
      Out.push_back(ND->getUnderlyingDecl());
    return Out;
  }
  // An object is called through its operator().
  QualType T = Callable->getType().getNonReferenceType();
  auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition() || T->isDependentType())
    return Out;
  LookupResult R(S,
                 S.Context.DeclarationNames.getCXXOperatorName(OO_Call),
                 Callable->getExprLoc(), Sema::LookupOrdinaryName);
  S.LookupQualifiedName(R, RD);
  if (R.isAmbiguous())
    return Out;
  for (const NamedDecl *ND : R)
    Out.push_back(ND->getUnderlyingDecl());
  return Out;
}

bool SemaDecorator::takesTokens(const Expr *Callable) const {
  // The parameter type decides the kind; an overload set of
  // both kinds is an error (hasBothKinds).
  SmallVector<const Decl *, 4> C = candidatesOf(Callable);
  if (!C.empty())
    return llvm::all_of(C, [&](const Decl *D) { return takesTokens(D); });
  // Any other expression: a pointer or reference to a function
  // has the parameter type in its type.
  QualType T = Callable->getType().getNonReferenceType();
  if (const auto *PT = T->getAs<PointerType>())
    T = PT->getPointeeType();
  const auto *FPT = T->getAs<FunctionProtoType>();
  return FPT && FPT->getNumParams() == 1 &&
         S.TokenInjection().isTokenSequenceType(
             FPT->getParamType(0).getNonReferenceType().getUnqualifiedType());
}

bool SemaDecorator::hasBothKinds(const Expr *Callable) const {
  bool Tokens = false, Info = false;
  for (const Decl *D : candidatesOf(Callable)) {
    if (takesTokens(D)) {
      Tokens = true;
      continue;
    }
    const FunctionDecl *FD = asFunction(D);
    if (FD && FD->getNumNonObjectParams() == 1 &&
        FD->getNonObjectParameter(0)
            ->getType()
            .getNonReferenceType()
            ->isMetaInfoType())
      Info = true;
  }
  return Tokens && Info;
}

bool SemaDecorator::callOnTokens(Expr *Callable, ArrayRef<Token> Toks,
                                 SourceLocation Loc,
                                 SmallVectorImpl<Operation> &Ops) {
  // queue_injection in it means define_outside, applied once the
  // declaration has been parsed, like the other results.
  InjectionSource Source;
  Source.TokenDecoratorPlace = S.CurContext;
  DumpedRun Dumped(S.TokenInjection().getInjectionDump(), "decorator", Callable,
                   /*Target=*/"", Loc, /*Extra=*/"");
  sema::MandatedEvaluation Result;
  QualType ResultTy;
  {
    EnterExpressionEvaluationContext Eval(
        S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    Sema::NonSFINAEContext Reported(S);
    ExprResult Arg = S.TokenInjection().ActOnTokenSequenceLiteral(
        Loc, SourceRange(Loc), Toks, {});
    if (Arg.isInvalid())
      return false;
    Expr *Args[] = {Arg.get()};
    ExprResult Call = S.BuildCallExpr(/*Scope=*/nullptr, Callable, Loc, Args,
                                      Loc);
    if (Call.isInvalid() || Call.get()->containsErrors())
      return false;
    ResultTy = Call.get()->getType();
    if (!isDecoratorResult(ResultTy->getAsCXXRecordDecl())) {
      S.Diag(Loc, diag::err_ti_decorator_bad_return) << ResultTy;
      return false;
    }
    ExprResult Full = S.ActOnFinishFullExpr(Call.get(), Loc,
                                            /*DiscardedValue=*/false,
                                            /*IsConstexpr=*/true);
    if (Full.isInvalid())
      return false;
    sema::MandatedEvaluationOptions Opts;
    Opts.Source = Source;
    Result = sema::evaluateMandated(S, Full.get(), ConstantExprKind::Normal,
                                    Opts);
    Dumped.finish();
  }
  SmallVector<sema::PendingInjection, 2> Queued =
      S.TokenInjection().getEffectJournal().takePendingInjections(Source);
  if (!Result.EffectsKept) {
    if (!Result.alreadyDiagnosed() &&
        !S.TokenInjection().diagnoseEscapedMetaException(Result.Notes, Loc)) {
      S.Diag(Loc, diag::err_ti_decorator_not_constant);
      for (const PartialDiagnosticAt &Note : Result.Notes)
        S.Diag(Note.first, Note.second);
    }
    return false;
  }
  size_t Start = Ops.size();
  if (!readResult(Result.Val, ResultTy->getAsCXXRecordDecl(), Loc, Ops))
    return false;
  Dumped.operations(ArrayRef(Ops).drop_front(Start));
  return queuedFirst(Ops, Start, [&] {
    return queuedOperations(/*D=*/nullptr, Queued, Mode::Decorator, Loc, Ops);
  });
}

/// Whether \p Entity is an explicit specialization of a variable template:
/// replaced in place, as one made from the template.
static bool isExplicitVarSpecialization(const Decl *Entity) {
  const auto *VS = dyn_cast<VarTemplateSpecializationDecl>(Entity);
  return VS && !isa<VarTemplatePartialSpecializationDecl>(VS) &&
         VS->getSpecializationKind() == TSK_ExplicitSpecialization;
}

bool SemaDecorator::applyDecoratorResult(Decl *D, Decl *Entity,
                                         ArrayRef<Operation> Ops,
                                         RunContext &Ctx,
                                         SmallVectorImpl<Operation> &Later) {
  for (const Operation &Op : Ops) {
    if (!applyOpen(D, Entity, Op, Mode::Decorator, Ctx, Later))
      return false;
    // What the class's own decorators added: the declaration as it is now.
    if (Op.Kind == AddMembers && !Op.MemberOf && Op.Tokens &&
        !Op.Tokens->empty())
      AddedMembers[D->getCanonicalDecl()].push_back(Op);
  }
  return true;
}

bool SemaDecorator::takeThenOperations(Decl *D, SmallVectorImpl<Operation> &Ops,
                                       SmallVectorImpl<Expr *> &Next) {
  bool Named = true;
  for (auto It = Ops.begin(); It != Ops.end();) {
    if (It->Kind != Then) {
      ++It;
      continue;
    }
    if (Expr *E = nameMetafunction(D, It->Metafn, It->Site))
      Next.push_back(E);
    else
      Named = false;
    It = Ops.erase(It);
  }
  return Named;
}

bool SemaDecorator::replacesInPlace(const RunContext &Ctx,
                                    const Decl *Entity) const {
  return Ctx.Instantiating || Ctx.Specialization || Ctx.InPlaceClass ||
         isExplicitClassSpecialization(Entity) ||
         isExplicitVarSpecialization(Entity);
}

void SemaDecorator::runDecorators(Decl *D, Decl *Entity,
                                  ArrayRef<Expr *> Items, RunContext &Ctx,
                                  ArrayRef<Operation> Inherited) {
  llvm::TimeTraceScope Trace("RunDecorators", [&] {
    auto *ND = dyn_cast<NamedDecl>(Entity);
    return ND ? ND->getQualifiedNameAsString() : std::string();
  });
  Running.push_back(D->getCanonicalDecl());
  if (Ctx.InitializerPending)
    InitPending.push_back(D->getCanonicalDecl());
  llvm::scope_exit PopRunning([&] {
    Running.pop_back();
    if (Ctx.InitializerPending)
      InitPending.pop_back();
  });
  // Macros after '@' were expanded by the parser before the declaration.
  // then(^^f) inserts f after the decorator that returned it.
  SmallVector<Expr *, 4> Decorators(Items.begin(), Items.end());
  // What waits for the final entity, from every decorator that ran (also
  // when a later one fails).
  SmallVector<Operation, 4> Later;
  // In-place replacements of a specialization in a row: the replacement's
  // decorators continue this loop.
  unsigned InPlace = ReplaceDepth;
  if (applyDecoratorResult(D, Entity, Inherited, Ctx, Later)) {
    for (unsigned I = 0; I != Decorators.size(); ++I) {
      SmallVector<Operation, 4> Ops;
      // Only one brought in by then() takes tokens here: the parser ran the
      // written ones before the declaration was parsed.
      if (!(takesTokens(Decorators[I])
                ? callLate(D, Decorators[I], Ops)
                : call(D, Entity, Decorators[I], Mode::Decorator, Ops)))
        break;
      // then(^^f): f runs next, on the entity, or on the tokens of the
      // declaration as they stand if it takes tokens.
      SmallVector<Expr *, 2> Next;
      if (!takeThenOperations(D, Ops, Next))
        break;
      Decorators.insert(Decorators.begin() + I + 1, Next.begin(), Next.end());
      const auto *Rep = llvm::find_if(
          Ops, [](const Operation &Op) { return Op.Kind == Replace; });
      // A parameter is part of the type of its function.
      if (Rep != Ops.end() && isa<ParmVarDecl>(Entity)) {
        S.Diag(Rep->Site, diag::err_ti_replace_parameter);
        break;
      }
      if (Rep != Ops.end() && replacesInPlace(Ctx, Entity)) {
        if (++InPlace >= 256) {
          S.Diag(Rep->Site, diag::err_ti_replace_recursion)
              << cast<NamedDecl>(Entity) << 256;
          break;
        }
        if (!replaceSpecialization(D, Entity, *Rep, Ops, Ctx, Later,
                                   Decorators))
          break;
        continue;
      }
      if (Rep != Ops.end()) {
        // What waits for the entity goes to the replacement.
        if (replace(D, Entity, *Rep, Ops, Ctx, Later,
                    ArrayRef<Expr *>(Decorators).drop_front(I + 1)))
          return;
        break;
      }
      // -fdump-lang-class-final: what its operations add.
      TokenInjectionDump::OriginScope Origin(
          S.TokenInjection().getClassFinalDump(), D, Decorators[I],
          Decorators[I]->getBeginLoc());
      if (!applyDecoratorResult(D, Entity, Ops, Ctx, Later))
        break;
      drainPassed();
    }
  }
  drainPassed();
  queueFinal(D, Later, /*AtEnd=*/false, Ctx.Specialization);
}

bool SemaDecorator::checkReplaceAlone(const Operation &Op,
                                      ArrayRef<Operation> Ops) {
  // The other operations of the result would act on the discarded entity.
  for (const Operation &Other : Ops) {
    if (&Other != &Op && (Other.Kind == AddMembers || Other.Kind == Discard ||
                          Other.Kind == Replace)) {
      S.Diag(Other.Site, diag::err_ti_replace_combined)
          << actionName(Other.Kind);
      return false;
    }
  }
  return true;
}

bool SemaDecorator::checkFirstDeclaration(Decl *D, Decl *Entity,
                                          const Operation &Op,
                                          const RunContext &Ctx) {
  // Only at the first declaration: an earlier one could have been used.
  auto *Old = cast<NamedDecl>(Entity);
  if (Ctx.DeclaredBefore) {
    S.Diag(Op.Site, diag::err_ti_replace_redeclaration) << Old;
    S.Diag(Ctx.DeclaredBefore->getLocation(), diag::note_ti_replace_earlier)
        << Old;
    return false;
  }
  for (Decl *X : {D, Entity}) {
    for (Decl *Prev = X->getPreviousDecl(); Prev;
         Prev = Prev->getPreviousDecl()) {
      // Written before this one: not the specialization that deduction
      // formed to match an explicit specialization with its template.
      if (Prev->isImplicit() ||
          !S.getSourceManager().isBeforeInTranslationUnit(Prev->getLocation(),
                                                          D->getBeginLoc()))
        continue;
      S.Diag(Op.Site, diag::err_ti_replace_redeclaration) << Old;
      S.Diag(Prev->getLocation(), diag::note_ti_replace_earlier) << Old;
      return false;
    }
  }
  return true;
}

void SemaDecorator::passClassHooks(CXXRecordDecl *RD, Replacement &R) {
  const CXXRecordDecl *Key = RD->getCanonicalDecl();
  // What came from the members of the old class goes with them.
  dropMemberFinals(RD);
  auto Inherit = [&](int Kind, const Decl *Metafn, SourceLocation Loc) {
    Operation Hooked;
    Hooked.Kind = Kind;
    Hooked.Metafn = Metafn;
    Hooked.Site = Loc;
    R.Inherited.push_back(Hooked);
  };
  llvm::erase_if(Completing, [&](const Hook &H) {
    if (H.Class->getCanonicalDecl() != Key)
      return false;
    if (!H.FromMember)
      Inherit(OnClassCompleting, H.Metafn, H.Loc);
    return true;
  });
  auto TakeHooks = [&](auto &Map, int Kind) {
    auto It = Map.find(Key);
    if (It == Map.end())
      return;
    for (auto &[Metafn, Loc] : It->second)
      Inherit(Kind, Metafn, Loc);
    Map.erase(It);
  };
  TakeHooks(DerivedHooks, OnDerived);
  TakeHooks(InstantiationHooks, OnInstantiation);
}

bool SemaDecorator::replace(Decl *D, Decl *Entity, const Operation &Op,
                            ArrayRef<Operation> Ops, RunContext &Ctx,
                            SmallVectorImpl<Operation> &Later,
                            ArrayRef<Expr *> Rest) {
  if (!checkReplaceAlone(Op, Ops) || !checkFirstDeclaration(D, Entity, Op, Ctx))
    return false;
  // The injection chain has a limit.
  constexpr unsigned MaxReplaceDepth = 256;
  if (ReplaceDepth >= MaxReplaceDepth) {
    S.Diag(Op.Site, diag::err_ti_replace_recursion)
        << cast<NamedDecl>(Entity) << MaxReplaceDepth;
    return false;
  }
  auto R = std::make_unique<Replacement>();
  R->Old = D;
  R->Tokens = Op.Tokens;
  R->Site = Op.Site;
  R->Depth = ReplaceDepth + 1;
  // What the decorators that ran queued for the entity: define_outside and
  // on_finalize, then the hooks attached to it (on_class_completing of the
  // class itself, on_derived, on_instantiation); then the rest of this
  // result.
  R->Inherited.append(Later.begin(), Later.end());
  Later.clear();
  CXXRecordDecl *RD = dyn_cast<CXXRecordDecl>(D);
  if (auto *CT = dyn_cast<ClassTemplateDecl>(Entity))
    RD = CT->getTemplatedDecl();
  if (RD)
    passClassHooks(RD, *R);
  // Members and bases that the decorators before this one added are part of
  // the declaration that is replaced: the new class has only what the
  // replacing tokens say.
  AddedMembers.erase(D->getCanonicalDecl());
  if (RD)
    AddedBases.erase(RD->getCanonicalDecl());
  for (const Operation &Other : Ops)
    if (&Other != &Op && Other.Kind != Keep)
      R->Inherited.push_back(Other);
  R->Rest.assign(Rest.begin(), Rest.end());
  // The declaration thrown away stays reachable through a reflection taken
  // before: it gets a linkage name of its own, as a discarded entity does.
  SmallVector<Token, 32> OldToks;
  declarationTokens(Entity, OldToks);
  S.TokenInjection().tagDiscardedEntity(Entity, OldToks);
  S.OpenEntity().discardEntity(Entity, /*Replaced=*/true, Op.Site);
  // What at_runtime queued for its members goes with it.
  S.TokenInjection().getEffectJournal().dropAtRuntimeOfMembers(Entity);
  Replacements.push_back(std::move(R));
  return true;
}

/// Whether \p Tok is an entity token (std::meta::decl_of) for
/// \p D: the class, the variable, or a specialization of the alias template.
static bool entityTokenNames(const Token &Tok, const Decl *D) {
  const ConstantExpr *CE = TokenSequence::getBoundValue(Tok);
  if (!CE || !CE->getType()->isMetaInfoType() ||
      !CE->getAPValueResult().isReflection())
    return false;
  ReflectionValue RV = CE->getAPValueResult().getReflection();
  if (RV.isDeclaration())
    return RV.castAsDeclaration()->getCanonicalDecl() == D->getCanonicalDecl();
  if (!RV.isType())
    return false;
  QualType T = RV.castAsType();
  if (const auto *TD = dyn_cast<TypeAliasTemplateDecl>(D)) {
    const auto *TST = T->getAs<TemplateSpecializationType>();
    const TemplateDecl *Named =
        TST ? TST->getTemplateName().getAsTemplateDecl() : nullptr;
    return TST && TST->isTypeAlias() && Named &&
           Named->getCanonicalDecl() == TD->getCanonicalDecl();
  }
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  return RD && RD->getCanonicalDecl() == D->getCanonicalDecl();
}

bool SemaDecorator::isExplicitClassSpecialization(const Decl *Entity) {
  const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(Entity);
  return CTS && !isa<ClassTemplatePartialSpecializationDecl>(CTS) &&
         CTS->getSpecializationKind() == TSK_ExplicitSpecialization &&
         CTS->isBeingDefined();
}

bool SemaDecorator::isReplacedVarSpecialization(const VarDecl *VS) const {
  return VS->getCanonicalDecl()->hasAttr<TIReplacedSpecializationAttr>();
}

/// Where the initializer of the variable declaration \p Decl, whose name is
/// at \p NameAt, begins: its '=' or '{' outside brackets; the size of
/// \p Decl if it has none.
static size_t initializerStart(ArrayRef<Token> Decl, size_t NameAt) {
  unsigned Depth = 0;
  for (size_t I = NameAt + 1; I != Decl.size(); ++I) {
    if (!Depth && Decl[I].isOneOf(tok::equal, tok::l_brace))
      return I;
    if (Decl[I].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (Decl[I].isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             Depth)
      --Depth;
  }
  return Decl.size();
}

/// Whether \p Tok is the keyword \p K; a keyword in a token sequence may
/// still be an identifier token.
static bool isKeyword(const Token &Tok, tok::TokenKind K) {
  return Tok.is(K) || (Tok.is(tok::identifier) && Tok.getIdentifierInfo() &&
                       Tok.getIdentifierInfo()->getTokenID() == K);
}

/// The type-id of the variable declaration \p Decl before \p InitAt: the
/// tokens without the name at \p NameAt and the specifiers; constexpr and
/// inline are reported in \p Constexpr and \p Inline.
static SmallVector<Token, 16> variableTypeTokens(ArrayRef<Token> Decl,
                                                 size_t NameAt, size_t InitAt,
                                                 bool &Constexpr,
                                                 bool &Inline) {
  SmallVector<Token, 16> Type;
  for (size_t I = 0; I != InitAt; ++I) {
    if (I == NameAt)
      continue;
    const Token &Tok = Decl[I];
    if (I < NameAt) {
      if (isKeyword(Tok, tok::kw_constexpr)) {
        Constexpr = true;
        continue;
      }
      if (isKeyword(Tok, tok::kw_inline)) {
        Inline = true;
        continue;
      }
      if (isKeyword(Tok, tok::kw_static) || isKeyword(Tok, tok::kw_extern) ||
          isKeyword(Tok, tok::kw_thread_local) ||
          isKeyword(Tok, tok::kw_constinit))
        continue;
    }
    Type.push_back(Tok);
  }
  return Type;
}

std::optional<size_t>
SemaDecorator::specializationNameAt(ArrayRef<Token> Decl,
                                    VarTemplateSpecializationDecl *VS,
                                    SourceLocation Site) {
  // The name is an entity token for the specialization (std::meta::decl_of,
  // or \(v)), not 'template <>' or the template's name.
  if (!Decl.empty() && Decl.front().is(tok::kw_template)) {
    S.Diag(Site, diag::err_ti_replace_spec_decl_of) << VS << 0;
    return std::nullopt;
  }
  const IdentifierInfo *Name = VS->getIdentifier();
  for (size_t I = 0; I != Decl.size(); ++I) {
    if (entityTokenNames(Decl[I], VS))
      return I;
    if (Decl[I].is(tok::identifier) && Decl[I].getIdentifierInfo() == Name &&
        !(I && Decl[I - 1].isOneOf(tok::coloncolon, tok::period, tok::arrow))) {
      S.Diag(Site, diag::err_ti_replace_spec_decl_of) << VS << 1;
      return std::nullopt;
    }
  }
  S.Diag(Site, diag::err_ti_replace_kind) << VS;
  return std::nullopt;
}

bool SemaDecorator::specializationTypeContext(VarTemplateSpecializationDecl *VS,
                                              SourceLocation Site,
                                              InjectionContext &IC) {
  // An explicit specialization: its type is read where it is declared; one
  // made from the template: with the template parameters bound to its
  // arguments.
  if (VS->getSpecializationKind() == TSK_ExplicitSpecialization) {
    IC.Loc = Site;
    IC.Context = VS->getDeclContext();
  } else {
    const VarDecl *Pattern = VS->getTemplateInstantiationPattern();
    if (!Pattern) {
      S.Diag(Site, diag::err_ti_replace_kind) << VS;
      return false;
    }
    MultiLevelTemplateArgumentList Args = S.getTemplateInstantiationArgs(VS);
    IC = InjectionContext(S.TokenInjection().makeSpecializationSite(
        Pattern, VS->getDeclContext(), Args, Site));
  }
  IC.Owner = VS;
  return true;
}

TypeSourceInfo *SemaDecorator::parseSpecializationType(
    ArrayRef<Token> Toks, const InjectionContext &IC, const Decl *Pattern,
    Decl *Entity, const MultiLevelTemplateArgumentList &Args,
    SourceLocation Site) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Site);
  if (!H)
    return nullptr;
  SmallVector<Token, 16> Type(Toks);
  S.getPreprocessor().relocateInjectedTokens(Type, SourceRange(Site),
                                             SrcMgr::ExpansionKind::Injection);
  InjectedResult R;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  // A variadic pattern: the type is read as template code in its context,
  // and instantiated.
  if (Pattern && S.TokenInjection().readsAsTemplateCode(Pattern)) {
    if (!S.TokenInjection().parseAsTemplateCode(
            Pattern, const_cast<DeclContext *>(Pattern->getDeclContext()),
            InjectedPosition::TypeId, Type, /*Owner=*/nullptr, Args, Site, R) ||
        !R.Type)
      return nullptr;
    Sema::InstantiatingTemplate Inst(S, Site, Entity);
    if (Inst.isInvalid())
      return nullptr;
    return S.SubstType(R.Type, Args, Site, DeclarationName());
  }
  if (!H->ParseInjected(InjectedPosition::TypeId, Type, IC, R))
    return nullptr;
  return R.Type;
}

void SemaDecorator::redeclareVarSpecialization(
    VarTemplateSpecializationDecl *VS, TypeSourceInfo *TSI, bool Constexpr,
    bool Inline, SourceLocation Site) {
  // As in a declarator: constexpr makes an object const.
  QualType Ty = TSI->getType();
  if (Constexpr && Ty->isObjectType() && !Ty.isConstQualified()) {
    Ty.addConst();
    TSI =
        S.Context.getTrivialTypeSourceInfo(Ty, TSI->getTypeLoc().getBeginLoc());
  }
  VS->setType(Ty);
  VS->setTypeSourceInfo(TSI);
  mark(VS->getCanonicalDecl(), TIReplacedSpecializationAttr::CreateImplicit(
                                   S.Context, SourceRange(Site)));
  VS->setConstexpr(Constexpr);
  if (Inline)
    VS->setInlineSpecified();
}

bool SemaDecorator::replaceVarSpecialization(
    VarTemplateSpecializationDecl *VS, const Operation &Op,
    SmallVectorImpl<Operation> &Later) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H || !generatedDepthOk(Op.Tokens, Op.Site))
    return false;
  auto BadKind = [&] {
    S.Diag(Op.Site, diag::err_ti_replace_kind) << VS;
    return false;
  };
  ArrayRef<Token> T = Op.Tokens->tokens();
  size_t Begin;
  size_t End = H->replacementDeclarationEnd(T, Begin);
  if (End == Begin)
    return BadKind();
  // [specifiers] type-specifiers declarator-with-the-name [initializer]: the
  // type-id is the tokens without the name, the specifiers and the
  // initializer.
  ArrayRef<Token> Decl = T.slice(Begin, End - Begin);
  if (!Decl.empty() && Decl.back().is(tok::semi))
    Decl = Decl.drop_back();
  std::optional<size_t> NameAt = specializationNameAt(Decl, VS, Op.Site);
  if (!NameAt)
    return false;
  size_t InitAt = initializerStart(Decl, *NameAt);
  bool Constexpr = false, Inline = false;
  SmallVector<Token, 16> Type =
      variableTypeTokens(Decl, *NameAt, InitAt, Constexpr, Inline);
  if (Type.empty())
    return BadKind();
  InjectionContext IC;
  if (!specializationTypeContext(VS, Op.Site, IC))
    return false;
  // An explicit specialization's type is its own; one made from the template
  // is given with its arguments.
  const VarDecl *Pattern =
      VS->getSpecializationKind() == TSK_ExplicitSpecialization
          ? nullptr
          : VS->getTemplateInstantiationPattern();
  TypeSourceInfo *TSI =
      parseSpecializationType(Type, IC, Pattern, VS,
                              Pattern ? S.getTemplateInstantiationArgs(VS)
                                      : MultiLevelTemplateArgumentList(),
                              Op.Site);
  if (!TSI)
    return false;
  redeclareVarSpecialization(VS, TSI, Constexpr, Inline, Op.Site);
  // The initializer of the tokens (none: none), parsed in place of the
  // template's (initializeSpecialization).
  GivenCode Old;
  give(givenKey(VS),
       TokenSequence::create(S.Context, Decl.drop_front(InitAt)), Op.Site,
       Old);
  deferRest(Op, T.drop_front(End), Later);
  return true;
}

/// Whether \p Var is the variable of the condition of a for in \p S.
static bool isForCondition(const Stmt *S, const VarDecl *Var) {
  if (!S)
    return false;
  if (const auto *F = dyn_cast<ForStmt>(S); F && F->getConditionVariable() == Var)
    return true;
  for (const Stmt *Child : S->children())
    if (isForCondition(Child, Var))
      return true;
  return false;
}

/// The token that ends the declaration of the variable \p Var of a
/// statement place: ':' of a range-for, ')' of the condition of
/// an if, a switch or a while, ';' otherwise.
static tok::TokenKind statementPlaceEnd(const VarDecl *Var) {
  if (Var->isCXXForRangeDecl())
    return tok::colon;
  if (!Var->isCXXCondDecl())
    return tok::semi;
  const Decl *Owner = Decl::castFromDeclContext(Var->getDeclContext());
  return isForCondition(Owner->getBody(), Var) ? tok::semi : tok::r_paren;
}

/// An access specifier \p AS and its ':', at \p Loc.
static std::pair<Token, Token> accessSpecifierTokens(Preprocessor &PP,
                                                     AccessSpecifier AS,
                                                     SourceLocation Loc) {
  Token Tok;
  Tok.startToken();
  StringRef Spelling = AS == AS_private     ? "private"
                       : AS == AS_protected ? "protected"
                                            : "public";
  Tok.setKind(AS == AS_private     ? tok::kw_private
              : AS == AS_protected ? tok::kw_protected
                                   : tok::kw_public);
  Tok.setIdentifierInfo(PP.getIdentifierInfo(Spelling));
  Tok.setLocation(Loc);
  Token Colon;
  Colon.startToken();
  Colon.setKind(tok::colon);
  Colon.setLocation(Loc);
  return {Tok, Colon};
}

std::optional<SemaDecorator::ReplacementTokens>
SemaDecorator::replacementTokens(const Operation &Op, const NamedDecl *Old,
                                 bool InStatement) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H)
    return std::nullopt;
  ReplacementTokens RT{H, Op.Tokens->tokens(), 0, 0};
  RT.End = H->replacementDeclarationEnd(RT.Tokens, RT.Begin, InStatement);
  if (RT.End == RT.Begin) {
    S.Diag(Op.Site, diag::err_ti_replace_kind) << Old;
    return std::nullopt;
  }
  if (!generatedDepthOk(Op.Tokens, Op.Site))
    return std::nullopt;
  return RT;
}

void SemaDecorator::deferRest(const Operation &Op, ArrayRef<Token> Rest,
                              SmallVectorImpl<Operation> &Later) {
  if (Rest.empty())
    return;
  Operation Outside;
  Outside.Kind = DefineOutside;
  Outside.Tokens = TokenSequence::create(S.Context, Rest);
  Outside.Site = Op.Site;
  Later.push_back(Outside);
}

bool SemaDecorator::checkReplacedBy(Decl *Old, SourceLocation Site, Decl *New) {
  Replacement R;
  R.Old = Old;
  R.Site = Site;
  return checkReplacement(R, New);
}

bool SemaDecorator::applyOtherOperations(Decl *D, Decl *Entity,
                                         const Operation &Op,
                                         ArrayRef<Operation> Ops,
                                         RunContext &Ctx,
                                         SmallVectorImpl<Operation> &Later) {
  for (const Operation &Other : Ops)
    if (&Other != &Op && Other.Kind != Keep &&
        !applyOpen(D, Entity, Other, Mode::Decorator, Ctx, Later))
      return false;
  return true;
}

bool SemaDecorator::replaceStatementVariable(Decl *&D, Decl *&Entity,
                                             const Operation &Op,
                                             RunContext &Ctx) {
  // The first declaration of the tokens is parsed as a declaration of that
  // place, with the names visible there; the statement is instantiated with
  // it (TemplateDeclInstantiator::VisitVarDecl).
  auto *Var = cast<VarDecl>(Entity);
  std::optional<ReplacementTokens> RT =
      replacementTokens(Op, Var, /*InStatement=*/true);
  if (!RT)
    return false;
  InjectionContext IC(S.TokenInjection().makeSpecializationSite(
      Ctx.StatementPattern, Var->getDeclContext(), *Ctx.StatementArgs,
      Op.Site));
  S.TokenInjection().addLocalFrame(IC, Ctx.StatementPattern, Var,
                                   /*WithVariable=*/false);
  IC.Loc = Op.Site;
  IC.StatementEnd = statementPlaceEnd(Ctx.StatementPattern);
  SmallVector<Token, 16> Toks(RT->Tokens.begin() + RT->Begin, RT->Tokens.end());
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(Op.Site),
                                             SrcMgr::ExpansionKind::Injection);
  S.OpenEntity().discardEntity(Entity, /*Replaced=*/true, Op.Site);
  InjectedResult Parsed;
  {
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    RT->Handler->ParseInjected(InjectedPosition::StatementVariable, Toks, IC,
                               Parsed);
  }
  auto *New =
      Parsed.Decls.empty() ? nullptr : dyn_cast<VarDecl>(Parsed.Decls.front());
  if (!checkReplacedBy(Entity, Op.Site, New))
    return false;
  if (Var->isCXXCondDecl())
    New->setCXXCondDecl();
  LocalReplacements[Entity] = New;
  // The pattern's variable means the replacement in what follows.
  if (auto *Found = S.CurrentInstantiationScope->findInstantiationOf(
          Ctx.StatementPattern))
    *Found = New;
  Entity = New;
  D = New;
  return true;
}

bool SemaDecorator::replaceLocalDeclaration(Decl *&D, Decl *&Entity,
                                            const Operation &Op,
                                            SmallVectorImpl<Operation> &Later) {
  auto *Old = cast<NamedDecl>(Entity);
  std::optional<ReplacementTokens> RT = replacementTokens(Op, Old);
  if (!RT)
    return false;
  S.OpenEntity().discardEntity(Entity, /*Replaced=*/true, Op.Site);
  SmallVector<Decl *, 2> Declared;
  {
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    if (!S.TokenInjection().injectIntoInstantiatedBlock(
            TokenSequence::create(S.Context, RT->Tokens.take_front(RT->End)),
            SourceRange(Op.Site), Declared)) {
      S.Diag(Op.Site, diag::err_ti_decorator_action_unsupported)
          << actionName(Replace);
      return false;
    }
  }
  Decl *New = nullptr;
  for (Decl *N : Declared)
    if (auto *ND = dyn_cast<NamedDecl>(N);
        ND && ND->getDeclName() == Old->getDeclName()) {
      New = ND;
      break;
    }
  if (!checkReplacedBy(Entity, Op.Site, New))
    return false;
  LocalReplacements[Entity] = New;
  deferRest(Op, RT->Tokens.drop_front(RT->End), Later);
  Entity = New;
  D = New;
  return true;
}

bool SemaDecorator::replaceInstantiatedMember(
    Decl *&D, Decl *&Entity, const Operation &Op, CXXRecordDecl *Class,
    FriendDecl *AsFriend, SmallVectorImpl<Operation> &Later) {
  auto *Old = cast<NamedDecl>(Entity);
  std::optional<ReplacementTokens> RT = replacementTokens(Op, Old);
  if (!RT)
    return false;
  Decl *InClass = Entity;
  if (TemplateDecl *TD = Entity->getDescribedTemplate())
    InClass = TD;
  if (AsFriend)
    InClass = AsFriend;
  assert(Class->containsDecl(InClass) && "a member of another class");
  // What waits for it from its own members goes with it.
  if (auto *Nested = dyn_cast<CXXRecordDecl>(Entity))
    dropMemberFinals(Nested);
  S.TokenInjection().getEffectJournal().dropAtRuntimeOfMembers(Entity);
  if (sema::OpenClass *OC = S.OpenEntity().getOpenClass(Class))
    S.OpenEntity().removeMembers(*OC, InClass);
  else
    Class->removeDecl(InClass);
  // In the access of the member, unless the tokens say otherwise.
  SmallVector<Token, 32> Toks;
  auto [Acc, Colon] =
      accessSpecifierTokens(S.getPreprocessor(), InClass->getAccess(),
                            RT->Tokens[RT->Begin].getLocation());
  Toks.push_back(Acc);
  Toks.push_back(Colon);
  Toks.append(RT->Tokens.begin(), RT->Tokens.begin() + RT->End);
  {
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    S.TokenInjection().injectIntoInstantiatedClass(
        Class, TokenSequence::create(S.Context, Toks), SourceRange(Op.Site));
  }
  Decl *New = nullptr;
  if (AsFriend) {
    for (Decl *M : Class->decls())
      if (auto *FrD = dyn_cast<FriendDecl>(M))
        if (NamedDecl *F = FrD->getFriendDecl();
            FrD != AsFriend && F && F->getDeclName() == Old->getDeclName())
          New = F;
  } else {
    for (NamedDecl *ND : Class->lookup(Old->getDeclName()))
      if (ND != InClass && Class->containsDecl(ND))
        New = ND;
  }
  if (!checkReplacedBy(Entity, Op.Site, New))
    return false;
  deferRest(Op, RT->Tokens.drop_front(RT->End), Later);
  Entity = New;
  D = New;
  if (auto *TD = dyn_cast<TemplateDecl>(New))
    D = TD->getTemplatedDecl();
  return true;
}

bool SemaDecorator::replaceSpecialization(Decl *&D, Decl *&Entity,
                                         const Operation &Op,
                                         ArrayRef<Operation> Ops,
                                         RunContext &Ctx,
                                         SmallVectorImpl<Operation> &Later,
                                         SmallVectorImpl<Expr *> &Decorators) {
  if (!checkReplaceAlone(Op, Ops))
    return false;
  auto *Old = cast<NamedDecl>(Entity);
  // A specialization of a function template is not replaced.
  if (auto *FD = dyn_cast<FunctionDecl>(Entity);
      FD && FD->isFunctionTemplateSpecialization()) {
    S.Diag(Op.Site, diag::err_ti_replace_function_specialization) << Old;
    return false;
  }
  // An enumerator of a specialization: the tokens are enumerators, declared
  // in its place, as in a definition that is not a template
  // (ParseEnumBody); the enumerators after them follow.
  if (auto *EC = dyn_cast<EnumConstantDecl>(Entity); EC && Ctx.Instantiating)
    return replaceEnumerator(EC, D, Entity, Op, Ops, Ctx, Later);
  // A variable of a for-init, an init-statement, a condition or a range-for.
  if (Ctx.StatementPattern)
    return replaceStatementVariable(D, Entity, Op, Ctx) &&
           applyOtherOperations(D, Entity, Op, Ops, Ctx, Later);
  // A block-scope declaration of a function template specialization: the
  // tokens are parsed in its place in the instantiated body, with the names
  // visible there (InjectedTokensForm::Declaration).
  if (Ctx.Instantiating && isa<VarDecl, TypedefNameDecl, EnumDecl>(Entity) &&
      Entity->getDeclContext()->isFunctionOrMethod())
    return replaceLocalDeclaration(D, Entity, Op, Later) &&
           applyOtherOperations(D, Entity, Op, Ops, Ctx, Later);
  // A member of the class being instantiated; a friend function is a member
  // of its class through the friend declaration.
  auto *RD = dyn_cast<CXXRecordDecl>(Entity);
  auto *Class = dyn_cast<CXXRecordDecl>(Entity->getDeclContext());
  FriendDecl *AsFriend = nullptr;
  if (Entity->getFriendObjectKind() != Decl::FOK_None)
    if (auto *LC = dyn_cast<CXXRecordDecl>(Entity->getLexicalDeclContext()))
      if ((AsFriend = SemaOpenEntity::friendDeclarationOf(LC, Entity)))
        Class = LC;
  if (Ctx.Instantiating && Class && Class != Entity &&
      Class->isBeingDefined() && !(RD && RD->isBeingDefined()))
    return replaceInstantiatedMember(D, Entity, Op, Class, AsFriend, Later) &&
           applyOtherOperations(D, Entity, Op, Ops, Ctx, Later);
  // A specialization of a variable template, declared again by the tokens
  // as a variable of the same name.
  if (auto *VS = dyn_cast<VarTemplateSpecializationDecl>(Entity);
      VS && !isa<VarTemplatePartialSpecializationDecl>(VS))
    return replaceVarSpecialization(VS, Op, Later) &&
           applyOtherOperations(D, Entity, Op, Ops, Ctx, Later);
  // A class not defined here (the class of a friend declaration of a class
  // template) was declared by the template, before this specialization.
  if (RD && !RD->isBeingDefined()) {
    S.Diag(Op.Site, diag::err_ti_replace_redeclaration) << Old;
    S.Diag(RD->getLocation(), diag::note_ti_replace_earlier) << Old;
    return false;
  }
  assert(RD && (Ctx.Instantiating || Ctx.InPlaceClass ||
                isExplicitClassSpecialization(RD)) &&
         "replaced at a specialization");
  SmallVector<Operation, 4> TokenOps;
  if (!replaceClassInPlace(RD, Op, Ctx, Later, Decorators, TokenOps))
    return false;
  for (const Operation &Other : TokenOps)
    if (!applyOpen(D, Entity, Other, Mode::Decorator, Ctx, Later))
      return false;
  return applyOtherOperations(D, Entity, Op, Ops, Ctx, Later);
}

bool SemaDecorator::replaceEnumerator(EnumConstantDecl *EC, Decl *&D,
                                     Decl *&Entity, const Operation &Op,
                                     ArrayRef<Operation> Ops, RunContext &Ctx,
                                     SmallVectorImpl<Operation> &Later) {
  auto *Enum = cast<EnumDecl>(EC->getDeclContext());
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H || !generatedDepthOk(Op.Tokens, Op.Site))
    return false;
  // Names are looked up as in the members of the specialization.
  InjectionContext EnumCtx;
  if (auto *Class = dyn_cast<CXXRecordDecl>(Enum->getDeclContext()))
    if (const InjectionSite *IS = S.TokenInjection().getInstantiationSite(Class))
      EnumCtx = InjectionContext(*IS);
  EnumCtx.Loc = Op.Site;
  EnumCtx.Context = Enum;
  EnumCtx.Owner = Enum;
  Enum->removeDecl(EC);
  SmallVector<Token, 16> Toks(Op.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(
      Toks, SourceRange(Op.Site), SrcMgr::ExpansionKind::Injection);
  InjectedResult IR;
  {
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    H->ParseInjected(InjectedPosition::Enumerators, Toks, EnumCtx, IR);
  }
  Replacement R;
  R.Old = Entity;
  R.Site = Op.Site;
  if (!checkReplacement(R, IR.Decls.empty() ? nullptr : IR.Decls.front()))
    return false;
  Entity = D = IR.Decls.front();
  for (const Operation &Other : Ops)
    if (&Other != &Op && Other.Kind != Keep &&
        !applyOpen(D, Entity, Other, Mode::Decorator, Ctx, Later))
      return false;
  return true;
}

/// The index after the bracket group that starts at \p J in \p T.
static size_t afterGroup(ArrayRef<Token> T, size_t J) {
  unsigned Depth = 0;
  for (; J != T.size(); ++J) {
    if (T[J].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T[J].isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             --Depth == 0)
      return J + 1;
  }
  return J;
}

/// The index after the template argument list whose '<' is at \p I in \p T.
static size_t afterTemplateArguments(ArrayRef<Token> T, size_t I) {
  unsigned Angle = 0;
  for (; I != T.size(); ++I) {
    if (T[I].isOneOf(tok::l_paren, tok::l_square)) {
      I = afterGroup(T, I) - 1;
      continue;
    }
    if (T[I].is(tok::less))
      ++Angle;
    else if (T[I].is(tok::greater) && --Angle == 0)
      return I + 1;
  }
  return I;
}

std::optional<SemaDecorator::ClassDefinitionTokens>
SemaDecorator::readClassDefinition(ArrayRef<Token> T, CXXRecordDecl *RD,
                                   SourceLocation Site) {
  // [access-specifiers] [template < >] [decorators, attributes] class-key
  // [attributes] name [<arguments>] [final] [base-clause] { members } ;
  // then the declarations that go where define_outside puts them.
  auto BadKind = [&] {
    S.Diag(Site, diag::err_ti_replace_kind) << RD;
    return std::nullopt;
  };
  auto At = [&](size_t J) -> const Token * {
    return J < T.size() ? &T[J] : nullptr;
  };
  ClassDefinitionTokens CD;
  size_t I = 0;
  while (At(I + 1) &&
         T[I].isOneOf(tok::kw_public, tok::kw_protected, tok::kw_private) &&
         T[I + 1].is(tok::colon))
    I += 2;
  // An instantiated specialization is declared with std::meta::decl_of of it
  // (its name an entity token), not with 'template <>' or the name of its
  // template.
  bool Instantiated = isa<ClassTemplateSpecializationDecl>(RD) &&
                      !isExplicitClassSpecialization(RD);
  if (At(I + 2) && T[I].is(tok::kw_template) && T[I + 1].is(tok::less) &&
      T[I + 2].is(tok::greater)) {
    if (Instantiated) {
      S.Diag(Site, diag::err_ti_replace_spec_decl_of) << RD << 0;
      return std::nullopt;
    }
    I += 3;
  }
  CD.PrefixBegin = I;
  while (At(I) && !At(I)->isOneOf(tok::kw_struct, tok::kw_class, tok::kw_union))
    I = At(I)->isOneOf(tok::l_paren, tok::l_square) ? afterGroup(T, I) : I + 1;
  if (!At(I))
    return BadKind();
  CD.KeyIdx = I++;
  CD.AttrBegin = I;
  while (At(I) && (At(I)->is(tok::l_square) || At(I)->is(tok::kw_alignas)))
    I = afterGroup(T, At(I)->is(tok::kw_alignas) ? I + 1 : I);
  CD.AttrEnd = I;
  bool Named = At(I) && At(I)->is(tok::identifier) &&
               At(I)->getIdentifierInfo() == RD->getIdentifier();
  if (Named && Instantiated) {
    S.Diag(Site, diag::err_ti_replace_spec_decl_of) << RD << 1;
    return std::nullopt;
  }
  if (!Named && !(At(I) && entityTokenNames(*At(I), RD)))
    return BadKind();
  ++I;
  // The template arguments of an explicit specialization.
  if (At(I) && At(I)->is(tok::less))
    I = afterTemplateArguments(T, I);
  if (At(I) && At(I)->is(tok::identifier) &&
      At(I)->getIdentifierInfo()->isStr("final"))
    CD.Final = &T[I++];
  CD.BaseBegin = I;
  while (At(I) && !At(I)->is(tok::l_brace))
    I = At(I)->isOneOf(tok::l_paren, tok::l_square) ? afterGroup(T, I) : I + 1;
  CD.BaseEnd = I;
  if (CD.BaseBegin != CD.BaseEnd && !T[CD.BaseBegin].is(tok::colon))
    return BadKind();
  if (!At(I))
    return BadKind();
  CD.Open = I;
  CD.Close = afterGroup(T, I) - 1;
  if (CD.Close >= T.size() || !T[CD.Close].is(tok::r_brace) ||
      !At(CD.Close + 1) || !At(CD.Close + 1)->is(tok::semi))
    return BadKind();
  return CD;
}

bool SemaDecorator::parseClassHead(CXXRecordDecl *RD, ArrayRef<Token> Head,
                                   SourceLocation Site,
                                   SmallVectorImpl<Expr *> &Found) {
  if (Head.empty())
    return true;
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Site);
  if (!H)
    return false;
  // Where the head is parsed: the scope of the class, with the frames of the
  // instantiation.
  InjectionContext HeadCtx;
  if (const InjectionSite *IS = S.TokenInjection().getInstantiationSite(RD))
    HeadCtx = InjectionContext(*IS);
  HeadCtx.Loc = Site;
  HeadCtx.Context = RD->getDeclContext();
  HeadCtx.Owner = RD;
  SmallVector<Token, 16> Toks(Head);
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(Site),
                                             SrcMgr::ExpansionKind::Injection);
  InjectedResult R;
  bool Ok = H->ParseInjected(InjectedPosition::ClassHead, Toks, HeadCtx, R);
  Found.append(R.Exprs.begin(), R.Exprs.end());
  return Ok;
}

bool SemaDecorator::runClassTokenDecorators(
    CXXRecordDecl *RD, ArrayRef<Expr *> Written, ArrayRef<Token> Decl,
    SmallVectorImpl<Expr *> &Info, SmallVectorImpl<Expr *> &Carried,
    SmallVectorImpl<Operation> &TokenOps, const TokenSequence *&Next) {
  for (Expr *E : Written) {
    if (Next) {
      Carried.push_back(E);
      continue;
    }
    if (!takesTokens(E)) {
      Info.push_back(E);
      continue;
    }
    SmallVector<Operation, 4> Ops;
    if (!callOnTokens(E, Decl, E->getBeginLoc(), Ops))
      return false;
    for (const Operation &TOp : Ops) {
      if (TOp.Kind == Replace)
        Next = TOp.Tokens;
      else if (TOp.Kind == Then) {
        if (Expr *ThenE = nameMetafunction(RD, TOp.Metafn, TOp.Site))
          Info.push_back(ThenE);
      } else if (TOp.Kind != Keep)
        TokenOps.push_back(TOp);
    }
  }
  return true;
}

void SemaDecorator::resetClassDefinition(CXXRecordDecl *RD,
                                         const Token *Final) {
  // The members of the old class go, with what came from them; the class
  // starts over: no bases, nothing declared.
  dropMemberFinals(RD);
  const CXXRecordDecl *Key = RD->getCanonicalDecl();
  llvm::erase_if(Completing, [&](const Hook &H) {
    return H.FromMember && H.Class->getCanonicalDecl() == Key;
  });
  S.TokenInjection().getEffectJournal().dropAtRuntimeOfMembers(RD);
  SmallVector<Decl *, 16> OldMembers;
  for (Decl *M : RD->decls())
    if (auto *Nested = dyn_cast<CXXRecordDecl>(M);
        !Nested || !Nested->isInjectedClassName())
      OldMembers.push_back(M);
  if (sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD))
    S.OpenEntity().removeMembers(*OC, OldMembers);
  else
    for (Decl *M : OldMembers)
      RD->removeDecl(M);
  RD->startDefinition();
  RD->dropAttr<FinalAttr>();
  if (Final)
    RD->addAttr(FinalAttr::Create(S.Context, Final->getLocation(),
                                  FinalAttr::Keyword_final));
}

bool SemaDecorator::defineClassFromTokens(CXXRecordDecl *RD,
                                          const Operation &Op,
                                          ArrayRef<Token> T,
                                          const ClassDefinitionTokens &CD,
                                          RunContext &Ctx,
                                          SmallVectorImpl<Operation> &Later) {
  // The head after the class-key: attributes and the base clause.
  SmallVector<Token, 16> Head(T.begin() + CD.AttrBegin, T.begin() + CD.AttrEnd);
  Head.append(T.begin() + CD.BaseBegin, T.begin() + CD.BaseEnd);
  SmallVector<Expr *, 1> None;
  if (!parseClassHead(RD, Head, Op.Site, None))
    return false;
  // The members, with the access the class-key of the tokens gives.
  const Token &Key = T[CD.KeyIdx];
  auto [Acc, Colon] = accessSpecifierTokens(
      S.getPreprocessor(), Key.is(tok::kw_class) ? AS_private : AS_public,
      Key.getLocation());
  SmallVector<Token, 32> Body{Acc, Colon};
  Body.append(T.begin() + CD.Open + 1, T.begin() + CD.Close);
  Operation Members;
  Members.Kind = AddMembers;
  Members.Tokens = TokenSequence::create(S.Context, Body);
  Members.Site = Op.Site;
  if (!applyOpen(RD, RD, Members, Mode::Decorator, Ctx, Later))
    return false;
  deferRest(Op, T.drop_front(CD.Close + 2), Later);
  return true;
}

bool SemaDecorator::replaceClassInPlace(CXXRecordDecl *RD, const Operation &Op,
                                        RunContext &Ctx,
                                        SmallVectorImpl<Operation> &Later,
                                        SmallVectorImpl<Expr *> &Decorators,
                                        SmallVectorImpl<Operation> &TokenOps) {
  if (!S.TokenInjection().requireTokenInjectionHandler(Op.Site))
    return false;
  const TokenSequence *Seq = Op.Tokens;
  // `@a @b D` where b replaces D by D2 is `@a` (if it waits) `@c D2`: the
  // info decorators wait across rounds, those after the replacing one carry
  // over to the next round, before the decorators of D2.
  SmallVector<Expr *, 2> Info, Carried;
  for (unsigned Round = 0;; ++Round) {
    ArrayRef<Token> T = Seq->tokens();
    std::optional<ClassDefinitionTokens> CD =
        readClassDefinition(T, RD, Op.Site);
    if (!CD)
      return false;
    // The decorators before the class-key; those that take tokens run now,
    // on the declaration without them.
    SmallVector<Expr *, 2> Written(Carried);
    Carried.clear();
    if (!parseClassHead(RD,
                        T.slice(CD->PrefixBegin, CD->KeyIdx - CD->PrefixBegin),
                        Op.Site, Written))
      return false;
    const TokenSequence *Next = nullptr;
    if (!runClassTokenDecorators(
            RD, Written, T.slice(CD->KeyIdx, CD->Close + 2 - CD->KeyIdx), Info,
            Carried, TokenOps, Next))
      return false;
    if (Next) {
      if (Round + 1 >= 256) {
        S.Diag(Op.Site, diag::err_ti_replace_recursion) << RD << 256;
        return false;
      }
      Seq = Next;
      continue;
    }
    if (!generatedDepthOk(Seq, Op.Site))
      return false;
    resetClassDefinition(RD, CD->Final);
    if (!defineClassFromTokens(RD, Op, T, *CD, Ctx, Later))
      return false;
    // The other decorators in the tokens run after those written after the
    // replacing one.
    Decorators.append(Info.begin(), Info.end());
    return true;
  }
}

std::unique_ptr<SemaDecorator::Replacement>
SemaDecorator::takeReplacement(const Decl *D) {
  for (auto It = Replacements.begin(); It != Replacements.end(); ++It) {
    if ((*It)->Old == D || decoratedEntity((*It)->Old) == D) {
      std::unique_ptr<Replacement> R = std::move(*It);
      Replacements.erase(It);
      return R;
    }
  }
  return nullptr;
}

bool SemaDecorator::isReplaced(const Decl *D) const {
  return llvm::any_of(Replacements, [&](const std::unique_ptr<Replacement> &R) {
    return R->Old == D || decoratedEntity(R->Old) == D;
  });
}

/// The kind of entity replace must keep: a class or class
/// template, a function or function template, a variable, data member or
/// variable template (a member may change from static to non-static or
/// back), an alias or alias template, a namespace, a namespace
/// alias; -1 for anything else.
static int replaceKind(const Decl *D) {
  if (isa<ConceptDecl>(D))
    return 5;
  if (isa<NamespaceDecl>(D))
    return 7;
  if (isa<NamespaceAliasDecl>(D))
    return 8;
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    D = TD->getTemplatedDecl();
  if (!D)
    return -1;
  if (isa<RecordDecl>(D))
    return 0;
  if (isa<EnumDecl>(D))
    return 4;
  if (isa<FunctionDecl>(D))
    return 1;
  if (isa<FieldDecl, VarDecl>(D))
    return 2;
  if (isa<TypedefNameDecl>(D))
    return 3;
  if (isa<EnumConstantDecl>(D))
    return 6;
  return -1;
}

bool SemaDecorator::checkReplacement(const Replacement &R, Decl *New) {
  auto *Old = cast<NamedDecl>(decoratedEntity(R.Old));
  auto *NewND = dyn_cast_or_null<NamedDecl>(New);
  if (!NewND || NewND->getDeclName() != Old->getDeclName() ||
      replaceKind(New) < 0 || replaceKind(New) != replaceKind(Old)) {
    S.Diag(R.Site, diag::err_ti_replace_kind) << Old;
    return false;
  }
  // The annotations of the old entity go to the new one, without those it
  // has already.
  Decl *Holder = New;
  if (auto *TD = dyn_cast<TemplateDecl>(New))
    Holder = TD->getTemplatedDecl();
  for (const auto *A : R.Old->specific_attrs<CXX26AnnotationAttr>()) {
    if (A->isRemoved())
      continue;
    bool Has = false;
    for (const Decl *Redecl : Holder->redecls())
      for (const auto *Own : Redecl->specific_attrs<CXX26AnnotationAttr>())
        Has |= !Own->isRemoved() &&
               sema::EffectJournal::sameAnnotation(S.Context, Own, A);
    if (!Has)
      Holder->getMostRecentDecl()->addAttr(A->clone(S.Context));
  }
  return true;
}

//===----------------------------------------------------------------------===//
// Per-specialization decorators
//===----------------------------------------------------------------------===//

/// What the friend declaration \p D declares: the function, the
/// function template or the class written with a class-key; \p D itself if
/// it is no friend declaration.
static const Decl *friendEntity(const Decl *D) {
  const auto *FrD = dyn_cast_or_null<FriendDecl>(D);
  if (!FrD)
    return D;
  if (const NamedDecl *F = FrD->getFriendDecl())
    return F;
  if (const TypeSourceInfo *TSI = FrD->getFriendType())
    return TSI->getType()->getAsTagDecl();
  return nullptr;
}

const TIDecoratorsAttr *
SemaDecorator::atClassInstantiation(const Decl *Member) {
  // A member of an anonymous struct or union is decorated in the
  // instantiation of that class, not again through the name the enclosing
  // class gets for it.
  if (isa<IndirectFieldDecl>(Member))
    return nullptr;
  const Decl *Owner = friendEntity(Member);
  if (const auto *TD = dyn_cast<TemplateDecl>(Member))
    Owner = TD->getTemplatedDecl();
  const auto *A = Owner ? Owner->getAttr<TIDecoratorsAttr>() : nullptr;
  // Written after the template-head of a member template: they run on the
  // specializations of the member template.
  if (!A || !A->getPerSpecialization() || A->getAfterTemplateHead())
    return nullptr;
  return A;
}

/// The declaration of the function \p FD whose parameters have decorators,
/// if any.
static const FunctionDecl *withDecoratedParameters(const FunctionDecl *FD) {
  for (const FunctionDecl *R : FD->redecls())
    if (llvm::any_of(R->parameters(), [](const ParmVarDecl *Param) {
          return Param->hasAttr<TIDecoratorsAttr>() ||
                 Param->hasAttr<TIParameterRewriteAttr>();
        }))
      return R;
  return nullptr;
}

bool SemaDecorator::decoratedAtClassInstantiation(const Decl *Member) {
  if (atClassInstantiation(Member))
    return true;
  // A member function template's parameters are decorated on each of its
  // specializations.
  const auto *FD = dyn_cast_or_null<FunctionDecl>(friendEntity(Member));
  return FD && withDecoratedParameters(FD);
}

bool SemaDecorator::substitute(const TIDecoratorsAttr *A, Decl *Spec,
                               const MultiLevelTemplateArgumentList &Args,
                               SmallVectorImpl<Expr *> &Out) {
  return substitute(
      ArrayRef<Expr *>(A->decorators_begin(), A->decorators_size()),
      A->getLocation(), Spec, Args, Out);
}

bool SemaDecorator::substitute(ArrayRef<Expr *> Decorators, SourceLocation Loc,
                               Decl *Spec,
                               const MultiLevelTemplateArgumentList &Args,
                               SmallVectorImpl<Expr *> &Out) {
  // Where the decorators are called (call()): the context of the
  // declaration, in a constant evaluation.
  Sema::ContextRAII Context(S, Spec->getDeclContext());
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  LocalInstantiationScope Scope(S, /*CombineWithOuterScope=*/true);
  Sema::NonSFINAEContext Reported(S);
  Sema::InstantiatingTemplate Inst(S, Loc, Spec);
  if (Inst.isInvalid())
    return false;
  for (Expr *E : Decorators) {
    ExprResult R = S.SubstExpr(E, Args);
    if (R.isInvalid())
      return false;
    Out.push_back(R.get());
  }
  return true;
}

void SemaDecorator::runMemberDecorators(
    ArrayRef<std::pair<Decl *, Decl *>> Members,
    const MultiLevelTemplateArgumentList &Args, RunContext &Ctx,
    bool SkipExplicit) {
  for (auto [Member, NewMember] : Members) {
    if (!NewMember || NewMember->isInvalidDecl())
      continue;
    // A decorated friend of a class template is decorated like a
    // member: its decorators run with each specialization, also when the
    // friend is the same entity for all of them (a class).
    Decl *Key = isa<FriendDecl>(NewMember) ? NewMember : nullptr;
    Decl *Spec = const_cast<Decl *>(friendEntity(NewMember));
    if (!Spec || Spec->isInvalidDecl())
      continue;
    // A member class defined in its class is decorated on its
    // definition, when that is instantiated (runAtClassInstantiation on the
    // member class), not on the declaration the class instantiation makes;
    // one only declared there, on that declaration.
    if (!Key && isa<CXXRecordDecl>(Spec) && !isa<TemplateDecl>(NewMember) &&
        cast<CXXRecordDecl>(Member)->isThisDeclarationADefinition())
      continue;
    bool MemberTemplateSpecialized = false;
    if (auto *TD = dyn_cast<TemplateDecl>(Spec)) {
      if (auto *CTD = dyn_cast<ClassTemplateDecl>(TD))
        MemberTemplateSpecialized = CTD->isMemberSpecialization();
      else if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
        MemberTemplateSpecialized = FTD->isMemberSpecialization();
      else if (auto *VTD = dyn_cast<VarTemplateDecl>(TD))
        MemberTemplateSpecialized = VTD->isMemberSpecialization();
      Spec = TD->getTemplatedDecl();
    }
    // A member explicitly specialized by the declaration that instantiated
    // the class is an entity of its own.
    if (SkipExplicit) {
      TemplateSpecializationKind TSK = TSK_Undeclared;
      if (auto *FD = dyn_cast<FunctionDecl>(Spec))
        TSK = FD->getTemplateSpecializationKind();
      else if (auto *VD = dyn_cast<VarDecl>(Spec))
        TSK = VD->getTemplateSpecializationKind();
      if (TSK == TSK_ExplicitSpecialization || MemberTemplateSpecialized)
        continue;
    }
    if (auto *FD = dyn_cast<FunctionDecl>(Spec);
        FD && !isa<TemplateDecl>(NewMember))
      if (const auto *Pattern =
              dyn_cast_or_null<FunctionDecl>(friendEntity(Member)))
        runInstantiatedParameterDecorators(Pattern, FD, Args, Ctx);
    if (const TIDecoratorsAttr *A = atClassInstantiation(Member))
      runOnSpecialization(A, Spec, Args, Ctx, Key);
  }
}

void SemaDecorator::runInstantiatedParameterDecorators(
    const FunctionDecl *Pattern, FunctionDecl *FD,
    const MultiLevelTemplateArgumentList &Args, RunContext &Ctx) {
  Pattern = withDecoratedParameters(Pattern);
  if (!Pattern || FD->isInvalidDecl())
    return;
  llvm::SaveAndRestore InSpecialization(Ctx.Specialization, true);
  SmallVector<ParameterPlace, 8> Places;
  if (!placeInstantiatedParameters(Pattern, FD, Args, Places))
    return;
  // Those that take tokens first: they may give FD other parameters.
  if (!rewriteInstantiatedParameters(Pattern, FD, Args, Ctx, Places))
    return;
  for (auto [PatternParam, Place] : llvm::zip(Pattern->parameters(), Places)) {
    const auto *A = PatternParam->getAttr<TIDecoratorsAttr>();
    if (!A)
      continue;
    for (unsigned I = 0; I != Place.Count; ++I) {
      ParmVarDecl *Param = FD->getParamDecl(Place.First + I);
      if (!markRun(Param))
        continue;
      std::optional<Sema::ArgPackSubstIndexRAII> PackIndex;
      if (Place.Expansion)
        PackIndex.emplace(S, I);
      SmallVector<Expr *, 4> Decorators;
      if (substitute(A, Param, Args, Decorators))
        runDecorators(Param, Param, Decorators, Ctx);
    }
  }
}

bool SemaDecorator::placeInstantiatedParameters(
    const FunctionDecl *Pattern, const FunctionDecl *FD,
    const MultiLevelTemplateArgumentList &Args,
    SmallVectorImpl<ParameterPlace> &Places) {
  // A pack stands for the parameters it expands to (as
  // Sema::addInstantiatedParametersToScope reads them).
  unsigned Index = 0;
  for (const ParmVarDecl *PatternParam : Pattern->parameters()) {
    ParameterPlace &Place = Places.emplace_back();
    Place.First = Index;
    Place.Count = 1;
    if (PatternParam->isParameterPack()) {
      UnsignedOrNone N =
          S.getNumArgumentsInExpansion(PatternParam->getType(), Args);
      if (!N)
        return false;
      Place.Count = *N;
      Place.Expansion = true;
    }
    Index += Place.Count;
  }
  return Index == FD->getNumParams();
}

bool SemaDecorator::rewriteInstantiatedParameters(
    const FunctionDecl *Pattern, FunctionDecl *FD,
    const MultiLevelTemplateArgumentList &Args, RunContext &Ctx,
    SmallVectorImpl<ParameterPlace> &Places) {
  if (llvm::none_of(Pattern->parameters(), [](const ParmVarDecl *Param) {
        return Param->hasAttr<TIParameterRewriteAttr>();
      }))
    return true;
  // Each parameter of the pattern gives its own, rewritten or not.
  SmallVector<ParmVarDecl *, 8> Params, AsRead;
  SmallVector<std::pair<ParmVarDecl *, SmallVector<Expr *, 2>>, 2> Then;
  bool Changed = false;
  for (unsigned I = 0; I != Pattern->getNumParams(); ++I) {
    RewrittenParameters New;
    SmallVector<Expr *, 2> Info;
    bool Kept = false;
    if (!rewriteInstantiatedParameter(Pattern, FD, I, Places[I], Args, New,
                                      Info, Kept))
      return false;
    Changed |= !Kept;
    // Decorators that take a reflection run on the parameters it expands to
    // if it is kept, else on the first one the rewrite gave.
    ParameterPlace &Place = Places[I];
    Place.First = Params.size();
    if (!Kept) {
      Place.Count = New.Instantiated.empty() ? 0 : 1;
      Place.Expansion = false;
    }
    if (!New.Instantiated.empty() && !Info.empty())
      Then.push_back({New.Instantiated.front(), Info});
    llvm::append_range(Params, New.Instantiated);
    llvm::append_range(AsRead, New.AsRead);
  }
  if (Changed && S.TokenInjection().readsAsTemplateCode(Pattern))
    RewrittenAsRead[FD->getCanonicalDecl()] = std::move(AsRead);
  // The body as written, in the class or in a definition outside it, read
  // with the specialization's parameters; a definition outside the class may
  // come after this.
  if (!giveWrittenBody(Pattern, FD) && Changed)
    RewrittenWithoutBody.insert(FD->getCanonicalDecl());
  if (Changed) {
    setParameters(FD, Params);
    // The decorators written on the new parameters, before their default
    // arguments are read.
    for (ParmVarDecl *Param : Params)
      if (Param->hasAttr<TIDecoratorsAttr>() && markRun(Param))
        run(Param, Ctx);
    if (sema::TokenInjectionHandler *H =
            S.TokenInjection().getTokenInjectionHandler())
      H->parseParameterDefaultArguments(FD);
  }
  for (auto &[Param, Info] : Then)
    runDecorators(Param, Param, Info, Ctx);
  return true;
}

bool SemaDecorator::giveWrittenBody(const FunctionDecl *Pattern,
                                    FunctionDecl *FD) {
  const FunctionDecl *Def = nullptr;
  if (!Pattern->isDefined(Def) || !Def->hasAttr<TIWrittenBodyAttr>())
    return false;
  const auto *B = Def->getAttr<TIWrittenBodyAttr>();
  GivenCode Old;
  give(givenKey(FD), B->getTokens(), B->getLocation(), Old);
  return true;
}

void SemaDecorator::noteWrittenParameters(const Declarator &D,
                                          const TokenSequence *Written) {
  PendingWrittenParameters = {&D, D.getIdentifierLoc(), Written};
}

void SemaDecorator::takeWrittenParameters(const Declarator &D,
                                          FunctionDecl *FD) {
  PendingWritten P = std::exchange(PendingWrittenParameters, {});
  // A declarator noted but not declared leaves its note behind; the name's
  // location tells it from a later declarator at the same address.
  if (P.D != &D || P.NameLoc != D.getIdentifierLoc())
    return;
  FD->addAttr(TIWrittenParametersAttr::CreateImplicit(
      S.Context, P.Written,
      SourceRange(P.Written->tokens().front().getLocation())));
}

void SemaDecorator::checkWrittenParameters(FunctionDecl *FD) {
  const FunctionDecl *Prev = FD->getPreviousDecl();
  if (!FD->isOutOfLine() || !Prev || !Prev->getLexicalDeclContext()->isRecord())
    return;
  const auto *New = FD->getAttr<TIWrittenParametersAttr>();
  const auto *Old = Prev->getAttr<TIWrittenParametersAttr>();
  if (!New && !Old)
    return;
  if (New && Old && New->getTokens()->isIdentical(*Old->getTokens()))
    return;
  S.Diag(FD->getLocation(), diag::err_ti_written_parameters_mismatch) << FD;
  S.Diag(Old ? Old->getLocation() : Prev->getLocation(),
         diag::note_ti_written_parameters)
      << !Old;
  FD->setInvalidDecl();
}

bool SemaDecorator::rewriteInstantiatedParameter(
    const FunctionDecl *Pattern, FunctionDecl *FD, unsigned I,
    const ParameterPlace &Place, const MultiLevelTemplateArgumentList &Args,
    RewrittenParameters &New, SmallVectorImpl<Expr *> &Info, bool &Kept) {
  auto Keep = [&] {
    for (unsigned K = 0; K != Place.Count; ++K)
      New.Instantiated.push_back(FD->getParamDecl(Place.First + K));
    New.AsRead.push_back(const_cast<ParmVarDecl *>(Pattern->getParamDecl(I)));
    Kept = true;
    return true;
  };
  const auto *A = Pattern->getParamDecl(I)->getAttr<TIParameterRewriteAttr>();
  if (!A)
    return Keep();
  // A macro on the parameter: the parameter-declaration as written, read in
  // the specialization, where the macro runs.
  if (A->decorators_size() == 0)
    return readWrittenParameter(A, Pattern, FD, Args, New);
  SmallVector<Expr *, 2> Work;
  if (!substitute(ArrayRef<Expr *>(A->decorators_begin(), A->decorators_size()),
                  A->getLocation(), FD, Args, Work))
    return false;
  SmallVector<Token, 16> Toks(A->getTokens()->tokens());
  bool Replaced = false, Discarded = false;
  runOnParameterTokens(Work, Toks, FD->getDeclContext(), Replaced, Discarded,
                       Info);
  if (Discarded)
    return true;
  if (!Replaced)
    return Keep();
  if (!parseSpecializationParameters(Toks, Pattern, FD, Args, A->getLocation(),
                                     New))
    return false;
  RewriteGiven.insert(New.Instantiated.begin(), New.Instantiated.end());
  return true;
}

bool SemaDecorator::readWrittenParameter(
    const TIParameterRewriteAttr *A, const FunctionDecl *Pattern,
    FunctionDecl *FD, const MultiLevelTemplateArgumentList &Args,
    RewrittenParameters &New) {
  if (!parseSpecializationParameters(A->getTokens()->tokens(), Pattern, FD,
                                     Args, A->getLocation(), New))
    return false;
  RewriteGiven.insert(New.Instantiated.begin(), New.Instantiated.end());
  return true;
}

bool SemaDecorator::parseSpecializationParameters(
    ArrayRef<Token> Toks, const FunctionDecl *Pattern, FunctionDecl *FD,
    const MultiLevelTemplateArgumentList &Args, SourceLocation Site,
    RewrittenParameters &Out) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Site);
  if (!H || !generatedDepthOk(TokenSequence::create(S.Context, Toks), Site))
    return false;
  SmallVector<Token, 16> Relocated(Toks);
  S.getPreprocessor().relocateInjectedTokens(Relocated, SourceRange(Site),
                                             SrcMgr::ExpansionKind::Injection);
  InjectedResult R;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  auto Params = [&] {
    return llvm::map_range(R.Decls,
                           [](Decl *D) { return cast<ParmVarDecl>(D); });
  };
  // A variadic pattern: the tokens are read as template code in the
  // pattern's class, and the parameters they declare instantiated.
  if (S.TokenInjection().readsAsTemplateCode(Pattern)) {
    if (!S.TokenInjection().parseAsTemplateCode(
            Pattern, const_cast<DeclContext *>(Pattern->getDeclContext()),
            InjectedPosition::Parameters, Relocated, FD, Args, Site, R))
      return false;
    for (ParmVarDecl *Param : Params()) {
      Param->setOwningFunction(const_cast<FunctionDecl *>(Pattern));
      Out.AsRead.push_back(Param);
    }
    return instantiateParameters(Out.AsRead, Args, Site, Out.Instantiated);
  }
  // Otherwise names are looked up as in the specialization, with the
  // template parameters bound to its arguments.
  InjectionContext IC(S.TokenInjection().makeSpecializationSite(
      Pattern, FD->getDeclContext(), Args, Site));
  IC.Owner = FD;
  if (!H->ParseInjected(InjectedPosition::Parameters, Relocated, IC, R))
    return false;
  llvm::append_range(Out.Instantiated, Params());
  return true;
}

bool SemaDecorator::instantiateParameters(
    ArrayRef<ParmVarDecl *> Params, const MultiLevelTemplateArgumentList &Args,
    SourceLocation Loc, SmallVectorImpl<ParmVarDecl *> &Out) {
  SmallVector<QualType, 8> Types;
  Sema::ExtParameterInfoBuilder Infos;
  LocalInstantiationScope Scope(S, /*CombineWithOuterScope=*/true);
  if (S.SubstParmTypes(Loc, Params, /*ExtParamInfos=*/nullptr, Args, Types,
                       &Out, Infos))
    return false;
  // The decorators written on a parameter (not instantiated with it) are
  // those of each parameter it instantiates to, which they run on once; a
  // default argument that waits for them waits for theirs.
  sema::TokenInjectionHandler *H =
      S.TokenInjection().getTokenInjectionHandler();
  for (ParmVarDecl *Param : Params) {
    const auto *A = Param->getAttr<TIDecoratorsAttr>();
    if (!A)
      continue;
    SmallVector<ParmVarDecl *, 4> New;
    auto *Found = Scope.findInstantiationOf(Param);
    if (auto *Pack =
            dyn_cast<LocalInstantiationScope::DeclArgumentPack *>(*Found))
      for (ValueDecl *Element : *Pack)
        New.push_back(cast<ParmVarDecl>(Element));
    else
      New.push_back(cast<ParmVarDecl>(cast<Decl *>(*Found)));
    for (ParmVarDecl *Each : New)
      giveDecorators(A, Each, Args, /*PerSpecialization=*/false);
    H->moveParameterDefaultArgument(Param, New);
  }
  return true;
}

void SemaDecorator::setParameters(FunctionDecl *FD,
                                  ArrayRef<ParmVarDecl *> Params) {
  const auto *FPT = FD->getType()->castAs<FunctionProtoType>();
  SmallVector<QualType, 8> Types;
  for (auto [I, Param] : llvm::enumerate(Params)) {
    Param->setOwningFunction(FD);
    Param->setScopeInfo(/*scopeDepth=*/0, I);
    Types.push_back(S.Context.getSignatureParameterType(Param->getType()));
  }
  FunctionProtoType::ExtProtoInfo EPI = FPT->getExtProtoInfo();
  EPI.ExtParameterInfos = nullptr;
  QualType T = S.Context.getFunctionType(FPT->getReturnType(), Types, EPI);
  // The written locations of the declarator, the new parameters in it.
  TypeSourceInfo *TSI =
      S.Context.getTrivialTypeSourceInfo(T, FD->getLocation());
  auto FTL = TSI->getTypeLoc().castAs<FunctionProtoTypeLoc>();
  if (FunctionTypeLoc Old = FD->getFunctionTypeLoc()) {
    FTL.setLocalRangeBegin(Old.getLocalRangeBegin());
    FTL.setLocalRangeEnd(Old.getLocalRangeEnd());
    FTL.setLParenLoc(Old.getLParenLoc());
    FTL.setRParenLoc(Old.getRParenLoc());
  }
  for (auto [I, Param] : llvm::enumerate(Params))
    FTL.setParam(I, Param);
  FD->setType(T);
  FD->setTypeSourceInfo(TSI);
  FD->replaceParams(Params);
}

void SemaDecorator::runOnParameterTokens(SmallVectorImpl<Expr *> &Work,
                                         SmallVectorImpl<Token> &Toks,
                                         DeclContext *DC, bool &Replaced,
                                         bool &Discarded,
                                         SmallVectorImpl<Expr *> &Info) {
  for (unsigned I = 0; I != Work.size() && !Discarded; ++I) {
    SmallVector<Operation, 4> Ops;
    if (!callOnTokens(Work[I], Toks, Work[I]->getBeginLoc(), Ops))
      break;
    SmallVector<Expr *, 2> Next;
    for (const Operation &Op : Ops) {
      if (Op.Kind == ReplaceKind) {
        Toks.assign(Op.Tokens->tokens().begin(), Op.Tokens->tokens().end());
        Replaced = true;
      } else if (Op.Kind == DiscardKind) {
        Discarded = true;
      } else if (Op.Kind == ThenKind) {
        // At once on the tokens, or on the parameter.
        if (Expr *E = nameMetafunctionIn(DC, Op.Metafn, Op.Site))
          (takesTokens(Op.Metafn) ? Next : Info).push_back(E);
      }
    }
    Work.insert(Work.begin() + I + 1, Next.begin(), Next.end());
  }
  // No tokens are no parameter.
  if (Replaced && Toks.empty())
    Discarded = true;
}

void SemaDecorator::localFunctionInstantiated(const FunctionDecl *Pattern,
                                              FunctionDecl *FD) {
  if (FD->getLexicalDeclContext()->isDependentContext())
    return;
  RunContext Ctx;
  runInstantiatedParameterDecorators(Pattern, FD,
                                     S.getTemplateInstantiationArgs(FD), Ctx);
}

void SemaDecorator::lambdaInstantiated(const CXXMethodDecl *Pattern,
                                       CXXMethodDecl *CallOp) {
  if (CallOp->getDescribedFunctionTemplate() ||
      CallOp->getDeclContext()->isDependentContext())
    return;
  RunContext Ctx;
  runInstantiatedParameterDecorators(
      Pattern, CallOp, S.getTemplateInstantiationArgs(CallOp), Ctx);
}

bool SemaDecorator::runMemberAtClassInstantiation(
    Decl *Member, Decl *NewMember,
    const MultiLevelTemplateArgumentList &Args) {
  // Still a template (a local class of a generic lambda in a template): its
  // own instantiation runs them (keepForInstantiation).
  if (defersMemberDecorators() ||
      NewMember->getDeclContext()->isDependentContext())
    return false;
  RunContext Ctx;
  Ctx.Instantiating = true;
  Ctx.Specialization = true;
  std::pair<Decl *, Decl *> One(Member, NewMember);
  runMemberDecorators(One, Args, Ctx, /*SkipExplicit=*/false);
  return true;
}

void SemaDecorator::injectSpecializationMembers(
    ClassTemplateSpecializationDecl *CTS) {
  auto It = SpecializationMembers.find(
      CTS->getSpecializedTemplate()->getCanonicalDecl());
  if (It == SpecializationMembers.end())
    return;
  for (const Operation &Op : SmallVector<Operation, 1>(It->second)) {
    if (!generatedDepthOk(Op.Tokens, Op.Site))
      continue;
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    S.TokenInjection().injectIntoInstantiatedClass(CTS, Op.Tokens,
                                                   SourceRange(Op.Site));
  }
}

void SemaDecorator::runTemplateHooks(ClassTemplateSpecializationDecl *CTS,
                                     RunContext &Ctx) {
  ClassTemplateDecl *CT = CTS->getSpecializedTemplate();
  while (ClassTemplateDecl *From = CT->getInstantiatedFromMemberTemplate())
    CT = From;
  const CXXRecordDecl *Key = CT->getTemplatedDecl()->getCanonicalDecl();
  // The results of its on_substitution functions, then its on_instantiation
  // functions.
  SmallVector<Operation, 2> Substituted = takeSubstitutionResults(CTS);
  SmallVector<Expr *, 4> Items;
  instantiationHookCallees(Key, CTS, Items);
  if ((!Items.empty() || !Substituted.empty()) && !CTS->isInvalidDecl() &&
      !isReplaced(CTS)) {
    llvm::SaveAndRestore InSpecialization(Ctx.Specialization, true);
    runDecorators(CTS, CTS, Items, Ctx, Substituted);
  }
  // Template code added by queue_meta_function: on the complete
  // specialization.
  auto Add = TemplateAdditions.find(Key);
  if (Add != TemplateAdditions.end() && !CTS->isInvalidDecl() &&
      !isReplaced(CTS)) {
    SmallVector<Operation, 2> Ops(Add->second.begin(), Add->second.end());
    queueFinal(CTS, Ops, /*AtEnd=*/false, /*Specialization=*/true);
  }
}

void SemaDecorator::applyGivenInitializers(
    CXXRecordDecl *Inst, ArrayRef<std::pair<Decl *, Decl *>> Members) {
  for (auto [Member, NewMember] : Members) {
    auto *Field = dyn_cast_or_null<FieldDecl>(NewMember);
    std::optional<GivenCode> G =
        Field ? getSetInitializer(Field) : std::nullopt;
    if (!G || Field->isInvalidDecl())
      continue;
    if (G->Tokens->empty()) {
      if (Field->hasInClassInitializer())
        Field->removeInClassInitializer();
    } else if (!Field->hasInClassInitializer()) {
      Field->addInClassInitializer(G->Tokens->tokens().front().is(tok::equal)
                                       ? ICIS_CopyInit
                                       : ICIS_ListInit);
      Inst->addedInClassInitializer(Field);
    }
  }
}

void SemaDecorator::runAtClassInstantiation(
    CXXRecordDecl *Inst, const CXXRecordDecl *Pattern,
    ArrayRef<std::pair<Decl *, Decl *>> Members,
    const MultiLevelTemplateArgumentList &Args, bool MembersRun) {
  if (Inst->isInvalidDecl() || Inst->getDeclContext()->isDependentContext())
    return;
  RunContext Ctx;
  Ctx.Instantiating = true;
  Ctx.Specialization = true;
  // The members' decorators, in the order of declaration, on the members of
  // the open specialization; for a class instantiated by the declaration of
  // an explicit specialization outside a function body and a class
  // definition, at the end of that declaration (ExplicitSpecializationScope).
  // With MembersRun they ran as each member was instantiated
  // (runMemberAtClassInstantiation).
  if (!MembersRun) {
    if (defersMemberDecorators()) {
      DeferredMembers &M =
          ExplicitSpecializations.back().Deferred.emplace_back();
      M.Inst = Inst;
      M.Members.assign(Members.begin(), Members.end());
    } else {
      runMemberDecorators(Members, Args, Ctx, /*SkipExplicit=*/false);
    }
  }
  // A specialization of a member template E<X>::MT: the members the
  // decorators before its head gave the member template; those decorators
  // ran on it, not on its specializations. Of a class template with
  // -fexperimental-macro-support: those that use macros. Not for one made
  // from a partial specialization, whose pattern is its own.
  auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(Inst);
  if (CTS && !SpecializationMembers.empty() && !madeFromPartial(CTS))
    injectSpecializationMembers(CTS);
  // Then its own, written after the template-head.
  if (const auto *A = Pattern->getAttr<TIDecoratorsAttr>();
      A && A->getPerSpecialization() && (!CTS || A->getAfterTemplateHead()))
    runOnSpecialization(A, Inst, Args, Ctx);
  // Then the on_instantiation metafunctions of its template: the same thing
  // as decorators written after the template-head, run after those. Not for
  // a specialization made from a partial specialization.
  if (CTS && !madeFromPartial(CTS))
    runTemplateHooks(CTS, Ctx);
  // Then its work queue (also the on_derived metafunctions of its bases),
  // before its completion.
  runWorkQueue(Inst, Ctx);
  removeDiscardedMembers(Inst);
  // A default member initializer given or removed: the class properties are
  // computed from the new state at its completion; the initializer is parsed
  // where it is needed (initializeFieldSpecialization).
  applyGivenInitializers(Inst, Members);
}

void SemaDecorator::runOnSpecialization(
    const TIDecoratorsAttr *A, Decl *Spec,
    const MultiLevelTemplateArgumentList &Args, RunContext &Ctx, Decl *Key) {
  if (!markRun((Key ? Key : Spec)->getCanonicalDecl()))
    return;
  SmallVector<Expr *, 4> Decorators;
  if (!substitute(A, Spec, Args, Decorators))
    return;
  // A variable's initializer is instantiated after its decorators.
  llvm::SaveAndRestore Pending(Ctx.InitializerPending, isa<VarDecl>(Spec));
  llvm::SaveAndRestore InSpecialization(Ctx.Specialization, true);
  runDecorators(Spec, decoratedEntity(Spec), Decorators, Ctx);
}

void SemaDecorator::parseGivenCode(const GivenCode &G, Decl *Owner,
                                   const Decl *Pattern,
                                   const MultiLevelTemplateArgumentList &Args,
                                   InjectedPosition P) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(G.Site);
  if (!H)
    return;
  DeclContext *DC = P == InjectedPosition::FunctionBody
                        ? Owner->getLexicalDeclContext()
                        : Owner->getDeclContext();
  InjectionContext IC(
      S.TokenInjection().makeSpecializationSite(Pattern, DC, Args, G.Site));
  // The initializer of a local variable sees the names visible there.
  if (auto *Var = dyn_cast<VarDecl>(Owner); Var && Var->isLocalVarDecl())
    S.TokenInjection().addLocalFrame(IC, cast<VarDecl>(Pattern), Var);
  IC.Owner = Owner;
  SmallVector<Token, 32> Toks(G.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(
      Toks, SourceRange(G.Site),
      P == InjectedPosition::FunctionBody
          ? SrcMgr::ExpansionKind::SetBody
          : SrcMgr::ExpansionKind::SetInitializer);
  InjectedResult R;
  H->ParseInjected(P, Toks, IC, R);
}

void SemaDecorator::keepForInstantiation(
    const TIDecoratorsAttr *A, Decl *New,
    const MultiLevelTemplateArgumentList &Args) {
  if (A->getPerSpecialization())
    giveDecorators(A, New, Args, /*PerSpecialization=*/true);
}

void SemaDecorator::giveDecorators(const TIDecoratorsAttr *A, Decl *New,
                                   const MultiLevelTemplateArgumentList &Args,
                                   bool PerSpecialization) {
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  SmallVector<Expr *, 4> Decorators;
  for (Expr *E : ArrayRef<Expr *>(A->decorators_begin(), A->decorators_size())) {
    ExprResult R = S.SubstExpr(E, Args);
    if (R.isInvalid())
      return;
    Decorators.push_back(R.get());
  }
  New->addAttr(TIDecoratorsAttr::CreateImplicit(
      S.Context, Decorators.data(), Decorators.size(), PerSpecialization,
      A->getAfterTemplateHead(), A->getRange()));
}

void SemaDecorator::runOnStatementVariable(
    const VarDecl *Pattern, VarDecl *Inst,
    const MultiLevelTemplateArgumentList &Args) {
  const auto *A = Pattern->getAttr<TIDecoratorsAttr>();
  if (!A || !A->getPerSpecialization() || Inst->isInvalidDecl())
    return;
  RunContext Ctx;
  Ctx.Instantiating = true;
  Ctx.Specialization = true;
  if (!BlockDeclarations.contains(Pattern)) {
    Ctx.StatementPattern = Pattern;
    Ctx.StatementArgs = &Args;
  }
  runOnSpecialization(A, Inst, Args, Ctx);
  flushFinal();
}

Decl *SemaDecorator::localReplacementOf(Decl *Var) const {
  for (auto It = LocalReplacements.find(Var); It != LocalReplacements.end();
       It = LocalReplacements.find(Var))
    Var = It->second;
  return Var;
}

Decl *SemaDecorator::runOnLocalDeclaration(
    const Decl *Pattern, Decl *Inst,
    const MultiLevelTemplateArgumentList &Args) {
  const auto *A = Pattern->getAttr<TIDecoratorsAttr>();
  if (!A || !A->getPerSpecialization() || Inst->isInvalidDecl())
    return Inst;
  RunContext Ctx;
  Ctx.Instantiating = true;
  Ctx.Specialization = true;
  runOnSpecialization(A, Inst, Args, Ctx);
  flushFinal();
  Decl *New = Inst;
  for (auto It = LocalReplacements.find(New); It != LocalReplacements.end();
       It = LocalReplacements.find(New))
    New = It->second;
  return New;
}

void SemaDecorator::noteFriendAnnotations(const Decl *Pattern) {
  if (!Pattern->hasAttr<TIOnceFriendAttr>())
    mark(Pattern, TIOnceFriendAttr::CreateImplicit(S.Context));
}

bool SemaDecorator::takeFriendAnnotation(const Decl *Owner, const Attr *A) {
  if (!Owner->hasAttr<TIOnceFriendAttr>())
    return true;
  unsigned Index = 0;
  for (const auto *Annotation : Owner->specific_attrs<CXX26AnnotationAttr>()) {
    if (Annotation == A)
      break;
    ++Index;
  }
  for (const auto *Given : Owner->specific_attrs<TIFriendAnnotationGivenAttr>())
    if (Given->getIndex() == Index)
      return false;
  mark(Owner, TIFriendAnnotationGivenAttr::CreateImplicit(S.Context, Index));
  return true;
}

bool SemaDecorator::initializeSpecialization(
    VarDecl *Var, const VarDecl *Pattern,
    const MultiLevelTemplateArgumentList &Args) {
  // Instantiating the given initializer read as the pattern's.
  if (Var == GivenInitializerInstantiation)
    return false;
  if (isa<VarTemplateSpecializationDecl>(Var)) {
    specializationUsed(Var);
  } else if (Var->isStaticDataMember() && !defersMemberDecorators()) {
    // The decorators of the member in its class (the first declaration);
    // while an explicit specialization is declared, with those of the other
    // members of its class (runAtClassInstantiation).
    if (const TIDecoratorsAttr *A =
            atClassInstantiation(Pattern->getCanonicalDecl())) {
      RunContext Ctx;
      Ctx.Instantiating = true;
      runOnSpecialization(A, Var, Args, Ctx);
    }
  }
  std::optional<GivenCode> G = getSetInitializer(Var);
  if (!G)
    return false;
  // A static data member declared in its class without 'inline' and without
  // an initializer gets it with its definition outside the class.
  if (Var->isStaticDataMember() && !Var->isInline() && !Var->isOutOfLine() &&
      !Pattern->getInit())
    return false;
  if (S.TokenInjection().readsAsTemplateCode(Pattern))
    instantiateGivenInitializer(*G, Var, const_cast<VarDecl *>(Pattern), Args);
  else
    parseGivenCode(*G, Var, Pattern, Args, InjectedPosition::Initializer);
  return true;
}

bool SemaDecorator::initializeFieldSpecialization(
    SourceLocation PointOfInstantiation, FieldDecl *Field,
    const FieldDecl *Pattern, const MultiLevelTemplateArgumentList &Args) {
  if (Field == GivenInitializerInstantiation)
    return false;
  std::optional<GivenCode> G = getSetInitializer(Field);
  if (!G)
    return false;
  if (G->Tokens->empty())
    return true;
  if (S.TokenInjection().readsAsTemplateCode(Pattern))
    instantiateGivenInitializer(*G, PointOfInstantiation, Field,
                                const_cast<FieldDecl *>(Pattern), Args);
  else
    parseGivenCode(*G, Field, Pattern, Args, InjectedPosition::Initializer);
  return true;
}

bool SemaDecorator::readGivenInitializer(
    const GivenCode &G, DeclaratorDecl *Pattern,
    const MultiLevelTemplateArgumentList &Args) {
  SmallVector<Token, 32> Toks(G.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(
      Toks, SourceRange(G.Site), SrcMgr::ExpansionKind::SetInitializer);
  InjectedResult R;
  return S.TokenInjection().parseAsTemplateCode(
      Pattern, Pattern->getDeclContext(), InjectedPosition::Initializer, Toks,
      Pattern, Args, G.Site, R);
}

void SemaDecorator::instantiateGivenInitializer(
    const GivenCode &G, VarDecl *Var, VarDecl *Pattern,
    const MultiLevelTemplateArgumentList &Args) {
  // The initializer is read as the pattern's own and instantiated as Clang
  // instantiates one; the pattern's own comes back after.
  Expr *Own = Pattern->getInit();
  VarDecl::InitializationStyle Style = Pattern->getInitStyle();
  Pattern->setInit(nullptr);
  llvm::scope_exit Restore([&] {
    Pattern->setInit(Own);
    Pattern->setInitStyle(Style);
  });
  if (!readGivenInitializer(G, Pattern, Args)) {
    Var->setInvalidDecl();
    return;
  }
  llvm::SaveAndRestore<const Decl *> Instantiating(
      GivenInitializerInstantiation, Var);
  S.InstantiateVariableInitializer(Var, Pattern, Args);
}

void SemaDecorator::instantiateGivenInitializer(
    const GivenCode &G, SourceLocation PointOfInstantiation, FieldDecl *Field,
    FieldDecl *Pattern, const MultiLevelTemplateArgumentList &Args) {
  // As for a variable; a member declared without an initializer has one, of
  // the specialization's style, while it lasts.
  Expr *Own = Pattern->getInClassInitializer();
  InClassInitStyle Style = Pattern->getInClassInitStyle();
  auto Take = [&] {
    if (Pattern->hasInClassInitializer())
      Pattern->removeInClassInitializer();
  };
  Take();
  Pattern->addInClassInitializer(Field->getInClassInitStyle());
  llvm::scope_exit Restore([&] {
    Take();
    if (Style == ICIS_NoInit)
      return;
    Pattern->addInClassInitializer(Style);
    if (Own)
      Pattern->setInClassInitializer(Own);
  });
  if (!readGivenInitializer(G, Pattern, Args)) {
    Field->setInvalidDecl();
    return;
  }
  llvm::SaveAndRestore<const Decl *> Instantiating(
      GivenInitializerInstantiation, Field);
  S.InstantiateInClassInitializer(PointOfInstantiation, Field, Pattern, Args);
}

/// Whether the member template \p T (or one it was instantiated from) was
/// explicitly specialized for its class (template <> template <...> X<A>::M):
/// its specializations come from that declaration, which runs only its own
/// decorators.
static bool isExplicitMemberTemplate(RedeclarableTemplateDecl *T) {
  for (; T; T = T->getInstantiatedFromMemberTemplate())
    if (T->isMemberSpecialization())
      return true;
  return false;
}

void SemaDecorator::specializationUsed(Decl *D) {
  if (D->isInvalidDecl() || D->getDeclContext()->isDependentContext())
    return;
  // The pattern that carries the decorators: that of the template (for a
  // member template of a class template specialization, the member template
  // of the class template).
  const Decl *Pattern = nullptr;
  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (!FD->isFunctionTemplateSpecialization() || FD->isDependentContext() ||
        FD->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      return;
    if (isExplicitMemberTemplate(FD->getPrimaryTemplate()))
      return;
    Pattern = FD->getTemplateInstantiationPattern(/*ForDefinition=*/false);
  } else if (auto *VS = dyn_cast<VarTemplateSpecializationDecl>(D)) {
    if (VS->getSpecializationKind() == TSK_ExplicitSpecialization ||
        isa<VarTemplatePartialSpecializationDecl>(VS) || madeFromPartial(VS) ||
        isExplicitMemberTemplate(VS->getSpecializedTemplate()))
      return;
    Pattern = VS->getTemplateInstantiationPattern();
  }
  // The decorators stand on the declaration that has them, which need not
  // be the one the pattern is (a decorated declaration, defined later).
  // Those after the head (a declaration may have both kinds).
  const TIDecoratorsAttr *A = nullptr;
  if (Pattern)
    for (const Decl *R : Pattern->redecls()) {
      for (const auto *Each : R->specific_attrs<TIDecoratorsAttr>())
        if (Each->getAfterTemplateHead())
          A = Each;
      if (A) {
        Pattern = R;
        break;
      }
    }
  // The on_instantiation hooks of the template, after them.
  const Decl *HookKey = nullptr;
  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    FunctionTemplateDecl *FT = FD->getPrimaryTemplate();
    while (FunctionTemplateDecl *From = FT->getInstantiatedFromMemberTemplate())
      FT = From;
    HookKey = FT->getTemplatedDecl()->getCanonicalDecl();
  } else {
    VarTemplateDecl *VT = cast<VarTemplateSpecializationDecl>(D)
                              ->getSpecializedTemplate();
    while (VarTemplateDecl *From = VT->getInstantiatedFromMemberTemplate())
      VT = From;
    HookKey = VT->getTemplatedDecl()->getCanonicalDecl();
  }
  bool Hooked = InstantiationHooks.count(HookKey) ||
                SubstitutionResults.count(D->getCanonicalDecl());
  auto *FD = dyn_cast<FunctionDecl>(D);
  bool ParametersDecorated =
      FD && withDecoratedParameters(cast<FunctionDecl>(Pattern));
  if ((!A && !Hooked && !ParametersDecorated) ||
      !markRun(D->getCanonicalDecl()))
    return;
  MultiLevelTemplateArgumentList Args =
      FD ? S.getTemplateInstantiationArgs(
               FD, FD->getLexicalDeclContext(), /*Final=*/false, std::nullopt,
               /*RelativeToPrimary=*/false, cast<FunctionDecl>(Pattern))
         : S.getTemplateInstantiationArgs(cast<NamedDecl>(D));
  RunContext Ctx;
  // The parameters' decorators run before the function's.
  if (ParametersDecorated)
    runInstantiatedParameterDecorators(cast<FunctionDecl>(Pattern), FD, Args,
                                       Ctx);
  SmallVector<Expr *, 4> Decorators;
  if (A && !substitute(A, D, Args, Decorators))
    return;
  instantiationHookCallees(HookKey, D, Decorators);
  SmallVector<Operation, 2> Substituted = takeSubstitutionResults(D);
  if (Decorators.empty() && Substituted.empty())
    return;
  // A variable's initializer is instantiated after its decorators.
  Ctx.InitializerPending = isa<VarDecl>(D);
  Ctx.Specialization = true;
  runDecorators(D, D, Decorators, Ctx, Substituted);
  flushFinal();
}

void SemaDecorator::instantiationHookCallees(const Decl *Pattern, Decl *D,
                                            SmallVectorImpl<Expr *> &Out) {
  auto It = InstantiationHooks.find(Pattern);
  if (It == InstantiationHooks.end())
    return;
  auto Hooks = It->second;
  for (auto [Metafn, Loc] : Hooks)
    if (Expr *Callee = nameMetafunction(D, Metafn, Loc)) {
      // A function run by a result may return void.
      HookCallees.try_emplace(Callee, OnInstantiation);
      Out.push_back(Callee);
    }
}

bool SemaDecorator::defineSpecializationFromSetBody(FunctionDecl *FD) {
  // Instantiating the given body read as the pattern's.
  if (FD == GivenBodyInstantiation)
    return false;
  const FunctionDecl *Pattern = FD->getTemplateInstantiationPattern(
      /*ForDefinition=*/false);
  // A specialization whose parameters were rewritten before the definition
  // outside the class was read: its written body now.
  if (Pattern && RewrittenWithoutBody.erase(FD->getCanonicalDecl()))
    giveWrittenBody(Pattern, FD);
  std::optional<GivenCode> G = getSetBody(FD);
  if (!G)
    return false;
  if (!Pattern)
    return true;
  // The body of the specialization, with the names of the template
  // parameters bound to its arguments (non-dependent, parsed with a block
  // scope of bindings).
  MultiLevelTemplateArgumentList Args = S.getTemplateInstantiationArgs(
      FD, FD->getLexicalDeclContext(), /*Final=*/false, std::nullopt,
      /*RelativeToPrimary=*/false, Pattern);
  if (S.TokenInjection().readsAsTemplateCode(Pattern))
    instantiateGivenBody(*G, FD, const_cast<FunctionDecl *>(Pattern), Args);
  else
    parseGivenCode(*G, FD, Pattern, Args, InjectedPosition::FunctionBody);
  return true;
}

namespace {
/// The parameters of a function and the type they give, set aside while it
/// has others (SemaDecorator::setParameters) and given back by restore.
class OwnParameters {
public:
  explicit OwnParameters(FunctionDecl *FD)
      : FD(FD), Type(FD->getType()), TSI(FD->getTypeSourceInfo()),
        Params(FD->parameters()) {
    for (const ParmVarDecl *P : Params)
      Scopes.push_back(
          {P->getFunctionScopeDepth(), P->getFunctionScopeIndex()});
  }
  void restore() {
    for (auto [P, Scope] : llvm::zip_equal(Params, Scopes)) {
      P->setOwningFunction(FD);
      P->setScopeInfo(Scope.first, Scope.second);
    }
    FD->setType(Type);
    FD->setTypeSourceInfo(TSI);
    FD->replaceParams(Params);
  }

private:
  FunctionDecl *FD;
  QualType Type;
  TypeSourceInfo *TSI;
  SmallVector<ParmVarDecl *, 8> Params;
  SmallVector<std::pair<unsigned, unsigned>, 8> Scopes;
};
} // namespace

void SemaDecorator::instantiateGivenBody(
    const GivenCode &G, FunctionDecl *FD, FunctionDecl *Pattern,
    const MultiLevelTemplateArgumentList &Args) {
  // A member defined outside its class: the body is that definition's.
  if (const FunctionDecl *Def = nullptr; Pattern->isDefined(Def))
    Pattern = const_cast<FunctionDecl *>(Def);
  // The body is read as the pattern's own, as a kept body is
  // (InstantiateFunctionDefinition): lambdas and local classes numbered from
  // the start. Parameters a rewrite gave the specialization are those of
  // every declaration of the pattern while it lasts, as the rewrite read
  // them, so that they instantiate to the specialization's (an instantiation
  // finds a parameter by its place in the first declaration).
  SmallVector<Token, 32> Toks(G.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(G.Site),
                                             SrcMgr::ExpansionKind::SetBody);
  SmallVector<OwnParameters, 2> Own;
  if (auto It = RewrittenAsRead.find(FD->getCanonicalDecl());
      It != RewrittenAsRead.end())
    for (FunctionDecl *Redecl : Pattern->redecls()) {
      Own.emplace_back(Redecl);
      setParameters(Redecl, It->second);
    }
  llvm::scope_exit RestoreParams([&] {
    for (OwnParameters &O : llvm::reverse(Own))
      O.restore();
  });
  std::unique_ptr<MangleNumberingContext> Numbering =
      S.Context.takeManglingNumberContext(Pattern);
  if (S.TokenInjection().readGivenBodyAt(Pattern, Toks, G.Site, Args)) {
    llvm::SaveAndRestore<const FunctionDecl *> Instantiating(
        GivenBodyInstantiation, FD);
    SourceLocation Loc = FD->getPointOfInstantiation();
    S.InstantiateFunctionDefinition(Loc.isValid() ? Loc : G.Site, FD);
  } else {
    FD->setInvalidDecl();
  }
  S.TokenInjection().endTemplateBodyRead(Pattern);
  S.Context.restoreManglingNumberContext(Pattern, std::move(Numbering));
}

void SemaDecorator::takeRound(CXXRecordDecl *RD,
                              llvm::SmallPtrSetImpl<const Decl *> &SeenDerived,
                              SmallVectorImpl<Hook> &Items) {
  // A round takes everything attached to the class so far.
  const CXXRecordDecl *Key = RD->getCanonicalDecl();
  llvm::erase_if(Completing, [&](const Hook &H) {
    if (H.Class->getCanonicalDecl() != Key)
      return false;
    Items.push_back(H);
    return true;
  });
  // A metafunction may add a base: collected in every round, each
  // metafunction once. Not for a template: its bases may depend on its
  // parameters (its specializations run them).
  if (!DerivedHooks.empty() && !RD->isDependentContext())
    collectOnDerived(RD, SeenDerived, Items);
}

bool SemaDecorator::runDerivedHook(CXXRecordDecl *RD, Expr *Callee,
                                   const RunContext &Ctx) {
  // A function a base's on_derived runs is a decorator of the class: it may
  // change or replace it.
  HookCallees.try_emplace(Callee, OnDerived);
  Expr *One[] = {Callee};
  RunContext DerivedCtx = Ctx;
  DerivedCtx.InPlaceClass = true;
  runDecorators(RD, RD, One, DerivedCtx);
  return !isReplaced(RD);
}

bool SemaDecorator::runCompletingHook(CXXRecordDecl *RD, Expr *Callee,
                                      SmallVectorImpl<Hook> &Items, unsigned K,
                                      RunContext &Ctx,
                                      SmallVectorImpl<Operation> &Later) {
  const Hook H = Items[K];
  SmallVector<Operation, 4> Ops;
  if (!call(RD, RD, Callee, Mode::Queue, Ops))
    return false;
  // then(^^d): d runs next, on the class.
  unsigned At = K + 1;
  for (auto It = Ops.begin(); It != Ops.end();) {
    if (It->Kind != Then) {
      ++It;
      continue;
    }
    Items.insert(Items.begin() + At++,
                 Hook{H.Class, It->Metafn, It->Site, H.FromMember});
    It = Ops.erase(It);
  }
  // -fdump-lang-class-final: what the operations add.
  TokenInjectionDump::OriginScope Origin(S.TokenInjection().getClassFinalDump(),
                                         RD, Callee, H.Loc);
  for (Operation &Op : Ops) {
    Op.Site = Op.Site.isValid() ? Op.Site : H.Loc;
    if (!applyOpen(RD, RD, Op, Mode::Queue, Ctx, Later))
      break;
  }
  return true;
}

void SemaDecorator::runWorkQueue(CXXRecordDecl *RD, RunContext &InCtx) {
  // For on_derived attached later.
  if (RD->getNumBases() && !RD->isDependentContext())
    ClassesWithBases.push_back(RD);
  if (Completing.empty() && DerivedHooks.empty())
    return;
  RunContext Ctx = InCtx;
  Ctx.AtClassEnd = true;
  // The metafunctions get the class itself, also for the pattern of a class
  // template.
  llvm::SmallPtrSet<const Decl *, 4> SeenDerived;
  SmallVector<Operation, 4> Later;
  auto Finish = [&] {
    InCtx.Access = Ctx.Access;
    queueFinal(RD, Later, /*AtEnd=*/true);
  };
  constexpr unsigned MaxRounds = 256;
  for (unsigned Round = 0;; ++Round) {
    llvm::SaveAndRestore InRound(WorkQueueRound, Round + 1);
    SmallVector<Hook, 4> Items;
    takeRound(RD, SeenDerived, Items);
    if (Items.empty())
      break;
    if (Round == MaxRounds) {
      S.Diag(RD->getLocation(), diag::err_ti_work_queue_rounds)
          << RD << MaxRounds;
      for (const Hook &H : ArrayRef<Hook>(Items).take_front(3))
        S.Diag(H.Loc, diag::note_ti_work_queue_again)
            << cast<NamedDecl>(H.Metafn);
      break;
    }
    for (unsigned K = 0; K != Items.size(); ++K) {
      Expr *Callee = nameMetafunction(RD, Items[K].Metafn, Items[K].Loc);
      if (!Callee)
        continue;
      if (Items[K].Derived) {
        if (!runDerivedHook(RD, Callee, Ctx)) {
          Finish();
          return;
        }
      } else if (!runCompletingHook(RD, Callee, Items, K, Ctx, Later)) {
        continue;
      }
      drainPassed();
    }
  }
  Finish();
}

void SemaDecorator::collectOnDerived(const CXXRecordDecl *RD,
                                     llvm::SmallPtrSetImpl<const Decl *> &Seen,
                                     SmallVectorImpl<Hook> &Items) {
  const CXXRecordDecl *Derived = RD;
  llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
  // What a hook inserts is where the derived class names the base through
  // which the hook is reached, its base specifier (as for on_substitution:
  // at the event that runs the hook), not at the decorator
  // of the base, which may be in another file or in an AST file (a preamble:
  // its tokens could not be ordered with the derived class's file).
  auto Walk = [&](auto &Self, const CXXRecordDecl *C,
                  SourceLocation Site) -> void {
    if (!C->hasDefinition())
      return;
    for (const CXXBaseSpecifier &B : C->bases()) {
      const CXXRecordDecl *Base = B.getType()->getAsCXXRecordDecl();
      if (!Base || !Visited.insert(Base->getCanonicalDecl()).second)
        continue;
      SourceLocation At = C == Derived ? B.getBaseTypeLoc() : Site;
      Self(Self, Base, At);
      auto It = DerivedHooks.find(Base->getCanonicalDecl());
      if (It == DerivedHooks.end())
        if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(Base))
          It = DerivedHooks.find(Spec->getSpecializedTemplate()
                                  ->getTemplatedDecl()
                                  ->getCanonicalDecl());
      if (It == DerivedHooks.end())
        continue;
      for (const auto &[Metafn, Loc] : It->second)
        if (Seen.insert(Metafn).second)
          Items.push_back({Derived, Metafn, At, /*FromMember=*/false,
                           /*Derived=*/true});
    }
  };
  Walk(Walk, RD, SourceLocation());
}

bool SemaDecorator::hasDerivedHooksFrom(const CXXRecordDecl *RD) {
  if (DerivedHooks.empty())
    return false;
  llvm::SmallPtrSet<const Decl *, 4> Seen;
  SmallVector<Hook, 2> Items;
  collectOnDerived(RD, Seen, Items);
  return !Items.empty();
}

bool SemaDecorator::attachOnDerived(Decl *Entity, const Decl *Metafn,
                                    SourceLocation Loc) {
  if (auto *CT = dyn_cast<ClassTemplateDecl>(Entity))
    Entity = CT->getTemplatedDecl();
  auto *RD = dyn_cast<CXXRecordDecl>(Entity);
  if (!RD) {
    S.Diag(Loc, diag::err_ti_on_derived_not_class);
    return false;
  }
  DerivedHooks[RD->getCanonicalDecl()].push_back({Metafn, Loc});
  // Attached by a metafunction applied later: the classes derived before
  // have passed that moment; it runs on each of them when this step has
  // finished.
  if (MetaFunctionDepth) {
    Operation Op;
    Op.Kind = OnFinalize;
    Op.Metafn = Metafn;
    Op.Site = Loc;
    const Decl *Template = RD->getDescribedClassTemplate();
    if (Template)
      Template = Template->getCanonicalDecl();
    const Decl *Key = RD->getCanonicalDecl();
    for (GlobalDeclID ID : ImportedClassesWithBases)
      ClassesWithBases.push_back(cast<CXXRecordDecl>(
          S.getASTContext().getExternalSource()->GetExternalDecl(ID)));
    ImportedClassesWithBases.clear();
    for (CXXRecordDecl *C : ClassesWithBases) {
      if (!C->isCompleteDefinition() || C->isInvalidDecl())
        continue;
      bool From = false;
      C->forallBases([&](const CXXRecordDecl *B) {
        if (B->getCanonicalDecl() == Key)
          From = true;
        else if (const auto *Spec =
                     dyn_cast<ClassTemplateSpecializationDecl>(B);
                 Spec && Template &&
                 Spec->getSpecializedTemplate()->getCanonicalDecl() ==
                     Template)
          From = true;
        return !From;
      });
      if (From)
        PassedHooks.push_back({C, Op});
    }
  }
  return true;
}

Expr *SemaDecorator::nameMetafunction(Decl *D, const Decl *Metafn,
                                      SourceLocation Loc) {
  return nameMetafunctionIn(D->getDeclContext(), Metafn, Loc);
}

Expr *SemaDecorator::nameMetafunctionIn(DeclContext *DC, const Decl *Metafn,
                                        SourceLocation Loc) {
  auto *ND = const_cast<NamedDecl *>(cast<NamedDecl>(Metafn));
  Sema::ContextRAII Context(S, DC);
  // The name is the callee of the call that call() evaluates as a constant:
  // naming a consteval metafunction is not an escaping reference of the
  // enclosing context ([expr.const] immediate-escalating; otherwise "cannot
  // take address of consteval function" when that context ends).
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  LookupResult R(S, ND->getDeclName(), Loc, Sema::LookupOrdinaryName);
  R.addDecl(ND);
  R.resolveKind();
  CXXScopeSpec SS;
  ExprResult E = S.BuildDeclarationNameExpr(SS, R, /*NeedsADL=*/false);
  return E.isInvalid() ? nullptr : E.get();
}

std::string SemaDecorator::runKind(Mode M, const Expr *Callable) const {
  if (M == Mode::Final)
    return "hook:on_finalize";
  if (M == Mode::Queue)
    return "hook:on_class_completing";
  if (M == Mode::Substitution)
    return "hook:on_substitution";
  auto Hook = HookCallees.find(Callable);
  if (Hook != HookCallees.end())
    return std::string("hook:") + actionName(Hook->second);
  return "decorator";
}

/// An expression at \p Loc whose value is the reflection \p R.
static ExprResult constantReflection(Sema &S, const ReflectionValue &R,
                                     SourceLocation Loc) {
  TemplateArgument Arg(S.Context, S.Context.MetaInfoTy, APValue(R));
  return S.BuildExpressionFromNonTypeTemplateArgument(Arg, Loc);
}

Expr *SemaDecorator::entityReflection(Decl *Entity, const QualType *EntityType,
                                      SourceLocation Loc) {
  ExprResult Refl;
  if (EntityType) {
    Refl = S.BuildCXXReflectExpr(
        Loc, S.Context.getTrivialTypeSourceInfo(*EntityType, Loc));
  } else if (isa<ClassTemplatePartialSpecializationDecl,
                 VarTemplatePartialSpecializationDecl>(Entity)) {
    // A partial specialization has no reflection: the null reflection.
    Refl = new (S.Context) CXXScalarValueInitExpr(
        S.Context.MetaInfoTy,
        S.Context.getTrivialTypeSourceInfo(S.Context.MetaInfoTy, Loc), Loc);
  } else if (const auto *Param = dyn_cast<ParmVarDecl>(Entity)) {
    // A function parameter: the reflection std::meta::parameters_of gives
    // for it, that of the parameter of the function's first declaration.
    Refl = constantReflection(
        S, ReflectionValue::makeParameter(cast<ParmVarDecl>(givenKey(Param))),
        Loc);
  } else if (isa<FunctionDecl, VarDecl>(Entity) &&
             Entity->isLocalExternDecl()) {
    // A block-scope function or extern variable declaration passes the
    // entity it names, as ^^ names it after a declaration at namespace scope
    // (^^ of the block-scope one is ill-formed, P2996 [expr.reflect]).
    Refl = CXXReflectExpr::Create(
        S.Context, Loc, SourceRange(Loc),
        ReflectionValue::makeDeclaration(namespaceScopeDeclaration(Entity)));
  } else {
    Refl = S.Reflection().BuildCXXReflectExpr(
        Loc, SourceRange(Loc), cast<NamedDecl>(Entity),
        /*IsReflectionName=*/false, /*IsQualified=*/true);
  }
  if (Refl.isInvalid())
    return nullptr;
  // In template code read with the arguments known, the reflection of the
  // entity is the entity as read, a constant; ^^ of a declaration in the
  // template's context would wait for instantiation.
  if (auto *RE = dyn_cast<CXXReflectExpr>(Refl.get());
      RE && RE->isValueDependent() && !RE->hasDependentOperand() &&
      S.TokenInjection().isParsingTemplateCode())
    Refl = constantReflection(S, RE->getReflection(), Loc);
  return Refl.isInvalid() ? nullptr : Refl.get();
}

bool SemaDecorator::checkResultType(Mode M, const Expr *Callable,
                                    QualType ResultTy, SourceLocation Loc,
                                    SourceLocation AppliedAt) {
  // The function of on_substitution returns nothing or a result for the
  // instantiation.
  if (M == Mode::Substitution && !ResultTy->isVoidType() &&
      !isDecoratorResult(ResultTy->getAsCXXRecordDecl())) {
    S.Diag(Loc, diag::err_ti_on_substitution_bad_return) << ResultTy;
    S.Diag(AppliedAt, diag::note_ti_on_substitution_applied);
    return false;
  }
  // A decorator returns a decorator_result; a metafunction a decorator result
  // runs may also return void.
  if (!isDecoratorResult(ResultTy->getAsCXXRecordDecl()) &&
      ((M == Mode::Decorator && !HookCallees.count(Callable)) ||
       !ResultTy->isVoidType())) {
    S.Diag(Loc, M == Mode::Decorator ? diag::err_ti_decorator_bad_return
                                     : diag::err_ti_metafunction_bad_return)
        << ResultTy;
    return false;
  }
  return true;
}

void SemaDecorator::diagnoseNotConstant(const sema::MandatedEvaluation &Result,
                                        SourceLocation EntityLoc,
                                        SourceLocation Loc) {
  if (Result.alreadyDiagnosed() ||
      S.TokenInjection().diagnoseEscapedMetaException(Result.Notes, EntityLoc))
    return;
  S.Diag(Loc, diag::err_ti_decorator_not_constant);
  for (const PartialDiagnosticAt &Note : Result.Notes)
    S.Diag(Note.first, Note.second);
}

bool SemaDecorator::call(Decl *D, Decl *Entity, Expr *Callable, Mode M,
                         SmallVectorImpl<Operation> &Ops,
                         const QualType *EntityType, SourceLocation AppliedAt,
                         SmallVectorImpl<Operation> *Returned) {
  SourceLocation Loc = Callable->getBeginLoc();
  InjectionSource Source;
  Source.Decorated = D;
  DumpedRun Dumped(
      S.TokenInjection().getInjectionDump(), runKind(M, Callable), Callable,
      TokenInjectionDump::entityName(Entity ? Entity : D), Loc,
      WorkQueueRound ? "round " + std::to_string(WorkQueueRound) : "");
  sema::MandatedEvaluation Result;
  QualType ResultTy;
  {
    // Called where the declaration is written, outside the entity (whose
    // definition may be in progress): in its block for a block-scope
    // function or extern variable declaration.
    Sema::ContextRAII Context(S, D->isLocalExternDecl()
                                     ? D->getLexicalDeclContext()
                                     : D->getDeclContext());
    EnterExpressionEvaluationContext Eval(
        S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    Sema::NonSFINAEContext Reported(S);
    Expr *Refl = entityReflection(Entity, EntityType, Loc);
    if (!Refl)
      return false;
    Expr *Args[] = {Refl};
    ExprResult Call = S.BuildCallExpr(/*Scope=*/nullptr, Callable, Loc, Args,
                                      Loc);
    if (Call.isInvalid() || Call.get()->containsErrors())
      return false;
    ResultTy = Call.get()->getType();
    if (!checkResultType(M, Callable, ResultTy, Loc, AppliedAt))
      return false;
    ExprResult Full = S.ActOnFinishFullExpr(Call.get(), Loc,
                                            /*DiscardedValue=*/false,
                                            /*IsConstexpr=*/true);
    if (Full.isInvalid())
      return false;
    sema::MandatedEvaluationOptions Opts;
    Opts.Source = Source;
    Result = sema::evaluateMandated(S, Full.get(), ConstantExprKind::Normal,
                                    Opts);
    Dumped.finish();
  }
  SmallVector<sema::PendingInjection, 2> Queued =
      S.TokenInjection().getEffectJournal().takePendingInjections(Source);
  if (!Result.EffectsKept) {
    diagnoseNotConstant(Result,
                        Entity ? Entity->getLocation() : D->getLocation(), Loc);
    return false;
  }
  SmallVectorImpl<Operation> &Into = Returned ? *Returned : Ops;
  size_t Start = Into.size();
  if (!ResultTy->isVoidType() &&
      !readResult(Result.Val, ResultTy->getAsCXXRecordDecl(), Loc, Into))
    return false;
  Dumped.operations(ArrayRef(Into).drop_front(Start));
  if (Returned)
    return queuedOperations(D, Queued, M, Loc, Ops);
  return queuedFirst(Ops, Start,
                     [&] { return queuedOperations(D, Queued, M, Loc, Ops); });
}

/// The class that \p D is or is a member of; null for anything else.
static CXXRecordDecl *classOf(Decl *D) {
  if (auto *CT = dyn_cast<ClassTemplateDecl>(D))
    D = CT->getTemplatedDecl();
  if (auto *RD = dyn_cast<CXXRecordDecl>(D))
    return RD;
  return dyn_cast<CXXRecordDecl>(D->getDeclContext());
}

bool SemaDecorator::queuedOperations(Decl *D,
                                     ArrayRef<sema::PendingInjection> Queued,
                                     Mode M, SourceLocation Site,
                                     SmallVectorImpl<Operation> &Ops) {
  // What the decorator queued with queue_injection (queuedFirst puts it
  // before the operations of its result): queue_injection(ts) and
  // queue_injection(ns, ts) are define_outside, queue_injection(c, ts) of
  // its own class add_members; from an on_finalize metafunction of a
  // member, also of the member's class.
  bool OK = true;
  for (const sema::PendingInjection &P : Queued) {
    if (P.Seq->empty())
      continue;
    Operation Op;
    Op.Tokens = P.Seq;
    Op.Site = Site;
    if (auto *RD = dyn_cast_or_null<CXXRecordDecl>(P.Target)) {
      // A decorator taking tokens (no D yet) decorates a member of the class
      // being parsed, if any.
      CXXRecordDecl *Own =
          !D ? nullptr
          : M == Mode::Final ? classOf(D)
                             : dyn_cast<CXXRecordDecl>(D);
      // A decorator of a member may inject into the member's
      // class while it is open.
      if (M == Mode::Decorator && (!D || !isa<CXXRecordDecl>(D)))
        if (CXXRecordDecl *Parent =
                D ? classOf(D) : dyn_cast<CXXRecordDecl>(S.CurContext);
            Parent && Parent->getCanonicalDecl() == RD->getCanonicalDecl()) {
          Own = Parent;
          Op.MemberOf = Parent;
        }
      if (!Own || Own->getCanonicalDecl() != RD->getCanonicalDecl()) {
        // Another class, from anywhere, at once.
        SmallVector<Token, 32> Toks(P.Seq->tokens());
        S.getPreprocessor().relocateInjectedTokens(
            Toks, SourceRange(Op.Site), SrcMgr::ExpansionKind::Injection);
        S.OpenEntity().injectFromOutside(RD, Toks, Op.Site);
        continue;
      }
      Op.Kind = AddMembers;
    } else {
      Op.Kind = DefineOutside;
      if (P.Target)
        Op.Namespace = Decl::castToDeclContext(P.Target);
    }
    Ops.push_back(Op);
  }
  return OK;
}

/// The value of the constant that the reflection \p R designates, if it is
/// a constant of class type (reflect_constant of a decorator_result).
static const APValue *constantOf(const ReflectionValue &R) {
  if (!R.isValue() && !R.isObject())
    return nullptr;
  const ReflectedConstant *C = R.castAsConstant();
  if (R.isValue())
    return &C->getValue();
  const APValue &LV = C->getValue();
  if (!LV.isLValue() || !LV.getLValuePath().empty())
    return nullptr;
  if (const auto *VD =
          LV.getLValueBase().dyn_cast<const ValueDecl *>()) {
    if (const auto *TPO = dyn_cast<TemplateParamObjectDecl>(VD))
      return &TPO->getValue();
    if (const auto *Var = dyn_cast<VarDecl>(VD))
      return Var->getEvaluatedValue();
  }
  return nullptr;
}

namespace {
/// The indexes of the fields of std::meta::decorator_result; -1 for one it
/// does not have.
struct ResultFields {
  int Kind = -1, Tokens = -1, Metafn = -1, Next = -1, Ns = -1;
};
} // namespace

/// The fields of the decorator result class \p RD, by name.
static ResultFields resultFields(const CXXRecordDecl *RD) {
  ResultFields Fields;
  int I = 0;
  for (const FieldDecl *F : RD->fields()) {
    StringRef N = F->getName();
    if (N == "kind")
      Fields.Kind = I;
    else if (N == "tokens")
      Fields.Tokens = I;
    else if (N == "metafn")
      Fields.Metafn = I;
    else if (N == "next")
      Fields.Next = I;
    else if (N == "ns")
      Fields.Ns = I;
    ++I;
  }
  return Fields;
}

/// The field \p F of the struct value \p V; null if it has none.
static const APValue *resultField(const APValue &V, int F) {
  if (F < 0 || !V.isStruct() || unsigned(F) >= V.getStructNumFields())
    return nullptr;
  return &V.getStructField(F);
}

/// The reflection in the field \p F of \p V; none if it is null or no
/// reflection.
static std::optional<ReflectionValue> resultReflection(const APValue &V,
                                                       int F) {
  const APValue *X = resultField(V, F);
  if (!X || !X->isReflection() || X->getReflection().isNull())
    return std::nullopt;
  return X->getReflection();
}

/// The metafunction \p M reflects: a function, a template, or a constant
/// object (reflect_constant(obj) or of a lambda, in then(d)): the template
/// parameter object it designates, called through its operator().
static const Decl *metafunctionOf(const ReflectionValue &M) {
  if (M.isDeclaration())
    return M.castAsDeclaration();
  if (M.isTemplate())
    return M.castAsTemplate().getAsTemplateDecl();
  if (M.isObject()) {
    const APValue &O = M.castAsConstant()->getValue();
    if (O.isLValue() && O.hasLValuePath() && O.getLValuePath().empty())
      return O.getLValueBase().dyn_cast<const ValueDecl *>();
  }
  return nullptr;
}

/// Whether \p Op has a kind and what that kind needs: tokens or a
/// metafunction.
static bool isWellFormedOperation(const SemaDecorator::Operation &Op) {
  int Kd = Op.Kind;
  return !(Kd < 0 || Kd > 12 || Kd == 1 || (Kd == Then && !Op.Metafn) ||
           ((Kd == AddMembers || Kd == DefineOutside || Kd == Replace) &&
            !Op.Tokens) ||
           (Kd >= OnFinalize && Kd <= OnSubstitution && !Op.Metafn));
}

bool SemaDecorator::readResult(const APValue &V, const CXXRecordDecl *RD,
                               SourceLocation Loc,
                               SmallVectorImpl<Operation> &Ops) {
  ResultFields Fields = resultFields(RD);
  auto Malformed = [&] {
    S.Diag(Loc, diag::err_ti_decorator_result_malformed);
    return false;
  };
  if (Fields.Kind < 0)
    return Malformed();
  for (const APValue *Cur = &V; Cur;) {
    const APValue *K = resultField(*Cur, Fields.Kind);
    if (!K || !K->isInt())
      return Malformed();
    Operation Op;
    Op.Kind = K->getInt().getSExtValue();
    Op.Site = Loc;
    if (auto T = resultReflection(*Cur, Fields.Tokens))
      if (T->isTokenSequence())
        Op.Tokens = T->castAsTokenSequence();
    if (auto M = resultReflection(*Cur, Fields.Metafn))
      Op.Metafn = metafunctionOf(*M);
    if (auto N = resultReflection(*Cur, Fields.Ns)) {
      if (!N->isNamespace()) {
        S.Diag(Loc, diag::err_ti_define_outside_not_namespace);
        return false;
      }
      const Decl *NS = N->castAsNamespace();
      if (const auto *Alias = dyn_cast<NamespaceAliasDecl>(NS))
        NS = Alias->getNamespace();
      Op.Namespace = Decl::castToDeclContext(const_cast<Decl *>(NS));
    }
    if (!isWellFormedOperation(Op))
      return Malformed();
    Ops.push_back(Op);
    if (Ops.size() > 100000) {
      S.Diag(Loc, diag::err_ti_decorator_result_too_long);
      return false;
    }
    auto Next = resultReflection(*Cur, Fields.Next);
    if (!Next)
      break;
    Cur = constantOf(*Next);
    if (!Cur)
      return Malformed();
  }
  return true;
}

bool SemaDecorator::addMembers(Decl *D, CXXRecordDecl *RD, bool DeclarationOnly,
                               const Operation &Op, RunContext &Ctx) {
  // A class template decorated before its template-head: the members go
  // into its pattern, where they may name its parameters, so every
  // specialization has them.
  auto *CT = dyn_cast<ClassTemplateDecl>(D);
  if (CT && !RD)
    RD = CT->getTemplatedDecl();
  else if (RD && !CT)
    CT = RD->getDescribedClassTemplate();
  // A member template of a specialization being instantiated: only
  // declared; its specializations get the members.
  if (CT && !Op.MemberOf && Ctx.Instantiating && !RD->isBeingDefined() &&
      !RD->isCompleteDefinition() && CT->getInstantiatedFromMemberTemplate()) {
    if (!Op.Tokens->empty())
      SpecializationMembers[CT->getCanonicalDecl()].push_back(Op);
    return true;
  }
  bool FromMember = Op.MemberOf;
  if (FromMember) {
    RD = Op.MemberOf;
    DeclarationOnly = false;
  }
  if (DeclarationOnly) {
    S.Diag(Op.Site, diag::err_ti_decorator_declaration_only) << RD;
    return false;
  }
  if (!RD || !(Ctx.AtClassEnd || Ctx.Instantiating ||
               (FromMember && RD->isBeingDefined()))) {
    if (RD && RD->isCompleteDefinition())
      S.Diag(Op.Site, diag::err_ti_add_members_complete) << RD;
    else
      S.Diag(Op.Site, diag::err_ti_add_members_not_class);
    return false;
  }
  if (Ctx.Instantiating) {
    // Members of the specialization being instantiated, parsed as those a
    // consteval block of its pattern injects (the names of the template
    // parameters bound).
    if (Op.Tokens->empty())
      return true;
    if (!generatedDepthOk(Op.Tokens, Op.Site))
      return false;
    llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
    S.TokenInjection().injectIntoInstantiatedClass(RD, Op.Tokens,
                                                   SourceRange(Op.Site));
    return true;
  }
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H)
    return false;
  if (Op.Tokens->empty())
    return true;
  // With -fexperimental-macro-support, template code of a class template
  // that uses macros is read for each specialization, as a kept member list
  // is: each gets the members when it is instantiated.
  if (CT && !FromMember && !CT->getDeclContext()->isDependentContext() &&
      S.getLangOpts().ExperimentalMacroSupport &&
      H->TokensUseMacros(Op.Tokens->tokens())) {
    SpecializationMembers[CT->getCanonicalDecl()].push_back(Op);
    // The template's own members name what each specialization gets as
    // members of a class that gains members when it is instantiated
    // (CXXRecordDecl::hasUnknownMembers): this->name is looked up there.
    if (!RD->hasAttr<TIGainsMembersAttr>())
      RD->addAttr(TIGainsMembersAttr::CreateImplicit(S.Context));
    return true;
  }
  // From a member's decorator: the access in effect at the member.
  // Otherwise each add_members starts from the access of the class-key,
  // whatever the class body ended with.
  AccessSpecifier Access = RD->isClass() ? AS_private : AS_public;
  if (FromMember && D->getAccess() != AS_none)
    Access = D->getAccess();
  return addMembersAtClassEnd(H, RD, Access, Op);
}

bool SemaDecorator::addMembersAtClassEnd(sema::TokenInjectionHandler *H,
                                         CXXRecordDecl *RD,
                                         AccessSpecifier Access,
                                         const Operation &Op) {
  SmallVector<Token, 32> Toks(Op.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(Op.Site),
                                             SrcMgr::ExpansionKind::Injection);
  if (!generatedDepthOk(Op.Tokens, Op.Site))
    return false;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  // At the end of the member-specification, as if written before the '}'.
  InjectionContext IC;
  IC.Loc = Op.Site;
  IC.InPlace = true;
  IC.Context = RD;
  IC.Owner = RD;
  IC.OpenClass = S.OpenEntity().getOpenClass(RD);
  IC.Access = Access;
  InjectedResult R;
  H->ParseInjected(InjectedPosition::MemberSpecification, Toks, IC, R);
  return true;
}

bool SemaDecorator::queueClassCompleting(Decl *D, Decl *Entity,
                                         CXXRecordDecl *RD,
                                         bool DeclarationOnly,
                                         const Operation &Op, Mode M,
                                         SmallVectorImpl<Operation> &Later) {
  // The work queue of the class being defined: the class itself, or the
  // class of a member.
  CXXRecordDecl *C = RD && RD->isBeingDefined() ? RD : nullptr;
  if (!C && M == Mode::Decorator)
    if (auto *Parent = dyn_cast<CXXRecordDecl>(D->getDeclContext());
        Parent && Parent->isBeingDefined())
      C = Parent;
  if (C) {
    Completing.push_back({C, Op.Metafn, Op.Site, /*FromMember=*/C != RD});
    return true;
  }
  // A class declaration only: when the class is defined, by then a passed
  // moment.
  if (DeclarationOnly) {
    attachOnDefinition(Entity, Op, Later);
    return true;
  }
  // The class is complete: the moment has passed; it runs when this step
  // has finished.
  CXXRecordDecl *Done = RD;
  if (!Done)
    Done = dyn_cast<CXXRecordDecl>(D->getDeclContext());
  if (Done && Done->isCompleteDefinition()) {
    PassedHooks.push_back({Done, Op});
    return true;
  }
  S.Diag(Op.Site, diag::err_ti_on_class_completing_misplaced);
  return false;
}

bool SemaDecorator::applyOpen(Decl *D, Decl *Entity, const Operation &Op,
                              Mode M, RunContext &Ctx,
                              SmallVectorImpl<Operation> &Later) {
  auto *RD = dyn_cast<CXXRecordDecl>(D);
  // A class declaration that is not its definition (and is not being
  // defined): it gets no members, and nothing runs on its definition.
  bool DeclarationOnly =
      RD && !RD->isBeingDefined() && !RD->isCompleteDefinition();
  switch (Op.Kind) {
  case Keep:
    return true;
  case AddMembers:
    return addMembers(D, RD, DeclarationOnly, Op, Ctx);
  case DefineOutside:
    // After on_finalize; for a declaration that is not a definition, right
    // after it, without waiting for a definition: tokens that need the
    // definition fail there.
    Later.push_back(Op);
    return true;
  case OnInstantiation:
    return attachOnInstantiation(Entity, Op.Metafn, Op.Site,
                                 Ctx.Specialization);
  case OnFinalize:
    // A class declaration that is not its definition: when the class is
    // defined.
    if (DeclarationOnly)
      attachOnDefinition(Entity, Op, Later);
    else
      Later.push_back(Op);
    return true;
  case OnDefinition:
    attachOnDefinition(Entity, Op, Later);
    return true;
  case OnClassCompleting:
    return queueClassCompleting(D, Entity, RD, DeclarationOnly, Op, M, Later);
  case OnDerived:
    return attachOnDerived(Entity, Op.Metafn, Op.Site);
  case OnSubstitution:
    return attachOnSubstitution(Entity, Op.Metafn, Op.Site);
  case Discard:
    // Only the entity's own decorator; the entity is processed completely
    // first, then hidden (runFinal).
    if (M != Mode::Decorator || !checkDiscard(D, Entity, Op.Site))
      return false;
    if (auto *Cls = dyn_cast<CXXRecordDecl>(Entity->getDeclContext());
        Cls && Cls->isBeingDefined())
      DiscardedMembers[Cls].push_back(Entity);
    Later.push_back(Op);
    return true;
  default:
    // replace or discard from a hook: only the entity's own decorator.
    S.Diag(Op.Site, diag::err_ti_replace_not_own) << actionName(Op.Kind);
    return false;
  }
}

void SemaDecorator::queueFinal(Decl *D, ArrayRef<Operation> Ops, bool AtEnd,
                               bool Specialization) {
  if (Ops.empty())
    return;
  unsigned At = AtEnd || HoldAt.empty() ? Finals.size()
                                        : std::min<unsigned>(HoldAt.back(),
                                                             Finals.size());
  Final F{D, SmallVector<Operation, 2>(Ops.begin(), Ops.end()), GenDepth,
          Specialization};
  Finals.insert(Finals.begin() + At, std::move(F));
  // What the members of the declarations being parsed queue comes after.
  for (unsigned &H : HoldAt)
    if (H > At)
      ++H;
}

const Decl *SemaDecorator::definitionKey(const Decl *D) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const Decl *Pattern = TD->getTemplatedDecl())
      D = Pattern;
  return D->getCanonicalDecl();
}

bool SemaDecorator::hasDefinitionNow(const Decl *D) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const Decl *Pattern = TD->getTemplatedDecl())
      D = Pattern;
  if (const auto *Tag = dyn_cast<TagDecl>(D))
    return Tag->isBeingDefined() || Tag->getDefinition();
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    return FD->isDefined() || FD->willHaveBody() ||
           FD->doesThisDeclarationHaveABody();
  if (const auto *VD = dyn_cast<VarDecl>(D))
    return VD->getDefinition();
  // Aliases, concepts, members without a definition of their own.
  return true;
}

void SemaDecorator::attachOnDefinition(Decl *D, const Operation &Op,
                                       SmallVectorImpl<Operation> &Later) {
  Operation Fin = Op;
  Fin.Kind = OnFinalize;
  if (hasDefinitionNow(D)) {
    Later.push_back(Fin);
    return;
  }
  AwaitingDefinition[definitionKey(D)].push_back(Fin);
}

void SemaDecorator::definitionDone(Decl *Def) {
  if (AwaitingDefinition.empty() || !Def || Def->isInvalidDecl())
    return;
  auto It = AwaitingDefinition.find(definitionKey(Def));
  if (It == AwaitingDefinition.end())
    return;
  SmallVector<Operation, 1> Ops = std::move(It->second);
  AwaitingDefinition.erase(It);
  queueFinal(Def, Ops, /*AtEnd=*/true);
}

/// A token of kind \p K at \p Loc that spells nothing in the source.
static Token zeroLengthToken(tok::TokenKind K, SourceLocation Loc) {
  Token T;
  T.startToken();
  T.setKind(K);
  T.setLocation(Loc);
  T.setLength(0);
  return T;
}

std::optional<TokenRecorder::Range>
SemaDecorator::writtenDeclarationTokens(const Decl *D, const TokenRecorder &R,
                                        SmallVectorImpl<Token> &Out) const {
  std::optional<TokenRecorder::Range> Range =
      R.getPart(TokenRecorder::Part::Declaration, definitionKey(D));
  if (Range) {
    Out.append(R.tokens(*Range).begin(), R.tokens(*Range).end());
    return Range;
  }
  // The first declaration of a replacement: its tokens.
  if (const auto *A = definitionKey(D)->getAttr<TIReplacementTokensAttr>()) {
    Out.append(A->getTokens()->tokens().begin(),
               A->getTokens()->tokens().end());
    return Range;
  }
  // A declaration without decorators (a metafunction applied with
  // queue_meta_function brings in a token decorator): its tokens as written,
  // lexed again from its source.
  lexDeclaration(D, Out);
  // The source range of a class ends at its '}'.
  if (isa<TagDecl, TemplateDecl>(D) && !Out.empty() &&
      Out.back().isNot(tok::semi))
    Out.push_back(zeroLengthToken(tok::semi, Out.back().getLocation()));
  return Range;
}

bool SemaDecorator::appendCachedBodyOrInitializer(
    const Decl *D, const TokenRecorder &R,
    std::optional<TokenRecorder::Range> Range,
    SmallVectorImpl<Token> &Out) const {
  if (!Range)
    return false;
  // A function defined at its decorators: its body was cached.
  if (const FunctionDecl *FD = asFunction(D)) {
    if (std::optional<TokenRecorder::Range> Body =
            R.getPart(TokenRecorder::Part::FunctionBody, FD);
        Body && Body->First > Range->Last) {
      ArrayRef<Token> B = R.tokens(*Body);
      Out.append(B.begin(), B.end());
      return true;
    }
  }
  // A variable at its decorators: its initializer was cached.
  const Decl *VarPattern = D;
  if (const auto *VT = dyn_cast<VarTemplateDecl>(D))
    VarPattern = VT->getTemplatedDecl();
  if (const auto *VD = dyn_cast_or_null<VarDecl>(VarPattern)) {
    if (std::optional<TokenRecorder::Range> Init =
            R.getPart(TokenRecorder::Part::Initializer, VD);
        Init && Init->First > Range->Last) {
      ArrayRef<Token> I = R.tokens(*Init);
      Out.append(I.begin(), I.end());
    }
  }
  return false;
}

void SemaDecorator::insertAddedBases(const TagDecl *Tag,
                                     SmallVectorImpl<Token> &Out) const {
  auto It = AddedBases.find(Tag->getCanonicalDecl());
  if (It == AddedBases.end() || It->second.empty())
    return;
  // The base clause ends at the '{' of the body, outside brackets.
  unsigned Depth = 0;
  size_t Body = Out.size(), Colon = Out.size();
  for (size_t I = 0; I != Out.size(); ++I) {
    const Token &T = Out[I];
    if (T.isOneOf(tok::l_paren, tok::l_square))
      ++Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square) && Depth)
      --Depth;
    else if (!Depth && T.is(tok::colon) && Colon == Out.size())
      Colon = I;
    else if (!Depth && T.is(tok::l_brace)) {
      Body = I;
      break;
    }
  }
  SmallVector<Token, 8> Bases;
  bool First = Colon >= Body;
  SourceLocation Loc =
      Body < Out.size() ? Out[Body].getLocation() : Out.back().getLocation();
  auto Kw = [&](tok::TokenKind K) {
    Token T = zeroLengthToken(K, Loc);
    if (const char *Spelling = tok::getKeywordSpelling(K))
      T.setIdentifierInfo(&S.Context.Idents.get(Spelling));
    Bases.push_back(T);
  };
  for (const AddedBase &B : It->second) {
    Kw(First ? tok::colon : tok::comma);
    First = false;
    if (B.Virtual)
      Kw(tok::kw_virtual);
    if (B.Access == AS_public)
      Kw(tok::kw_public);
    else if (B.Access == AS_protected)
      Kw(tok::kw_protected);
    else if (B.Access == AS_private)
      Kw(tok::kw_private);
    Bases.push_back(TokenSequence::makeBoundToken(
        S.Context, S.Context.MetaInfoTy,
        APValue(ReflectionValue::makeType(B.Base)), Loc));
  }
  Out.insert(Out.begin() + std::min(Body, Out.size()), Bases.begin(),
             Bases.end());
}

void SemaDecorator::completeClassBeingDefined(
    const Decl *D, const TagDecl *Tag, SourceLocation End,
    SmallVectorImpl<Token> &Out) const {
  int Open = 0;
  for (const Token &T : Out)
    Open += T.is(tok::l_brace) - T.is(tok::r_brace);
  // The members its decorators added stand at the end of its body: the
  // declaration as it is now.
  SmallVector<Token, 16> Added;
  if (auto It = AddedMembers.find(D->getCanonicalDecl());
      It != AddedMembers.end())
    for (const Operation &Op : It->second)
      Added.append(Op.Tokens->tokens().begin(), Op.Tokens->tokens().end());
  // The bases they added, after the written ones.
  insertAddedBases(Tag, Out);
  if (Open > 0) {
    Out.append(Added.begin(), Added.end());
    Out.push_back(zeroLengthToken(tok::r_brace, End));
  } else if (!Added.empty()) {
    auto Close = std::find_if(Out.rbegin(), Out.rend(), [](const Token &T) {
      return T.is(tok::r_brace);
    });
    if (Close != Out.rend())
      Out.insert(std::prev(Close.base()), Added.begin(), Added.end());
  }
  if (Out.back().isNot(tok::semi))
    Out.push_back(zeroLengthToken(tok::semi, End));
}

void SemaDecorator::declarationTokens(const Decl *D,
                                      SmallVectorImpl<Token> &Out) const {
  const TokenRecorder *R = S.TokenInjection().getTokenRecorder();
  if (!R)
    return;
  std::optional<TokenRecorder::Range> Range =
      writtenDeclarationTokens(D, *R, Out);
  if (Out.empty())
    return;
  SourceLocation End = Out.back().getLocation();
  if (appendCachedBodyOrInitializer(D, *R, Range, Out))
    return;
  // A class at its '}' (which may not be among the tokens yet).
  const Decl *Pattern = D;
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    Pattern = TD->getTemplatedDecl();
  if (const auto *Tag = dyn_cast_or_null<TagDecl>(Pattern);
      Tag && Tag->isBeingDefined()) {
    completeClassBeingDefined(D, Tag, End, Out);
    return;
  }
  if (Out.back().isNot(tok::semi) && Out.back().isNot(tok::r_brace))
    Out.push_back(zeroLengthToken(tok::semi, End));
}

void SemaDecorator::lexDeclaration(const Decl *D,
                                   SmallVectorImpl<Token> &Out) const {
  SourceManager &SM = S.getSourceManager();
  SourceRange Range = D->getSourceRange();
  if (Range.isInvalid())
    return;
  SourceLocation Begin = SM.getExpansionLoc(Range.getBegin());
  SourceLocation End = SM.getExpansionLoc(Range.getEnd());
  auto [FID, Offset] = SM.getDecomposedLoc(Begin);
  auto [EndFID, EndOffset] = SM.getDecomposedLoc(End);
  if (FID != EndFID || EndOffset < Offset)
    return;
  bool Invalid = false;
  StringRef Buffer = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return;
  Lexer L(SM.getLocForStartOfFile(FID), S.getLangOpts(), Buffer.begin(),
          Buffer.begin() + Offset, Buffer.end());
  Preprocessor &PP = S.getPreprocessor();
  Token T;
  while (!L.LexFromRawLexer(T)) {
    if (SM.getFileOffset(T.getLocation()) > EndOffset)
      break;
    if (T.is(tok::raw_identifier))
      PP.LookUpIdentifierInfo(T);
    Out.push_back(T);
  }
  if (T.is(tok::eof) || SM.getFileOffset(T.getLocation()) > EndOffset)
    return;
  if (T.is(tok::raw_identifier))
    PP.LookUpIdentifierInfo(T);
  Out.push_back(T);
}

/// The declaration of an instantiated specialization, for a token
/// decorator brought in by then(): \p Toks, the template's, beginning as
/// std::meta::decl_of writes it (the name an entity token, no template-head),
/// then the rest as the template has it.
static void asSpecializationTokens(ASTContext &C, const Decl *D,
                                   SmallVectorImpl<Token> &Toks) {
  APValue R;
  // The template's declaration, whose tokens these are: its name is the
  // token at its location.
  const Decl *Templated;
  if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(D);
      CTS && !isa<ClassTemplatePartialSpecializationDecl>(CTS) &&
      CTS->getSpecializationKind() != TSK_ExplicitSpecialization) {
    R = APValue(ReflectionValue::makeType(
        C.getTypeDeclType(static_cast<const TypeDecl *>(CTS))));
    Templated = CTS->getSpecializedTemplate()->getTemplatedDecl();
  } else if (const auto *VTS = dyn_cast<VarTemplateSpecializationDecl>(D);
             VTS && !isa<VarTemplatePartialSpecializationDecl>(VTS) &&
             VTS->getSpecializationKind() != TSK_ExplicitSpecialization) {
    R = APValue(ReflectionValue::makeDeclaration(VTS));
    Templated = VTS->getSpecializedTemplate()->getTemplatedDecl();
  } else {
    return;
  }
  SourceLocation NameLoc = Templated->getLocation();
  size_t NameAt = llvm::find_if(Toks, [&](const Token &T) {
                    return T.getLocation() == NameLoc;
                  }) - Toks.begin();
  if (NameAt == Toks.size())
    return;
  SmallVector<Token, 32> Out;
  if (declOfTokens(C, R, Out, [](StringRef, SmallVectorImpl<Token> &) {
        return false;
      }) != DeclOfResult::Ok)
    return;
  for (Token &T : Out)
    T.setLocation(Toks[NameAt].getLocation());
  Out.append(Toks.begin() + NameAt + 1, Toks.end());
  Toks.assign(Out.begin(), Out.end());
}

bool SemaDecorator::callLate(const Decl *D, Expr *Callable,
                             SmallVectorImpl<Operation> &Ops) {
  SmallVector<Token, 32> Toks;
  declarationTokens(D, Toks);
  asSpecializationTokens(S.Context, D, Toks);
  return callOnTokens(Callable, Toks, Callable->getBeginLoc(), Ops);
}

void SemaDecorator::applyFinalResult(const Final &F, Decl *Entity,
                                     const Operation &Op,
                                     MetafunctionQueue &Queue,
                                     SmallVectorImpl<Operation> &Outside) {
  Decl *D = F.D;
  switch (Op.Kind) {
  case Keep:
    break;
  case DefineOutside:
    Outside.push_back(Op);
    break;
  case OnFinalize:
  case Then:
    // The next metafunction on the final entity (one that takes tokens: on
    // the tokens of the declaration).
    Queue.push_back({Op.Metafn, Op.Site});
    break;
  case OnDefinition: {
    SmallVector<Operation, 1> Now;
    attachOnDefinition(Entity, Op, Now);
    for (const Operation &N : Now)
      Queue.push_back({N.Metafn, N.Site});
    break;
  }
  case OnDerived:
    attachOnDerived(Entity, Op.Metafn, Op.Site);
    break;
  case OnSubstitution:
    attachOnSubstitution(Entity, Op.Metafn, Op.Site);
    break;
  case OnInstantiation:
    attachOnInstantiation(Entity, Op.Metafn, Op.Site, F.Specialization);
    break;
  case AddMembers:
    // Members added to the complete class, the decorated one or the class of
    // the decorated member, at once.
    addToCompleteClass(classOf(D), Op);
    break;
  case OnClassCompleting:
    // The moment has passed: at once, on the complete class, when this
    // metafunction's results are applied.
    if (CXXRecordDecl *C = classOf(D); C && C->isCompleteDefinition())
      PassedHooks.push_back({C, Op});
    else
      S.Diag(Op.Site, diag::err_ti_on_class_completing_misplaced);
    break;
  default:
    S.Diag(Op.Site, diag::err_ti_on_finalize_result)
        << actionName(Op.Kind) << (MetaFunctionDepth != 0);
    break;
  }
}

void SemaDecorator::defineInLocalBlock(const Operation &Op) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H || Op.Tokens->empty() || !generatedDepthOk(Op.Tokens, Op.Site))
    return;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  // Template code read with the arguments known is parsed into its block, as
  // code that is not a template.
  if (S.inTemplateInstantiation() &&
      !S.TokenInjection().isParsingTemplateCode()) {
    SmallVector<Decl *, 2> Declared;
    [[maybe_unused]] bool InBlock =
        S.TokenInjection().injectIntoInstantiatedBlock(
            Op.Tokens, SourceRange(Op.Site), Declared);
    assert(InBlock && "a decorated local declaration is instantiated "
                      "in its block (onBlockStatementEnd)");
    return;
  }
  H->defineInBlock(Op.Tokens, Op.Site);
}

void SemaDecorator::defineOutside(Decl *D, const Operation &Op) {
  DeclContext *NS = Op.Namespace;
  if (!NS) {
    NS = D->getDeclContext()->getEnclosingNamespaceContext();
    // Right after the entity (of the outermost class, for a nested one):
    // inside the export block or linkage specification it stands in, as
    // written declarations there would be.
    const Decl *Outer = D;
    while (const auto *RD =
               dyn_cast<CXXRecordDecl>(Outer->getLexicalDeclContext()))
      Outer = RD;
    // In the block it was declared in: the one being parsed, or the one being
    // instantiated (TransformInjectedTokens, Declaration form).
    if (Outer->getLexicalDeclContext()->isFunctionOrMethod()) {
      defineInLocalBlock(Op);
      return;
    }
    // A block with braces only: export or extern written on the declaration
    // itself does not extend to what follows it.
    auto *Lex = const_cast<DeclContext *>(Outer->getLexicalDeclContext());
    bool Block = false;
    if (const auto *ED = dyn_cast<ExportDecl>(Lex))
      Block = ED->hasBraces();
    else if (const auto *LS = dyn_cast<LinkageSpecDecl>(Lex))
      Block = LS->hasBraces();
    if (Block && Lex->getRedeclContext()->Equals(NS))
      NS = Lex;
  }
  parseOutside(Op.Tokens, NS, Op.Site, D);
}

void SemaDecorator::discardAfterFinal(Decl *Entity, SourceLocation Site) {
  // A member that is part of the layout was removed when the member list of
  // its class ended (removeDiscardedMembers).
  if (Entity->isInvalidDecl() || S.OpenEntity().isRemovedMember(Entity))
    return;
  // It and an entity that takes its name later are two entities of the
  // program.
  SmallVector<Token, 32> Toks;
  declarationTokens(Entity, Toks);
  S.TokenInjection().tagDiscardedEntity(Entity, Toks);
  S.OpenEntity().discardEntity(Entity, /*Replaced=*/false, Site);
}

/// Whether the member \p D is part of the layout of its class: removing it
/// changes the class's size, members or vtable.
static bool isLayoutMember(const Decl *D) {
  if (isa<FieldDecl>(D))
    return true;
  if (const auto *MD = dyn_cast<CXXMethodDecl>(D))
    return MD->isVirtual();
  const auto *RD = dyn_cast<RecordDecl>(D);
  return RD && RD->isAnonymousStructOrUnion();
}

void SemaDecorator::removeDiscardedMembers(CXXRecordDecl *RD) {
  auto It = DiscardedMembers.find(RD);
  if (It == DiscardedMembers.end())
    return;
  SmallVector<Decl *, 2> Discarded = std::move(It->second);
  DiscardedMembers.erase(It);
  // A class template being defined has no layout; its specializations have.
  sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
  if (!OC || RD->isDependentContext())
    return;
  SmallVector<Decl *, 4> Layout;
  for (Decl *D : Discarded) {
    if (D->isInvalidDecl() || !isLayoutMember(D))
      continue;
    // An anonymous union goes with its object and the names of its members.
    if (auto *Anon = dyn_cast<RecordDecl>(D))
      SemaOpenEntity::declaredByAnonymousRecord(Anon, Layout);
    Layout.push_back(D);
  }
  if (!Layout.empty())
    S.OpenEntity().removeMembers(*OC, Layout);
}

void SemaDecorator::runFinal(const Final &F) {
  Decl *D = F.D;
  if (D->isInvalidDecl())
    return;
  Decl *Entity = decoratedEntity(D);
  // It runs at the depth of the declaration that queued it.
  llvm::SaveAndRestore DepthRAII(GenDepth, F.Depth);
  // The on_finalize metafunctions first, in order (those they return after
  // them), then the define_outside of all of them, in order.
  SmallVector<std::pair<const Decl *, SourceLocation>, 4> Queue;
  SmallVector<Operation, 2> Outside;
  std::optional<SourceLocation> Discarded;
  for (const Operation &Op : F.Ops) {
    if (Op.Kind == OnFinalize)
      Queue.push_back({Op.Metafn, Op.Site});
    else if (Op.Kind == AddMembers && TemplateAdditionTokens.count(Op.Tokens)) {
      // Template code added by queue_meta_function.
      if (auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(D))
        addToSpecialization(Spec, Op);
    } else if (Op.Kind == Discard)
      Discarded = Op.Site;
    else
      Outside.push_back(Op);
  }
  for (unsigned I = 0; I != Queue.size(); ++I) {
    auto [Metafn, Loc] = Queue[I];
    Expr *Callee = nameMetafunction(D, Metafn, Loc);
    SmallVector<Operation, 4> Ops;
    if (!Callee || !(takesTokens(Metafn)
                         ? callLate(D, Callee, Ops)
                         : call(D, Entity, Callee, Mode::Final, Ops)))
      continue;
    for (Operation &Op : Ops)
      applyFinalResult(F, Entity, Op, Queue, Outside);
    drainPassed();
  }
  for (const Operation &Op : Outside)
    defineOutside(D, Op);
  // discard(): hidden from name lookup, after everything else.
  if (Discarded)
    discardAfterFinal(Entity, *Discarded);
}

const void *SemaDecorator::awaitingId(const Operation &Op) {
  return Op.Tokens ? static_cast<const void *>(Op.Tokens) : Op.Metafn;
}

SmallVector<SemaDecorator::Operation, 2>
SemaDecorator::takeSubstitutionResults(const Decl *Spec) {
  auto It = SubstitutionResults.find(Spec->getCanonicalDecl());
  if (It == SubstitutionResults.end())
    return {};
  SmallVector<Operation, 2> Ops = std::move(It->second);
  SubstitutionResults.erase(It);
  return Ops;
}

void SemaDecorator::forEachSaved(
    llvm::function_ref<void(const Saved &)> F) const {
  if (!std::exchange(DiagnosedWaitingResults, true))
    for (const auto &Waiting : SubstitutionResults)
      S.Diag(Waiting.second.front().Site,
             diag::err_ti_on_substitution_result_unsupported)
          << 1;
  for (const auto &[Field, Pattern] : S.TokenInjection().givenFieldPatterns())
    F(Saved{SavedKind::GivenFieldPattern, Field, Pattern});
  auto Hooks = [&](SavedKind Kind, const Decl *Entity, const auto &V) {
    for (const auto &[Metafn, Loc] : V)
      if (!ReadHooks.count({Entity, Metafn})) {
        Saved E{Kind, Entity, Metafn};
        E.Loc = Loc;
        F(E);
      }
  };
  for (const auto &[TD, V] : SubstitutionHooks)
    Hooks(SavedKind::Substitution, TD, V);
  for (const auto &[Pattern, V] : InstantiationHooks)
    for (const auto &[Metafn, Loc] : V)
      if (!ReadHooks.count({Pattern, Metafn})) {
        Saved E{SavedKind::Instantiation, Pattern, Metafn};
        E.Loc = Loc;
        F(E);
      }
  for (const auto &[RD, V] : DerivedHooks)
    Hooks(SavedKind::Derived, RD, V);
  auto Code = [&](SavedKind Kind, const Decl *Entity, const auto &Ops) {
    for (const Operation &Op : Ops)
      if (!ReadTokens.count(Op.Tokens)) {
        Saved E{Kind, Entity};
        E.Op = Op;
        F(E);
      }
  };
  for (const auto &[CT, Ops] : SpecializationMembers)
    Code(SavedKind::SpecializationMembers, CT, Ops);
  for (const auto &[Pattern, Ops] : TemplateAdditions)
    Code(SavedKind::TemplateAddition, Pattern, Ops);
  for (const auto &[Key, Ops] : AwaitingDefinition)
    for (const Operation &Op : Ops)
      if (!ReadAwaiting.count({Key, awaitingId(Op)})) {
        Saved E{SavedKind::AwaitingDefinition, Key};
        E.Op = Op;
        F(E);
      }
  for (const auto &[Key, Result] : AliasSpecializations)
    if (!ReadAliasSpecializations.count(Key)) {
      const auto *T = cast<TemplateSpecializationType>(
          QualType::getFromOpaquePtr(Key).getTypePtr());
      Saved E{SavedKind::AliasSpecialization,
              T->getTemplateName().getAsTemplateDecl()};
      E.Args.append(T->template_arguments().begin(),
                    T->template_arguments().end());
      E.Result = Result;
      F(E);
    }
  for (const CXXRecordDecl *RD : ClassesWithBases)
    if (!RD->isFromASTFile())
      F(Saved{SavedKind::ClassWithBases, RD});
  for (const auto &Run : SubstitutionsRun) {
    if (ReadSubstitutionsRun.count(Run))
      continue;
    Saved E{SavedKind::SubstitutionRun, nullptr, Run.first};
    if (const auto *T = dyn_cast<const Type *>(Run.second))
      E.Type = QualType(T, 0);
    else
      E.Entity = cast<const Decl *>(Run.second);
    F(E);
  }
}

void SemaDecorator::addSaved(const Saved &E) {
  auto Hook = [&](auto &V) {
    const Decl *Entity = E.Entity->getCanonicalDecl();
    if (!ReadHooks.insert({Entity, E.Metafn}).second)
      return;
    for (const auto &H : V)
      if (H.first == E.Metafn)
        return;
    V.push_back({E.Metafn, E.Loc});
  };
  switch (E.Kind) {
  case SavedKind::Substitution:
    Hook(SubstitutionHooks[E.Entity->getCanonicalDecl()]);
    return;
  case SavedKind::Instantiation:
    Hook(InstantiationHooks[E.Entity->getCanonicalDecl()]);
    return;
  case SavedKind::Derived:
    Hook(DerivedHooks[cast<CXXRecordDecl>(E.Entity->getCanonicalDecl())]);
    return;
  case SavedKind::SpecializationMembers:
    ReadTokens.insert(E.Op.Tokens);
    SpecializationMembers[cast<ClassTemplateDecl>(E.Entity->getCanonicalDecl())]
        .push_back(E.Op);
    return;
  case SavedKind::TemplateAddition:
    ReadTokens.insert(E.Op.Tokens);
    TemplateAdditionTokens.insert(E.Op.Tokens);
    TemplateAdditions[cast<CXXRecordDecl>(E.Entity->getCanonicalDecl())]
        .push_back(E.Op);
    return;
  case SavedKind::AwaitingDefinition: {
    // A later AST file of the chain may have defined it.
    if (hasDefinitionNow(E.Entity))
      return;
    const Decl *Key = definitionKey(E.Entity);
    if (!ReadAwaiting.insert({Key, awaitingId(E.Op)}).second)
      return;
    AwaitingDefinition[Key].push_back(E.Op);
    return;
  }
  case SavedKind::SubstitutionRun: {
    SpecializationKey Key;
    if (E.Entity)
      Key = E.Entity->getCanonicalDecl();
    else
      Key = E.Type.getCanonicalType().getTypePtr();
    SubstitutionsRun.insert({E.Metafn, Key});
    ReadSubstitutionsRun.insert({E.Metafn, Key});
    return;
  }
  case SavedKind::AliasSpecialization: {
    const void *Key = aliasSpecializationKey(
        cast<TypeAliasTemplateDecl>(const_cast<Decl *>(E.Entity)), E.Args);
    AliasSpecializations.try_emplace(Key, E.Result);
    ReadAliasSpecializations.insert(Key);
    return;
  }
  case SavedKind::ClassWithBases:
    llvm_unreachable("read by its ID (addImportedClassWithBases)");
  case SavedKind::GivenFieldPattern:
    S.TokenInjection().noteGivenFieldPattern(
        cast<FieldDecl>(E.Entity),
        cast<FieldDecl>(const_cast<Decl *>(E.Metafn)));
    return;
  }
}

bool SemaDecorator::attachOnSubstitution(Decl *Entity, const Decl *Metafn,
                                         SourceLocation Loc) {
  auto *TD = dyn_cast<TemplateDecl>(Entity);
  if (!TD || isa<ConceptDecl, BuiltinTemplateDecl>(TD)) {
    S.Diag(Loc, diag::err_ti_on_substitution_misplaced);
    return false;
  }
  // The function returns nothing or a decorator_result; known at once for a
  // function whose return type is not deduced later (a template's is known
  // at a specialization: call).
  if (const auto *FD = dyn_cast<FunctionDecl>(Metafn)) {
    QualType R = FD->getReturnType();
    if (!R->isDependentType() && !R->isUndeducedType() && !R->isVoidType() &&
        !isDecoratorResult(R->getAsCXXRecordDecl())) {
      S.Diag(Loc, diag::err_ti_on_substitution_bad_return) << R;
      return false;
    }
  }
  SubstitutionHooks[TD->getCanonicalDecl()].push_back({Metafn, Loc});
  // The specializations formed before (by a metafunction applied later).
  if (auto *CT = dyn_cast<ClassTemplateDecl>(TD)) {
    SmallVector<ClassTemplateSpecializationDecl *, 4> Specs(
        CT->specializations().begin(), CT->specializations().end());
    for (ClassTemplateSpecializationDecl *Spec : Specs)
      if (Spec->getSpecializationKind() != TSK_ExplicitSpecialization)
        specializationFormed(CT, Spec,
                             QualType(S.Context.getCanonicalTagType(Spec)),
                             Spec->getCanonicalDecl(), Loc);
  } else if (auto *FT = dyn_cast<FunctionTemplateDecl>(TD)) {
    SmallVector<FunctionDecl *, 4> Specs(FT->specializations().begin(),
                                         FT->specializations().end());
    for (FunctionDecl *Spec : Specs)
      if (Spec->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
        specializationFormed(FT, Spec, QualType(), Spec->getCanonicalDecl(),
                             Loc);
  } else if (auto *VT = dyn_cast<VarTemplateDecl>(TD)) {
    SmallVector<VarTemplateSpecializationDecl *, 4> Specs(
        VT->specializations().begin(), VT->specializations().end());
    for (VarTemplateSpecializationDecl *Spec : Specs)
      if (Spec->getSpecializationKind() != TSK_ExplicitSpecialization)
        specializationFormed(VT, Spec, QualType(), Spec->getCanonicalDecl(),
                             Loc);
  }
  return true;
}

void SemaDecorator::specializationFormed(TemplateDecl *TD, Decl *Spec,
                                         QualType T, SpecializationKey Key,
                                         SourceLocation Loc) {
  auto It = SubstitutionHooks.find(TD->getCanonicalDecl());
  if (It == SubstitutionHooks.end())
    return;
  // Only for specializations made from the primary template: not for one
  // made from a partial specialization, nor for an explicit
  // specialization, named or being declared. (Whether
  // a partial specialization matches is asked last: it deduces against each
  // partial specialization, and this runs at every naming.)
  if (MatchingExplicitSpecialization)
    return;
  if (auto *CTS = dyn_cast_or_null<ClassTemplateSpecializationDecl>(Spec);
      CTS && CTS->getSpecializationKind() == TSK_ExplicitSpecialization)
    return;
  if (auto *FD = dyn_cast_or_null<FunctionDecl>(Spec))
    for (const FunctionDecl *R : FD->redecls())
      if (R->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
        return;
  // While the arguments contain a template parameter nothing runs.
  if ((!T.isNull() && T->isInstantiationDependentType()) ||
      (Spec && Spec->getDeclContext()->isDependentContext()))
    return;
  if (auto *FD = dyn_cast_or_null<FunctionDecl>(Spec);
      FD && FD->getType()->isInstantiationDependentType())
    return;
  if (llvm::all_of(It->second, [&](const auto &H) {
        return SubstitutionsRun.contains({H.first, Key});
      }))
    return;
  if (Spec && madeFromPartial(Spec))
    return;
  // The hooks may attach more while they run.
  SmallVector<std::pair<const Decl *, SourceLocation>, 2> Hooks(
      It->second.begin(), It->second.end());
  for (auto [Metafn, HookLoc] : Hooks) {
    if (!SubstitutionsRun.insert({Metafn, Key}).second)
      continue;
    Expr *Callee = nameMetafunction(TD, Metafn, Loc);
    SmallVector<Operation, 4> Ops, Result;
    if (!Callee || !call(TD, Spec, Callee, Mode::Substitution, Ops,
                         Spec ? nullptr : &T, HookLoc, &Result))
      continue;
    // Its result is applied when the specialization is instantiated.
    if (llvm::any_of(Result,
                     [](const Operation &Op) { return Op.Kind != Keep; })) {
      if (Spec)
        llvm::append_range(SubstitutionResults[Spec->getCanonicalDecl()],
                           Result);
      else
        S.Diag(Callee->getBeginLoc(),
               diag::err_ti_on_substitution_result_unsupported)
            << 0;
    }
    // What it queues takes effect at once, in the namespace of the template
    // unless it names one.
    for (const Operation &Op : Ops) {
      assert(Op.Kind == DefineOutside &&
             "an on_substitution metafunction queues declarations");
      DeclContext *NS = Op.Namespace;
      if (!NS)
        NS = TD->getDeclContext()->getEnclosingNamespaceContext();
      // Its tokens are where the specialization was first formed.
      parseOutside(Op.Tokens, NS, Loc);
    }
  }
}

const void *
SemaDecorator::aliasSpecializationKey(TypeAliasTemplateDecl *TD,
                                      ArrayRef<TemplateArgument> Args) const {
  return S.Context
      .getCanonicalTemplateSpecializationType(
          ElaboratedTypeKeyword::None,
          S.Context.getCanonicalTemplateName(TemplateName(TD)), Args)
      .getAsOpaquePtr();
}

QualType SemaDecorator::aliasSpecializationFormed(
    TypeAliasTemplateDecl *TD, ArrayRef<TemplateArgument> Converted,
    QualType Sugared, QualType Aliased, SourceLocation Loc) {
  TypeAliasDecl *Pattern = TD->getTemplatedDecl();
  // Those after the head (a declaration may have both kinds).
  const TIDecoratorsAttr *A = nullptr;
  for (const auto *Each : Pattern->specific_attrs<TIDecoratorsAttr>())
    if (Each->getAfterTemplateHead())
      A = Each;
  const Decl *HookKey = Pattern->getCanonicalDecl();
  if (!A && !InstantiationHooks.count(HookKey))
    return Aliased;
  const void *Key = aliasSpecializationKey(TD, Converted);
  auto [It, First] = AliasSpecializations.try_emplace(Key, QualType());
  if (!First)
    return It->second.isNull() ? Aliased : It->second;
  MultiLevelTemplateArgumentList Args(TD, Converted, /*Final=*/false);
  SmallVector<Expr *, 4> Decorators;
  if (A && !substitute(A, Pattern, Args, Decorators))
    return Aliased;
  // The on_instantiation hooks of the template, after them.
  instantiationHookCallees(HookKey, Pattern, Decorators);
  QualType Result = Aliased;
  for (Expr *E : Decorators) {
    SmallVector<Operation, 4> Ops;
    if (!call(TD, nullptr, E, Mode::Decorator, Ops, &Sugared))
      continue;
    for (const Operation &Op : Ops) {
      switch (Op.Kind) {
      case Keep:
        continue;
      case DefineOutside: {
        DeclContext *NS = Op.Namespace;
        if (!NS)
          NS = TD->getDeclContext()->getEnclosingNamespaceContext();
        parseOutside(Op.Tokens, NS, Op.Site.isValid() ? Op.Site : Loc);
        continue;
      }
      case Replace:
        if (QualType New = replaceAliasSpecialization(TD, Args, Op);
            !New.isNull()) {
          Result = New;
          It = AliasSpecializations.find(Key);
          It->second = New;
        }
        continue;
      default:
        S.Diag(Op.Site.isValid() ? Op.Site : Loc,
               diag::err_ti_alias_specialization_result)
            << TD << actionName(Op.Kind);
        continue;
      }
    }
  }
  flushFinal();
  return Result;
}

QualType SemaDecorator::replaceAliasSpecialization(
    TypeAliasTemplateDecl *TD, const MultiLevelTemplateArgumentList &Args,
    const Operation &Op) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Op.Site);
  if (!H || !generatedDepthOk(Op.Tokens, Op.Site))
    return QualType();
  // The tokens begin with `using name = type-id ;` (an alias of the same
  // name); what follows lands where define_outside would put it.
  ArrayRef<Token> T = Op.Tokens->tokens();
  auto IsKeyword = [](const Token &Tok, tok::TokenKind K) {
    return Tok.is(K) || (Tok.is(tok::identifier) && Tok.getIdentifierInfo() &&
                         Tok.getIdentifierInfo()->getTokenID() == K);
  };
  auto BadKind = [&] {
    S.Diag(Op.Site, diag::err_ti_replace_kind) << TD;
    return QualType();
  };
  // `using \(a) = ...;` (std::meta::decl_of), not 'template <>'
  // or the template's name.
  if (!T.empty() && T[0].is(tok::kw_template)) {
    S.Diag(Op.Site, diag::err_ti_replace_spec_decl_of) << TD << 0;
    return QualType();
  }
  if (T.size() >= 2 && IsKeyword(T[0], tok::kw_using) &&
      T[1].is(tok::identifier) &&
      T[1].getIdentifierInfo() == TD->getIdentifier()) {
    S.Diag(Op.Site, diag::err_ti_replace_spec_decl_of) << TD << 1;
    return QualType();
  }
  if (T.size() < 4 || !IsKeyword(T[0], tok::kw_using) ||
      !entityTokenNames(T[1], TD) || !T[2].is(tok::equal))
    return BadKind();
  size_t End = 3;
  unsigned Depth = 0;
  for (; End != T.size(); ++End) {
    if (!Depth && T[End].is(tok::semi))
      break;
    if (T[End].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T[End].isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             Depth)
      --Depth;
  }
  if (End == 3)
    return BadKind();
  SmallVector<Token, 16> Type(T.begin() + 3, T.begin() + End);
  InjectionContext IC(S.TokenInjection().makeSpecializationSite(
      TD->getTemplatedDecl(), TD->getDeclContext(), Args, Op.Site));
  TypeSourceInfo *TSI = parseSpecializationType(
      Type, IC, TD->getTemplatedDecl(), TD, Args, Op.Site);
  if (!TSI)
    return QualType();
  if (End + 1 < T.size())
    parseOutside(TokenSequence::create(S.Context, T.drop_front(End + 1)),
                 TD->getDeclContext()->getEnclosingNamespaceContext(),
                 Op.Site);
  return TSI->getType();
}

void SemaDecorator::dropMemberFinals(const CXXRecordDecl *RD) {
  auto InClass = [&](const Decl *D) {
    for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
      if (const auto *C = dyn_cast<CXXRecordDecl>(DC);
          C && C->getCanonicalDecl() == RD->getCanonicalDecl())
        return true;
    return false;
  };
  for (unsigned I = 0; I != Finals.size();) {
    if (!Finals[I].D || !InClass(Finals[I].D)) {
      ++I;
      continue;
    }
    Finals.erase(Finals.begin() + I);
    for (unsigned &H : HoldAt)
      if (H > I)
        --H;
  }
}

bool SemaDecorator::checkDiscard(Decl *D, Decl *Entity, SourceLocation Site) {
  // The entities discard() is not available for.
  int Why = -1;
  const Decl *Pattern = Entity;
  if (const auto *TD = dyn_cast<TemplateDecl>(Entity))
    Pattern = TD->getTemplatedDecl();
  if (isa<NamespaceDecl>(Pattern))
    Why = 0;
  else if (isa<ParmVarDecl>(Pattern))
    Why = 2;
  else if (isa<ClassTemplateSpecializationDecl>(Pattern) ||
           (isa<FunctionDecl>(Pattern) &&
            cast<FunctionDecl>(Pattern)->getTemplateSpecializationKind() !=
                TSK_Undeclared) ||
           (isa<VarDecl>(Pattern) &&
            cast<VarDecl>(Pattern)->getTemplateSpecializationKind() !=
                TSK_Undeclared))
    Why = 1;
  if (Why >= 0) {
    S.Diag(Site, diag::err_ti_discard_not_allowed) << Why;
    return false;
  }
  // Only at the first declaration, like replace.
  for (Decl *X : {D, Entity})
    for (Decl *Prev = X->getPreviousDecl(); Prev;
         Prev = Prev->getPreviousDecl()) {
      if (Prev->isImplicit())
        continue;
      S.Diag(Site, diag::err_ti_discard_redeclaration)
          << cast<NamedDecl>(Entity);
      S.Diag(Prev->getLocation(), diag::note_ti_replace_earlier)
          << cast<NamedDecl>(Entity);
      return false;
    }
  return true;
}

void SemaDecorator::applyMetaFunction(Decl *D, const FunctionDecl *Fn,
                                      SourceLocation Site) {
  Operation Op;
  Op.Kind = OnFinalize;
  Op.Metafn = Fn;
  Op.Site = Site;
  Final F{D, {Op}, GenDepth, false};
  // One applied by a metafunction that queue_meta_function applied
  // is nested in it.
  if (unsigned Max = S.getLangOpts().ExpansionDepth;
      Max && MetaFunctionDepth >= Max) {
    S.Diag(Site, diag::err_ti_meta_function_depth) << Max;
    return;
  }
  llvm::SaveAndRestore Depth(MetaFunctionDepth, MetaFunctionDepth + 1);
  runFinal(F);
}

void SemaDecorator::drainPassed() {
  while (!PassedHooks.empty()) {
    auto [C, Op] = PassedHooks.front();
    PassedHooks.erase(PassedHooks.begin());
    Operation Run = Op;
    Run.Kind = OnFinalize;
    Final F{C, {Run}, GenDepth, false};
    runFinal(F);
  }
}

void SemaDecorator::addToCompleteClass(CXXRecordDecl *RD,
                                       const Operation &Op) {
  // A metafunction applied with queue_meta_function.
  if (RD && MetaFunctionDepth) {
    // On a class template: template code a class template may be given
    // after its definition, also for the specializations instantiated
    // before; each gets
    // the members when it is complete (atClassInstantiation).
    if (ClassTemplateDecl *CT = RD->getDescribedClassTemplate()) {
      if (Op.Tokens->empty())
        return;
      TemplateAdditions[RD->getCanonicalDecl()].push_back(Op);
      TemplateAdditionTokens.insert(Op.Tokens);
      SmallVector<ClassTemplateSpecializationDecl *, 4> Specs(
          CT->specializations().begin(), CT->specializations().end());
      for (ClassTemplateSpecializationDecl *Spec : Specs)
        if (Spec->getSpecializationKind() != TSK_ExplicitSpecialization &&
            Spec->isCompleteDefinition() && !Spec->isInvalidDecl())
          addToSpecialization(Spec, Op);
      return;
    }
    // On a class that is still open: applied to it, under the limits on
    // what a metafunction applied later may add.
    if (RD->isBeingDefined() && !RD->isCompleteDefinition()) {
      sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
      if (OC) {
        if (Op.Tokens->empty() || !generatedDepthOk(Op.Tokens, Op.Site))
          return;
        llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
        Decl *Last = nullptr;
        for (Decl *D : RD->decls())
          Last = D;
        SmallVector<Token, 32> Toks(Op.Tokens->tokens());
        S.getPreprocessor().relocateInjectedTokens(
            Toks, SourceRange(Op.Site), SrcMgr::ExpansionKind::Injection);
        InjectionSite Site;
        Site.Loc = Op.Site;
        Site.Context = RD;
        CXXRecordDecl::DefinitionDataSnapshot Before =
            RD->saveDefinitionData();
        S.OpenEntity().addMembers(*OC, Toks, Site,
                                  RD->isClass() ? AS_private : AS_public);
        // After an error the class properties are those from before.
        if (S.OpenEntity().rejectLimitedAdditions(RD, *OC, Last))
          RD->restoreDefinitionData(Before);
        return;
      }
    }
  }
  // Template code added by queue_meta_function, for a specialization.
  if (auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(RD);
      Spec && TemplateAdditionTokens.count(Op.Tokens)) {
    addToSpecialization(Spec, Op);
    return;
  }
  if (!RD || !RD->isCompleteDefinition()) {
    S.Diag(Op.Site, diag::err_ti_add_members_not_class);
    return;
  }
  if (!SemaOpenEntity::canAddToCompleteClass(RD)) {
    S.OpenEntity().diagnoseCannotInjectInto(RD, Op.Site);
    return;
  }
  if (Op.Tokens->empty() || !generatedDepthOk(Op.Tokens, Op.Site))
    return;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  SmallVector<Token, 32> Toks(Op.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(
      Toks, SourceRange(Op.Site), SrcMgr::ExpansionKind::Injection);
  InjectionSite Site;
  Site.Loc = Op.Site;
  Site.Context = RD;
  S.OpenEntity().addMembersToCompleteClass(
      RD, Toks, Site, RD->isClass() ? AS_private : AS_public);
}

void SemaDecorator::addToSpecialization(ClassTemplateSpecializationDecl *Spec,
                                        const Operation &Op) {
  if (!SemaOpenEntity::canAddToCompleteClass(Spec)) {
    S.OpenEntity().diagnoseCannotInjectInto(Spec, Op.Site);
    return;
  }
  if (!generatedDepthOk(Op.Tokens, Op.Site))
    return;
  const CXXRecordDecl *Pattern = Spec->getTemplateInstantiationPattern();
  if (!Pattern || S.TokenInjection().diagnosePackInSpecializationMembers(
                      Pattern, Op.Tokens))
    return;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  MultiLevelTemplateArgumentList Args = S.getTemplateInstantiationArgs(Spec);
  InjectionSite Site = S.TokenInjection().makeSpecializationSite(
      Pattern, Spec, Args, Op.Site);
  SmallVector<Token, 32> Toks(Op.Tokens->tokens());
  S.getPreprocessor().relocateInjectedTokens(
      Toks, SourceRange(Op.Site), SrcMgr::ExpansionKind::Injection);
  S.OpenEntity().addMembersToCompleteClass(
      Spec, Toks, Site, Spec->isClass() ? AS_private : AS_public);
}

void SemaDecorator::parseOutside(const TokenSequence *Seq, DeclContext *NS,
                                 SourceLocation Site, const Decl *From) {
  if (Seq->empty() || !generatedDepthOk(Seq, Site))
    return;
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Site);
  if (!H)
    return;
  llvm::SaveAndRestore DepthRAII(GenDepth, GenDepth + 1);
  SmallVector<Token, 32> Toks(Seq->tokens());
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(Site),
                                             SrcMgr::ExpansionKind::Injection);
  InjectionContext IC;
  IC.Loc = Site;
  IC.Context = NS;
  IC.Owner = Decl::castFromDeclContext(NS);
  if (From)
    IC.AttachTo = S.TokenInjection().instantiationModule(From);
  InjectedResult R;
  H->ParseInjected(InjectedPosition::DeclarationSeq, Toks, IC, R);
}

bool SemaDecorator::isOpen(const Decl *D) const {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    D = TD->getTemplatedDecl();
  if (!D)
    return false;
  if (const auto *RD = dyn_cast<RecordDecl>(D))
    return RD->isBeingDefined() && !RD->isCompleteDefinition();
  bool Decorating = llvm::is_contained(Running, D->getCanonicalDecl());
  const auto *Parent = dyn_cast<CXXRecordDecl>(D->getDeclContext());
  bool InOpenClass = Parent && Parent->isBeingDefined();
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (FD->isDeleted() || FD->isDefaulted() || FD->isImplicit() ||
        FD->getBuiltinID())
      return false;
    for (const FunctionDecl *R : FD->redecls())
      if (R->doesThisDeclarationHaveABody())
        return false;
    return FD->willHaveBody() || InOpenClass || Decorating;
  }
  if (const auto *FD = dyn_cast<FieldDecl>(D)) {
    if (FD->getInClassInitializer())
      return false;
    return InOpenClass || Decorating;
  }
  if (const auto *PVD = dyn_cast<ParmVarDecl>(D)) {
    // A default argument can be set while the function's decorators run
    // (those of a function declared outside a class are parsed afterwards),
    // and for a member function declared in its class until the class is
    // complete (they are parsed at its end). Not for a specialization: its
    // default arguments are those of its template.
    // A parameter a decorator gave a specialization in place of one is its
    // own.
    const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
    if (!FD || PVD->isExplicitObjectParameter() ||
        ((FD->isFunctionTemplateSpecialization() ||
          FD->getTemplateSpecializationKind() != TSK_Undeclared) &&
         !RewriteGiven.contains(PVD)))
      return false;
    if (isRunning(FD->getCanonicalDecl()) || isDecoratingParameter(PVD))
      return true;
    const auto *Cls = dyn_cast<CXXRecordDecl>(FD->getLexicalDeclContext());
    return Cls && Cls->isBeingDefined() &&
           FD->getFriendObjectKind() == Decl::FOK_None;
  }
  if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (VD->getAnyInitializer())
      return false;
    // Declared in its class without 'inline' (and without an initializer):
    // an initializer belongs to its definition outside the class.
    if (VD->isStaticDataMember() && VD->getLexicalDeclContext()->isRecord() &&
        !VD->isInline() &&
        !llvm::is_contained(InitPending, VD->getCanonicalDecl()))
      return false;
    return InOpenClass || Decorating;
  }
  return false;
}

bool SemaDecorator::isDecorating(const Decl *D) const {
  return D && isRunning(D->getCanonicalDecl());
}

bool SemaDecorator::isRunning(const Decl *D) const {
  const Decl *Owner = D;
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (const FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate())
      Owner = FTD->getCanonicalDecl();
  } else if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (const VarTemplateDecl *VTD = VD->getDescribedVarTemplate())
      Owner = VTD->getCanonicalDecl();
  }
  return llvm::is_contained(Running, D) || llvm::is_contained(Running, Owner);
}

const Decl *SemaDecorator::givenKey(const Decl *D) {
  if (const auto *PVD = dyn_cast<ParmVarDecl>(D))
    if (const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext())) {
      const FunctionDecl *Canon = FD->getCanonicalDecl();
      unsigned I = PVD->getFunctionScopeIndex();
      if (I < Canon->getNumParams())
        return Canon->getParamDecl(I);
    }
  return D->getCanonicalDecl();
}

void SemaDecorator::mark(const Decl *D, Attr *A) {
  const_cast<Decl *>(D)->addAttr(A);
  if (D->isFromASTFile())
    if (ASTMutationListener *L = S.Context.getASTMutationListener())
      L->AddedTokenInjectionAttr(A, D);
}

bool SemaDecorator::markRun(const Decl *D) {
  if (D->hasAttr<TIDecoratorsRanAttr>())
    return false;
  mark(D, TIDecoratorsRanAttr::CreateImplicit(S.Context));
  return true;
}

const TIGivenCodeAttr *SemaDecorator::givenCode(const Decl *D) const {
  const TIGivenCodeAttr *Last = nullptr;
  for (const auto *A : D->specific_attrs<TIGivenCodeAttr>())
    Last = A;
  return Last && !Last->getWithdrawn() ? Last : nullptr;
}

void SemaDecorator::give(const Decl *D, const TokenSequence *Tokens,
                         SourceLocation Site, GivenCode &Old) {
  const TIGivenCodeAttr *A = givenCode(D);
  Old = A ? GivenCode{A->getTokens(), A->getLocation()} : GivenCode();
  mark(D, TIGivenCodeAttr::CreateImplicit(S.Context, Tokens,
                                          /*Withdrawn=*/false,
                                          SourceRange(Site)));
}

bool SemaDecorator::setBody(const FunctionDecl *FD,
                            const TokenSequence *Tokens, SourceLocation Site,
                            GivenCode &Old) {
  const FunctionDecl *Canon = FD->getCanonicalDecl();
  if (!isRunning(Canon) || !isOpen(FD))
    return false;
  give(Canon, Tokens, Site, Old);
  return true;
}

bool SemaDecorator::setInitializer(const DeclaratorDecl *D,
                                   const TokenSequence *Tokens,
                                   SourceLocation Site, GivenCode &Old) {
  if (!isa<VarDecl, FieldDecl>(D))
    return false;
  // A parameter belongs to the declaration of its function; its own
  // decorators may give it a default argument too.
  const Decl *Owner = D->getCanonicalDecl();
  const auto *Param = dyn_cast<ParmVarDecl>(D);
  if (Param) {
    const auto *FD = dyn_cast<FunctionDecl>(D->getDeclContext());
    if (!FD)
      return false;
    Owner = FD->getCanonicalDecl();
  }
  bool Decorating = isRunning(Owner) || (Param && isDecoratingParameter(Param));
  if (!Decorating || !isOpen(D))
    return false;
  give(givenKey(D), Tokens, Site, Old);
  return true;
}

bool SemaDecorator::isDecoratingParameter(const ParmVarDecl *Param) const {
  const Decl *Key = givenKey(Param);
  return llvm::any_of(Running, [&](const Decl *R) {
    return isa<ParmVarDecl>(R) && givenKey(R) == Key;
  });
}

void SemaDecorator::runParameterDecorators(FunctionDecl *FD) {
  auto IsDecorated = [](const ParmVarDecl *Param) {
    return Param->hasAttr<TIDecoratorsAttr>();
  };
  if (llvm::none_of(FD->parameters(), IsDecorated))
    return;
  // Those of a templated function run on each specialization.
  if (!FD->isTemplated() && !FD->isInvalidDecl())
    for (ParmVarDecl *Param : FD->parameters())
      if (IsDecorated(Param)) {
        RunContext Ctx;
        run(Param, Ctx);
      }
  if (sema::TokenInjectionHandler *H =
          S.TokenInjection().getTokenInjectionHandler())
    H->parseParameterDefaultArguments(FD);
}

void SemaDecorator::restoreCode(const Decl *D, GivenCode Old) {
  // Marks are not taken back (an AST file may have them): the code before
  // the call is given again, or none.
  const TokenSequence *Tokens =
      Old.Tokens ? Old.Tokens : TokenSequence::create(S.Context, {});
  mark(givenKey(D),
       TIGivenCodeAttr::CreateImplicit(S.Context, Tokens,
                                       /*Withdrawn=*/!Old.Tokens,
                                       SourceRange(Old.Site)));
}

std::optional<SemaDecorator::GivenCode>
SemaDecorator::getSetBody(const FunctionDecl *FD) const {
  if (const TIGivenCodeAttr *A = givenCode(FD->getCanonicalDecl()))
    return GivenCode{A->getTokens(), A->getLocation()};
  return std::nullopt;
}

std::optional<SemaDecorator::GivenCode>
SemaDecorator::getSetInitializer(const Decl *D) const {
  if (const TIGivenCodeAttr *A = givenCode(givenKey(D)))
    return GivenCode{A->getTokens(), A->getLocation()};
  return std::nullopt;
}

bool SemaDecorator::generatedDepthOk(const TokenSequence *Seq,
                                     SourceLocation Site) {
  unsigned Max = S.getLangOpts().ExpansionDepth;
  if (GenDepth < Max)
    return true;
  SourceLocation Loc = Site;
  if (!Seq->empty() && Seq->tokens().front().getLocation().isValid())
    Loc = Seq->tokens().front().getLocation();
  S.Diag(Loc, diag::err_ti_decorator_injection_depth) << Max;
  return false;
}

void SemaDecorator::flushLocalFinals() {
  if (!HoldAt.empty() || Flushing)
    return;
  Flushing = true;
  for (size_t I = 0; I < Finals.size();) {
    if (!Finals[I].D->getParentFunctionOrMethod()) {
      ++I;
      continue;
    }
    Final F = std::move(Finals[I]);
    Finals.erase(Finals.begin() + I);
    runFinal(F);
  }
  Flushing = false;
}

void SemaDecorator::flushFinal() {
  if (!HoldAt.empty() || Flushing)
    return;
  // Running may queue more (decorated declarations in the tokens, results
  // of on_finalize); it runs in this loop.
  // A cursor, the run entries emptied (D null) and the queue cleared at the
  // end: taking each from the front is quadratic in what one class queues.
  Flushing = true;
  for (size_t I = 0; I != Finals.size(); ++I) {
    Final F = std::move(Finals[I]);
    Finals[I].D = nullptr;
    runFinal(F);
  }
  Finals.clear();
  Flushing = false;
}
