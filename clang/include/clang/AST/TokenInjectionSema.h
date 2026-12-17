//===--- TokenInjectionSema.h - Sema services for builtins ---- -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The services of semantic analysis that the constant evaluation of the token
// injection builtins needs, reached through SemaProxy::getTokenInjectionSema()
// of a language-mandated evaluation.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONSEMA_H
#define LLVM_CLANG_AST_TOKENINJECTIONSEMA_H

#include "clang/AST/Reflection.h"
#include "clang/AST/SemaProxy.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace clang {

class ReflectedPreprocessorPart;

class ConstevalBlockDecl;
class CXX26AnnotationAttr;
class CXXRecordDecl;
class Decl;
class DeclaratorDecl;
class Expr;
class FunctionDecl;
class ParmVarDecl;
class Token;
class TokenInjectionDump;
class TokenSequence;

/// Effects requested by the constant evaluator, and services for builtins.
///
/// Effects take place at once: later queries of the same evaluation see them.
/// Each is recorded in the journal frame of the language-mandated evaluation
/// that requested it (the frame belongs to the evaluation's SemaProxy). The
/// Sema call site that requested the evaluation commits the frame when the
/// evaluation counts as a success; otherwise the effects are undone, in
/// reverse order, when the proxy goes away. A frame committed while an
/// enclosing evaluation's frame is open (a nested evaluation, for example one
/// that a parse requested by an effect needs) joins the enclosing frame.
///
/// The evaluator does not ask for effects (the builtin fails without a note,
/// so that a function containing it is not "never a constant expression")
/// when the evaluation has no SemaProxy (it is not language-mandated: a
/// warning, folding, tooling), when it checks for a potential constant
/// expression or for undefined behavior, and in a speculative
/// sub-evaluation (__builtin_constant_p and the like).
class TokenInjectionSema {
public:
  virtual ~TokenInjectionSema() = default;

  /// \name Test effects (-fti-test-hooks)
  ///@{

  /// Increments the counter \p Key and returns its new value. Not undone:
  /// it counts the evaluations that reach it.
  virtual uint64_t testCount(int64_t Key) = 0;

  /// Parses the tokens of the string literal \p Tokens as member-declarations
  /// of \p RD, which must be being defined, at \p Loc. Returns false, after a
  /// diagnostic, if \p RD is not being defined or the tokens had errors; the
  /// failing evaluation then undoes what was parsed.
  virtual bool testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                              SourceLocation Loc) = 0;

  ///@}

  /// \name Injection (T1-INJECT)
  ///@{

  /// queue_injection: the tokens \p Seq are parsed right after the
  /// evaluation \p Source: as declarations of \p Target (a namespace, or a
  /// class: the decorator case) or, if \p Target is null, as if they followed
  /// the consteval block (from a decorator: as define_outside). \p Site is
  /// the call of the <meta> function. The entry is dropped if the evaluation
  /// fails.
  virtual void queueInjection(InjectionSource Source, Decl *Target,
                              const TokenSequence *Seq, SourceRange Site) = 0;

  /// at_runtime: the statements \p Seq run during dynamic initialization;
  /// they are parsed at the end of the translation unit in the scope of the
  /// namespace \p Namespace. Unless \p AllowDuplicates, not if a sequence
  /// equal to it was queued before. The entry is dropped if the evaluation
  /// fails, and if \p Source (the block or decorated declaration that
  /// queued it) is a member of a class that is then replaced.
  /// queue_meta_function (recon/spec/behavior.md 15.3): when the evaluation
  /// \p Source ends, the metafunction \p Fn is applied to the entity
  /// declared by \p Entity, which counts as complete. The entry is dropped
  /// if the evaluation fails.
  virtual void queueMetaFunction(InjectionSource Source, Decl *Entity,
                                 const FunctionDecl *Fn, SourceRange Site) = 0;

  virtual void queueAtRuntime(InjectionSource Source, Decl *Namespace,
                              const TokenSequence *Seq, SourceRange Site,
                              bool AllowDuplicates) = 0;

  ///@}

  /// \name Raw-token macro calls (T2-CALL, T2-RECV)
  ///@{

  /// The operation \p Op of __builtin_ti_macro_query on the innermost macro
  /// call whose expansion is being evaluated (0: whether it is written with
  /// '->'). std::nullopt outside the evaluation of a macro call.
  virtual std::optional<int64_t> macroCallQuery(int64_t Op) = 0;

  /// is_well_formed (recon/spec/behavior.md 2.7): whether \p Seq, put
  /// where queue_injection(Seq) called now by the evaluation of \p Source
  /// would put it (after what that evaluation queued so far), leaves the
  /// program well-formed up to its last token. Nothing of the check stays
  /// but the instantiations it causes. std::nullopt: no parser to ask.
  virtual std::optional<bool> isWellFormed(InjectionSource Source,
                                           const TokenSequence *Seq,
                                           SourceRange Site) {
    return std::nullopt;
  }

  /// try_queue_injection (spec 2.8): between beginTryQueue and endTryQueue,
  /// tryQueueItem checks each item as isWellFormed does, with the items
  /// accepted before it in front of it, and queues it if it is well-formed.
  /// Sessions nest (an item's parse may evaluate a block that opens one).
  /// beginTryQueue returns false where there is no parser to ask.
  virtual bool beginTryQueue(InjectionSource Source, SourceRange Site) {
    return false;
  }
  virtual std::optional<bool> tryQueueItem(InjectionSource Source,
                                           const TokenSequence *Seq,
                                           SourceRange Site) {
    return std::nullopt;
  }
  virtual void endTryQueue() {}

  /// The tokens after a consteval block or a macro call (spec 2.9). A place
  /// is an input session and a number of tokens into it.
  enum class InputRead { Token, End, Gone };
  /// The place right after what \p Source evaluates: offset 0 of its input
  /// session (an empty input where there is none, e.g. at an
  /// instantiation).
  virtual const ReflectedPreprocessorPart *
  currentInput(InjectionSource Source) {
    return nullptr;
  }
  /// The place \p Offset tokens into the session \p Session (uniqued).
  virtual const ReflectedPreprocessorPart *inputPlace(unsigned Session,
                                                     unsigned Offset) {
    return nullptr;
  }
  /// The token at \p Offset of the session \p Session: Token, the end of
  /// the input, or Gone (the session is over or cannot be read here).
  /// The tokens (after '=') of the default argument \p Param wrote, not
  /// parsed yet while its function's decorators run (std::meta::decl_of,
  /// spec 12.2), or null.
  virtual const TokenSequence *unparsedDefaultArgument(const ParmVarDecl *) {
    return nullptr;
  }
  virtual InputRead inputToken(unsigned Session, unsigned Offset, Token &Tok) {
    return InputRead::Gone;
  }
  /// queue_resume_at: what \p Source queued is put after the first \p
  /// Offset tokens of its session \p Session, which are removed; the last
  /// call counts.
  virtual void queueResumeAt(InjectionSource Source, unsigned Session,
                             unsigned Offset, SourceRange Site) {}

  ///@}

  /// The expansion log (-fdump-lang-injection), or null when it is off: the
  /// builtins write their records into it.
  virtual TokenInjectionDump *getInjectionDump() { return nullptr; }
  /// The final class definitions (-fdump-lang-class-final), or null when
  /// the dump is off: the builtins note their edits in it.
  virtual TokenInjectionDump *getClassFinalDump() { return nullptr; }

  /// \name Edits of entities (T4-ADD)
  ///@{

  /// annotate: adds the annotation whose underlying constant \p Value (a
  /// Value or Object reflection) represents to the latest declaration of
  /// \p Entity, after its annotations, as if [[=v]] had been written there;
  /// unless \p AllowDuplicates, nothing if a declaration of \p Entity has an
  /// annotation of the same type and value. \p Site is the call of the
  /// <meta> function. Undone if the evaluation fails. Returns false, without
  /// a diagnostic, if \p Value cannot be the value of an annotation (an
  /// object that is not a template parameter object).
  virtual bool annotate(Decl *Entity, ReflectionValue Value,
                        bool AllowDuplicates, SourceRange Site) = 0;

  /// remove of an annotation of \p Owner: \p A is no annotation of its
  /// entity any more (CXX26AnnotationAttr::isRemoved). Nothing if it was
  /// removed. Undone if the evaluation fails. False, with nothing done, if
  /// no decorator of \p Owner is running (spec 10.2).
  virtual bool removeAnnotation(const Decl *Owner, CXX26AnnotationAttr *A) = 0;

  /// set_body: the function \p FD gets the body \p Body (it begins with '{',
  /// 'try' or ':': the caller checked), parsed in place of the written one.
  /// False, with nothing done, if \p FD is not the open declaration whose
  /// decorators are running. \p Site is the call of the <meta> function.
  /// Undone if the evaluation fails.
  virtual bool setBody(const FunctionDecl *FD, const TokenSequence *Body,
                       SourceRange Site) = 0;

  /// set_initializer: the variable or non-static data member \p D gets the
  /// initializer \p Init (empty: none; otherwise it begins with '=', '{' or,
  /// for a variable not declared in a class, '(': the caller checked), parsed
  /// in place of the written one. False, with nothing done, if \p D is not
  /// the open declaration whose decorators are running. Undone if the
  /// evaluation fails.
  virtual bool setInitializer(const DeclaratorDecl *D,
                              const TokenSequence *Init, SourceRange Site) = 0;

  /// A call the evaluation is in, innermost first: the function it is
  /// written in (null where the evaluation starts) and its range.
  struct EvaluationCall {
    const FunctionDecl *Function;
    SourceRange Range;
  };

  enum class AddBaseResult {
    Added,
    /// The class is not open (being defined, not yet complete): no
    /// diagnostic.
    NotOpen,
    /// Sema diagnosed the base.
    Failed
  };

  /// add_base: appends the direct base \p Base (a complete class type that
  /// is not the class, not final and not yet a direct base: the caller
  /// checked) with access \p Access to the class \p RD, which is being
  /// defined, and gives its index in \p Index. \p Init (null or empty for
  /// none) is the initializer that the user-provided constructors of \p RD
  /// that do not name the base use. \p Site is the call of the <meta>
  /// function, and \p Calls the calls the evaluation is in (Calls[0] is
  /// the call of the <meta> function). Undone if the evaluation fails.
  virtual AddBaseResult addBase(CXXRecordDecl *RD, QualType Base,
                                AccessSpecifier Access, bool Virtual,
                                const TokenSequence *Init, SourceRange Site,
                                ArrayRef<EvaluationCall> Calls,
                                unsigned &Index) = 0;

  ///@}

  /// \name Native compile-time code (recon/spec/behavior.md 4.3)
  ///@{

  /// std::meta::native_consteval_as (\p Implementation false) or
  /// native_consteval_implementation_as on \p D (null if the reflection is
  /// not a function or function template): checks what the decorator
  /// requires of the declaration and records \p Name (empty: its own) as the
  /// qualified name it is known under. False after a diagnostic.
  virtual bool nativeDecorate(bool Implementation, Decl *D, StringRef Name,
                              SourceRange Site) = 0;

  /// A call of the function \p FD decorated with native_consteval_as: runs
  /// the native function known under the same name with the same type, with
  /// the serialized argument list \p In; \p Out gets the serialized result.
  /// False after a diagnostic at \p Loc (the call being evaluated).
  /// \p Source: what the evaluation making the call evaluates, which the
  /// queries of the native code see (current_access, 4.4). \p Caller: the
  /// function that called \p FD, whose scope access_context::current() is in
  /// the native code; null when the expression being evaluated called it.
  virtual bool nativeCall(const FunctionDecl *FD, StringRef In,
                          std::string &Out, SourceLocation Loc,
                          InjectionSource Source,
                          const FunctionDecl *Caller) = 0;

  /// During a native call: the Caller given to nativeCall (null if none).
  virtual const FunctionDecl *nativeCallCaller() const = 0;

  /// The type of this program known in native code under \p Name (spelled
  /// as the native code spells its own types, 4.2); null if there is none.
  virtual QualType nativeTypeNamed(StringRef Name) = 0;

  /// A handle for the reflection \p Reflection: of the native call whose
  /// query is being answered, or (\p ForNextCall) of the next native call,
  /// whose arguments are being sent. 0 for the null reflection.
  virtual uint64_t nativeHandle(const APValue &Reflection,
                                bool ForNextCall) = 0;

  /// The reflection a handle of a running native call, or of the one that
  /// ended last, stands for; the handle ~0: where the native::exception
  /// that left the last native call points. False if there is none.
  virtual bool nativeReflection(uint64_t Handle, APValue &Reflection) = 0;

  /// std::meta::lookup(scope, name) and lookup(scope, tokens) (4.4): the
  /// text \p Name, or the tokens \p Tokens if not null, looked up at the
  /// scope \p Scope (a reflection) as if written there at \p Loc: a name, a
  /// type-id or an id-expression; the null reflection if nothing is found.
  /// False with \p Error when the result is not one entity.
  virtual bool nativeLookup(const APValue &Scope, StringRef Name,
                            const TokenSequence *Tokens, SourceLocation Loc,
                            APValue &Result, std::string &Error) = 0;

  /// std::meta::depends_on(path) (4.4): the compilation read the file
  /// \p Path (made absolute): it goes to the dependency output.
  virtual void nativeDependsOn(StringRef Path) = 0;

  /// std::meta::native::request_execution_policy (4.1): the module
  /// interface being compiled asks that its native calls run in-process
  /// (\p Policy 0) or in the helper process (1). \p Loc: the evaluation.
  virtual void nativeRequestPolicy(unsigned Policy, SourceLocation Loc) = 0;

  ///@}

  /// \name Modules (recon/spec/behavior.md 5.2, 5.3)
  ///@{

  /// The named module (or partition) called \p Name (a.b, a.b:p) that this
  /// translation unit imports, or is; null if there is none.
  virtual const Module *findImportedModule(StringRef Name) = 0;

  enum class ModuleExportResult { Exported, NotInterfaceUnit, NotExportable };

  /// add_module_export: \p D, an entity of the current module interface,
  /// is exported from here on, as if declared with export. Nothing more if
  /// it is exported. Undone if the evaluation fails.
  virtual ModuleExportResult addModuleExport(Decl *D, SourceRange Site) = 0;

  /// add_module_export of a module: the imported module \p M is exported
  /// from the current module interface, as `export import M;` does. Nothing
  /// more if it is exported. NotExportable if this translation unit does not
  /// import \p M (or \p M is the current module). Undone if the evaluation
  /// fails.
  virtual ModuleExportResult addModuleReexport(const Module *M,
                                               SourceRange Site) = 0;

  ///@}

  /// \name Preprocessor macros from code (recon/spec/behavior.md 3.9)
  ///@{

  /// The point of current_preprocessor_context() (an expansion location):
  /// in a template instantiation its point of instantiation, otherwise
  /// \p EvalLoc, where the evaluated expression is.
  virtual SourceLocation getPreprocessorPoint(SourceLocation EvalLoc) = 0;

  /// The value __COUNTER__ has now.
  virtual unsigned getPreprocessorCounter() = 0;

  /// preprocess: the tokens \p In after macro replacement with the macros
  /// \p Defs, __LINE__ and __FILE__ from \p Place, __COUNTER__ from \p TU
  /// (each null for none). Null, with \p Error set, if the preprocessor
  /// reports an error. \p Loc is the call of the <meta> function.
  virtual const TokenSequence *
  preprocess(const ReflectedPreprocessorPart *Defs,
             const ReflectedPreprocessorPart *TU,
             const ReflectedPreprocessorPart *Place, const TokenSequence *In,
             SourceLocation Loc, std::string &Error) = 0;
  ///@}

  /// \name Frames of nested evaluations
  ///
  /// An evaluation started from inside a running one (a builtin evaluating
  /// another expression, interp::evaluateNested) gets its own journal frame,
  /// opened and closed within the builtin call, so that a nested evaluation
  /// that fails is undone even if the enclosing one goes on.
  ///@{

  /// Opens the frame of a nested evaluation inside the innermost open frame
  /// and returns its depth.
  virtual unsigned openNestedFrame() = 0;

  /// Closes the innermost frame, of depth \p Depth, opened by
  /// openNestedFrame(). If \p Commit (the nested evaluation succeeded), its
  /// effects join the enclosing frame; otherwise they are undone at once, in
  /// reverse order.
  virtual void closeNestedFrame(unsigned Depth, bool Commit) = 0;

  ///@}
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENINJECTIONSEMA_H
