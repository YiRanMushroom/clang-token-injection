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

#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclContextInternals.h"
#include "clang/AST/DeclFriend.h"
#include "clang/Sema/CXXFieldCollector.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/TokenInjectionHandler.h"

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
    if (!Frames.empty())
      for (std::unique_ptr<JournalEntry> &E : Entries)
        Frames.back().Entries.push_back(std::move(E));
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

namespace {

/// Members parsed into a class that is being defined. The entry is recorded
/// before the parse (so that the entries of nested evaluations that join the
/// frame during the parse come after it and are undone first) and completed
/// after it.
class AddedMembers final : public JournalEntry {
public:
  explicit AddedMembers(CXXRecordDecl *RD)
      : RD(RD), Saved(RD->saveDefinitionData()), LastBefore(lastDecl(RD)),
        WasInvalid(RD->isInvalidDecl()), SavedAccess(RD->getAccess()) {}

  /// Records the declarations the parse added.
  void collectAdded() {
    bool After = !LastBefore;
    for (Decl *D : RD->decls()) {
      if (After)
        Added.push_back(D);
      else if (D == LastBefore)
        After = true;
    }
  }

  void undo(Sema &S) override {
    SemaTokenInjection &TI = S.TokenInjection();
    for (Decl *D : llvm::reverse(Added)) {
      // An entry of a nested evaluation may have removed it already.
      if (!RD->containsDecl(D))
        continue;
      RD->removeDecl(D);
      // Sema's list of the fields of the class being parsed: at the closing
      // brace, ActOnFields would see the removed field and make the class
      // invalid.
      if (auto *Field = dyn_cast<FieldDecl>(D); Field && S.FieldCollector)
        S.FieldCollector->RemoveFromCurrent(Field);
      if (auto *ND = dyn_cast<NamedDecl>(D))
        S.UnusedPrivateFields.remove(ND);
      // The late-parsed parts of the declaration (a member function body,
      // default arguments, a default member initializer) are not parsed at
      // the end of the class.
      TI.markRemovedMember(D);
      if (auto *Friend = dyn_cast<FriendDecl>(D))
        unlinkFriend(Friend, TI);
      D->setInvalidDecl();
    }
    if (!RD->isBeingDefined()) {
      RD->restoreDefinitionData(Saved);
      return;
    }
    // A field of an incomplete type made the class invalid (and public).
    RD->setInvalidDecl(WasInvalid);
    RD->setAccess(SavedAccess);
    // The friend chain and the conversion functions are rebuilt from the
    // remaining members; the bits are restored exactly.
    RD->recomputeDefinitionData();
    RD->restoreDefinitionData(Saved);
  }

private:
  /// A friend declaration declares (or redeclares) a function or a function
  /// template in the enclosing namespace, which only the FriendDecl holds:
  /// remove it from that namespace's lookup table, putting back the
  /// declaration it replaced there. (It stays in a redeclaration chain it
  /// joined, invalid.)
  static void unlinkFriend(FriendDecl *Friend, SemaTokenInjection &TI) {
    NamedDecl *ND = Friend->getFriendDecl();
    if (!ND)
      return;
    TI.markRemovedMember(ND);
    ND->setInvalidDecl();
    DeclContext *DC =
        ND->getDeclContext()->getRedeclContext()->getPrimaryContext();
    StoredDeclsMap *Map = DC->getLookupPtr();
    if (!Map)
      return;
    auto Pos = Map->find(ND->getDeclName());
    if (Pos == Map->end() || !llvm::is_contained(Pos->second.getLookupResult(),
                                                 ND))
      return;
    Pos->second.remove(ND);
    if (auto *Prev = dyn_cast_or_null<NamedDecl>(ND->getPreviousDecl()))
      Pos->second.addOrReplaceDecl(Prev);
  }

  static Decl *lastDecl(CXXRecordDecl *RD) {
    Decl *Last = nullptr;
    for (Decl *D : RD->decls())
      Last = D;
    return Last;
  }

  CXXRecordDecl *RD;
  CXXRecordDecl::DefinitionDataSnapshot Saved;
  Decl *LastBefore;
  bool WasInvalid;
  AccessSpecifier SavedAccess;
  SmallVector<Decl *, 4> Added;
};

} // namespace

bool EffectJournal::testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                                   SourceLocation Loc) {
  assert(RD->isBeingDefined() && "members are added to an open class");
  SemaTokenInjection &TI = S.TokenInjection();
  SmallVector<Token, 32> Toks;
  if (!TI.lexTestTokens(Tokens, Loc, Toks))
    return false;
  sema::TokenInjectionHandler *Handler = TI.requireTokenInjectionHandler(Loc);
  if (!Handler)
    return false;
  // The class is not a template: no template-parameter frames.
  InjectionSite Site;
  Site.Context = RD;
  Site.Loc = Loc;
  unsigned Index = record(std::make_unique<AddedMembers>(RD));
  bool OK = Handler->ParseInjectedMemberDeclarations(
      RD, RD->isClass() ? AS_private : AS_public, Site, Toks);
  static_cast<AddedMembers &>(getEntry(Index)).collectAdded();
  return OK;
}
