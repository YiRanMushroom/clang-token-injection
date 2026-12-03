//===- unittests/Sema/DiagnosticCheckpointTest.cpp ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/DiagnosticCheckpoint.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "gtest/gtest.h"
#include <string>
#include <vector>

using namespace clang;

namespace {

/// Records "<level>: <message>" for each diagnostic it receives.
class Recorder : public DiagnosticConsumer {
public:
  std::vector<std::string> &Out;
  explicit Recorder(std::vector<std::string> &Out) : Out(Out) {}
  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    DiagnosticConsumer::HandleDiagnostic(Level, Info);
    SmallString<64> Msg;
    Info.FormatDiagnostic(Msg);
    const char *L = Level == DiagnosticsEngine::Error     ? "error"
                    : Level == DiagnosticsEngine::Warning ? "warning"
                    : Level == DiagnosticsEngine::Note    ? "note"
                                                          : "other";
    Out.push_back(std::string(L) + ": " + std::string(Msg));
  }
};

class DiagnosticCheckpointTest : public ::testing::Test {
protected:
  std::vector<std::string> Out;
  DiagnosticOptions DiagOpts;
  DiagnosticsEngine Diags{DiagnosticIDs::create(), DiagOpts,
                          new Recorder(Out)};

  void error(StringRef Triple) {
    Diags.Report(diag::err_target_unknown_triple) << Triple;
  }
  void warning(StringRef Text) {
    Diags.Report(diag::warn_apinotes_message) << Text;
  }
  void note(StringRef Text) { Diags.Report(diag::note_apinotes_message) << Text; }
};

TEST_F(DiagnosticCheckpointTest, HoldAndRelease) {
  warning("before");
  {
    DiagnosticCheckpoint CP(Diags);
    error("a");
    note("on a");
    warning("w");
    EXPECT_EQ(Out.size(), 1u);
    EXPECT_EQ(CP.held().size(), 3u);
    EXPECT_TRUE(CP.hasError());
    EXPECT_EQ(CP.errorText(), "unknown target triple 'a'");
    // Counted when reported.
    EXPECT_TRUE(Diags.hasErrorOccurred());
    CP.release();
    EXPECT_FALSE(CP.isOpen());
  }
  std::vector<std::string> Want = {"warning: before",
                                   "error: unknown target triple 'a'",
                                   "note: on a", "warning: w"};
  EXPECT_EQ(Out, Want);
  EXPECT_EQ(Diags.getNumErrors(), 1u);
  EXPECT_EQ(Diags.getNumWarnings(), 2u);
  // The consumer is the original one again.
  error("after");
  EXPECT_EQ(Out.back(), "error: unknown target triple 'after'");
  EXPECT_EQ(Diags.getNumErrors(), 2u);
}

TEST_F(DiagnosticCheckpointTest, Drop) {
  warning("before");
  {
    DiagnosticErrorTrap Trap(Diags);
    DiagnosticCheckpoint CP(Diags);
    error("a");
    warning("w");
    EXPECT_TRUE(Trap.hasErrorOccurred());
    CP.drop();
    EXPECT_FALSE(Trap.hasErrorOccurred());
  }
  EXPECT_EQ(Out, std::vector<std::string>{"warning: before"});
  EXPECT_FALSE(Diags.hasErrorOccurred());
  EXPECT_FALSE(Diags.hasUncompilableErrorOccurred());
  EXPECT_EQ(Diags.getNumErrors(), 0u);
  EXPECT_EQ(Diags.getNumWarnings(), 1u);
}

TEST_F(DiagnosticCheckpointTest, DestructorReleases) {
  {
    DiagnosticCheckpoint CP(Diags);
    warning("w");
    EXPECT_FALSE(CP.hasError());
    EXPECT_EQ(CP.errorText(), "");
  }
  EXPECT_EQ(Out, std::vector<std::string>{"warning: w"});
  EXPECT_EQ(Diags.getNumWarnings(), 1u);
}

TEST_F(DiagnosticCheckpointTest, NestedReleaseThenOuterDrop) {
  DiagnosticCheckpoint Outer(Diags);
  error("outer");
  {
    DiagnosticCheckpoint Inner(Diags);
    error("inner");
    EXPECT_EQ(Inner.held().size(), 1u);
    Inner.release();
  }
  // What the inner checkpoint released is held by the outer one.
  EXPECT_TRUE(Out.empty());
  EXPECT_EQ(Outer.held().size(), 2u);
  EXPECT_EQ(Outer.errorText(),
            "unknown target triple 'outer'\nunknown target triple 'inner'");
  Outer.drop();
  EXPECT_TRUE(Out.empty());
  EXPECT_FALSE(Diags.hasErrorOccurred());
  EXPECT_EQ(Diags.getNumErrors(), 0u);
}

TEST_F(DiagnosticCheckpointTest, NestedDropThenOuterRelease) {
  {
    DiagnosticCheckpoint Outer(Diags);
    error("outer");
    {
      DiagnosticCheckpoint Inner(Diags);
      error("inner");
      Inner.drop();
    }
    // The inner drop restores the state at the inner checkpoint: the outer
    // error still counts.
    EXPECT_TRUE(Diags.hasErrorOccurred());
    EXPECT_EQ(Diags.getNumErrors(), 1u);
    Outer.release();
  }
  EXPECT_EQ(Out,
            std::vector<std::string>{"error: unknown target triple 'outer'"});
  EXPECT_EQ(Diags.getNumErrors(), 1u);
}

TEST_F(DiagnosticCheckpointTest, IgnoredDiagnosticsAreNotHeld) {
  Diags.setSeverity(diag::warn_apinotes_message, diag::Severity::Ignored,
                    SourceLocation());
  DiagnosticCheckpoint CP(Diags);
  warning("ignored");
  note("follows an ignored warning");
  EXPECT_TRUE(CP.held().empty());
  CP.release();
  EXPECT_TRUE(Out.empty());
}

} // namespace
