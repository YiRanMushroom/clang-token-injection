//===--- TokenInjectionDump.h - Dumps of what metaprogramming did -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// TokenInjectionDump, the writer of the dumps of token injection, in this
/// format:
///
/// - the expansion log (-fdump-lang-injection[=<file>]): one record per event
///   (a macro expansion, queue_injection, at_runtime, ...), in the
///   order of the events,
///
///     <indent>#<n> <kind> <name>[ -> <target>] at <file>:<line>:<col>[ <extra>]
///     <indent>  | <tokens, one line each>
///
///   <indent> being two spaces per level of nesting: an event while injected
///   tokens are parsed is one level deeper than the event that made them,
///   what the evaluation of a macro does one level deeper than the macro's
///   record (which follows it, carrying the expansion);
/// - the final class definitions (-fdump-lang-class-final[=<file>]): every
///   class that metaprogramming changed, printed when it is complete
///   (printClass), from the member-declarations the parser recorded
///   (noteMember) and the edits the builtins noted (noteReplaced,
///   noteBaseAdded, noteAnnotationsChanged).
///
/// Each file starts with the line ";; -fdump-lang-<name>, format 1". Every
/// hook tests for the dump object first: with the dumps off nothing runs.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONDUMP_H
#define LLVM_CLANG_AST_TOKENINJECTIONDUMP_H

#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <memory>
#include <string>

namespace llvm {
class raw_ostream;
} // namespace llvm

namespace clang {

class ASTContext;
class CXX26AnnotationAttr;
class CXXRecordDecl;
class Decl;
class Expr;
class FunctionDecl;
class QualType;
class Token;
class TokenSequence;

class TokenInjectionDump {
public:
  /// Opens the dump \p Name ("injection", "class-final") on \p Path (stdout
  /// and stderr: those streams) and writes its first line. Null, after a
  /// diagnostic, if the file cannot be opened.
  static std::unique_ptr<TokenInjectionDump>
  create(ASTContext &C, llvm::StringRef Path, llvm::StringRef Name);
  /// The records of the final class definitions without a dump: what the
  /// generated view needs (-fprint-generated).
  static std::unique_ptr<TokenInjectionDump> createRecorder(ASTContext &C);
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
  /// The annotation \p A as written: [[=v]].
  static std::string annotationText(const ASTContext &C,
                                    const CXX26AnnotationAttr *A);

  ///@}

  /// \name The final class definitions
  ///@{

  /// Who made an injected token sequence that is parsed, and where (GCC
  /// injected_buffer::dump_by and site): the macro, the decorator or hook
  /// whose result or queue_injection added it, the caller of
  /// queue_injection; the macro call, the decorator,
  /// the call of queue_injection.
  struct Origin {
    std::string Who;
    SourceLocation Where;
    /// For the generated view: what made it. Decorated: the operations of
    /// the decorator or hook Decorator (Who is the metafunction that queued
    /// it, if one did); Macro: the call of the macro Decorator (Who: the
    /// function that implements it); Injected: anything else (Who: the
    /// metafunction that called queue_injection, a consteval block).
    enum Kinds : unsigned char { Injected, Macro, Decorated };
    Kinds Kind = Injected;
    std::string Decorator;
    /// Injected: where the tokens are located, the consteval block that
    /// queued them when one did (Where is then the call of queue_injection).
    SourceLocation Block;
  };

  /// What \p Who did at \p Site (a macro call, a call of queue_injection or
  /// at_runtime) is parsed from tokens relocated to \p Site; for a
  /// queue_injection, \p Decorated is the declaration whose decorator or
  /// hook was running (null: a consteval block).
  void noteInjectionBy(SourceLocation Site, llvm::StringRef Who,
                       const Decl *Decorated, llvm::StringRef Macro = {});

  /// While it lives, the operations of the decorator or hook \p Callable
  /// that ran on \p Decorated are applied: what they add was added by it at
  /// \p Loc (GCC parses what a decorator queued at the decorator, too).
  /// Nothing if \p Dump is null.
  class OriginScope {
  public:
    OriginScope(TokenInjectionDump *Dump, const Decl *Decorated,
                const Expr *Callable, SourceLocation Loc);
    ~OriginScope();
    OriginScope(const OriginScope &) = delete;
    OriginScope &operator=(const OriginScope &) = delete;

  private:
    TokenInjectionDump *Dump;
  };

  /// The tokens relocated into the expansion \p FID were queued by the call
  /// \p Call (noteInjectionBy): they are located elsewhere (spec 0.3a).
  void noteExpansionCall(FileID FID, SourceLocation Call) {
    ExpansionCalls.try_emplace(FID, Call);
  }
  /// Whether noteExpansionCall named the call for \p FID.
  bool hasExpansionCall(FileID FID) const {
    return ExpansionCalls.count(FID);
  }

  /// The origin of injected tokens relocated to \p Site, in the expansion
  /// \p FID, of kind \p MacroCall (a macro) or not (an injection).
  Origin originOf(SourceLocation Site, FileID FID, bool MacroCall) const;

  /// The parser read a member-declaration of \p Class that declared
  /// \p Decls, from the tokens \p Toks (as written, decorators left out);
  /// \p Added is its origin if metafunctions added it, \p Tag its content
  /// tag if it has one (SemaAddedMembers.cpp).
  void noteMember(const CXXRecordDecl *Class, llvm::ArrayRef<Decl *> Decls,
                  llvm::ArrayRef<Token> Toks, const Origin *Added,
                  llvm::StringRef Tag);
  /// set_body (\p Body) or set_initializer gave \p D the tokens \p Toks:
  /// \p Who at \p Where.
  void noteReplaced(const Decl *D, bool Body, const TokenSequence *Toks,
                    llvm::StringRef Who, SourceLocation Where);
  /// add_base gave \p Class the base \p Base: \p Who at \p Where.
  void noteBaseAdded(const CXXRecordDecl *Class, const QualType &Base,
                     llvm::StringRef Who, SourceLocation Where);
  /// annotate or remove changed the annotations of \p D.
  void noteAnnotationsChanged(const Decl *D);
  /// \p Class is complete: its definition, if metaprogramming changed it.
  void printClass(const CXXRecordDecl *Class);

  /// The name of the decorator or metafunction \p Callable names.
  static std::string calleeName(const Expr *Callable);

  ///@}

  /// The generated view of the translation unit (recon/spec/behavior.md
  /// 18.3, -fprint-generated): what blocks, macros, decorators and replace
  /// produced, as C++ source, unformatted. \p Source names the source file
  /// in its first line. Of a dump made by create or createRecorder for the
  /// final class definitions, at the end of the translation unit.
  /// \p Entries, if given, gets the offset in \p Out of each declaration
  /// the view shows as generated or changed, and of each name the view
  /// writes that refers to a declaration (Reference), with the viewKey of
  /// the declaration.
  struct ViewEntry {
    uint64_t Offset;
    std::string Key;
    bool Reference = false;
  };
  void printGeneratedView(llvm::raw_ostream &Out, llvm::StringRef Source,
                          llvm::SmallVectorImpl<ViewEntry> *Entries = nullptr);
  /// What names \p D in the line map of a generated view (clangd's
  /// go-to-definition): its qualified name, with the template arguments of
  /// a specialization, and for a function its type.
  static std::string viewKey(const Decl *D);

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

  /// The final class definitions.
  struct MemberRecord;
  struct ClassRecord;
  struct DeclEdits {
    /// 1: set_body, 2: set_initializer, with the tokens Toks and the comment
    /// Note.
    int Replaced = 0;
    const TokenSequence *Toks = nullptr;
    std::string Note;
    /// Who replaced it, where (for the generated view).
    std::string ByWho;
    SourceLocation ByWhere;
    /// The annotations changed.
    bool Annotated = false;
    /// Of a class: the comments of the bases added.
    std::string BaseNotes;
  };
  struct QueuedBy {
    std::string Who;
    const Decl *Decorated;
    /// A macro call: the macro as called.
    std::string Macro;
  };
  struct ScopeOrigin {
    Origin O;
    const Decl *Decorated;
  };
  /// The member-declarations of each class being defined, by class.
  llvm::DenseMap<const CXXRecordDecl *, std::unique_ptr<ClassRecord>>
      Classes;
  /// What the builtins did to declarations (canonical, a template by its
  /// templated declaration).
  llvm::DenseMap<const Decl *, std::unique_ptr<DeclEdits>> Edits;
  /// noteInjectionBy, by site.
  llvm::DenseMap<SourceLocation, QueuedBy> InjectionsBy;
  /// noteExpansionCall.
  llvm::DenseMap<FileID, SourceLocation> ExpansionCalls;
  /// The OriginScopes, innermost last.
  llvm::SmallVector<ScopeOrigin, 2> Scopes;
  /// Whether the final class definitions are written (not createRecorder).
  bool Writes = true;
  /// For the generated view: the origin of each added member (key()), and
  /// the classes metaprogramming changed, in the order they were completed.
  llvm::DenseMap<const Decl *, Origin> AddedBy;
  llvm::SmallVector<const CXXRecordDecl *, 0> Changed;
  llvm::DenseSet<const CXXRecordDecl *> ChangedSet;
  struct View;

  /// The text of the member \p D, from its record \p R (if any).
  void printMember(llvm::raw_ostream &Out, const MemberRecord *R,
                   const Decl *D);
  /// "<file>:<line>" of \p Loc.
  std::string where(SourceLocation Loc) const;
  /// \p D as the key of Edits and of the records.
  static const Decl *key(const Decl *D);
  const DeclEdits *editsOf(const Decl *D) const;
  DeclEdits &edits(const Decl *D);
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENINJECTIONDUMP_H
