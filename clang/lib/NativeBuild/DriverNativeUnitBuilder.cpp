//===--- DriverNativeUnitBuilder.cpp - Native units through the driver ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The NativeUnitBuilder of clang's programs: the driver library makes the
// commands of a native build in this process; they run as processes.
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticDriver.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/Job.h"
#include "clang/Driver/ToolChain.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Frontend/SerializedDiagnosticReader.h"
#include "clang/Frontend/SerializedDiagnostics.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "clang/Sema/NativeUnitBuilder.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include <memory>
#include <optional>

using namespace clang;

volatile int clang::ClangNativeBuildAnchorSource = 0;

namespace {

/// The driver's diagnostics, as the clang program writes them; notes a
/// command that could not be started.
class Printer : public TextDiagnosticPrinter {
public:
  using TextDiagnosticPrinter::TextDiagnosticPrinter;
  bool NotStarted = false;
  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    NotStarted |= Info.getID() == diag::err_drv_command_failure;
    TextDiagnosticPrinter::HandleDiagnostic(Level, Info);
  }
};

/// A driver run: the compilation of a command line, the driver's
/// diagnostics written to Text. Set up as clang_main (tools/driver/driver.cpp)
/// sets up a run of the same program: a target and driver mode in the
/// program's name (x86_64-w64-mingw32-clang++) apply.
struct DriverRun {
  std::string Text;
  llvm::raw_string_ostream OS{Text};
  std::vector<std::string> Words;
  std::vector<const char *> Argv;
  std::unique_ptr<DiagnosticOptions> DiagOpts;
  Printer *P;
  std::unique_ptr<DiagnosticsEngine> Diags;
  std::unique_ptr<driver::Driver> D;
  std::unique_ptr<driver::Compilation> C;

  DriverRun(llvm::StringRef Driver, llvm::ArrayRef<std::string> Args) {
    driver::ParsedClangName TargetAndMode =
        driver::ToolChain::getTargetAndModeFromProgramName(Driver);
    Words.push_back(Driver.str());
    // Before the arguments, which may override them.
    if (TargetAndMode.TargetIsValid) {
      Words.push_back("-target");
      Words.push_back(TargetAndMode.TargetPrefix);
    }
    if (TargetAndMode.DriverMode)
      Words.push_back(TargetAndMode.DriverMode);
    llvm::append_range(Words, Args);
    for (const std::string &W : Words)
      Argv.push_back(W.c_str());
    DiagOpts = CreateAndPopulateDiagOpts(Argv);
    // The driver's own diagnostics use no suppression mappings (clang_main).
    DiagOpts->DiagnosticSuppressionMappingsFile.clear();
    P = new Printer(OS, *DiagOpts);
    // A driver named cl reports as clang-cl, not as MSVC (clang_main).
    llvm::StringRef Prefix = llvm::sys::path::stem(Driver);
    P->setPrefix(Prefix.equals_insensitive("cl") ? "clang-cl" : Prefix.str());
    Diags = std::make_unique<DiagnosticsEngine>(DiagnosticIDs::create(),
                                                *DiagOpts, P);
    D = std::make_unique<driver::Driver>(Driver,
                                         llvm::sys::getDefaultTargetTriple(),
                                         *Diags, "clang LLVM compiler");
    D->setTargetAndMode(TargetAndMode);
    C.reset(D->BuildCompilation(Argv));
  }

  bool failed() const {
    return !C || C->containsError() || Diags->hasErrorOccurred();
  }
};

void trimEnd(std::string &S) {
  while (!S.empty() && llvm::isSpace(S.back()))
    S.pop_back();
}

/// The first error in a serialized diagnostics file.
class FirstError : public serialized_diags::SerializedDiagnosticReader {
public:
  std::string File;
  unsigned Line = 0;

protected:
  llvm::DenseMap<unsigned, std::string> Files;

  std::error_code visitFilenameRecord(unsigned ID, unsigned, unsigned,
                                      llvm::StringRef Name) override {
    Files[ID] = Name.str();
    return {};
  }
  std::error_code visitDiagnosticRecord(unsigned Severity,
                                        const serialized_diags::Location &L,
                                        unsigned, unsigned,
                                        llvm::StringRef) override {
    if (!Line && (Severity == serialized_diags::Error ||
                  Severity == serialized_diags::Fatal)) {
      File = Files.lookup(L.FileID);
      Line = L.Line;
    }
    return {};
  }
};

class DriverNativeUnitBuilder : public NativeUnitBuilder {
public:
  Result run(llvm::StringRef Driver, llvm::ArrayRef<std::string> Args,
             llvm::StringRef OutputFile,
             llvm::StringRef DiagnosticsFile) override {
    Result R;
    std::vector<std::string> All(Args.begin(), Args.end());
    if (!DiagnosticsFile.empty()) {
      All.push_back("--serialize-diagnostics");
      All.push_back(DiagnosticsFile.str());
    }
    DriverRun Run(Driver, All);
    if (!Run.failed()) {
      std::optional<llvm::StringRef> Redirects[] = {llvm::StringRef(""),
                                                    OutputFile, OutputFile};
      Run.C->Redirect(Redirects);
      llvm::SmallVector<std::pair<int, const driver::Command *>, 4> Failing;
      int RC = Run.D->ExecuteCompilation(*Run.C, Failing);
      R.Started = !Run.P->NotStarted;
      R.Ok = R.Started && RC == 0 && Failing.empty();
      if (!R.Started) {
        R.Error = Run.Text;
        trimEnd(R.Error);
      }
    } else {
      // The driver rejected the command line: reported like a failed compile.
      R.Started = true;
    }
    std::string Commands;
    if (auto Buf =
            llvm::MemoryBuffer::getFile(OutputFile, /*IsText=*/false,
                                        /*RequiresNullTerminator=*/false))
      Commands = (*Buf)->getBuffer().str();
    llvm::sys::fs::remove(OutputFile);
    R.Output = Run.Text + Commands;
    trimEnd(R.Output);
    if (!DiagnosticsFile.empty()) {
      FirstError E;
      if (!E.readDiagnostics(DiagnosticsFile)) {
        R.FirstErrorFile = std::move(E.File);
        R.FirstErrorLine = E.Line;
      }
      llvm::sys::fs::remove(DiagnosticsFile);
    }
    return R;
  }
};

NativeUnitBuilderRegistry::Add<DriverNativeUnitBuilder>
    X("driver", "native builds through the clang driver");

} // namespace
