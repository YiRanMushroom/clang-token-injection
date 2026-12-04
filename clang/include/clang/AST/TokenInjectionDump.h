//===--- TokenInjectionDump.h - Dumps of what metaprogramming did -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// TokenInjectionDump, the writer of the dumps of token injection, in the
/// format of the GCC implementation (its IMPLEMENTATION_NOTES, "Dumps"):
///
/// - the expansion log (-fdump-lang-injection[=<file>]): one record per event
///   (a macro expansion, queue_injection, immediate_injection, ...), in the
///   order of the events,
///
///     <indent>#<n> <kind> <name>[ -> <target>] at <file>:<line>:<col>[ <extra>]
///     <indent>  | <tokens, one line each>
///
///   <indent> being two spaces per level of nesting: an event while injected
///   tokens are parsed is one level deeper than the event that made them,
///   what the evaluation of a macro does one level deeper than the macro's
///   record (which follows it, carrying the expansion);
/// - the final class definitions (-fdump-lang-class-final[=<file>]).
///
/// Each file starts with the line ";; -fdump-lang-<name>, format 1". Every
/// hook tests for the dump object first: with the dumps off nothing runs.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONDUMP_H
#define LLVM_CLANG_AST_TOKENINJECTIONDUMP_H

#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <memory>
#include <string>

namespace llvm {
class raw_ostream;
} // namespace llvm

namespace clang {

class ASTContext;
class Decl;
class FunctionDecl;
class TokenSequence;

class TokenInjectionDump {
public:
  /// Opens the dump \p Name ("injection", "class-final") on \p Path (stdout
  /// and stderr: those streams) and writes its first line. Null, after a
  /// diagnostic, if the file cannot be opened.
  static std::unique_ptr<TokenInjectionDump>
  create(ASTContext &C, llvm::StringRef Path, llvm::StringRef Name);
  ~TokenInjectionDump();

  llvm::raw_ostream &os() { return *OS; }

  /// \name The expansion log
  ///@{

  /// The level of nesting of an event triggered at \p Loc: the number of
  /// token injection expansions (macro calls, injections, ...) the location
  /// is in, and at least the level of the innermost evaluation that is
  /// running (pushEvaluation).
  unsigned levelOf(SourceLocation Loc) const;

  /// What the evaluation run at level \p Level - 1 (a macro's) does is at
  /// level \p Level.
  void pushEvaluation(unsigned Level) { Evaluations.push_back(Level); }
  void popEvaluation() { Evaluations.pop_back(); }

  /// Writes a record at level \p Level: kind, name, target (if not empty),
  /// the location \p Loc (where the trigger was written), \p Extra (if not
  /// empty) and the tokens \p Toks (if any), formatted as pretty_string_of.
  void record(unsigned Level, llvm::StringRef Kind, llvm::StringRef Name,
              llvm::StringRef Target, SourceLocation Loc,
              llvm::StringRef Extra, const TokenSequence *Toks);
  /// Likewise, with the text \p Text (if not empty) in place of tokens, one
  /// "| " line per line of it (what add_base did, say).
  void recordText(unsigned Level, llvm::StringRef Kind, llvm::StringRef Name,
                  llvm::StringRef Target, SourceLocation Loc,
                  llvm::StringRef Extra, llvm::StringRef Text);

  /// The name of the metafunction responsible for an event of a builtin
  /// called by \p Caller (null: from a consteval block itself).
  static std::string metafunctionName(const FunctionDecl *Caller);
  /// The qualified name of \p D (a namespace, a class, a member) as a
  /// target; "::" for the global namespace.
  static std::string entityName(const Decl *D);

  ///@}

private:
  TokenInjectionDump(ASTContext &C, std::unique_ptr<llvm::raw_ostream> Owned,
                     llvm::raw_ostream *OS);
  /// The first line of a record (record, recordText).
  void writeHeader(unsigned Level, llvm::StringRef Kind, llvm::StringRef Name,
                   llvm::StringRef Target, SourceLocation Loc,
                   llvm::StringRef Extra);
  /// The lines of \p Text, each as "| " and the line, below a record.
  void writeLines(unsigned Level, llvm::StringRef Text);

  ASTContext &Ctx;
  std::unique_ptr<llvm::raw_ostream> Owned;
  llvm::raw_ostream *OS;
  /// The number of records written.
  unsigned Records = 0;
  /// The levels of the running evaluations, innermost last.
  llvm::SmallVector<unsigned, 4> Evaluations;
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENINJECTIONDUMP_H
