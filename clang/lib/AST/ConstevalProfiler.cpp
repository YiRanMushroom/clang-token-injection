//===--- ConstevalProfiler.cpp - Constant-evaluation profiler -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// -fconsteval-profile: where the constant evaluations of a translation unit
// spend their steps and time. See ConstevalProfiler.h.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ConstevalProfiler.h"
#include "ByteCode/Context.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/TimeProfiler.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace clang;

ConstevalProfiler::ConstevalProfiler(ASTContext &Ctx)
    : Ctx(Ctx), TimeTrace(llvm::timeTraceProfilerEnabled()) {}

ConstevalProfiler::~ConstevalProfiler() = default;

ConstevalProfiler *ConstevalProfiler::get(const ASTContext &Ctx) {
  return Ctx.getInterpContext().Profiler;
}

void ConstevalProfiler::install(ASTContext &Ctx, ConstevalProfiler *P) {
  Ctx.getInterpContext().Profiler = P;
}

std::string ConstevalProfiler::location(SourceLocation Loc) const {
  if (Loc.isInvalid())
    return "-";
  const SourceManager &SM = Ctx.getSourceManager();
  PresumedLoc PL = SM.getPresumedLoc(SM.getFileLoc(Loc));
  if (PL.isInvalid())
    return "-";
  return (Twine(PL.getFilename()) + ":" + Twine(PL.getLine()) + ":" +
          Twine(PL.getColumn()))
      .str();
}

unsigned ConstevalProfiler::entryFor(EntryKind K, const void *Key,
                                     llvm::function_ref<void(Entry &)> Init) {
  auto [It, New] = EntryIndex.try_emplace({unsigned(K), Key}, Entries.size());
  if (New) {
    Entries.push_back(Entry{K, {}, {}});
    Init(Entries.back());
  }
  return It->second;
}

void ConstevalProfiler::enter(unsigned Index) {
  Entry &E = Entries[Index];
  ++E.Calls;
  ++E.Active;
  Call C;
  C.Entry = Index;
  C.StepsAt = Steps;
  if (TimeTrace)
    C.Trace = llvm::timeTraceProfilerBegin(E.Name, E.Location);
  C.TimeAt = Clock::now();
  Calls.push_back(C);
}

void ConstevalProfiler::enterFunction(const FunctionDecl *FD, const void *Key) {
  const void *K = FD ? static_cast<const void *>(FD->getCanonicalDecl()) : Key;
  enter(entryFor(EntryKind::Function, K, [&](Entry &E) {
    if (!FD) {
      E.Name = "<expression>";
      return;
    }
    // An instantiation by its full name.
    llvm::raw_string_ostream OS(E.Name);
    FD->getNameForDiagnostic(OS, Ctx.getPrintingPolicy(), /*Qualified=*/true);
    E.Location = location(FD->getLocation());
  }));
}

void ConstevalProfiler::enterBuiltin(unsigned BuiltinID) {
  enter(entryFor(EntryKind::Builtin,
                 reinterpret_cast<const void *>(uintptr_t(BuiltinID)),
                 [&](Entry &E) {
                   E.Name = std::string(Ctx.BuiltinInfo.getName(BuiltinID));
                   E.Location = "-";
                 }));
}

void ConstevalProfiler::enterNative(EntryKind K, const FunctionDecl *FD) {
  enter(entryFor(K, FD->getCanonicalDecl(), [&](Entry &E) {
    llvm::raw_string_ostream OS(E.Name);
    FD->getNameForDiagnostic(OS, Ctx.getPrintingPolicy(), /*Qualified=*/true);
    E.Location = location(FD->getLocation());
  }));
}

void ConstevalProfiler::leave() {
  assert(!Calls.empty() && "leave without enter");
  Clock::time_point Now = Clock::now();
  Call C = Calls.pop_back_val();
  if (C.Trace)
    llvm::timeTraceProfilerEnd(C.Trace);
  Entry &E = Entries[C.Entry];
  uint64_t Total = Steps - C.StepsAt;
  Clock::duration Time = Now - C.TimeAt;
  uint64_t Self = Total - C.ChildSteps;
  E.SelfSteps += Self;
  E.SelfTime += Time - C.ChildTime;
  if (--E.Active == 0) {
    E.TotalSteps += Total;
    E.TotalTime += Time;
  }
  if (!Calls.empty()) {
    Calls.back().ChildSteps += Total;
    Calls.back().ChildTime += Time;
  }
  if (!Active.empty() && Self)
    Active.back().Self[C.Entry] += Self;
}

void ConstevalProfiler::beginEvaluation(StringRef What, SourceLocation Loc,
                                        bool MayInject, bool Own) {
  Evaluation Ev;
  if (!Own && !PendingWhat.empty()) {
    What = PendingWhat;
    PendingWhat = {};
  }
  Ev.What = What.str();
  Ev.Loc = Loc;
  Ev.Depth = Active.size();
  Evaluations.push_back(std::move(Ev));
  ActiveEvaluation A;
  A.Index = unsigned(Evaluations.size() - 1);
  A.StepsAt = Steps;
  A.MayInject = MayInject;
  A.Own = Own;
  if (TimeTrace)
    A.Trace =
        llvm::timeTraceProfilerBegin(Evaluations.back().What, location(Loc));
  A.TimeAt = Clock::now();
  Active.push_back(std::move(A));
}

void ConstevalProfiler::endEvaluation() {
  assert(!Active.empty() && "endEvaluation without beginEvaluation");
  Clock::time_point Now = Clock::now();
  ActiveEvaluation A = Active.pop_back_val();
  if (A.Trace)
    llvm::timeTraceProfilerEnd(A.Trace);
  Evaluation &Ev = Evaluations[A.Index];
  Ev.Steps = Steps - A.StepsAt;
  Ev.Time = Now - A.TimeAt;
  // Folding that interpreted nothing is no cost of the program's.
  if (A.Own && Ev.Steps == 0 && A.Index + 1 == Evaluations.size() &&
      Ev.ParseTime == Clock::duration::zero()) {
    Evaluations.pop_back();
    return;
  }
  // The five functions with the most self steps.
  SmallVector<std::pair<unsigned, uint64_t>, 16> Top(A.Self.begin(),
                                                     A.Self.end());
  llvm::sort(Top, [](const auto &L, const auto &R) {
    return L.second != R.second ? L.second > R.second : L.first < R.first;
  });
  if (Top.size() > 5)
    Top.resize(5);
  Ev.Top.assign(Top.begin(), Top.end());
  // The enclosing evaluation includes this one.
  if (!Active.empty())
    for (const auto &[Index, Self] : A.Self)
      Active.back().Self[Index] += Self;
  if (A.MayInject)
    Injector = A.Index;
}

int ConstevalProfiler::parseTarget() const {
  // A parse during an evaluation (a metafunction parsing what it is given)
  // is part of it; otherwise it is what the last injecting evaluation
  // injected.
  return Active.empty() ? Injector : int(Active.back().Index);
}

void ConstevalProfiler::beginInjectedParse() {
  Parses.push_back({parseTarget(), Clock::now()});
}

unsigned ConstevalProfiler::beginSplicedParse() {
  Splices.push_back({parseTarget(), Clock::now()});
  return Splices.size() - 1;
}

void ConstevalProfiler::endSplicedParse(unsigned Splice) {
  const Parse &P = Splices[Splice];
  if (P.Target >= 0)
    Evaluations[P.Target].ParseTime += Clock::now() - P.TimeAt;
}

void ConstevalProfiler::endInjectedParse() {
  assert(!Parses.empty() && "endInjectedParse without beginInjectedParse");
  Parse P = Parses.pop_back_val();
  if (P.Target >= 0)
    Evaluations[P.Target].ParseTime += Clock::now() - P.TimeAt;
  // Evaluations of the injected code do not own what follows it.
  Injector = P.Target;
}

//===----------------------------------------------------------------------===//
// Scopes
//===----------------------------------------------------------------------===//

ConstevalProfiler::LabelScope::LabelScope(const ASTContext &Ctx, StringRef What)
    : P(get(Ctx)) {
  if (P) {
    Old = P->PendingWhat;
    P->PendingWhat = What;
  }
}

ConstevalProfiler::LabelScope::~LabelScope() {
  if (P)
    P->PendingWhat = Old;
}

ConstevalProfiler::EvaluationScope::EvaluationScope(
    const ASTContext &Ctx, llvm::function_ref<std::string()> What,
    SourceLocation Loc, bool MayInject)
    : P(get(Ctx)) {
  if (P)
    P->beginEvaluation(What(), Loc, MayInject);
}

ConstevalProfiler::EvaluationScope::~EvaluationScope() {
  if (P)
    P->endEvaluation();
}

ConstevalProfiler::OwnEvaluationScope::OwnEvaluationScope(
    ConstevalProfiler *Prof, llvm::function_ref<std::string()> What,
    SourceLocation Loc) {
  if (Prof && !Prof->inEvaluation()) {
    P = Prof;
    P->beginEvaluation(What(), Loc, /*MayInject=*/false, /*Own=*/true);
  }
}

ConstevalProfiler::OwnEvaluationScope::~OwnEvaluationScope() {
  if (P)
    P->endEvaluation();
}

ConstevalProfiler::NativeScope::NativeScope(const ASTContext &Ctx, EntryKind K,
                                            const FunctionDecl *FD)
    : P(get(Ctx)) {
  if (P)
    P->enterNative(K, FD);
}

ConstevalProfiler::NativeScope::~NativeScope() {
  if (P)
    P->leave();
}

ConstevalProfiler::InjectedParseScope::InjectedParseScope(const ASTContext &Ctx)
    : P(get(Ctx)) {
  if (P)
    P->beginInjectedParse();
}

ConstevalProfiler::InjectedParseScope::~InjectedParseScope() {
  if (P)
    P->endInjectedParse();
}

//===----------------------------------------------------------------------===//
// The report
//===----------------------------------------------------------------------===//

namespace {
using Duration = ConstevalProfiler::Clock::duration;

double ms(Duration D) {
  return std::chrono::duration<double, std::milli>(D).count();
}

/// A table: right-aligned numeric columns, then left-aligned text columns
/// (padded to at most MaxTextWidth; the last one not padded).
class Table {
public:
  Table(std::vector<std::string> Header, unsigned NumNumeric)
      : NumNumeric(NumNumeric) {
    Rows.push_back(std::move(Header));
  }
  void add(std::vector<std::string> Row) { Rows.push_back(std::move(Row)); }
  /// A line under the last row, starting at the first text column.
  void note(std::string Text) { Notes[Rows.size() - 1] = std::move(Text); }

  void print(raw_ostream &OS) const {
    std::vector<size_t> W(Rows[0].size(), 0);
    for (const auto &R : Rows)
      for (size_t I = 0; I != R.size(); ++I)
        W[I] = std::max(W[I], R[I].size());
    for (size_t I = NumNumeric; I < W.size(); ++I)
      W[I] = std::min(W[I], MaxTextWidth);
    size_t TextStart = 0;
    for (unsigned I = 0; I != NumNumeric; ++I)
      TextStart += W[I] + 2;
    for (size_t RI = 0; RI != Rows.size(); ++RI) {
      const auto &R = Rows[RI];
      for (size_t I = 0; I + 1 < R.size(); ++I)
        OS << (I < NumNumeric ? llvm::right_justify(R[I], W[I])
                              : llvm::left_justify(R[I], W[I]))
           << "  ";
      OS << R.back() << "\n";
      auto N = Notes.find(RI);
      if (N != Notes.end())
        OS.indent(TextStart) << N->second << "\n";
    }
  }

private:
  std::vector<std::vector<std::string>> Rows;
  llvm::DenseMap<size_t, std::string> Notes;
  unsigned NumNumeric;
  static constexpr size_t MaxTextWidth = 40;
};

std::string num(uint64_t N) { return std::to_string(N); }
std::string msText(Duration D) {
  std::string S;
  llvm::raw_string_ostream(S) << llvm::format("%.3f", ms(D));
  return S;
}

/// The heading of a table of \p Shown of \p Total rows.
void heading(raw_ostream &OS, StringRef Title, size_t Shown, size_t Total) {
  OS << "\n" << Title << " (" << Total;
  if (Shown != Total)
    OS << ", " << Shown << " shown";
  OS << ")\n";
}

void more(raw_ostream &OS, size_t Shown, size_t Total) {
  if (Shown != Total)
    OS << "... " << (Total - Shown)
       << " more (-fconsteval-profile-limit=0 shows all)\n";
}
} // namespace

using Entry = ConstevalProfiler::Entry;
using EntryKind = ConstevalProfiler::EntryKind;
using Evaluation = ConstevalProfiler::Evaluation;

/// The number of rows of \p N shown: at most \p Limit, all if it is zero.
static size_t shownRows(size_t N, unsigned Limit) {
  return Limit ? std::min<size_t>(N, Limit) : N;
}

/// The evaluations, by steps, each with its functions of most self steps.
static void
writeEvaluations(raw_ostream &OS, ArrayRef<Evaluation> Evaluations,
                 ArrayRef<Entry> Entries, unsigned Limit,
                 llvm::function_ref<std::string(SourceLocation)> Location) {
  std::vector<unsigned> Order(Evaluations.size());
  for (unsigned I = 0; I != Order.size(); ++I)
    Order[I] = I;
  llvm::stable_sort(Order, [&](unsigned L, unsigned R) {
    const Evaluation &A = Evaluations[L], &B = Evaluations[R];
    return A.Steps != B.Steps ? A.Steps > B.Steps : A.Time > B.Time;
  });
  size_t Shown = shownRows(Order.size(), Limit);
  heading(OS, "Evaluations, by steps", Shown, Order.size());
  Table T({"steps", "ms", "parse ms", "evaluation", "location"}, 3);
  for (size_t I = 0; I != Shown; ++I) {
    const Evaluation &Ev = Evaluations[Order[I]];
    T.add({num(Ev.Steps), msText(Ev.Time), msText(Ev.ParseTime), Ev.What,
           Location(Ev.Loc)});
    if (!Ev.Top.empty()) {
      std::string Top = "top:";
      for (const auto &[Index, Self] : Ev.Top)
        Top += " " + Entries[Index].Name + " " + num(Self) + ";";
      Top.pop_back();
      T.note(std::move(Top));
    }
  }
  T.print(OS);
  more(OS, Shown, Order.size());
}

/// The functions the interpreter runs, \p Functions of \p Entries, by self
/// steps.
static void writeFunctions(raw_ostream &OS, ArrayRef<Entry> Entries,
                           std::vector<unsigned> Functions, unsigned Limit) {
  llvm::stable_sort(Functions, [&](unsigned L, unsigned R) {
    const Entry &A = Entries[L], &B = Entries[R];
    return A.SelfSteps != B.SelfSteps ? A.SelfSteps > B.SelfSteps
                                      : A.SelfTime > B.SelfTime;
  });
  size_t Shown = shownRows(Functions.size(), Limit);
  heading(OS, "Functions, by self steps", Shown, Functions.size());
  Table T({"calls", "self steps", "total steps", "self ms", "total ms",
           "function", "location"},
          5);
  for (size_t I = 0; I != Shown; ++I) {
    const Entry &E = Entries[Functions[I]];
    T.add({num(E.Calls), num(E.SelfSteps), num(E.TotalSteps),
           msText(E.SelfTime), msText(E.TotalTime), E.Name, E.Location});
  }
  T.print(OS);
  more(OS, Shown, Functions.size());
}

/// Builtins (reflection) and native calls, \p Others of \p Entries, by time:
/// they take no steps.
static void writeOtherCalls(raw_ostream &OS, ArrayRef<Entry> Entries,
                            std::vector<unsigned> Others, unsigned Limit) {
  llvm::stable_sort(Others, [&](unsigned L, unsigned R) {
    return Entries[L].SelfTime > Entries[R].SelfTime;
  });
  size_t Shown = shownRows(Others.size(), Limit);
  heading(OS, "Built-in and native calls, by time", Shown, Others.size());
  Table T({"calls", "self ms", "total ms", "kind", "function", "location"}, 3);
  for (size_t I = 0; I != Shown; ++I) {
    const Entry &E = Entries[Others[I]];
    StringRef Kind = E.Kind == EntryKind::Builtin  ? "builtin"
                     : E.Kind == EntryKind::Native ? "native call"
                                                   : "native load";
    T.add({num(E.Calls), msText(E.SelfTime), msText(E.TotalTime), Kind.str(),
           E.Name, E.Location});
  }
  T.print(OS);
  more(OS, Shown, Others.size());
}

void ConstevalProfiler::writeReport(raw_ostream &OS, StringRef Source,
                                    unsigned Limit) const {
  // Totals: of the outermost evaluations.
  Duration EvalTime{}, ParseTime{};
  for (const Evaluation &Ev : Evaluations)
    if (Ev.Depth == 0) {
      EvalTime += Ev.Time;
      ParseTime += Ev.ParseTime;
    }
  OS << "Constant evaluation profile of " << Source << "\n";
  OS << "steps: " << Steps << ", evaluations: " << Evaluations.size()
     << ", evaluation time: " << msText(EvalTime)
     << " ms, parsing injected code: " << msText(ParseTime) << " ms\n";

  writeEvaluations(OS, Evaluations, Entries, Limit,
                   [&](SourceLocation Loc) { return location(Loc); });
  std::vector<unsigned> Functions, Others;
  for (unsigned I = 0; I != Entries.size(); ++I)
    (Entries[I].Kind == EntryKind::Function ? Functions : Others).push_back(I);
  writeFunctions(OS, Entries, std::move(Functions), Limit);
  writeOtherCalls(OS, Entries, std::move(Others), Limit);
}
