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

class ConstevalBlockDecl;
class CXX26AnnotationAttr;
class CXXRecordDecl;
class Decl;
class DeclaratorDecl;
class Expr;
class FunctionDecl;
class Token;
class TokenInjectionDump;
class TokenSequence;

/// The interface of a native metafunction (std::meta::native_call), chosen by
/// its declared signature, as in the GCC implementation.
enum class NativeInterface {
  /// Neither signature.
  None,
  /// The text interface: R fn(const char *).
  Text,
  /// The structured interface of <gtl/native.h>:
  /// R fn(const tin_api *, U, U *).
  Structured,
};

/// The interface \p FD has. R is std::meta::native_result or a class
/// tin_result of the global namespace (either for either interface), tin_api
/// a class of the global namespace, U a 32-bit unsigned integer type and the
/// first pointer to const. Defined in clang/lib/AST/Meta/MetaNative.cpp.
NativeInterface getNativeInterface(const FunctionDecl *FD);

/// The outcome of one call of a native metafunction
/// (TokenInjectionSema::nativeCall).
struct NativeCallResult {
  enum Kind {
    /// An error has been reported at the call (no library, the library
    /// cannot be loaded, the function is not defined in it, it used an
    /// invalid handle). The program is ill-formed; the call gives the empty
    /// sequence.
    Error,
    /// The function reported a failure: String is the message, thrown as
    /// std::meta::exception.
    Failure,
    /// The text interface returned String, to be lexed like tokenize.
    Text,
    /// The structured interface built Seq.
    Tokens,
  };
  Kind K = Error;
  std::string String;
  const TokenSequence *Seq = nullptr;
};

/// A reflection question native code asks during a structured call (the
/// reflection functions of tin_api, NAT-REFL), answered with the semantics of
/// the std::meta function of that name; the member queries with unchecked
/// access.
enum class NativeQuery {
  HasIdentifier,
  IsType,
  /// A non-union class type (false for what is not a type).
  IsClassType,
  IsNamespace,
  IsFunction,
  IsVariable,
  IsNonstaticDataMember,
  IsClassMember,
  TypeOf,
  ParentOf,
  Dealias,
  IdentifierOf,
  DisplayStringOf,
  MembersOf,
  NonstaticDataMembersOf,
};

/// The answer to a NativeQuery.
struct NativeQueryResult {
  /// False if the precondition of the std::meta function does not hold:
  /// Error says why, as the GCC implementation words it ("reflection does
  /// not have a type"); nothing is thrown or reported.
  bool Ok = false;
  std::string Error;
  /// The predicates.
  bool Bool = false;
  /// type_of, parent_of, dealias.
  ReflectionValue Info;
  /// identifier_of, display_string_of.
  std::string String;
  /// members_of, nonstatic_data_members_of.
  std::vector<ReflectionValue> Infos;
};

/// A value passed to or returned by invoke and invoke_info of the structured
/// interface (tin_value, NAT-INVOKE).
struct NativeValue {
  enum Kind {
    None,
    Info,
    Int,
    UInt,
    Double,
    Bool,
    String,
    Array,
    Access,
    List
  };
  Kind K = None;
  /// Info.
  ReflectionValue R;
  /// Int, Bool (0 or 1), Access (TIN_ACCESS_*).
  int64_t I = 0;
  /// UInt.
  uint64_t U = 0;
  /// Double.
  double D = 0;
  /// String; IsNull for a null pointer result.
  std::string S;
  bool IsNull = false;
  /// Array.
  std::vector<ReflectionValue> Infos;
  /// List (NAT-WIRE): any kinds, lists included; the value of a wire type.
  std::vector<NativeValue> Elements;
};

/// The evaluation that runs a std::meta::native_call, answering the
/// reflection questions of the native function while it runs
/// (clang/lib/AST/Meta/MetaNative.cpp).
class NativeReflectionQueries {
public:
  virtual ~NativeReflectionQueries() = default;
  virtual NativeQueryResult query(NativeQuery Q, ReflectionValue R) = 0;

  /// invoke_info (\p Fn, the function to call) or, with a null \p Fn, the
  /// by-name invoke of std::meta::\p Name (and "lookup"): builds the call
  /// (MetaSema::buildInvocation), evaluates it as an evaluation nested in
  /// this one, and converts the result, as the GCC implementation. False with
  /// the whole message in \p Error ("invoke_info: f: no overload matches
  /// ...").
  virtual bool invoke(const ReflectionValue *Fn, StringRef Name,
                      ArrayRef<NativeValue> Args, NativeValue &Out,
                      std::string &Error) = 0;

  /// token_value of a wire token (NAT-WIRE): reads the wire encoding \p Enc
  /// (std::meta::__wire_encode, <meta>) into \p Out, a List. False with the
  /// whole message in \p Error.
  virtual bool readWireEncoding(ReflectionValue Enc, NativeValue &Out,
                                std::string &Error) = 0;

  /// seq_append_value: the value token of the type \p Type with the value
  /// \p V: for a wire type the call std::meta::__wire_decode<T>(encoding)
  /// (a wire token, evaluated once here so that a mismatch fails now), for an
  /// arithmetic or enumeration type the constant static_cast<T>(V). False
  /// with the whole message in \p Error.
  virtual bool makeValueToken(ReflectionValue Type, const NativeValue &V,
                              Token &Out, std::string &Error) = 0;
};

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

  /// immediate_injection: the tokens \p Seq are parsed now, where the
  /// consteval block \p Block, whose evaluation this is, was written, as if
  /// queued. Not undone (as in GCC). Returns false, without a diagnostic, if
  /// the block is not the one the parser has just parsed (it is evaluated by
  /// a template instantiation).
  virtual bool immediateInjection(const ConstevalBlockDecl *Block,
                                  const TokenSequence *Seq,
                                  SourceRange Site) = 0;

  /// at_runtime: the statements \p Seq run during dynamic initialization;
  /// they are parsed at the end of the translation unit in the scope of the
  /// namespace \p Namespace. Unless \p AllowDuplicates, not if a sequence
  /// equal to it was queued before. The entry is dropped if the evaluation
  /// fails.
  virtual void queueAtRuntime(Decl *Namespace, const TokenSequence *Seq,
                              SourceRange Site, bool AllowDuplicates) = 0;

  ///@}

  /// \name Raw-token macro calls (T2-CALL, T2-RECV)
  ///@{

  /// The operation \p Op of __builtin_ti_macro_query on the innermost macro
  /// call whose expansion is being evaluated (0: whether it is written with
  /// '->'). std::nullopt outside the evaluation of a macro call.
  virtual std::optional<int64_t> macroCallQuery(int64_t Op) = 0;

  ///@}

  /// \name Native metafunctions (std::meta::native_call, NAT-CALL)
  ///@{

  /// Whether std::meta::native_call is available: with -fnative-call
  /// (implied by -fnative-macro-lib= and -fnative-macro-path=), or once a
  /// native macro library is loaded (an imported module loads them).
  virtual bool nativeCallsEnabled() = 0;

  /// Calls the native function \p Fn, whose interface is \p I (not None),
  /// for a call at \p Loc: the text interface with \p Text, the structured
  /// one with \p Args, whose reflection questions \p Queries answers. Loads
  /// the -fnative-macro-lib= libraries the first time. Not undone: native
  /// code has run.
  virtual NativeCallResult nativeCall(const FunctionDecl *Fn,
                                      NativeInterface I,
                                      const TokenSequence *Args,
                                      StringRef Text, SourceLocation Loc,
                                      NativeReflectionQueries &Queries) = 0;

  /// std::meta::require_native_library: loads the native macro library
  /// \p Name now and records the requirement for the module file or PCH this
  /// translation unit writes. False after an error at \p Loc.
  virtual bool requireNativeLibrary(StringRef Name, SourceLocation Loc) = 0;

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

  /// remove of an annotation: \p A is no annotation of its entity any more
  /// (CXX26AnnotationAttr::isRemoved). Nothing if it was removed. Undone if
  /// the evaluation fails.
  virtual void removeAnnotation(CXX26AnnotationAttr *A) = 0;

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
  /// function. Undone if the evaluation fails.
  virtual AddBaseResult addBase(CXXRecordDecl *RD, QualType Base,
                                AccessSpecifier Access, bool Virtual,
                                const TokenSequence *Init, SourceRange Site,
                                unsigned &Index) = 0;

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
