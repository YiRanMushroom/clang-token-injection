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
      : RD(RD), Saved(RD->saveDefinitionData()), LastBefore(lastDecl(RD)) {}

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
    for (Decl *D : llvm::reverse(Added)) {
      // An entry of a nested evaluation may have removed it already.
      if (!RD->containsDecl(D))
        continue;
      if (const FunctionDecl *FD = D->getAsFunction();
          FD && isa<CXXConversionDecl>(FD)) {
        for (auto I = RD->conversion_begin(), E = RD->conversion_end(); I != E;
             ++I) {
          if (I.getDecl() == D) {
            RD->removeConversion(cast<NamedDecl>(D));
            break;
          }
        }
      }
      RD->removeDecl(D);
      // Sema's list of the fields of the class being parsed: at the closing
      // brace, ActOnFields would see the removed field and make the class
      // invalid.
      if (auto *Field = dyn_cast<FieldDecl>(D); Field && S.FieldCollector)
        S.FieldCollector->RemoveFromCurrent(Field);
      // The late-parsed parts of the declaration (a default member
      // initializer, a member function body) may still be parsed at the end
      // of the class; they belong to an invalid declaration that is not a
      // member.
      D->setInvalidDecl();
    }
    RD->restoreDefinitionData(Saved);
  }

private:
  static Decl *lastDecl(CXXRecordDecl *RD) {
    Decl *Last = nullptr;
    for (Decl *D : RD->decls())
      Last = D;
    return Last;
  }

  CXXRecordDecl *RD;
  CXXRecordDecl::DefinitionDataSnapshot Saved;
  Decl *LastBefore;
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
