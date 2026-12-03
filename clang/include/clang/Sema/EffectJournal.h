//===--- EffectJournal.h - Undo log of evaluator effects ------ -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The journal of the effects the constant evaluator requests from Sema
// (clang/AST/TokenInjectionSema.h): one frame per language-mandated
// evaluation, committed or undone by the evaluation's Sema call site.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_EFFECTJOURNAL_H
#define LLVM_CLANG_SEMA_EFFECTJOURNAL_H

#include "clang/AST/TokenInjectionSema.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include <memory>

namespace clang {
class Sema;

namespace sema {

/// One applied effect, with what it takes to undo it.
class JournalEntry {
public:
  virtual ~JournalEntry();
  /// Undoes the effect. Entries are undone in reverse order of recording.
  virtual void undo(Sema &S) = 0;
};

/// Implements TokenInjectionSema for the evaluations of one Sema. Frames are
/// opened and closed by sema::EvalProxy, one per language-mandated
/// evaluation; they nest like the proxies.
class EffectJournal final : public TokenInjectionSema {
public:
  explicit EffectJournal(Sema &S);
  ~EffectJournal() override;

  /// Opens the frame of a new evaluation and returns its depth.
  unsigned openFrame();

  /// Closes the innermost frame, of depth \p Depth. If \p Commit, its entries
  /// join the enclosing frame, or become permanent if there is none;
  /// otherwise they are undone in reverse order.
  void closeFrame(unsigned Depth, bool Commit);

  /// Records an effect that has been applied in the innermost frame. Returns
  /// the index of the entry in that frame.
  unsigned record(std::unique_ptr<JournalEntry> E);

  /// The entry \p Index of the innermost frame (to complete an entry that was
  /// recorded before the effect was applied, so that entries of nested
  /// frames that join this one during the effect come after it).
  JournalEntry &getEntry(unsigned Index);

  /// An evaluation frame is open: effects can be recorded.
  bool hasOpenFrame() const { return !Frames.empty(); }

  uint64_t testCount(int64_t Key) override;
  bool testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                      SourceLocation Loc) override;

private:
  using Frame = SmallVector<std::unique_ptr<JournalEntry>, 2>;

  Sema &S;
  SmallVector<Frame, 4> Frames;
  llvm::DenseMap<int64_t, uint64_t> Counters;
};

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_EFFECTJOURNAL_H
