//===--- SemaTokenInjectionEffects.cpp - Evaluator-requested effects ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the effects the constant evaluator requests from Sema
// (clang/AST/TokenInjectionSema.h) and their journal: effects are applied at
// once and recorded in the frame of the language-mandated evaluation; a frame
// that is not committed is undone in reverse order.
//
// The design follows the phase-0 spike of this project (branch spike/effects,
// commits 3423b7166800 and 32002e6e5adb).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclContextInternals.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/Module.h"
#include "clang/Lex/HeaderSearch.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/SemaNative.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include <functional>

using namespace clang;
using namespace clang::sema;

JournalEntry::~JournalEntry() = default;

EffectJournal::EffectJournal(Sema &S) : S(S) {}

EffectJournal::~EffectJournal() {
  assert(Frames.empty() && "an evaluation frame is still open");
}

unsigned EffectJournal::openFrame() {
  Frames.emplace_back(S.getDiagnostics());
  return Frames.size() - 1;
}

void EffectJournal::closeFrame(unsigned Depth, bool Commit) {
  assert(Depth + 1 == Frames.size() && "evaluation frames must nest");
  (void)Depth;
  Frame &F = Frames.back();
  if (Commit) {
    F.Diagnostics.release();
    SmallVector<std::unique_ptr<JournalEntry>, 2> Entries =
        std::move(F.Entries);
    Frames.pop_back();
    if (!Frames.empty()) {
      for (std::unique_ptr<JournalEntry> &E : Entries)
        Frames.back().Entries.push_back(std::move(E));
      return;
    }
    for (std::unique_ptr<JournalEntry> &E : Entries)
      E->commit(S);
    return;
  }
  for (std::unique_ptr<JournalEntry> &E : llvm::reverse(F.Entries))
    E->undo(S);
  // Only what an undone effect reported is withdrawn: a frame without
  // entries keeps its diagnostics (an error of an instantiation done during
  // the evaluation is not undone and must not disappear).
  if (!F.Entries.empty() && S.isSFINAEContext())
    F.Diagnostics.drop();
  else
    F.Diagnostics.release();
  Frames.pop_back();
}

unsigned EffectJournal::record(std::unique_ptr<JournalEntry> E) {
  assert(hasOpenFrame() && "effects are recorded in an evaluation frame");
  Frames.back().Entries.push_back(std::move(E));
  return Frames.back().Entries.size() - 1;
}

JournalEntry &EffectJournal::getEntry(unsigned Index) {
  return *Frames.back().Entries[Index];
}

uint64_t EffectJournal::testCount(int64_t Key) { return ++Counters[Key]; }

TokenInjectionDump *EffectJournal::getInjectionDump() {
  return S.TokenInjection().getInjectionDump();
}

TokenInjectionDump *EffectJournal::getClassFinalDump() {
  return S.TokenInjection().getClassFinalDump();
}

SourceLocation EffectJournal::getPreprocessorPoint(SourceLocation EvalLoc) {
  return S.TokenInjection().getPreprocessorPoint(EvalLoc);
}

unsigned EffectJournal::getPreprocessorCounter() {
  return S.TokenInjection().getPreprocessorCounter();
}

const TokenSequence *EffectJournal::preprocess(
    const ReflectedPreprocessorPart *Defs, const ReflectedPreprocessorPart *TU,
    const ReflectedPreprocessorPart *Place, const TokenSequence *In,
    SourceLocation Loc, std::string &Error) {
  return S.TokenInjection().preprocess(Defs, TU, Place, In, Loc, Error);
}

std::optional<int64_t> EffectJournal::macroCallQuery(int64_t Op) {
  assert(Op == 0 && "unknown macro query");
  std::optional<bool> Arrow = S.TokenInjection().getMacroReceiverIsArrow();
  if (!Arrow)
    return std::nullopt;
  return *Arrow;
}

namespace {

/// An entry of the queue of pending injections.
class QueuedInjection final : public JournalEntry {
public:
  QueuedInjection(EffectJournal &J, uint64_t Serial) : J(J), Serial(Serial) {}
  void undo(Sema &) override { J.dropPendingInjection(Serial); }

private:
  EffectJournal &J;
  uint64_t Serial;
};

} // namespace

void EffectJournal::queueInjection(InjectionSource Source, Decl *Target,
                                   const TokenSequence *Seq, SourceRange Call) {
  // The tokens are located at the construct that inserted them,
  // the block, wherever the call is and wherever the tokens go.
  SourceRange Site = Call;
  if (Source.Block && Source.Block->getLocation().isValid())
    Site = SourceRange(Source.Block->getLocation());
  uint64_t Serial = NextSerial++;
  Pending.push_back({Source, Target, Seq, Site, Call, Serial});
  record(std::make_unique<QueuedInjection>(*this, Serial));
}

SmallVector<PendingInjection, 2>
EffectJournal::takePendingInjections(InjectionSource Source) {
  // The evaluation has ended: what queue_meta_function queued for it is
  // applied now, in the order of the calls.
  SmallVector<PendingMetaFunction, 2> Apply;
  llvm::erase_if(MetaFunctions, [&](const PendingMetaFunction &M) {
    if (M.Source != Source)
      return false;
    Apply.push_back(M);
    return true;
  });
  for (const PendingMetaFunction &M : Apply)
    S.TokenInjection().decorators().applyMetaFunction(M.Entity, M.Fn,
                                                      M.Site.getBegin());
  SmallVector<PendingInjection, 2> Taken;
  llvm::erase_if(Pending, [&](const PendingInjection &P) {
    if (P.Source != Source)
      return false;
    Taken.push_back(P);
    return true;
  });
  return Taken;
}

const ReflectedPreprocessorPart *EffectJournal::inputPlace(unsigned Session,
                                                           unsigned Offset) {
  const ReflectedPreprocessorPart *&P = InputPlaces[{Session, Offset}];
  if (!P) {
    Token Tok;
    SourceLocation Loc;
    if (Session && inputToken(Session, Offset, Tok) == InputRead::Token)
      Loc = Tok.getLocation();
    P = ReflectedPreprocessorPart::createInputPlace(S.Context, Session, Offset,
                                                    Loc);
  }
  return P;
}

const ReflectedPreprocessorPart *
EffectJournal::currentInput(InjectionSource Source) {
  // An operator macro's input is at the end: session 0.
  if (S.TokenInjection().isOperatorMacroBlock(Source.Block))
    return inputPlace(0, 0);
  TokenInjectionHandler *H = S.TokenInjection().getTokenInjectionHandler();
  return inputPlace(H ? H->inputSession(Source) : 0, 0);
}

TokenInjectionSema::InputRead
EffectJournal::inputToken(unsigned Session, unsigned Offset, Token &Tok) {
  if (!Session)
    return InputRead::End;
  TokenInjectionHandler *H = S.TokenInjection().getTokenInjectionHandler();
  return H ? H->inputToken(Session, Offset, Tok) : InputRead::Gone;
}

void EffectJournal::queueResumeAt(InjectionSource Source, unsigned Session,
                                  unsigned Offset, SourceRange Site) {
  uint64_t Serial = NextSerial++;
  Resumes.push_back({Source, Session, Offset, Serial});
  struct Undo final : JournalEntry {
    EffectJournal &J;
    uint64_t Serial;
    Undo(EffectJournal &J, uint64_t Serial) : J(J), Serial(Serial) {}
    void undo(Sema &) override {
      llvm::erase_if(J.Resumes, [&](const PendingResume &R) {
        return R.Serial == Serial;
      });
    }
  };
  record(std::make_unique<Undo>(*this, Serial));
}

std::optional<std::pair<unsigned, unsigned>>
EffectJournal::takeResume(const ConstevalBlockDecl *Block) {
  std::optional<std::pair<unsigned, unsigned>> Last;
  llvm::erase_if(Resumes, [&](const PendingResume &R) {
    if (R.Source.Block != Block)
      return false;
    Last = {R.Session, R.Offset};
    return true;
  });
  return Last;
}

void EffectJournal::dropPendingInjection(uint64_t Serial) {
  llvm::erase_if(Pending,
                 [&](const PendingInjection &P) { return P.Serial == Serial; });
  llvm::erase_if(AtRuntime, [&](const std::pair<PendingInjection, bool> &E) {
    return E.first.Serial == Serial;
  });
  llvm::erase_if(MetaFunctions, [&](const PendingMetaFunction &M) {
    return M.Serial == Serial;
  });
}

void EffectJournal::queueMetaFunction(InjectionSource Source, Decl *Entity,
                                      const FunctionDecl *Fn,
                                      SourceRange Site) {
  uint64_t Serial = NextSerial++;
  MetaFunctions.push_back({Source, Entity, Fn, Site, Serial});
  record(std::make_unique<QueuedInjection>(*this, Serial));
}

void EffectJournal::queueAtRuntime(InjectionSource Source, Decl *Namespace,
                                   const TokenSequence *Seq, SourceRange Site,
                                   bool AllowDuplicates) {
  uint64_t Serial = NextSerial++;
  AtRuntime.push_back(
      {{Source, Namespace, Seq, Site, Site, Serial}, AllowDuplicates});
  record(std::make_unique<QueuedInjection>(*this, Serial));
}

void EffectJournal::dropAtRuntimeOfMembers(const Decl *Replaced) {
  const auto *Class = dyn_cast<DeclContext>(Replaced);
  if (!Class)
    return;
  auto IsMember = [&](const Decl *D) {
    if (!D || D == Replaced)
      return false;
    for (const DeclContext *DC = D->getLexicalDeclContext(); DC;
         DC = DC->getLexicalParent())
      if (DC == Class)
        return true;
    return false;
  };
  llvm::erase_if(AtRuntime, [&](const std::pair<PendingInjection, bool> &E) {
    return IsMember(E.first.Source.Decorated) || IsMember(E.first.Source.Block);
  });
}

SmallVector<PendingInjection, 2> EffectJournal::takeAtRuntime() {
  // Only what no open evaluation may still undo.
  SmallVector<PendingInjection, 2> Taken;
  if (hasOpenFrame())
    return Taken;
  for (auto &[E, AllowDuplicates] : AtRuntime) {
    if (!AllowDuplicates &&
        llvm::any_of(AtRuntimeTaken, [&](const TokenSequence *Seq) {
          return Seq->isIdentical(*E.Seq);
        }))
      continue;
    AtRuntimeTaken.push_back(E.Seq);
    Taken.push_back(E);
  }
  AtRuntime.clear();
  return Taken;
}

namespace {

/// Members parsed into a class that is being defined. The entry is recorded
/// before the parse (so that the entries of nested evaluations that join the
/// frame during the parse come after it and are undone first) and completed
/// after it.
class AddedMembers final : public JournalEntry {
public:
  explicit AddedMembers(CXXRecordDecl *RD, sema::OpenClass *OC)
      : RD(RD), Saved(RD->saveDefinitionData()),
        SavedLists(RD->saveMemberLists()), LastBefore(lastDecl(RD)),
        WasInvalid(RD->isInvalidDecl()), SavedAccess(RD->getAccess()),
        FieldsBefore(OC->fieldListSize()) {}

  /// Records the declarations the parse added.
  void collectAdded() {
    for (Decl *D = LastBefore ? LastBefore->getNextDeclInContext()
                              : *RD->decls_begin();
         D; D = D->getNextDeclInContext())
      Added.push_back(D);
  }

  void undo(Sema &S) override {
    // The class was completed during the evaluation: it is a specialization
    // that the evaluation instantiated, which is not undone, and neither are
    // the members added while it was being defined.
    sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
    if (!OC)
      return;
    // The members it added are the last ones (what joined later was undone
    // first): taken out in time proportional to their number, not to the
    // class's.
    S.OpenEntity().removeTrailingMembers(*OC, LastBefore);
    // Also a field that redeclares a member, laid out but no member.
    OC->truncateFields(FieldsBefore);
    // Declarations that the evaluation still refers to must not be used.
    for (Decl *D : Added) {
      D->setInvalidDecl();
      if (auto *Friend = dyn_cast<FriendDecl>(D))
        if (NamedDecl *ND = Friend->getFriendDecl())
          ND->setInvalidDecl();
    }
    // A field of an incomplete type made the class invalid (and public).
    RD->setInvalidDecl(WasInvalid);
    RD->setAccess(SavedAccess);
    RD->restoreDefinitionData(Saved);
    RD->restoreMemberLists(SavedLists);
  }

private:
  static Decl *lastDecl(CXXRecordDecl *RD) {
    (void)RD->decls_begin();
    return RD->getLastDeclNoLoad();
  }

  CXXRecordDecl *RD;
  CXXRecordDecl::DefinitionDataSnapshot Saved;
  CXXRecordDecl::MemberListSnapshot SavedLists;
  Decl *LastBefore;
  bool WasInvalid;
  AccessSpecifier SavedAccess;
  size_t FieldsBefore;
  SmallVector<Decl *, 4> Added;
};

} // namespace

namespace {
/// An annotation added by std::meta::annotate.
class AddedAnnotation final : public JournalEntry {
public:
  AddedAnnotation(Decl *D, Attr *A) : D(D), A(A) {}
  void undo(Sema &) override {
    AttrVec &Attrs = D->getAttrs();
    llvm::erase(Attrs, A);
    if (Attrs.empty())
      D->dropAttrs();
  }

private:
  Decl *D;
  Attr *A;
};
} // namespace

bool EffectJournal::sameAnnotation(ASTContext &C, const CXX26AnnotationAttr *A,
                                   const CXX26AnnotationAttr *B) {
  if (!C.hasSameUnqualifiedType(A->getArg()->getType(), B->getArg()->getType()))
    return false;
  llvm::FoldingSetNodeID IA, IB;
  A->getValue().Profile(IA);
  B->getValue().Profile(IB);
  return IA == IB;
}

bool EffectJournal::annotate(Decl *Entity, ReflectionValue Value,
                             bool AllowDuplicates, SourceRange Site) {
  CXX26AnnotationAttr *New =
      S.Reflection().BuildAnnotationOfConstant(Value, Site.getBegin());
  if (!New)
    return false;
  // An equal annotation on any declaration of the entity, written or added
  // (annotations are a set unless duplicates are allowed).
  if (!AllowDuplicates)
    for (const Decl *R : Entity->redecls())
      for (const auto *Old : R->specific_attrs<CXX26AnnotationAttr>())
        if (!Old->isRemoved() && sameAnnotation(S.Context, Old, New))
          return true;
  // After the annotations it has: on its latest declaration, at the end.
  Decl *Latest = Entity->getMostRecentDecl();
  Latest->addAttr(New);
  record(std::make_unique<AddedAnnotation>(Latest, New));
  return true;
}

namespace {
/// An annotation removed by std::meta::remove.
class RemovedAnnotation final : public JournalEntry {
public:
  explicit RemovedAnnotation(CXX26AnnotationAttr *A) : A(A) {}
  void undo(Sema &) override { A->setRemoved(false); }

private:
  CXX26AnnotationAttr *A;
};
} // namespace

bool EffectJournal::removeAnnotation(const Decl *Owner,
                                     CXX26AnnotationAttr *A) {
  // Any code may remove an annotation, as any code may add one; with
  // -fexperimental-macro-support only a decorator of the entity may.
  if (S.getLangOpts().ExperimentalMacroSupport &&
      !S.TokenInjection().decorators().isDecorating(Owner))
    return false;
  if (A->isRemoved())
    return true;
  A->setRemoved(true);
  record(std::make_unique<RemovedAnnotation>(A));
  return true;
}

namespace {
/// A body set by std::meta::set_body or an initializer set by
/// std::meta::set_initializer.
class GiveCode final : public JournalEntry {
public:
  GiveCode(const Decl *D, SemaDecorator::GivenCode Old) : D(D), Old(Old) {}
  void undo(Sema &S) override {
    S.TokenInjection().decorators().restoreCode(D, Old);
  }

private:
  const Decl *D;
  SemaDecorator::GivenCode Old;
};
} // namespace

bool EffectJournal::setBody(const FunctionDecl *FD, const TokenSequence *Body,
                            SourceRange Site) {
  SemaDecorator::GivenCode Old;
  if (!S.TokenInjection().decorators().setBody(FD, Body, Site.getBegin(), Old))
    return false;
  record(std::make_unique<GiveCode>(FD, Old));
  return true;
}

bool EffectJournal::nativeDecorate(bool Implementation, Decl *D, StringRef Name,
                                   SourceRange Site) {
  return S.TokenInjection().native().decorate(Implementation, D, Name, Site);
}

bool EffectJournal::nativeCall(const FunctionDecl *FD, StringRef In,
                               std::string &Out, SourceLocation Loc,
                               InjectionSource Source,
                               const FunctionDecl *Caller) {
  return S.TokenInjection().native().call(FD, In, Out, Loc, Source, Caller);
}

const TokenSequence *
EffectJournal::unparsedDefaultArgument(const ParmVarDecl *P) {
  return S.TokenInjection().decorators().getUnparsedDefaultArgument(P);
}

const FunctionDecl *EffectJournal::nativeCallCaller() const {
  return S.TokenInjection().native().callCaller();
}

QualType EffectJournal::nativeTypeNamed(StringRef Name) {
  return S.TokenInjection().native().typeNamed(Name);
}

uint64_t EffectJournal::nativeHandle(const APValue &Reflection,
                                     bool ForNextCall) {
  return S.TokenInjection().native().handleFor(Reflection, ForNextCall);
}

bool EffectJournal::nativeReflection(uint64_t Handle, APValue &Reflection) {
  return S.TokenInjection().native().reflectionFor(Handle, Reflection);
}

bool EffectJournal::nativeLookup(const APValue &Scope, StringRef Name,
                                 const TokenSequence *Tokens,
                                 SourceLocation Loc, APValue &Result,
                                 std::string &Error) {
  return S.TokenInjection().native().lookup(Scope, Name, Tokens, Loc, Result,
                                            Error);
}

void EffectJournal::nativeDependsOn(StringRef Path) {
  // The dependency output is outside the compiler, so the record
  // waits until the evaluation commits; an undone one (an is_well_formed
  // trial) leaves none.
  struct DependsOn final : JournalEntry {
    std::string Path;
    DependsOn(StringRef Path) : Path(Path) {}
    void undo(Sema &) override {}
    void commit(Sema &S) override {
      S.TokenInjection().native().dependsOn(Path);
    }
  };
  if (!hasOpenFrame()) {
    S.TokenInjection().native().dependsOn(Path);
    return;
  }
  record(std::make_unique<DependsOn>(Path));
}

void EffectJournal::nativeRequestPolicy(unsigned Policy, SourceLocation Loc) {
  // Kept with the module interface when the evaluation commits.
  struct RequestPolicy final : JournalEntry {
    unsigned Policy;
    SourceLocation Loc;
    RequestPolicy(unsigned Policy, SourceLocation Loc)
        : Policy(Policy), Loc(Loc) {}
    void undo(Sema &) override {}
    void commit(Sema &S) override {
      S.TokenInjection().native().requestPolicy(Policy, Loc);
    }
  };
  if (!hasOpenFrame()) {
    S.TokenInjection().native().requestPolicy(Policy, Loc);
    return;
  }
  record(std::make_unique<RequestPolicy>(Policy, Loc));
}

void EffectJournal::recordCounter() {
  // A trial gives back the values of __COUNTER__ it took.
  struct Counter final : JournalEntry {
    unsigned Value;
    Counter(unsigned Value) : Value(Value) {}
    void undo(Sema &S) override { S.getPreprocessor().setCounterValue(Value); }
  };
  record(std::make_unique<Counter>(S.getPreprocessor().getCounterValue()));
}

const Module *EffectJournal::findImportedModule(StringRef Name) {
  if (Module *Cur = S.Context.getCurrentNamedModule();
      Cur && Cur->getFullModuleName() == Name)
    return Cur;
  Module *M =
      S.getPreprocessor().getHeaderSearchInfo().getModuleMap().findModule(Name);
  if (!M || !M->isNamedModule() || !S.isModuleVisible(M))
    return nullptr;
  return M;
}

namespace {
/// The module ownership of declarations changed by add_module_export.
class ExportedEntity final : public JournalEntry {
public:
  void undo(Sema &) override {
    for (auto [D, Kind] : llvm::reverse(Old)) {
      D->setModuleOwnershipKind(Kind);
      if (auto *ND = dyn_cast<NamedDecl>(D))
        ND->invalidateCachedLinkage();
    }
    for (const NamespaceDecl *NS : Deferred)
      DeferredSet->erase(NS);
  }
  SmallVector<std::pair<Decl *, Decl::ModuleOwnershipKind>, 4> Old;
  /// The open namespace definitions this export made exported when they end,
  /// in Sema::DeferredExportedNamespaces (DeferredSet).
  SmallVector<const NamespaceDecl *, 2> Deferred;
  llvm::SmallPtrSetImpl<const NamespaceDecl *> *DeferredSet = nullptr;
};
} // namespace

/// Whether add_module_export may export \p D from the module interface
/// \p Cur: a namespace-scope entity attached to this module, outside an
/// unnamed namespace (where export cannot be written either), that export
/// can be written on. An entity of another module is not exportable here
/// even if that module exports it.
static bool isExportable(const Decl *D, const Module *Cur) {
  const Module *Owner = D->getOwningModule();
  if (!Owner || Owner->getTopLevelModule() != Cur->getTopLevelModule() ||
      Owner->isGlobalModule() || Owner->isPrivateModule() ||
      D->isFromASTFile() ||
      !D->getDeclContext()->getRedeclContext()->isFileContext() ||
      D->isInAnonymousNamespace())
    return false;
  // export cannot be written on an enumerator (an unscoped enum's is in the
  // enclosing namespace's scope, but declared by the enum), nor on a name
  // with internal linkage.
  if (isa<EnumConstantDecl>(D))
    return false;
  const auto *ND = dyn_cast<NamedDecl>(D);
  return !ND || isa<NamespaceDecl>(ND) ||
         ND->getFormalLinkage() != Linkage::Internal;
}

namespace {
/// Makes declarations exported for add_module_export, recording their old
/// module ownership in an ExportedEntity.
class EntityExporter {
public:
  /// \p DeferredSet: Sema's namespaces exported when their definitions end.
  EntityExporter(Sema &S, Module *Cur, ExportedEntity &Entry,
                 llvm::SmallPtrSetImpl<const NamespaceDecl *> &DeferredSet)
      : S(S), Cur(Cur), Entry(Entry), DeferredSet(DeferredSet) {}

  /// Every declaration of \p D.
  void exportRedecls(Decl *D) {
    for (Decl *R : D->redecls()) {
      if (R->isFromASTFile())
        continue;
      Entry.Old.push_back({R, R->getModuleOwnershipKind()});
      R->setModuleOwnershipKind(Decl::ModuleOwnershipKind::VisibleWhenImported);
      if (auto *ND = dyn_cast<NamedDecl>(R))
        ND->invalidateCachedLinkage();
    }
  }

  /// What export written on the member \p D of a namespace exports with
  /// it: the pattern of a template, the names a using-declaration brings in,
  /// and the enumerators of an unscoped enum, which are found unqualified.
  void exportParts(Decl *D) {
    if (auto *TD = dyn_cast<TemplateDecl>(D))
      if (Decl *Pattern = TD->getTemplatedDecl())
        exportRedecls(Pattern);
    if (auto *UD = dyn_cast<UsingDecl>(D))
      for (UsingShadowDecl *Shadow : UD->shadows())
        exportRedecls(Shadow);
    if (auto *ED = dyn_cast<EnumDecl>(D); ED && !ED->isScoped())
      if (EnumDecl *Def = ED->getDefinition())
        for (EnumConstantDecl *E : Def->enumerators())
          exportRedecls(E);
  }

  /// As with a written export, the namespaces around \p D are exported too,
  /// so that lookup reaches it: their definitions in this module. A
  /// definition still open is exported where it ends (as for a written
  /// export, Sema::ActOnStartExportDecl's DeferredExportedNamespaces):
  /// exported now, it would export every declaration that follows in it.
  void exportEnclosingNamespaces(Decl *D) {
    for (DeclContext *DC = D->getDeclContext()->getRedeclContext();
         auto *NS = dyn_cast<NamespaceDecl>(DC);
         DC = NS->getParent()->getRedeclContext())
      for (NamespaceDecl *R : NS->redecls())
        exportEnclosingNamespace(R);
  }

  /// A namespace: every declaration in \p DC that export could be written
  /// on, nested namespaces included, as if declared inside export namespace;
  /// the others are left as they are.
  void exportMembers(DeclContext *DC) {
    for (Decl *M : DC->decls()) {
      // extern "C++" { } and export { } blocks: their declarations.
      if (isa<LinkageSpecDecl, ExportDecl>(M)) {
        exportMembers(cast<DeclContext>(M));
        continue;
      }
      auto *ND = dyn_cast<NamedDecl>(M);
      if (!ND || ND->isImplicit() || ND->isFromASTFile() ||
          !ND->getDeclName() || isa<EnumConstantDecl>(ND) ||
          !isInThisModule(ND))
        continue;
      if (auto *NS = dyn_cast<NamespaceDecl>(ND)) {
        if (NS->isAnonymousNamespace())
          continue;
        if (NS->getModuleOwnershipKind() !=
            Decl::ModuleOwnershipKind::VisibleWhenImported) {
          Entry.Old.push_back({NS, NS->getModuleOwnershipKind()});
          NS->setModuleOwnershipKind(
              Decl::ModuleOwnershipKind::VisibleWhenImported);
        }
        exportMembers(NS);
        continue;
      }
      if (!canExportMember(ND) || isExportedEntity(ND))
        continue;
      exportRedecls(ND);
      exportParts(ND);
    }
  }

private:
  void exportEnclosingNamespace(NamespaceDecl *R) {
    Module *M = R->getOwningModule();
    if (R->isFromASTFile() || !M ||
        M->getTopLevelModule() != Cur->getTopLevelModule() ||
        R->getModuleOwnershipKind() ==
            Decl::ModuleOwnershipKind::VisibleWhenImported)
      return;
    if (isOpen(R)) {
      if (DeferredSet.insert(R).second) {
        Entry.Deferred.push_back(R);
        Entry.DeferredSet = &DeferredSet;
      }
      return;
    }
    Entry.Old.push_back({R, R->getModuleOwnershipKind()});
    R->setModuleOwnershipKind(Decl::ModuleOwnershipKind::VisibleWhenImported);
  }

  /// Whether the namespace definition \p R is being parsed.
  bool isOpen(const NamespaceDecl *R) const {
    for (const DeclContext *C = S.CurContext; C; C = C->getLexicalParent())
      if (C == R)
        return true;
    return false;
  }

  /// Whether \p ND is attached to this module, or declared in it within
  /// extern "C++" (the implicit global module), where export can be written
  /// too.
  bool isInThisModule(const NamedDecl *ND) const {
    const Module *MO = ND->getOwningModule();
    return MO && !MO->isPrivateModule() && !MO->isExplicitGlobalModule() &&
           (MO->isImplicitGlobalModule() ||
            MO->getTopLevelModule() == Cur->getTopLevelModule());
  }

  /// Whether export can be written on the member \p ND: not an explicit
  /// specialization, not a name with internal linkage.
  static bool canExportMember(const NamedDecl *ND) {
    if (isa<ClassTemplateSpecializationDecl, VarTemplateSpecializationDecl>(ND))
      return false;
    if (const auto *FD = dyn_cast<FunctionDecl>(ND);
        FD && FD->getTemplateSpecializationKind() != TSK_Undeclared)
      return false;
    return isa<UsingDecl>(ND) || ND->getFormalLinkage() != Linkage::Internal;
  }

  Sema &S;
  Module *Cur;
  ExportedEntity &Entry;
  llvm::SmallPtrSetImpl<const NamespaceDecl *> &DeferredSet;
};
} // namespace

TokenInjectionSema::ModuleExportResult
EffectJournal::addModuleExport(Decl *D, SourceRange Site) {
  Module *Cur = S.Context.getCurrentNamedModule();
  if (!Cur || !Cur->isInterfaceOrPartition())
    return ModuleExportResult::NotInterfaceUnit;
  if (!isExportable(D, Cur))
    return ModuleExportResult::NotExportable;
  if (isExportedEntity(D))
    return ModuleExportResult::Exported;
  auto Entry = std::make_unique<ExportedEntity>();
  EntityExporter Exporter(S, Cur, *Entry, S.DeferredExportedNamespaces);
  Exporter.exportRedecls(D);
  // A using-declaration: also the names it brings in (a using enum's
  // enumerators), as export using would.
  if (auto *UD = dyn_cast<BaseUsingDecl>(D))
    for (UsingShadowDecl *Shadow : UD->shadows())
      Exporter.exportRedecls(Shadow);
  Exporter.exportEnclosingNamespaces(D);
  if (auto *TD = dyn_cast<TemplateDecl>(D))
    if (Decl *Pattern = TD->getTemplatedDecl())
      Exporter.exportRedecls(Pattern);
  // The enumerators of an unscoped enum are found unqualified as if export
  // had been written on the enum.
  if (auto *ED = dyn_cast<EnumDecl>(D); ED && !ED->isScoped())
    if (EnumDecl *Def = ED->getDefinition())
      for (EnumConstantDecl *E : Def->enumerators())
        Exporter.exportRedecls(E);
  if (auto *NS = dyn_cast<NamespaceDecl>(D))
    for (NamespaceDecl *R : NS->redecls())
      if (!R->isFromASTFile())
        Exporter.exportMembers(R);
  record(std::move(Entry));
  return ModuleExportResult::Exported;
}

namespace {
/// A module exported by add_module_export (export import).
class ReexportedModule final : public JournalEntry {
public:
  explicit ReexportedModule(Module *Cur) : Cur(Cur) {}
  void undo(Sema &) override { Cur->Exports.pop_back(); }

private:
  Module *Cur;
};
} // namespace

TokenInjectionSema::ModuleExportResult
EffectJournal::addModuleReexport(const Module *M, SourceRange Site) {
  Module *Cur = S.Context.getCurrentNamedModule();
  if (!Cur || !Cur->isInterfaceOrPartition())
    return ModuleExportResult::NotInterfaceUnit;
  if (M->getFullModuleName() == Cur->getFullModuleName() ||
      findImportedModule(M->getFullModuleName()) != M)
    return ModuleExportResult::NotExportable;
  for (const Module::ExportDecl &E : Cur->Exports)
    if (E.first == M)
      return ModuleExportResult::Exported;
  Cur->Exports.emplace_back(const_cast<Module *>(M), false);
  record(std::make_unique<ReexportedModule>(Cur));
  return ModuleExportResult::Exported;
}

bool EffectJournal::setInitializer(const DeclaratorDecl *D,
                                   const TokenSequence *Init,
                                   SourceRange Site) {
  SemaDecorator::GivenCode Old;
  if (!S.TokenInjection().decorators().setInitializer(D, Init, Site.getBegin(),
                                                      Old))
    return false;
  record(std::make_unique<GiveCode>(D, Old));
  return true;
}

namespace {
/// A base appended by std::meta::add_base.
class AddedBase final : public JournalEntry {
public:
  explicit AddedBase(CXXRecordDecl *RD)
      : RD(RD), Saved(RD->saveDefinitionData()) {}
  void undo(Sema &S) override {
    // As for added members: a class completed during the evaluation keeps
    // its base.
    if (S.OpenEntity().getOpenClass(RD))
      S.OpenEntity().removeLastBase(RD, Saved, Overrides);
  }

  /// The overrides of the base's virtual functions that adding it recorded.
  SemaOpenEntity::OverridePairs Overrides;

private:
  CXXRecordDecl *RD;
  CXXRecordDecl::DefinitionDataSnapshot Saved;
};
} // namespace

TokenInjectionSema::AddBaseResult
EffectJournal::addBase(CXXRecordDecl *RD, QualType Base, AccessSpecifier Access,
                       bool Virtual, const TokenSequence *Init,
                       SourceRange Site, ArrayRef<EvaluationCall> Calls,
                       unsigned &Index) {
  sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
  if (!OC)
    return AddBaseResult::NotOpen;
  // The initializer is parsed in the constructors of the class; in a class
  // template specialization the names of the template parameters are bound
  // to the arguments (as for the tokens a consteval block injects).
  InjectionSite InitSite;
  if (const InjectionSite *Spec = S.TokenInjection().getInstantiationSite(RD))
    InitSite = *Spec;
  InitSite.Context = RD;
  InitSite.Loc = Site.getBegin();
  unsigned Before = RD->getNumBases();
  auto Entry = std::make_unique<AddedBase>(RD);
  bool OK = S.OpenEntity().appendBase(*OC, Base, Access, Virtual, Init,
                                      InitSite, Site, Entry->Overrides);
  // Appended (also when the bases were then found invalid): undone with the
  // evaluation.
  if (RD->getNumBases() != Before)
    record(std::move(Entry));
  if (!OK)
    return AddBaseResult::Failed;
  // As a written base that depends on a template parameter.
  if (S.TokenInjection().addedBaseIsDependent(RD, Calls)) {
    const_cast<CXXBaseSpecifier &>(RD->bases_begin()[Before])
        .setTIDependentInTemplate();
  }
  // A member list read for a specialization is read into a copy
  // of the pattern; the copy has the base too, so that what is read after
  // the block, and the bodies read later, find its members as the
  // specialization's members do.
  const InjectionSite *Bound;
  if (CXXRecordDecl *Copy =
          S.TokenInjection().classMembersBeingRead(RD, Bound)) {
    ASTContext &C = S.Context;
    TypeSourceInfo *TInfo = C.getTrivialTypeSourceInfo(Base, Site.getBegin());
    if (CXXBaseSpecifier *Spec =
            S.CheckBaseSpecifier(Copy, Site, Virtual, Access, TInfo,
                                 /*EllipsisLoc=*/SourceLocation())) {
      const CXXBaseSpecifier &Added = RD->bases_begin()[Before];
      Spec->setAttrs(C, SmallVector<const Attr *, 2>(Added.attrs()));
      Spec->setTIDependentInTemplate(Added.isTIDependentInTemplate());
      SmallVector<CXXBaseSpecifier *, 8> All;
      for (const CXXBaseSpecifier &B : Copy->bases())
        All.push_back(new (C) CXXBaseSpecifier(B));
      All.push_back(Spec);
      Copy->setBases(All.data(), All.size());
    }
  }
  if (S.getLangOpts().Decorators)
    S.TokenInjection().decorators().noteAddedBase(RD, Base, Access, Virtual,
                                                  Init, Site);
  Index = Before;
  return AddBaseResult::Added;
}

namespace {
/// The declarations an is_well_formed parse added to a namespace or a
/// function, taken out again: from the scopes, the identifier
/// chains and the lookup tables, and marked as discarded so that nothing of
/// them is emitted. A declaration they redeclared is found again.
class AddedDecls final : public JournalEntry {
public:
  AddedDecls(DeclContext *DC, SourceLocation Loc)
      : DC(DC), Loc(Loc), LastBefore(lastDecl(DC)) {}

  void collectAdded() {
    for (Decl *D = LastBefore ? LastBefore->getNextDeclInContext()
                              : *DC->decls_begin();
         D; D = D->getNextDeclInContext())
      Added.push_back(D);
  }

  void undo(Sema &S) override {
    // Collected first: taking a declaration out of an export block or a
    // linkage specification empties it.
    llvm::SmallPtrSet<const Decl *, 16> Gone;
    SmallVector<Decl *, 16> Work(Added.begin(), Added.end());
    while (!Work.empty()) {
      Decl *D = Work.pop_back_val();
      if (!Gone.insert(D).second)
        continue;
      if (auto *DC = dyn_cast<DeclContext>(D))
        Work.append(DC->decls_begin(), DC->decls_end());
    }
    // From the last: each one is then the last of its context, after the
    // one before it (or after LastBefore), so taking it out is O(1).
    for (size_t I = Added.size(); I--;)
      remove(S, Added[I], I ? Added[I - 1] : LastBefore);
    forget(S, Gone);
  }

private:
  /// Takes the declarations out of the lists that Sema keeps for the end of
  /// the translation unit and for the module: no unused-declaration warning,
  /// no module initializer for them.
  void forget(Sema &S, const llvm::SmallPtrSetImpl<const Decl *> &Gone) {
    // The trial's declarations are the last ones added.
    auto &Unused = S.UnusedFileScopedDecls;
    auto B = Unused.begin(nullptr, /*LocalOnly=*/true), E = Unused.end();
    auto I = E;
    while (I != B && Gone.count(*std::prev(I)))
      --I;
    Unused.erase(I, E);
    for (const Decl *D : Gone)
      if (Module *M = D->getOwningModule())
        S.Context.removeModuleInitializer(M, const_cast<Decl *>(D));
  }

  static Decl *lastDecl(DeclContext *DC) {
    // Loads the declarations of an AST file once.
    (void)DC->decls_begin();
    return DC->getLastDeclNoLoad();
  }

  /// A redeclaration taken out leaves its chain: a later redeclaration
  /// follows the one before it (its default arguments, its type).
  static void unlink(ASTContext &C, Decl *D) {
    if (auto *TD = dyn_cast<RedeclarableTemplateDecl>(D)) {
      TD->unlinkFromRedeclChain(C);
      if (NamedDecl *Pattern = TD->getTemplatedDecl())
        unlink(C, Pattern);
    } else if (auto *FD = dyn_cast<FunctionDecl>(D))
      FD->unlinkFromRedeclChain(C);
    else if (auto *VD = dyn_cast<VarDecl>(D))
      VD->unlinkFromRedeclChain(C);
    else if (auto *Tag = dyn_cast<TagDecl>(D))
      Tag->unlinkFromRedeclChain(C);
    else if (auto *TND = dyn_cast<TypedefNameDecl>(D))
      TND->unlinkFromRedeclChain(C);
    else if (auto *NS = dyn_cast<NamespaceDecl>(D))
      NS->unlinkFromRedeclChain(C);
    else if (auto *NA = dyn_cast<NamespaceAliasDecl>(D))
      NA->unlinkFromRedeclChain(C);
    else if (auto *US = dyn_cast<UsingShadowDecl>(D))
      US->unlinkFromRedeclChain(C);
  }

  /// Takes \p D out; \p Before, if given, is the declaration before it in
  /// its lexical context (the trial's own declarations).
  void remove(Sema &S, Decl *D, std::optional<Decl *> Before = std::nullopt) {
    // The declarations of a namespace defined again are found through its
    // first definition; those of a linkage specification or export block,
    // through the enclosing context.
    if ((isa<NamespaceDecl>(D) && !cast<NamespaceDecl>(D)->isFirstDecl()) ||
        isa<LinkageSpecDecl, ExportDecl>(D)) {
      SmallVector<Decl *, 8> Inner(cast<DeclContext>(D)->decls());
      for (Decl *X : llvm::reverse(Inner))
        remove(S, X);
    }
    auto *ND = dyn_cast<NamedDecl>(D);
    auto *Prev =
        ND ? dyn_cast_or_null<NamedDecl>(D->getPreviousDecl()) : nullptr;
    if (ND)
      for (Scope *Sc = S.getCurScope(); Sc; Sc = Sc->getParent()) {
        if (!Sc->isDeclScope(ND))
          continue;
        Sc->RemoveDecl(ND);
        S.IdResolver.RemoveDecl(ND);
        // It replaced the declaration it redeclares in the scope.
        if (Prev && !Sc->isDeclScope(Prev)) {
          Sc->AddDecl(Prev);
          S.IdResolver.AddDecl(Prev);
        }
        break;
      }
    DeclContext *Lexical = D->getLexicalDeclContext();
    if (Lexical->containsDecl(D)) {
      if (Before)
        Lexical->removeDecl(D, *Before);
      else
        Lexical->removeDecl(D);
    }
    if (Prev && Prev->getDeclName()) {
      DeclContext *Sem =
          Prev->getDeclContext()->getRedeclContext()->getPrimaryContext();
      StoredDeclsMap *Map = Sem->getLookupPtr();
      auto Pos =
          Map ? Map->find(Prev->getDeclName()) : StoredDeclsMap::iterator();
      if (Map && Pos != Map->end())
        Pos->second.addOrReplaceDecl(Prev);
      else if (Map)
        Sem->makeDeclVisibleInContext(Prev);
    }
    unlink(S.Context, D);
    // (A complete class cannot be made invalid.)
    if (!isa<TagDecl>(D))
      D->setInvalidDecl();
    if (!D->hasAttr<TIDiscardedAttr>())
      D->addAttr(TIDiscardedAttr::CreateImplicit(S.Context,
                                                 /*Replaced=*/false, Loc));
  }

  DeclContext *DC;
  SourceLocation Loc;
  Decl *LastBefore;
  SmallVector<Decl *, 4> Added;
};
} // namespace

DeclContext *
EffectJournal::injectionPlace(InjectionSource Source,
                              SmallVectorImpl<PendingInjection> &Before) {
  // Where queue_injection would put tokens: after a consteval block, in its
  // scope; from a decorator, where define_outside puts them: in
  // the block of a local class, else in the namespace of the outermost
  // class.
  auto *Place = const_cast<DeclContext *>(Source.getPlace());
  if (!Source.Block) {
    while (isa<CXXRecordDecl>(Place))
      Place = Place->getParent();
    if (!Place->isFunctionOrMethod())
      Place = Place->getEnclosingNamespaceContext();
  }
  // A block of a specialization whose member list is being read: the
  // tokens go into the copy the list is read into.
  const InjectionSite *Bound;
  if (auto *RD = dyn_cast<CXXRecordDecl>(Place))
    if (CXXRecordDecl *Copy =
            S.TokenInjection().classMembersBeingRead(RD, Bound))
      Place = Copy;
  // One of a specialization whose kept body is being read: the tokens go
  // into the body read, which is its pattern's.
  if (FunctionDecl *Pattern = S.TokenInjection().templateBodyBeingRead(Place))
    Place = Pattern;
  for (const PendingInjection &P : Pending)
    if (P.Source == Source &&
        (!P.Target || Decl::castToDeclContext(P.Target)->getPrimaryContext() ==
                          Place->getPrimaryContext()))
      Before.push_back(P);
  return Place;
}

unsigned EffectJournal::recordAddedAt(DeclContext *Place, SourceLocation Loc) {
  auto *RD = dyn_cast<CXXRecordDecl>(Place);
  if (sema::OpenClass *OC = RD ? S.OpenEntity().getOpenClass(RD) : nullptr)
    return record(std::make_unique<AddedMembers>(RD, OC));
  return record(std::make_unique<AddedDecls>(Place, Loc));
}

void EffectJournal::collectAddedAt(DeclContext *Place, unsigned Index) {
  JournalEntry &E = *Frames.back().Entries[Index];
  auto *RD = dyn_cast<CXXRecordDecl>(Place);
  if (RD && S.OpenEntity().getOpenClass(RD))
    static_cast<AddedMembers &>(E).collectAdded();
  else
    static_cast<AddedDecls &>(E).collectAdded();
}

void EffectJournal::undoTo(size_t Mark) {
  Frame &F = Frames.back();
  while (F.Entries.size() > Mark) {
    std::unique_ptr<JournalEntry> E = std::move(F.Entries.back());
    F.Entries.pop_back();
    E->undo(S);
  }
}

std::optional<bool> EffectJournal::isWellFormed(InjectionSource Source,
                                                const TokenSequence *Seq,
                                                SourceRange Site) {
  TokenInjectionHandler *H = S.TokenInjection().getTokenInjectionHandler();
  if (!H || !hasOpenFrame())
    return std::nullopt;
  SmallVector<PendingInjection, 4> Before;
  DeclContext *Place = injectionPlace(Source, Before);
  // Everything the parse does is undone: entries recorded from here on
  // (nested evaluations join this frame) and what it declared.
  size_t Mark = Frames.back().Entries.size();
  recordCounter();
  H->BeginWellFormedTrials(Source, Place, Site);
  unsigned Index = recordAddedAt(Place, Site.getBegin());
  bool OK = H->RunWellFormedTrial(Before, Seq, Site).OK;
  collectAddedAt(Place, Index);
  undoTo(Mark);
  H->EndWellFormedTrials();
  return OK;
}

bool EffectJournal::beginTryQueue(InjectionSource Source, SourceRange Site) {
  TokenInjectionHandler *H = S.TokenInjection().getTokenInjectionHandler();
  if (!H || !hasOpenFrame())
    return false;
  SmallVector<PendingInjection, 4> Before;
  DeclContext *Place = injectionPlace(Source, Before);
  TryQueueSession T{Source,
                    Place,
                    Frames.back().Entries.size(),
                    /*Fast=*/true,
                    /*BeforeBad=*/false,
                    {}};
  recordCounter();
  H->BeginWellFormedTrials(Source, Place, Site);
  // What was queued before: parsed once, kept as context.
  if (!Before.empty()) {
    unsigned Index = recordAddedAt(Place, Site.getBegin());
    TokenInjectionHandler::WellFormedTrial R =
        H->RunWellFormedTrial(Before, nullptr, Site);
    collectAddedAt(Place, Index);
    T.BeforeBad = !R.OK;
    if (R.Open) {
      undoTo(T.Outer);
      H->EndWellFormedTrials();
      T.Fast = false;
    }
  }
  TryQueues.push_back(std::move(T));
  return true;
}

void EffectJournal::finishFastSession(TryQueueSession &T) {
  undoTo(T.Outer);
  S.TokenInjection().getTokenInjectionHandler()->EndWellFormedTrials();
  T.Fast = false;
  for (auto &[Seq, Site] : T.Accepted)
    queueInjection(T.Source, /*Target=*/nullptr, Seq, Site);
  T.Accepted.clear();
}

std::optional<bool> EffectJournal::tryQueueItem(InjectionSource Source,
                                                const TokenSequence *Seq,
                                                SourceRange Site) {
  if (TryQueues.empty() || !(TryQueues.back().Source == Source))
    return std::nullopt;
  TryQueueSession &T = TryQueues.back();
  if (T.BeforeBad)
    return false;
  if (!T.Fast) {
    std::optional<bool> OK = isWellFormed(Source, Seq, Site);
    if (OK && *OK)
      queueInjection(Source, /*Target=*/nullptr, Seq, Site);
    return OK;
  }
  TokenInjectionHandler *H = S.TokenInjection().getTokenInjectionHandler();
  size_t Mark = Frames.back().Entries.size();
  unsigned Index = recordAddedAt(T.Place, Site.getBegin());
  TokenInjectionHandler::WellFormedTrial R =
      H->RunWellFormedTrial({}, Seq, Site);
  collectAddedAt(T.Place, Index);
  if (!R.OK) {
    undoTo(Mark);
    return false;
  }
  T.Accepted.push_back({Seq, Site});
  if (R.Open)
    finishFastSession(T);
  return true;
}

void EffectJournal::endTryQueue() {
  if (TryQueues.empty())
    return;
  if (TryQueues.back().Fast)
    finishFastSession(TryQueues.back());
  TryQueues.pop_back();
}

bool EffectJournal::testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                                   SourceLocation Loc) {
  sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
  if (!OC)
    return false;
  SmallVector<Token, 32> Toks;
  if (!S.TokenInjection().lexTestTokens(Tokens, Loc, Toks))
    return false;
  // The class is not a template: no template-parameter frames.
  InjectionSite Site;
  Site.Context = RD;
  Site.Loc = Loc;
  unsigned Index = record(std::make_unique<AddedMembers>(RD, OC));
  bool OK = S.OpenEntity().addMembers(*OC, Toks, Site,
                                      RD->isClass() ? AS_private : AS_public);
  static_cast<AddedMembers &>(getEntry(Index)).collectAdded();
  return OK;
}
