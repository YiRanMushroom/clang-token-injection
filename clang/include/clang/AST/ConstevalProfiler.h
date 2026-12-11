//===--- ConstevalProfiler.h - Constant-evaluation profiler -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// -fconsteval-profile (recon/spec/behavior.md 19): where the constant
/// evaluations of a translation unit spend their steps (instructions of the
/// bytecode interpreter) and their time, per evaluation and per function.
///
/// Without the flag no profiler is installed: the interpreter dispatches
/// through its plain table and every hook is one null test.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_CONSTEVALPROFILER_H
#define LLVM_CLANG_AST_CONSTEVALPROFILER_H

#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace llvm {
class raw_ostream;
struct TimeTraceProfilerEntry;
} // namespace llvm

namespace clang {
class ASTContext;
class FunctionDecl;

class ConstevalProfiler {
public:
  using Clock = std::chrono::steady_clock;

  /// What an entry of the function tables is.
  enum class EntryKind : uint8_t {
    /// A function run by the interpreter.
    Function,
    /// A builtin: the std::meta and gtl built-ins (17.6) among them.
    Builtin,
    /// A native call (4.4): the time the call took.
    Native,
    /// What a native call runs being compiled and loaded (once).
    NativeLoad,
  };

  explicit ConstevalProfiler(ASTContext &Ctx);
  ~ConstevalProfiler();
  ConstevalProfiler(const ConstevalProfiler &) = delete;
  ConstevalProfiler &operator=(const ConstevalProfiler &) = delete;

  /// The profiler of the translation unit of \p Ctx; null without
  /// -fconsteval-profile.
  static ConstevalProfiler *get(const ASTContext &Ctx);
  /// Makes \p P the profiler of \p Ctx (null: none). Evaluations started
  /// afterwards are profiled.
  static void install(ASTContext &Ctx, ConstevalProfiler *P);

  /// One instruction of the evaluator.
  void countStep() { ++Steps; }

  /// A call of the function \p FD (null: an expression the interpreter runs
  /// as a function, \p Key) starts.
  void enterFunction(const FunctionDecl *FD, const void *Key);
  /// A call of the builtin \p BuiltinID starts.
  void enterBuiltin(unsigned BuiltinID);
  /// A native call of \p FD (Native) or the compiling and loading of what it
  /// runs (NativeLoad) starts.
  void enterNative(EntryKind K, const FunctionDecl *FD);
  /// The call that started last ends.
  void leave();

  /// One evaluation starts: \p What it is ("consteval block", ...) and where.
  /// \p MayInject: what it injects is parsed after it (a consteval block, a
  /// decorator), and counted as its parse time.
  /// \p Own: the compiler starts it on its own (OwnEvaluationScope): a
  /// LabelScope's label is not for it, and it is left out if it ran no step.
  void beginEvaluation(StringRef What, SourceLocation Loc, bool MayInject,
                       bool Own = false);
  void endEvaluation();
  /// An evaluation is running.
  bool inEvaluation() const { return !Active.empty(); }

  /// Tokens injected by the last evaluation that may inject are parsed.
  void beginInjectedParse();
  void endInjectedParse();
  /// Tokens injected by the last evaluation that may inject are put into the
  /// token stream: their parse ends with endSplicedParse(the result), when
  /// the parser has read them.
  unsigned beginSplicedParse();
  void endSplicedParse(unsigned Splice);

  /// The plain-text report (spec 19): the evaluations, then the functions,
  /// each sorted by cost, highest first, cut at \p Limit lines (0: all).
  /// \p Source names the translation unit.
  void writeReport(raw_ostream &OS, StringRef Source, unsigned Limit) const;

  /// An entry of the function tables.
  struct Entry {
    EntryKind Kind;
    std::string Name;
    std::string Location;
    uint64_t Calls = 0;
    uint64_t SelfSteps = 0;
    uint64_t TotalSteps = 0;
    Clock::duration SelfTime{};
    Clock::duration TotalTime{};
    /// Calls of it that have not ended (recursion: the total of the outermost
    /// one only).
    unsigned Active = 0;
  };

  /// One evaluation.
  struct Evaluation {
    std::string What;
    SourceLocation Loc;
    uint64_t Steps = 0;
    Clock::duration Time{};
    Clock::duration ParseTime{};
    /// Nested in how many other evaluations.
    unsigned Depth = 0;
    /// The functions with the most self steps in it: entry, self steps.
    SmallVector<std::pair<unsigned, uint64_t>, 5> Top;
  };

  /// Labels the evaluation that a scope (a static_assert, ...) starts, when
  /// the evaluation itself does not know what it is.
  class LabelScope {
  public:
    LabelScope(const ASTContext &Ctx, StringRef What);
    ~LabelScope();

  private:
    ConstevalProfiler *P;
    StringRef Old;
  };

  /// One evaluation, for its scope; nothing without a profiler.
  class EvaluationScope {
  public:
    /// \p What is computed only when profiling.
    EvaluationScope(const ASTContext &Ctx, llvm::function_ref<std::string()> What,
                    SourceLocation Loc, bool MayInject = false);
    ~EvaluationScope();

  private:
    ConstevalProfiler *P;
  };

  /// An evaluation the compiler starts on its own (folding, the check of a
  /// constexpr function, ...), when no other evaluation is running: its steps
  /// are then those of no evaluation of the language.
  class OwnEvaluationScope {
  public:
    OwnEvaluationScope(ConstevalProfiler *Prof,
                       llvm::function_ref<std::string()> What,
                       SourceLocation Loc);
    ~OwnEvaluationScope();

  private:
    ConstevalProfiler *P = nullptr;
  };

  /// A native call or its compiling and loading, for its scope.
  class NativeScope {
  public:
    NativeScope(const ASTContext &Ctx, EntryKind K, const FunctionDecl *FD);
    ~NativeScope();

  private:
    ConstevalProfiler *P;
  };

  /// The parse of injected tokens, for its scope.
  class InjectedParseScope {
  public:
    explicit InjectedParseScope(const ASTContext &Ctx);
    ~InjectedParseScope();

  private:
    ConstevalProfiler *P;
  };

private:
  unsigned entryFor(EntryKind K, const void *Key,
                    llvm::function_ref<void(Entry &)> Init);
  void enter(unsigned Index);
  std::string location(SourceLocation Loc) const;

  ASTContext &Ctx;
  /// Steps counted so far.
  uint64_t Steps = 0;
  /// -ftime-trace is on: evaluations and calls appear in the trace too.
  bool TimeTrace;
  std::vector<Entry> Entries;
  llvm::DenseMap<std::pair<unsigned, const void *>, unsigned> EntryIndex;
  std::vector<Evaluation> Evaluations;

  struct Call {
    unsigned Entry;
    uint64_t StepsAt;
    uint64_t ChildSteps = 0;
    Clock::time_point TimeAt;
    Clock::duration ChildTime{};
    llvm::TimeTraceProfilerEntry *Trace = nullptr;
  };
  SmallVector<Call, 64> Calls;

  struct ActiveEvaluation {
    unsigned Index;
    uint64_t StepsAt;
    Clock::time_point TimeAt;
    bool MayInject;
    bool Own;
    /// Self steps per entry, of the calls in it.
    llvm::DenseMap<unsigned, uint64_t> Self;
    llvm::TimeTraceProfilerEntry *Trace = nullptr;
  };
  SmallVector<ActiveEvaluation, 4> Active;

  /// The label of the next evaluation (LabelScope).
  StringRef PendingWhat;
  /// The evaluation whose injected tokens are parsed now (an index into
  /// Evaluations, or -1).
  int Injector = -1;
  struct Parse {
    int Target;
    Clock::time_point TimeAt;
  };
  SmallVector<Parse, 4> Parses;
  /// The spliced parses (beginSplicedParse), by number.
  std::vector<Parse> Splices;
  /// The parse target now: the innermost evaluation, or the last injecting
  /// one.
  int parseTarget() const;
};

} // namespace clang

#endif // LLVM_CLANG_AST_CONSTEVALPROFILER_H
