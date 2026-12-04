//===--- TokenInjectionDump.cpp - Dumps of what metaprogramming did -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The writer of -fdump-lang-injection and -fdump-lang-class-final
// (clang/AST/TokenInjectionDump.h).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

TokenInjectionDump::TokenInjectionDump(ASTContext &C,
                                       std::unique_ptr<raw_ostream> Owned,
                                       raw_ostream *OS)
    : Ctx(C), Owned(std::move(Owned)), OS(OS) {}

TokenInjectionDump::~TokenInjectionDump() { OS->flush(); }

std::unique_ptr<TokenInjectionDump>
TokenInjectionDump::create(ASTContext &C, StringRef Path, StringRef Name) {
  std::unique_ptr<raw_ostream> Owned;
  raw_ostream *OS;
  if (Path == "stdout" || Path == "-") {
    OS = &llvm::outs();
  } else if (Path == "stderr") {
    OS = &llvm::errs();
  } else {
    std::error_code EC;
    auto File = std::make_unique<llvm::raw_fd_ostream>(Path, EC,
                                                       llvm::sys::fs::OF_Text);
    if (EC) {
      C.getDiagnostics().Report(diag::err_fe_unable_to_open_output)
          << Path << EC.message();
      return nullptr;
    }
    OS = File.get();
    Owned = std::move(File);
  }
  *OS << ";; -fdump-lang-" << Name << ", format 1\n";
  return std::unique_ptr<TokenInjectionDump>(
      new TokenInjectionDump(C, std::move(Owned), OS));
}

unsigned TokenInjectionDump::levelOf(SourceLocation Loc) const {
  // As the depth limit of macro calls (ParseMacroCall.cpp): the expansions
  // of token injection the location is in, macro arguments looked through.
  const SourceManager &SM = Ctx.getSourceManager();
  unsigned Level = 0;
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
    if (SM.isMacroArgExpansion(Loc))
      continue;
    if (SM.getSLocEntry(SM.getFileID(Loc)).getExpansion().getKind() !=
        SrcMgr::ExpansionKind::Macro)
      ++Level;
  }
  if (!Evaluations.empty())
    Level = std::max(Level, Evaluations.back());
  return Level;
}

void TokenInjectionDump::writeHeader(unsigned Level, StringRef Kind,
                                     StringRef Name, StringRef Target,
                                     SourceLocation Loc, StringRef Extra) {
  raw_ostream &Out = *OS;
  Out << std::string(2 * Level, ' ') << '#' << ++Records << ' ' << Kind << ' '
      << Name;
  if (!Target.empty())
    Out << " -> " << Target;
  // Where the trigger was written (also inside injected tokens).
  const SourceManager &SM = Ctx.getSourceManager();
  PresumedLoc PL = SM.getPresumedLoc(SM.getSpellingLoc(Loc));
  Out << " at ";
  if (PL.isValid())
    Out << PL.getFilename() << ':' << PL.getLine() << ':' << PL.getColumn();
  else
    Out << "<unknown>";
  if (!Extra.empty())
    Out << ' ' << Extra;
  Out << '\n';
}

void TokenInjectionDump::writeLines(unsigned Level, StringRef Text) {
  std::string Indent(2 * Level, ' ');
  StringRef Rest = Text.rtrim('\n');
  while (!Rest.empty()) {
    auto [Line, Tail] = Rest.split('\n');
    *OS << Indent << "  | " << Line << '\n';
    Rest = Tail;
  }
}

void TokenInjectionDump::record(unsigned Level, StringRef Kind,
                                StringRef Name, StringRef Target,
                                SourceLocation Loc, StringRef Extra,
                                const TokenSequence *Toks) {
  writeHeader(Level, Kind, Name, Target, Loc, Extra);
  if (!Toks || Toks->empty())
    return;
  std::string Text;
  llvm::raw_string_ostream TOS(Text);
  Toks->print(TOS, Ctx, TokenSequence::PrintLines | TokenSequence::PrintMarks);
  writeLines(Level, Text);
}

void TokenInjectionDump::recordText(unsigned Level, StringRef Kind,
                                    StringRef Name, StringRef Target,
                                    SourceLocation Loc, StringRef Extra,
                                    StringRef Text) {
  writeHeader(Level, Kind, Name, Target, Loc, Extra);
  writeLines(Level, Text);
}

std::string TokenInjectionDump::metafunctionName(const FunctionDecl *Caller) {
  // A consteval block is evaluated as the call of a lambda ([dcl.pre]).
  const auto *MD = dyn_cast_or_null<CXXMethodDecl>(Caller);
  if (!Caller || (MD && MD->getParent()->isLambdaForConstevalBlock()))
    return "<consteval-block>";
  return Caller->getQualifiedNameAsString();
}

std::string TokenInjectionDump::entityName(const Decl *D) {
  if (!D)
    return "";
  if (isa<TranslationUnitDecl>(D))
    return "::";
  if (const auto *ND = dyn_cast<NamedDecl>(D))
    return ND->getQualifiedNameAsString();
  return "";
}
