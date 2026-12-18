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
#include "clang/Sema/DiagnosticCheckpoint.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include <deque>
#include <memory>

namespace clang {
class ASTContext;
class ConstevalBlockDecl;
class CXX26AnnotationAttr;
class FunctionDecl;
class Decl;
class DeclaratorDecl;
class Sema;
class TokenSequence;

namespace sema {

/// One applied effect, with what it takes to undo it.
class JournalEntry {
public:
  virtual ~JournalEntry();
  /// Undoes the effect. Entries are undone in reverse order of recording.
  virtual void undo(Sema &S) = 0;
  /// The outermost evaluation has committed: an effect held until then (one
  /// outside the compiler, which cannot be undone) takes place.
  virtual void commit(Sema &S) {}
};

/// A token sequence queued by queue_injection (TokenInjectionSema), which the
/// parser takes after the evaluation of its consteval block.
struct PendingInjection {
  /// The evaluation that queued it: a consteval block or a decorator run.
  InjectionSource Source;
  /// The namespace or class to inject into, or null: where the block is.
  Decl *Target;
  const TokenSequence *Seq;
  /// Where the tokens are located (spec 0.3a): the block that queued them
  /// (that of a macro call stands at the call), else the call.
  SourceRange Site;
  /// The call of queue_injection (or try_queue): who queued them, for
  /// -fdump-lang-class-final.
  SourceRange Call;
  /// Identifies the entry for the undo of its effect.
  uint64_t Serial;
};

/// Implements TokenInjectionSema for the evaluations of one Sema. Frames are
/// opened and closed by sema::EvalProxy, one per language-mandated
/// evaluation; they nest like the proxies.
class EffectJournal final : public TokenInjectionSema {
public:
  explicit EffectJournal(Sema &S);
  ~EffectJournal() override;

  /// Opens the frame of a new evaluation and returns its depth. The frame
  /// holds the diagnostics reported while it is open (a DiagnosticCheckpoint).
  unsigned openFrame();

  /// Closes the innermost frame, of depth \p Depth. If \p Commit, its
  /// diagnostics are released (to the enclosing frame, if any) and its
  /// entries join the enclosing frame, or become permanent if there is none.
  /// Otherwise its entries are undone in reverse order; then, if it had
  /// entries and Sema is in a SFINAE context, its diagnostics are dropped
  /// with the error state they caused (a speculative parse that failed
  /// leaves nothing), else they are released.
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

  unsigned openNestedFrame() override {
    assert(hasOpenFrame() && "a nested evaluation runs inside an open frame");
    return openFrame();
  }
  void closeNestedFrame(unsigned Depth, bool Commit) override {
    closeFrame(Depth, Commit);
  }

  void queueInjection(InjectionSource Source, Decl *Target,
                      const TokenSequence *Seq, SourceRange Site) override;

  void queueAtRuntime(InjectionSource Source, Decl *Namespace,
                      const TokenSequence *Seq, SourceRange Site,
                      bool AllowDuplicates) override;
  void queueMetaFunction(InjectionSource Source, Decl *Entity,
                         const FunctionDecl *Fn, SourceRange Site) override;

  /// The class \p Replaced is replaced: the at_runtime entries queued by its
  /// members (their decorators, blocks inside it) are dropped
  /// (recon/spec/behavior.md 14).
  void dropAtRuntimeOfMembers(const Decl *Replaced);

  /// What at_runtime queued since the last call and stays, in the order of
  /// the calls, without the duplicates it refused. They are forgotten.
  SmallVector<PendingInjection, 2> takeAtRuntime();

  /// The token sequences that the evaluation of \p Block queued and that
  /// stay (the evaluation counted as a success), in the order of the calls.
  /// They are forgotten: each is parsed once.
  SmallVector<PendingInjection, 2> takePendingInjections(InjectionSource Source);
  SmallVector<PendingInjection, 2>
  takePendingInjections(const ConstevalBlockDecl *Block) {
    InjectionSource Source;
    Source.Block = Block;
    return takePendingInjections(Source);
  }

  /// Drops the pending entry \p Serial, if it was not taken (the undo of
  /// queueInjection and queueAtRuntime).
  void dropPendingInjection(uint64_t Serial);

  bool annotate(Decl *Entity, ReflectionValue Value, bool AllowDuplicates,
                SourceRange Site) override;
  bool removeAnnotation(const Decl *Owner, CXX26AnnotationAttr *A) override;
  /// Whether the annotations \p A and \p B have the same type and value (an
  /// annotation is added once unless duplicates are allowed).
  static bool sameAnnotation(ASTContext &C, const CXX26AnnotationAttr *A,
                             const CXX26AnnotationAttr *B);
  bool setBody(const FunctionDecl *FD, const TokenSequence *Body,
               SourceRange Site) override;
  bool nativeDecorate(bool Implementation, Decl *D, StringRef Name,
                      SourceRange Site) override;
  bool nativeCall(const FunctionDecl *FD, StringRef In, std::string &Out,
                  SourceLocation Loc, InjectionSource Source,
                  const FunctionDecl *Caller) override;
  const FunctionDecl *nativeCallCaller() const override;
  QualType nativeTypeNamed(StringRef Name) override;
  uint64_t nativeHandle(const APValue &Reflection, bool ForNextCall) override;
  bool nativeReflection(uint64_t Handle, APValue &Reflection) override;
  bool nativeLookup(const APValue &Scope, StringRef Name,
                    const TokenSequence *Tokens, SourceLocation Loc,
                    APValue &Result, std::string &Error) override;
  void nativeDependsOn(StringRef Path) override;
  void nativeRequestPolicy(unsigned Policy, SourceLocation Loc) override;
  /// Records the value of __COUNTER__, given back when undone (a trial).
  void recordCounter();
  const Module *findImportedModule(StringRef Name) override;
  ModuleExportResult addModuleExport(Decl *D, SourceRange Site) override;
  ModuleExportResult addModuleReexport(const Module *M,
                                       SourceRange Site) override;
  bool setInitializer(const DeclaratorDecl *D, const TokenSequence *Init,
                      SourceRange Site) override;
  AddBaseResult addBase(CXXRecordDecl *RD, QualType Base,
                        AccessSpecifier Access, bool Virtual,
                        const TokenSequence *Init, SourceRange Site,
                        ArrayRef<EvaluationCall> Calls,
                        unsigned &Index) override;

  std::optional<int64_t> macroCallQuery(int64_t Op) override;

  /// Asks the parser (TokenInjectionHandler::IsWellFormed), then undoes
  /// what the parse did: the declarations it added (an entry recorded
  /// before the parse) and the effects of the evaluations it caused.
  std::optional<bool> isWellFormed(InjectionSource Source,
                                   const TokenSequence *Seq,
                                   SourceRange Site) override;

  /// try_queue_injection (spec 2.8): one session of the parser's trials.
  /// An accepted item's declarations stay as context for the next items;
  /// a failing item is undone alone. At the end everything the trials did
  /// is undone and the accepted items are queued. An accepted item that
  /// leaves a construct open (a prefix) would be continued by the next: from
  /// then on each item is checked with isWellFormed and queued at once.
  bool beginTryQueue(InjectionSource Source, SourceRange Site) override;
  std::optional<bool> tryQueueItem(InjectionSource Source,
                                   const TokenSequence *Seq,
                                   SourceRange Site) override;
  void endTryQueue() override;

  SourceLocation getPreprocessorPoint(SourceLocation EvalLoc) override;
  unsigned getPreprocessorCounter() override;
  const TokenSequence *preprocess(const ReflectedPreprocessorPart *Defs,
                                  const ReflectedPreprocessorPart *TU,
                                  const ReflectedPreprocessorPart *Place,
                                  const TokenSequence *In, SourceLocation Loc,
                                  std::string &Error) override;

  TokenInjectionDump *getInjectionDump() override;
  TokenInjectionDump *getClassFinalDump() override;

  const ReflectedPreprocessorPart *
  currentInput(InjectionSource Source) override;
  const ReflectedPreprocessorPart *inputPlace(unsigned Session,
                                             unsigned Offset) override;
  InputRead inputToken(unsigned Session, unsigned Offset, Token &Tok) override;
  const TokenSequence *unparsedDefaultArgument(const ParmVarDecl *P) override;
  void queueResumeAt(InjectionSource Source, unsigned Session, unsigned Offset,
                     SourceRange Site) override;
  /// queue_resume_at (spec 2.9): the last call of each evaluation.
  struct PendingResume {
    InjectionSource Source;
    unsigned Session, Offset;
    uint64_t Serial;
  };
  SmallVector<PendingResume, 1> Resumes;
  /// What queue_resume_at queued for \p Block that stays: the session and
  /// the number of tokens to remove. Forgotten.
  std::optional<std::pair<unsigned, unsigned>>
  takeResume(const ConstevalBlockDecl *Block);

  uint64_t testCount(int64_t Key) override;
  bool testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                      SourceLocation Loc) override;

private:
  struct Frame {
    explicit Frame(DiagnosticsEngine &Diags) : Diagnostics(Diags) {}
    SmallVector<std::unique_ptr<JournalEntry>, 2> Entries;
    DiagnosticCheckpoint Diagnostics;
  };

  Sema &S;
  /// A deque: the open checkpoints must not move.
  std::deque<Frame> Frames;
  llvm::DenseMap<int64_t, uint64_t> Counters;
  SmallVector<PendingInjection, 4> Pending;
  llvm::DenseMap<std::pair<unsigned, unsigned>,
                 const ReflectedPreprocessorPart *>
      InputPlaces;

  /// The place where the evaluation of \p Source queues what it injects,
  /// and what it queued there so far.
  DeclContext *injectionPlace(InjectionSource Source,
                              SmallVectorImpl<PendingInjection> &Before);
  /// Records the entry that undoes what a parse at \p Place declares, before
  /// the parse; collectAddedAt completes it after the parse.
  unsigned recordAddedAt(DeclContext *Place, SourceLocation Loc);
  void collectAddedAt(DeclContext *Place, unsigned Index);
  /// Undoes the entries of the innermost frame down to \p Mark.
  void undoTo(size_t Mark);

  struct TryQueueSession {
    InjectionSource Source;
    DeclContext *Place;
    size_t Outer;
    bool Fast;
    bool BeforeBad;
    SmallVector<std::pair<const TokenSequence *, SourceRange>, 8> Accepted;
  };
  SmallVector<TryQueueSession, 1> TryQueues;
  /// Ends the parser's session of \p T and queues what it accepted.
  void finishFastSession(TryQueueSession &T);
  /// at_runtime entries (Target: the namespace; Source unused), and whether
  /// each allows duplicates.
  SmallVector<std::pair<PendingInjection, bool>, 4> AtRuntime;
  /// What queue_meta_function queued, applied when the injections of its
  /// evaluation are taken (takePendingInjections).
  struct PendingMetaFunction {
    InjectionSource Source;
    Decl *Entity;
    const FunctionDecl *Fn;
    SourceRange Site;
    uint64_t Serial;
  };
  SmallVector<PendingMetaFunction, 2> MetaFunctions;
  /// The at_runtime sequences taken so far (for the duplicate check).
  SmallVector<const TokenSequence *, 4> AtRuntimeTaken;
  uint64_t NextSerial = 0;
};

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_EFFECTJOURNAL_H
