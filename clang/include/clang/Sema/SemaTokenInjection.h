//===--- SemaTokenInjection.h - Semantic analysis for token injection -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares the Sema part of the token injection extension
/// (clang/docs/TokenInjection.rst), reached as Sema::TokenInjection(). The
/// features of the extension keep their Sema state and entry points here.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMATOKENINJECTION_H
#define LLVM_CLANG_SEMA_SEMATOKENINJECTION_H

#include "clang/AST/DeclID.h"
#include "clang/AST/TemplateBase.h"
#include "clang/Basic/OptionalUnsigned.h"
#include "clang/Basic/OperatorKinds.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/Specifiers.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <memory>
#include <optional>
#include <tuple>

namespace clang {

class PreprocessorMacros;
class ReflectedPreprocessorPart;
class SemaDecorator;
class SemaNative;
class CoroutineBodyStmt;
class CallExpr;
class ConstevalBlockDecl;
class CXXRecordDecl;
class Decl;
class DeclContext;
class InjectedTokensStmt;
class InjectedTokensExpr;
struct InjectedTokensCall;
enum class InjectedTokensForm : unsigned;
class MultiLevelTemplateArgumentList;
class NamedDecl;
class Stmt;
class VarDecl;
class CXXScopeSpec;
class Decl;
class Declarator;
class LocalInstantiationScope;
class LookupResult;
class OverloadCandidateSet;
class TemplateArgumentListInfo;
class NamedDecl;
class Expr;
class FunctionDecl;
class IdentifierInfo;
class TIMacroAttr;
class Scope;
class SpliceSpecifier;
class Token;
class TokenInjectionDump;
struct InjectionSource;
class TokenSequence;
class TokenRecorder;
namespace sema {
class EffectJournal;
class TokenInjectionHandler;
} // namespace sema

class SemaTokenInjection : public SemaBase {
  std::unique_ptr<SemaDecorator> Decorators;
  std::unique_ptr<SemaNative> Native;

public:
  SemaTokenInjection(Sema &S);

  /// The block expression ({ Body }), entered with
  /// ActOnStartStmtExpr, its last statement given its value (a tail, a
  /// block, an if or a switch with a value). \p Tails are the tails read in
  /// Body; those given to the value are removed (the rest lack ';'). In a
  /// dependent context an if or switch with a value stays as written, its
  /// tails marked (CompoundStmt::endsWithTail), and the expression has a
  /// dependent type; TreeTransform::TransformStmtExpr calls this again with
  /// the instantiated statements. \p HasResult: a last expression statement
  /// written with ';' is the value (GNU). \p S may be null.
  ExprResult BuildBlockExpr(Scope *S, unsigned TemplateDepth,
                            SourceLocation LParenLoc, CompoundStmt *Body,
                            SourceLocation RParenLoc,
                            llvm::SmallPtrSetImpl<Stmt *> &Tails,
                            bool HasResult);

  /// 'operator return void' of the class type \p T (cv ignored,
  /// not a reference), found by lookup in T and returning T; else null.
  CXXMethodDecl *findReturnVoidOperator(QualType T, SourceLocation Loc);
  /// The call T::operator return void(), its access and deletion
  /// checked as for any call; ExprEmpty() when T has no such operator.
  ExprResult buildReturnVoidCall(QualType T, SourceLocation Loc);
  /// At the end of the body of \p FD (not dependent): gives the
  /// 'return;' statements whose return type was to be deduced their value,
  /// or has them deduce void as usual.
  void finishVoidReturns(FunctionDecl *FD,
                         SmallVectorImpl<ReturnStmt *> &VoidReturns);
  /// Returns T::operator return void() at the closing brace of
  /// \p FD (and of each handler of a function-try-block) if its end can be
  /// reached. For a coroutine, diagnoseCoroutineFallOff. Returns the body.
  Stmt *returnVoidAtEnd(FunctionDecl *FD, Stmt *Body, bool IsCoroutine,
                        bool HadErrors);
  /// A coroutine \p FD whose promise has only return_value, of a
  /// type V whose operator return void cannot be called here (inaccessible,
  /// deleted): an end that can be reached is that error (SemaCoroutine.cpp).
  void diagnoseCoroutineFallOff(FunctionDecl *FD, CoroutineBodyStmt *Body);
  ~SemaTokenInjection();

  /// Decorators (SemaDecorator.h), created on first use.
  SemaDecorator &decorators();
  /// The module that what tokens inserted into a namespace at \p D declare
  /// is attached to, if not the current one: at an instantiation (D or a
  /// context of it is a specialization), the module of the template, as
  /// for a friend defined in a class
  /// template; null otherwise.
  Module *instantiationModule(const Decl *D) const;

  /// Native compile-time code (SemaNative.h), created on first use.
  SemaNative &native();
  /// SemaNative::libraryDecls, if native code was used here.
  void nativeLibraryDecls(SmallVectorImpl<const NamedDecl *> &Decls);
  /// At the end of the translation unit: the note that native calls were not
  /// run (-fnative-calls=none or isolated), if one was not.
  void diagnoseNativeCallsNotRun();
  /// Code completion: the function template pattern whose kept
  /// body holds the completion point, and the site \p Site of its
  /// definition. Completion happens where the body is
  /// read, at an instantiation (completeInKeptBody). A kept member list,
  /// expression or generic lambda body is read only at an instantiation.
  void noteCompletionBody(FunctionDecl *FD, InjectionSite Site) {
    CompletionBody = FD;
    CompletionSite = std::move(Site);
  }
  /// At the end of a translation unit parsed for code completion whose
  /// completion point is not reached, for the body noted by
  /// noteCompletionBody:
  /// the first pending instantiation of the body is performed (the end of
  /// the unit would perform it; a completion run does not), else the body is
  /// read at the definition, as without the option.
  void completeInKeptBody();
  /// At the very end of the translation unit: SemaNative::release.
  void releaseNativeCode();
  /// Native code was to be run in this translation unit.
  bool usedNativeCode() const;

  /// Checks a call of a token injection builtin (including the test-only
  /// ones); called from Sema::CheckBuiltinFunctionCall after the checks of
  /// integer-constant arguments.
  ExprResult CheckBuiltinFunctionCall(unsigned BuiltinID, CallExpr *TheCall);

  /// The parser, which parses injected tokens. Set by the parser for its
  /// lifetime; null without a parser (AST input, after the parser is gone).
  sema::TokenInjectionHandler *getTokenInjectionHandler() const {
    return Handler;
  }
  void setTokenInjectionHandler(sema::TokenInjectionHandler *H) { Handler = H; }

  /// Returns the parser, or diagnoses at \p Loc that no parser is available
  /// and returns null.
  sema::TokenInjectionHandler *requireTokenInjectionHandler(SourceLocation Loc);

  /// \p FD is used; if it is a
  /// member function injected into a class template specialization whose
  /// body was kept at the specialization's completion, its body is read.
  void readInjectedBody(FunctionDecl *FD);

  /// The journal of the effects requested by the constant evaluator
  /// (SemaTokenInjectionEffects.cpp), created on first use.
  sema::EffectJournal &getEffectJournal();

  /// The tokens of the translation unit for token reflections and for the
  /// receivers of macro calls (recorded from the creation of Sema on); null
  /// without -ftoken-reflections and -fproc-macro.
  TokenRecorder *getTokenRecorder() const { return Recorder.get(); }

  /// The expansion log (-fdump-lang-injection) and the final class
  /// definitions (-fdump-lang-class-final); null when the dump is off.
  TokenInjectionDump *getInjectionDump() const { return InjectionDump.get(); }
  TokenInjectionDump *getClassFinalDump() const {
    return ClassFinalDump.get();
  }
  /// Keeps the records of the final class definitions without the dump, for
  /// the generated view (clang/Frontend/GeneratedView.h). Before parsing.
  void recordForGeneratedView();

  /// \name Symbol names of added members (SemaAddedMembers.cpp)
  ///
  /// A member that metaprogramming adds to a class attached to the
  /// global module keeps its external linkage, but its name carries the ABI
  /// tag "inj" + 16 hex digits, a hash of the tokens of the added
  /// member-declaration.
  ///@{

  /// The member-declaration with the tokens \p Toks as written (the pristine
  /// injected tokens) was added to \p Class and declared \p Decls: tags
  /// what carries the content tag, and returns the tag (empty: none).
  std::string onAddedMemberDeclaration(CXXRecordDecl *Class,
                                       ArrayRef<Decl *> Decls,
                                       ArrayRef<Token> Toks);
  /// The content tag of the member-declaration \p Toks ("inj" and the FNV-1a
  /// 64 hash of the canonical spellings of the tokens joined by spaces).
  std::string computeAddedMemberTag(ArrayRef<Token> Toks);
  /// \p D is being discarded or replaced, and another entity may take its
  /// name. The two are different entities: gives \p D the ABI tag "dis" + 16
  /// hex digits, a hash of the tokens \p Toks of its declaration, so that its
  /// linkage name differs from the other one's, in the same way in every
  /// translation unit.
  void tagDiscardedEntity(Decl *D, ArrayRef<Token> Toks);
  ///@}

  /// Test hooks: lexes the contents of the string literal \p Arg in place, so
  /// that the tokens have the locations of their characters in the source.
  /// Diagnoses at \p Loc and returns false if \p Arg is not a string literal
  /// without escape sequences (SemaTokenInjectionTest.cpp).
  bool lexTestTokens(const Expr *Arg, SourceLocation Loc,
                     SmallVectorImpl<Token> &Toks);

  /// \name Token sequence literals (SemaTokenSequence.cpp)
  /// ^^{ ... } is lowered to
  /// std::meta::__tokens_literal(__builtin_ti_token_seq(0, raw, piece...)):
  /// raw is a CXXTokenSequenceExpr of type std::meta::info without children
  /// whose slot tokens stand for the interpolations, and each piece is a call
  /// of a <meta> function that turns one interpolation into a token_sequence.
  ///@{

  /// The forms of an interpolation.
  enum class InterpolationKind {
    /// \\(e), ${e}, $name: __interp(e).
    Value,
    /// \\(p...): __interp_comma(p...); the argument is the pack expansion.
    Comma,
    /// \\(p...; sep): __interp_list(sep, p...); the arguments are the
    /// separator and the pack expansion.
    List,
  };

  /// Builds the piece of one interpolation written at \p Loc.
  ExprResult BuildTokenInterpolation(InterpolationKind K, SourceLocation Loc,
                                     MultiExprArg Args);

  /// Checks the argument \p E for a parameter marked __ti_constant_value (an
  /// operand of an interpolator, passed to a function of <meta>) where the
  /// call is built, also when an instantiation rebuilds it: the operand must
  /// satisfy std::meta::__interpolable (a token sequence, a token or a
  /// reflection), and naming a variable usable in constant expressions there
  /// is not an odr-use (Sema::CheckConstantValueOperand).
  ExprResult CheckInterpolationOperand(Expr *E);

  /// std::meta, for what literals, interpolations and macro calls need of
  /// <meta> (the literal's type, __interp, __interpolable,
  /// __queue_injection; <__meta/token_sequence.h>, which the compiler
  /// includes in every translation unit): found also where it is not
  /// visible (an importer of a module whose global module fragment has it).
  NamespaceDecl *literalMetaNamespace();

  /// The declarations of <meta> the compiler calls for literals,
  /// interpolations and macro calls. A named module's file keeps them
  /// (also a reduced BMI, where nothing exported names them), so that an
  /// importer that does not include <meta> can call the module's macros.
  void literalLibraryDecls(SmallVectorImpl<const NamedDecl *> &Decls);

  /// Builds the literal from the tokens between its braces \p Toks, with one
  /// slot token per interpolation, and the pieces of the interpolations.
  ExprResult ActOnTokenSequenceLiteral(SourceLocation OpLoc,
                                       SourceRange Braces,
                                       ArrayRef<Token> Toks,
                                       ArrayRef<Expr *> Pieces);
  ///@}

  /// \name Raw-token macro calls name!(...) (SemaMacroCall.cpp)
  ///@{

  /// The receiver of a call obj.name!(...) or obj->name!(...).
  struct MacroReceiver {
    /// The tokens of the postfix-expression obj as written.
    ArrayRef<Token> Tokens;
    /// The parsed object, for the friend macros of its class (ActOnMacroCall
    /// waits if it is type-dependent and not known).
    Expr *Object = nullptr;
    bool IsArrow = false;
    /// obj.name(...) of macros declared without '!' (spec 3.10): the
    /// candidates are those, and if none accepts the receiver and the
    /// arguments, the expression is the member access
    /// (MacroExpansion::NoneAccepted), not an error.
    bool OrMember = false;
  };

  /// The expansion of a macro call.
  struct MacroExpansion {
    /// The tokens; null after a diagnostic.
    const TokenSequence *Tokens = nullptr;
    /// No macro accepts a MacroReceiver::OrMember call: it is the member
    /// access. Not diagnosed.
    bool NoneAccepted = false;
    /// The consteval block the implementation ran in: what it queued
    /// comes before the tokens.
    const ConstevalBlockDecl *Block = nullptr;
    /// The call selected an expression macro: the tokens are one
    /// expression, parsed as a unit in place of the call (the receiver
    /// included).
    bool IsExpression = false;
    /// No tokens: the call depends on a template parameter and waits for the
    /// instantiation; not diagnosed. The
    /// parser keeps the call as an InjectedTokensExpr where it can, and
    /// diagnoses it elsewhere. IsExpression tells whether an expression macro
    /// was found.
    bool Dependent = false;
    /// The call selected a macro declared without '!': in the tokens the
    /// macro's own name is not a call again.
    bool Plain = false;

    static MacroExpansion dependent(bool IsExpression) {
      MacroExpansion E;
      E.IsExpression = IsExpression;
      E.Dependent = true;
      return E;
    }
  };

  /// Analyzes the arguments of a call at its first \p Limit positions (all of
  /// them for ~0u) where they are written, as an expression-list, into
  /// the expressions \p Out (one of type void for an argument that is no
  /// expression); \p More: the call has positions after them, which are not
  /// looked at; \p ImplArgs: the argument tokens for the implementation, those
  /// of the analyzed positions with their macro calls replaced by their
  /// results. False after an error (diagnosed).
  using MacroArgumentParser = llvm::function_ref<bool(
      unsigned Limit, SmallVectorImpl<Expr *> &Out, bool &More,
      SmallVectorImpl<Token> &ImplArgs)>;

  /// The call \p SS \p Name!(...) written at \p Site in the scope \p S, the
  /// name at \p NameLoc: looks up the macro (with a receiver of class type
  /// and no qualifier, the friend macros of its class and its bases first;
  /// then ordinary lookup, where an unqualified name ignores what is not a
  /// function), calls it with the token sequences of \p Receiver (empty
  /// without one) and \p Args as written, and evaluates the call. A
  /// \p Bracketless call name! has no arguments; with a receiver and no
  /// macro of that name, a static token_sequence member \p Name of the class
  /// of the object is the expansion. Its tokens are null after a diagnostic.
  ///
  /// If the name denotes expression macros, \p ParseArguments
  /// parses the arguments, the declaration is selected by overload
  /// resolution (with the object as the first argument of a receiver call;
  /// nothing is converted or evaluated), and its implementation is called
  /// with the same token sequences; the expansion is then one expression.
  ///
  /// \p TemplateArgs (null if none) are the explicit template arguments of
  /// name<args>!(...): the call is then an expression
  /// macro call whose overload resolution takes them, or, if the name
  /// denotes raw-token macro templates and no expression macros, a call of
  /// the specialization they name (every template argument given; no
  /// deduction).
  MacroExpansion ActOnMacroCall(Scope *S, CXXScopeSpec &SS,
                                IdentifierInfo *Name, SourceLocation NameLoc,
                                const TemplateArgumentListInfo *TemplateArgs,
                                const MacroReceiver *Receiver,
                                ArrayRef<Token> Args, bool Bracketless,
                                SourceRange Site,
                                MacroArgumentParser ParseArguments);

  /// The identifier "name!" under which the macros called name! are
  /// declared (no other lookup finds them).
  IdentifierInfo *getMacroIdentifier(IdentifierInfo *Name);

  /// The macros declared without '!' that ordinary lookup of \p Name
  /// (qualified by \p SS) finds from \p Sc: the first of them, or null when
  /// lookup finds anything else, or (unless \p ReceiverOnly) only receiver
  /// forms, whose name is a call only after '.' or '->' (spec 3.10).
  /// \p Choose, if given: whether a call chooses among them by its arguments
  /// (spec 3.4), as name!(...) does; a single declaration that takes '(...)'
  /// takes any call.
  FunctionDecl *findPlainMacro(Scope *Sc, CXXScopeSpec &SS,
                               IdentifierInfo *Name, SourceLocation NameLoc,
                               bool *Choose = nullptr,
                               bool ReceiverOnly = false);
  /// Whether obj.name(...), \p Object being obj, has candidates among the
  /// macros declared without '!' with a 'this' parameter: those ordinary
  /// lookup of \p Name finds from \p Sc and those found through the
  /// receiver's type (spec 3.10).
  bool hasPlainReceiverMacros(Scope *Sc, IdentifierInfo *Name,
                              SourceLocation NameLoc, Expr *Object);
  /// \name obj.name(...) at an instantiation (spec 3.10, 3a.5)
  /// A member access of the name \p Name whose object depended on a
  /// template parameter is \p Object now: the macros declared without '!'
  /// that ordinary lookup finds where the template is defined and those
  /// found through \p Object's type are tried before the member.
  ///@{
  /// Whether there are such macros with a 'this' parameter.
  bool hasPlainReceiverMacrosAtInstantiation(Expr *Object,
                                             const DeclarationNameInfo &Name);
  /// The call with the arguments \p Args (none and no brackets with
  /// \p Bracketless): the expansion of the macro that accepts \p Object and
  /// them, an error, or none if no macro accepts them (the member access).
  /// The implementation gets element tokens of \p Object and of \p Args.
  std::optional<ExprResult> substitutePlainReceiverCall(
      Expr *Object, bool IsArrow, const DeclarationNameInfo &Name,
      ArrayRef<Expr *> Args, bool Bracketless, SourceRange Site);
  ///@}
  /// The lookup of findPlainMacro into \p R: whether it found macros declared
  /// without '!' and nothing else.
  bool lookupPlainMacros(Scope *Sc, CXXScopeSpec &SS, IdentifierInfo *Name,
                         SourceLocation NameLoc, LookupResult &R);
  /// Calls \p Macro, declared without '!', with the arguments
  /// \p Args (the brackets included, or none) and an empty receiver.
  const TokenSequence *expandPlainMacro(Scope *Sc, FunctionDecl *Macro,
                                        SourceLocation NameLoc,
                                        ArrayRef<Token> Args, SourceRange Site,
                                        const ConstevalBlockDecl **Block);

  /// The macro that the call whose name is at \p NameLoc called, if any (for
  /// tools: clangd's hover and go-to-definition on the name of a macro call,
  /// which leaves no node in the AST).
  const FunctionDecl *getCalledMacro(SourceLocation NameLoc) const {
    return CalledMacros.lookup(NameLoc.getRawEncoding());
  }

  /// After "undeclared" for the operand \p SS \p NameInfo of '^^' in the
  /// scope \p S: notes the macro name! if there is one (macros cannot be
  /// reflected).
  void noteMacroOfName(Scope *S, CXXScopeSpec &SS,
                       const DeclarationNameInfo &NameInfo);

  /// Whether the unqualified name \p Name at \p NameLoc, followed by
  /// '<' ... '>' '!', can start a macro call with template arguments in the
  /// scope \p S: not if ordinary lookup finds a
  /// variable, a parameter, a data member, an enumerator or a non-type
  /// template parameter, for which a < b > !(c) is (a < b) > (!(c)), as
  /// a < b > (c) is (a < b) > (c). Diagnoses nothing.
  /// Whether \p Name, followed by '<', may begin a template-id: it does
  /// not name a variable (a < b is a comparison).
  bool mayNameTemplate(Scope *S, IdentifierInfo *Name, SourceLocation NameLoc);
  bool canBeMacroTemplateName(Scope *S, IdentifierInfo *Name,
                              SourceLocation NameLoc);

  /// What the name of a call \p SS \p Name! denotes, by ordinary lookup. The
  /// expression macros are one more kind here.
  enum class MacroNameKind {
    /// Nothing that makes name! without a bracket a call.
    None,
    /// A raw-token macro: name! is name!().
    RawMacro,
    /// Expression macros (among other functions): name! is name!().
    ExpressionMacro,
  };

  /// Classifies the name \p SS \p Name of a call name! in the scope \p S,
  /// the name at \p NameLoc. Diagnoses nothing.
  MacroNameKind classifyMacroName(Scope *S, CXXScopeSpec &SS,
                                  IdentifierInfo *Name, SourceLocation NameLoc);

  /// Whether \p T is std::meta::token_sequence (cv-qualified or not).
  bool isTokenSequenceType(QualType T);

  /// The evaluation of a macro call, shared by the macro call forms (raw-token,
  /// receiver, expression macros) and decorator macros (SemaDecorator):
  /// \p Call is the built call of the macro named \p Name at \p NameLoc,
  /// written at \p Site. Its result converts to \p SeqTy (token_sequence) as
  /// the operand of 'return' would, and is evaluated as a constant expression
  /// of its own; \p Source is what may queue injections during it (a
  /// decorator run). Writes the expansion log record \p DumpKind with the
  /// target \p DumpTarget. Returns the expansion; null after a diagnostic
  /// (an invalid \p Call has been diagnosed).
  const TokenSequence *
  evaluateMacroCall(ExprResult Call, QualType SeqTy, DeclarationName Name,
                    SourceLocation NameLoc, SourceRange Site,
                    StringRef DumpKind, StringRef DumpTarget = StringRef(),
                    const InjectionSource *Source = nullptr);

  ///@}

  /// \name Expression and operator macro declarations (SemaMacroCall.cpp)
  /// 'consteval name!(params) = impl;' and 'consteval operator@(params) =
  /// impl;' are rewritten by the parser to 'consteval decltype(auto)
  /// name(params);' (friend at class scope); the function gets a TIMacroAttr
  /// with the reflection of impl. The parameters serve overload resolution
  /// only; the function is never defined, called or odr-used.
  ///@{

  /// The function \p FD has been declared from a macro declaration of form
  /// \p Form (TIMacroAttr::MacroForm) whose implementation is \p Impl (null
  /// after an error): checks the implementation unless it is dependent and
  /// attaches the attribute (Sema::ActOnFunctionDeclarator).
  void ActOnMacroDeclaration(FunctionDecl *FD, unsigned Form, Expr *Impl,
                             bool AnyReceiver);

  /// The macro declaration \p FD has been checked as a redeclaration
  /// (Sema::ActOnFunctionDeclarator): one with the same name and parameters
  /// as an earlier one is an error.
  void checkMacroRedeclaration(FunctionDecl *FD);

  /// Instantiates the macro attribute \p A of a template for \p New
  /// (Sema::InstantiateAttrs): substitutes and checks the implementation.
  void instantiateMacroAttr(const MultiLevelTemplateArgumentList &Args,
                            const TIMacroAttr *A, Decl *New);

  /// The implementation function of the macro \p FD; null if \p FD is no
  /// macro, or if its implementation is erroneous or dependent.
  FunctionDecl *getMacroImplementation(const FunctionDecl *FD) const;

  /// A use of \p D at \p Loc other than a macro call (Sema::DiagnoseUseOfDecl):
  /// diagnoses and returns true if \p D is an expression or operator macro.
  /// The operator macro that overload resolution selects for the operator
  /// expression of the innermost OperatorMacroScope is not diagnosed: it is
  /// recorded there, and the result is true (the expression is not built),
  /// unless \p Rewritten (a rewritten candidate was selected).
  bool diagnoseMacroUse(const NamedDecl *D, SourceLocation Loc,
                        bool Rewritten = false);

  /// Active while the parser builds one operator expression, whose operator
  /// (the opening bracket of a[...] and a(...)) is at OpLoc (an invalid OpLoc
  /// stands for any operator, for the substitutions that probe which operator
  /// macro the known operands select): if overload resolution selects an
  /// operator macro for it, the expression is invalid without a diagnostic and
  /// the macro is getSelected(); the parser then expands it
  /// (ActOnOperatorMacro). An operator macro selected by a rewritten candidate,
  /// by a call written operator@(...), or outside such a scope is an error
  /// (diagnoseMacroUse).
  class OperatorMacroScope {
  public:
    OperatorMacroScope(SemaTokenInjection &TI, SourceLocation OpLoc)
        : TI(TI), Prev(TI.InnermostOperatorMacro), OpLoc(OpLoc) {
      TI.InnermostOperatorMacro = this;
    }
    ~OperatorMacroScope() { TI.InnermostOperatorMacro = Prev; }
    OperatorMacroScope(const OperatorMacroScope &) = delete;
    OperatorMacroScope &operator=(const OperatorMacroScope &) = delete;

    FunctionDecl *getSelected() const { return Selected; }

  private:
    friend class SemaTokenInjection;
    SemaTokenInjection &TI;
    OperatorMacroScope *Prev;
    SourceLocation OpLoc;
    FunctionDecl *Selected = nullptr;
  };

  /// The non-member operator macros operator= , operator[] and operator() for
  /// the operator expression of the innermost OperatorMacroScope, its
  /// operator at \p OpLoc: C++ looks up only members for these operators;
  /// their non-member declarations, which can only be operator macros, are
  /// found by unqualified lookup and argument-dependent lookup as for the
  /// other operators, and added to \p CandidateSet for the operands \p Args
  /// (the object first).
  void addNonMemberOperatorMacros(OverloadedOperatorKind Op,
                                  SourceLocation OpLoc, ArrayRef<Expr *> Args,
                                  OverloadCandidateSet &CandidateSet);

  /// An operator expression rebuilt by a substitution (TemplateInstantiator:
  /// an operator of the template whose operands were type-dependent, one
  /// step of an expanded fold expression), built by \p Build with the
  /// substituted operands \p Operands (the left or only operand, the callee
  /// or the object first). If overload resolution selects an operator macro
  /// for the operator at \p OpLoc, the macro is called with element tokens
  /// of the operands (receiver: the first; args: the others, separated by
  /// commas) and its expansion is parsed as one expression where the
  /// substitution is (names looked up from there): that is the result. In
  /// an OperatorMacroScope (a probe, or an expression the parser builds)
  /// nothing changes.
  ExprResult substituteOperator(SourceLocation OpLoc, ArrayRef<Expr *> Operands,
                                llvm::function_ref<ExprResult()> Build);

  /// Appends element tokens of \p Exprs, separated by commas, at \p Loc to
  /// \p Out (TokenSequence::makeElementToken; the text names an element of
  /// a function parameter pack name#index).
  void makeElementTokens(ArrayRef<Expr *> Exprs, SourceLocation Loc,
                         SmallVectorImpl<Token> &Out);

  /// The operator macro \p Macro, selected for the operator at \p OpLoc in
  /// the scope \p S (OperatorMacroScope), whose operator expression is
  /// written at \p Site: calls its implementation with the token sequences
  /// \p Receiver (the left or only operand as written) and \p Args (the
  /// right operand, or what is between the brackets of a[...] and a(...)),
  /// and evaluates the call. Returns the expansion; null after a diagnostic.
  /// The operator macro operator[] or operator() (\p Op) declared
  /// with '...' that the object \p Object selects for the operator at
  /// \p OpLoc, whose operands are the tokens between the brackets; null if
  /// there is none. If several are equally good, the ambiguity is diagnosed,
  /// \p Ambiguous is set and null is returned.
  FunctionDecl *selectRawBracketMacro(OverloadedOperatorKind Op,
                                      SourceLocation OpLoc, Expr *Object,
                                      bool &Ambiguous);

  /// Whether \p Block is the consteval block of an operator
  /// macro call, chosen after its expression was read: its input is at the
  /// end.
  bool isOperatorMacroBlock(const ConstevalBlockDecl *Block) const {
    return OperatorMacroBlocks.contains(Block);
  }

  const TokenSequence *ActOnOperatorMacro(Scope *S, FunctionDecl *Macro,
                                          ArrayRef<Token> Receiver,
                                          ArrayRef<Token> Args,
                                          SourceLocation OpLoc,
                                          SourceRange Site);

  /// The operand \p Found of '^^' at \p CaretCaretLoc: if it names a macro,
  /// the reflection of its implementation (an error if the name has more
  /// than one declaration); std::nullopt otherwise.
  std::optional<ExprResult> reflectMacroName(SourceLocation CaretCaretLoc,
                                             SourceRange Range,
                                             const LookupResult &Found);
  ///@}

  ///@{
  /// Whether the innermost macro call being evaluated is written with '->'
  /// (std::meta::macro_receiver_is_arrow); std::nullopt outside the
  /// evaluation of a macro call.
  /// \name Preprocessor macros from code (SemaPreprocessorMacros.cpp); see
  /// TokenInjectionSema.
  ///@{
  SourceLocation getPreprocessorPoint(SourceLocation EvalLoc);
  unsigned getPreprocessorCounter();
  const TokenSequence *preprocess(const ReflectedPreprocessorPart *Defs,
                                  const ReflectedPreprocessorPart *TU,
                                  const ReflectedPreprocessorPart *Place,
                                  const TokenSequence *In, SourceLocation Loc,
                                  std::string &Error);
  ///@}

  std::optional<bool> getMacroReceiverIsArrow() const {
    if (MacroCallArrows.empty())
      return std::nullopt;
    return MacroCallArrows.back();
  }
  ///@}

  /// \name Injection at template instantiation
  /// (SemaTokenInjectionHandler.cpp)
  /// A consteval block of a template is evaluated once per instantiation,
  /// and what it injects is parsed there: members of a class template
  /// specialization, statements of a function. In a function the block's
  /// statement is a placeholder (InjectedTokensStmt) that records the names
  /// visible at the block; template parameters are bound to their arguments.
  ///@{

  /// Where the tokens that the consteval blocks instantiated in one context
  /// inject are parsed: a class template specialization (for its member
  /// walk) or a function (for one placeholder). Scopes nest; the innermost
  /// one whose context is Sema's current context receives the next block.
  class InstantiationScope {
  public:
    /// The member walk of \p Instantiation, a specialization of the class
    /// template (or member class) \p Pattern with \p TemplateArgs
    /// (Sema::InstantiateClassImpl).
    InstantiationScope(SemaTokenInjection &TI, CXXRecordDecl *Instantiation,
                       const CXXRecordDecl *Pattern,
                       const MultiLevelTemplateArgumentList &TemplateArgs);
    /// One placeholder in the function being instantiated (Sema's current
    /// context), whose names are bound by \p Site; the statements parsed
    /// are appended to \p Stmts. With \p CodeArgs, the statements are read
    /// as the pattern's code at \p CodeSite and substituted with those
    /// arguments.
    InstantiationScope(SemaTokenInjection &TI, InjectionSite Site,
                       SmallVectorImpl<Stmt *> &Stmts,
                       const MultiLevelTemplateArgumentList *CodeArgs = nullptr,
                       InjectionSite CodeSite = InjectionSite());
    ~InstantiationScope();
    InstantiationScope(const InstantiationScope &) = delete;
    InstantiationScope &operator=(const InstantiationScope &) = delete;

    /// Parses \p Seq, injected at \p Site, into the context (or into the
    /// namespace \p Target).
    void inject(Decl *Target, const TokenSequence *Seq, SourceRange Site);

    /// The member walk has instantiated the member \p Member of the pattern
    /// as \p NewMember (null if it failed): the access an access-specifier
    /// in injected tokens left in effect applies to the members of the
    /// pattern up to its next access-specifier.
    void noteInstantiatedMember(Decl *Member, Decl *NewMember);

    /// The member walk instantiates the members of a copy of the pattern
    /// with \p F (members read as template code: readMembersAsTemplateCode).
    void setCopyInstantiation(llvm::function_ref<void(CXXRecordDecl *)> F) {
      InstantiateCopy = F;
    }

  private:
    friend class SemaTokenInjection;
    const InjectionSite &getSite();

    SemaTokenInjection &TI;
    InstantiationScope *Prev;
    DeclContext *Context;
    /// The class: its pattern and arguments, from which the site is made on
    /// first use.
    const CXXRecordDecl *Pattern = nullptr;
    const MultiLevelTemplateArgumentList *TemplateArgs = nullptr;
    std::optional<InjectionSite> Site;
    /// The function: where the statements go; and, if they are read as the
    /// pattern's code, the arguments they are substituted with and the site.
    SmallVectorImpl<Stmt *> *Stmts = nullptr;
    const MultiLevelTemplateArgumentList *CodeArgs = nullptr;
    InjectionSite CodeSite;
    /// The class: the access in effect by the pattern's access-specifiers,
    /// and the access injected tokens left in effect (AS_none: none).
    AccessSpecifier PatternAccess = AS_none;
    AccessSpecifier InjectedAccess = AS_none;
    /// The class: instantiates the members of a copy of the pattern.
    llvm::function_ref<void(CXXRecordDecl *)> InstantiateCopy;
    /// InstantiateConstevalBlock waits for its block / the block.
    bool AwaitingBlock = false;
    const ConstevalBlockDecl *Block = nullptr;
  };

  /// Instantiates a consteval block whose call \p Call has been substituted,
  /// at \p Loc (TemplateDeclInstantiator::VisitConstevalBlockDecl): builds
  /// and evaluates it, then parses what it queued, in the innermost
  /// instantiation scope of Sema's current context.
  Decl *InstantiateConstevalBlock(SourceLocation Loc, Expr *Call,
                                  AccessSpecifier AS,
                                  const ConstevalBlockDecl *Pattern);
  /// \name Dependent bases at an instantiation
  /// Unqualified names in tokens parsed at an instantiation, as code of the
  /// specialization, are looked up as if the tokens were written in the
  /// template: they do not find members of a base that depends on a
  /// template parameter (CXXBaseSpecifier::isTIDependentInTemplate), as in
  /// standard C++.
  ///@{
  /// A parse of tokens whose site is at an instantiation begins / ends.
  void beginParseAtInstantiation() { ++ParsesAtInstantiation; }
  void endParseAtInstantiation() {
    if (!--ParsesAtInstantiation)
      SkippedBaseMember = nullptr;
  }
  /// Whether unqualified lookup in a class skips the base \p Base: a parse
  /// at an instantiation is going on and \p Base depends on a template
  /// parameter.
  bool skipsBase(const CXXBaseSpecifier &Base) const;
  /// Unqualified lookup skipped \p D, a member of a base skipsBase()
  /// names; the diagnostic of a lookup of its name that finds nothing says
  /// so (takeSkippedBaseMember()).
  void noteSkippedBaseMember(NamedDecl *D) { SkippedBaseMember = D; }
  /// The member noteSkippedBaseMember() recorded if it is named \p Name; in
  /// template code read with the arguments known, a member \p Name of a
  /// base of the class being instantiated.
  NamedDecl *takeSkippedBaseMember(DeclarationName Name);
  /// \p Name, which a lookup in the expansion of an operator macro
  /// read in a lambda did not find, names a local variable or parameter of a
  /// function the lambda is in. What a lambda captures is decided by the
  /// expression as written, so it is not captured: reports that, naming the
  /// variable and the macro. True if it did.
  /// \p Bound, named unqualified
  /// at \p Loc in a member body of a class template, was found at the
  /// definition in a base or a namespace; if the specialization being
  /// instantiated now has a member of that name that its pattern does not
  /// declare (added by a decorator, an on_derived hook or a consteval block),
  /// warns, unless \p Bound is virtual and the added member overrides it.
  void warnIfHiddenByAddedMember(const NamedDecl *Bound, SourceLocation Loc);

private:
  /// For warnIfHiddenByAddedMember: the names an instantiated class has that
  /// its pattern does not declare, found once per class after its
  /// instantiation.
  llvm::DenseMap<const CXXRecordDecl *, SmallVector<DeclarationName, 1>>
      AddedMemberNames;
  bool hasAddedMember(const CXXRecordDecl *RD, const CXXRecordDecl *Pattern,
                      DeclarationName Name);
  /// For tagDiscardedEntity: how many entities with the same declaration
  /// tokens (by hash) were discarded in a scope.
  llvm::DenseMap<std::pair<const DeclContext *, uint64_t>, unsigned>
      DiscardedInScope;

public:
  /// \p Var, named at \p Loc by an expansion in the body of the
  /// generic lambda at \p LambdaLoc read at the instantiation of its call
  /// operator, is not captured: the error names the innermost macro call the
  /// expansion comes from (its record, CalledMacros), or the injection.
  void diagnoseUncapturedInExpansion(SourceLocation Loc, const ValueDecl *Var,
                                     SourceLocation LambdaLoc);
  bool diagnoseUncapturedInOperatorExpansion(DeclarationName Name,
                                             SourceLocation Loc);
  /// Whether the base that add_base adds to \p RD depends on a template
  /// parameter: \p RD is being instantiated, the call is evaluated for a
  /// consteval block of the template, and the argument that gives the base
  /// depends on a template parameter there. \p Calls are the calls the
  /// evaluation is in, the add_base call first: an argument in a function
  /// the block calls is followed through the parameters it reads to the
  /// arguments of the call, up to the block (where it cannot be followed:
  /// whether the block depends on one).
  bool addedBaseIsDependent(
      const CXXRecordDecl *RD,
      ArrayRef<TokenInjectionSema::EvaluationCall> Calls) const;
  ///@}

  /// The consteval block \p D has been created and is about to be evaluated
  /// (Sema::BuildConstevalBlockDeclaration).
  void noteConstevalBlock(const ConstevalBlockDecl *D);

  /// The site of the class template specialization or function \p DC if it
  /// is being instantiated (the innermost instantiation scope of \p DC): its
  /// frames bind the names of the template parameters to the arguments, and
  /// in a function those of the locals at the consteval block. Null
  /// otherwise.
  const InjectionSite *getInstantiationSite(const DeclContext *DC);

  /// The site of code given to a specialization (std::meta::set_body
  /// and set_initializer by a decorator that runs per specialization), in
  /// \p Context, at \p Loc: one frame that binds the names of the template
  /// parameters of \p Pattern and of the templates enclosing it to their
  /// arguments \p Args, as for the site of a class template specialization.
  InjectionSite
  makeSpecializationSite(const Decl *Pattern, DeclContext *Context,
                         const MultiLevelTemplateArgumentList &Args,
                         SourceLocation Loc);
  /// Whether code given to a specialization of \p Pattern is read as
  /// template code (parseAsTemplateCode) and then instantiated: a template
  /// parameter of \p Pattern or of a template enclosing it is a pack, which
  /// a specialization site cannot bind.
  bool readsAsTemplateCode(const Decl *Pattern) const;
  /// Parses \p Seq, injected at \p Range, as statements of the function
  /// pattern at the template-code site \p At, and appends each substituted
  /// with \p Args to \p Out.
  void injectStatementsAsTemplateCode(
      const TokenSequence *Seq, SourceRange Range, const InjectionSite &At,
      const MultiLevelTemplateArgumentList &Args, SmallVectorImpl<Stmt *> &Out);
  /// Parses \p Toks, code given to a specialization of \p Pattern, at
  /// position \p P as template code: in \p Context, a context of the
  /// pattern, with the template parameters of \p Pattern and of the templates
  /// enclosing it in scope, and macro calls and blocks that need one decided
  /// with the specialization's arguments \p Args (as template code parsed at
  /// an instantiation). What it declares is dependent; the caller
  /// instantiates it with \p Args.
  bool parseAsTemplateCode(const Decl *Pattern, DeclContext *Context,
                           InjectedPosition P, ArrayRef<Token> Toks,
                           Decl *Owner,
                           const MultiLevelTemplateArgumentList &Args,
                           SourceLocation Loc, InjectedResult &Result);
  /// Adds to \p Site a frame naming what is visible at the local variable
  /// \p Inst, instantiated from \p Pattern, as the instantiations of the
  /// names visible at \p Pattern in the body of its function: the
  /// parameters, the declarations before it in the enclosing blocks and
  /// statements, and, if \p WithVariable, \p Inst itself (its
  /// initializer; not for the tokens that replace it).
  void addLocalFrame(InjectionSite &Site, const VarDecl *Pattern,
                     VarDecl *Inst, bool WithVariable = true);

  /// add_members from a decorator that runs per specialization: parses
  /// \p Seq, injected at \p Site, as members of the class template
  /// specialization \p RD if it is being instantiated (its innermost
  /// instantiation scope), as the tokens a consteval block of its pattern
  /// injects. False (nothing done) if \p RD is not being instantiated.
  bool injectIntoInstantiatedClass(const CXXRecordDecl *RD,
                                   const TokenSequence *Seq, SourceRange Site);

  /// replace of a block-scope declaration at its instantiation: parses \p Seq,
  /// injected at \p Site, as statements in place of the declaration being
  /// instantiated (InjectedTokensForm::Declaration); what they declare is
  /// appended to \p Declared. False if no declaration of a block is being
  /// instantiated.
  bool injectIntoInstantiatedBlock(const TokenSequence *Seq, SourceRange Site,
                                   SmallVectorImpl<Decl *> &Declared);

  /// The name of the template parameter \p Param bound to its argument in
  /// \p Args, for injected tokens parsed at \p Loc: a type alias for a type
  /// parameter, for a non-type parameter a name whose use is the argument
  /// (BuildBoundParameterRef; it is no object), for a template template
  /// parameter a using-declaration of the argument template. Null if
  /// \p Param is not bound: its level is not substituted or it is a pack.
  NamedDecl *bindTemplateParameter(const NamedDecl *Param,
                                   const MultiLevelTemplateArgumentList &Args,
                                   SourceLocation Loc);

  /// A reference at \p Loc to \p D (Sema::BuildDeclarationNameExpr): if \p D
  /// is the binding of a non-type template parameter, the argument as an
  /// expression; std::nullopt otherwise.
  std::optional<ExprResult> BuildBoundParameterRef(const NamedDecl *D,
                                                   SourceLocation Loc);

  /// The placeholder for what \p Generator (a consteval block's statement)
  /// or the fixed tokens \p Tokens (may be null) inject at instantiation,
  /// parsed with the names of \p Site visible, as \p Form.
  InjectedTokensStmt *BuildInjectedTokensStmt(
      const InjectionSite &Site, Stmt *Generator, const TokenSequence *Tokens,
      SourceRange Range, InjectedTokensForm Form);

  /// The expression that waits for the instantiation as the
  /// tokens \p Tokens (a macro call that depends on a template parameter,
  /// as written at \p Range), parsed with the names of \p Site visible.
  /// \p Operands: the receiver and arguments as parsed (they make it name
  /// the packs they name); \p Call: the call as written (its mangling).
  ExprResult BuildInjectedTokensExpr(const InjectionSite &Site,
                                     const TokenSequence *Tokens,
                                     SourceRange Range,
                                     ArrayRef<Expr *> Operands,
                                     const InjectedTokensCall &Call);

  ///@}

  /// \name Template code parsed at an instantiation
  /// (SemaTokenInjectionHandler.cpp)
  /// The tokens of a macro call that is a dependent expression
  /// (InjectedTokensExpr) are parsed at each instantiation as code of the
  /// template, where they stand: in the context of the pattern, with the names
  /// it recorded (function parameter packs included) and its template
  /// parameters in scope. The instantiator then substitutes what was parsed, as
  /// any template code: a pack expansion in the tokens expands, a discarded
  /// branch of 'if constexpr' is not instantiated. Macro calls in the tokens
  /// are not deferred again; one that depends on a template parameter is
  /// decided with the arguments of the instantiation (substituteKnown), and
  /// waits for the substitution (an InjectedTokensExpr) where they do not
  /// decide it (an element of a pack, a local not yet instantiated).
  ///@{

  /// Parses the tokens of \p E as one expression of the template.
  /// With -fexperimental-macro-support, the body of a function
  /// template or of a generic lambda's call operator that uses macros or
  /// blocks, kept as the tokens \p Toks (from '{', ':' or 'try') with the
  /// names of \p Site, and read at each instantiation: a compound statement
  /// whose only statement is an InjectedTokensStmt of the form FunctionBody.
  Stmt *BuildKeptTemplateBody(const InjectionSite &Site, ArrayRef<Token> Toks);
  /// An expression part of a template (a default argument, a
  /// noexcept operand, a variable template's initializer) that uses macros
  /// or blocks, kept as the waiting expression of its tokens \p Toks with the
  /// names of \p Site.
  ExprResult BuildKeptTemplateExpression(const InjectionSite &Site,
                                         ArrayRef<Token> Toks);
  /// The kept body of \p FD (BuildKeptTemplateBody), null if its body is
  /// not kept; also while it is being read.
  InjectedTokensStmt *keptTemplateBody(const FunctionDecl *FD) const;
  /// Whether the kept body of \p FD is being read.
  bool isReadingTemplateBody(const FunctionDecl *FD) const;
  /// Reads the kept member list of the class template pattern
  /// \p Pattern (TIKeptMembersAttr) for its specialization \p Instantiation,
  /// as template code with the arguments \p Args known, into a dependent
  /// copy of the pattern, which it returns: the specialization's members are
  /// instantiated from it. Before a block of the member list runs, \p
  /// BeforeBlock is called with the copy: it opens the specialization and
  /// instantiates the members read so far.
  CXXRecordDecl *
  readClassMembersAt(CXXRecordDecl *Instantiation, CXXRecordDecl *Pattern,
                     const MultiLevelTemplateArgumentList &Args,
                     SourceLocation Loc,
                     llvm::function_ref<void(CXXRecordDecl *)> BeforeBlock);
  /// For CTAD, the macro calls of a constructor declaration read at
  /// the definition run once; each read of the member list uses their
  /// expansions (by the location of the macro's name). While \p Into is
  /// set, the expansions are collected there; those of a declaration that
  /// was read are kept with the member list (TIKeptMembersAttr Once, made by
  /// BuildOnceExpansion).
  using OnceExpansion = std::pair<SourceLocation, const TokenSequence *>;
  void collectOnceExpansions(SmallVectorImpl<OnceExpansion> *Into) {
    CollectingOnce = Into;
  }
  Expr *BuildOnceExpansion(const InjectionSite &Site,
                           const OnceExpansion &Once);
  /// While a member list of \p RD is read (or what goes with it), the copy
  /// it is read into: a qualifier that names the class (the current
  /// instantiation, C<T>::) names the copy. Otherwise \p RD.
  CXXRecordDecl *readCopyOf(CXXRecordDecl *RD) const;
  /// An out-of-class definition of a member of \p Pattern was
  /// kept as \p Kept after specializations of it were read: it is read
  /// into their copies now.
  void readOutOfClassDefinitionForExisting(CXXRecordDecl *Pattern,
                                           Expr *Kept);
  /// The pattern whose kept member list is being read into \p Copy, or null.
  CXXRecordDecl *classMembersReadPattern(const CXXRecordDecl *Copy) const;
  /// The copy the members of the specialization \p Instantiation were
  /// instantiated from (readClassMembersAt), or null.
  CXXRecordDecl *classMembersRead(const CXXRecordDecl *Instantiation) const;
  /// While the member list of the specialization \p
  /// Instantiation is read into its copy, the copy, and in \p Bound the
  /// site of the read with the template parameters bound to the arguments
  /// (what is checked there is checked as at the instantiation); else null.
  CXXRecordDecl *classMembersBeingRead(const CXXRecordDecl *Instantiation,
                                       const InjectionSite *&Bound) const;
  /// While the kept body of the specialization \p Instantiation
  /// is read (into its pattern), the pattern; else null.
  FunctionDecl *templateBodyBeingRead(const DeclContext *Instantiation) const;
  /// The statements \p Stmts a trial parsed into a kept body read
  /// at an instantiation (template code) are checked as at the
  /// instantiation: each that names only what is known is substituted with
  /// the arguments, and what that declares is taken out again. False if a
  /// substitution fails.
  bool checkWithKnownArguments(ArrayRef<Stmt *> Stmts);
  /// Reads the kept body of \p FD for the instantiation with \p Args, in
  /// its context (the parameters of the specialization are in the current
  /// instantiation scope). \p FD has it, and the declarations it made, until
  /// endTemplateBodyRead, which gives back what it had before (the kept
  /// body, or what a read for another specialization that is going on
  /// made). Returns the body, null if there is none (an error).
  Stmt *readTemplateBodyAt(FunctionDecl *FD,
                           const MultiLevelTemplateArgumentList &Args);
  /// Reads \p Toks, a body given to a specialization of the function
  /// template pattern \p FD at \p Loc, as the body of \p FD until
  /// endTemplateBodyRead: template code, with \p Args known. False if it
  /// cannot be read.
  bool readGivenBodyAt(FunctionDecl *FD, ArrayRef<Token> Toks,
                       SourceLocation Loc,
                       const MultiLevelTemplateArgumentList &Args);
  void endTemplateBodyRead(FunctionDecl *FD);
  /// The names visible to the kept code \p S, read as template code with the
  /// arguments \p Args known (defined with the template instantiator).
  /// The site of the kept code \p S, kept outside any template (its names
  /// are as they were found).
  InjectionSite keptSiteOutsideTemplates(const InjectedTokensStmt *S);
  InjectionSite keptCodeSite(InjectedTokensStmt *S,
                             const MultiLevelTemplateArgumentList &Args,
                             SourceLocation Loc, bool AsTemplateCode = true);

  ExprResult
  ParseTemplateCodeAtInstantiation(const InjectedTokensExpr *E,
                                   const InjectionSite &Site,
                                   const MultiLevelTemplateArgumentList &Args);

  /// In template code read for a specialization of a function template (a
  /// body given to it), the parameter \p P of the specialization: the
  /// pattern's parameter that gives it, an element of a pack indexed in it.
  /// Empty if \p P is not one.
  ExprResult parameterOfSpecialization(const ParmVarDecl *P,
                                       SourceLocation Loc);

  /// Whether template code is being parsed at an instantiation, in Sema's
  /// current context (no other parse or instantiation has intervened).
  bool isParsingTemplateCode() const;
  /// A local class whose decorators run per
  /// specialization, at its end in template code read with the arguments
  /// known: instantiated now, in the specialization, so that its decorators
  /// see it with the arguments known and what they define is seen by the
  /// rest of the code; the instantiation of the code takes it
  /// (TemplateInstantiator::TransformDefinition).
  void instantiateDecoratedLocalInRead(CXXRecordDecl *RD);
  /// While such a class is instantiated: a local of the code read before it
  /// that it uses, instantiated then too (FindInstantiatedDecl); otherwise
  /// null.
  NamedDecl *instantiateLocalForRead(const Decl *D);
  /// Whether \p D, a local of template code read with the arguments known,
  /// was instantiated where it was read.
  bool instantiatedInRead(const Decl *D) const {
    return !InstantiatedInRead.empty() && InstantiatedInRead.contains(D);
  }

private:
  struct TemplateCodeParse;
  /// The read in which a local class is being instantiated
  /// (instantiateDecoratedLocalInRead), and the locals instantiated so.
  TemplateCodeParse *EarlyRead = nullptr;
  llvm::DenseSet<const Decl *> InstantiatedInRead;
  /// noteSourceLocationOf.
  llvm::DenseMap<SourceLocation, SourceLocation> ExpansionLocationsOf;
  /// The notes of \p Notes other than \p Reported, without the calls made
  /// in system headers.
  void noteUserCalls(ArrayRef<PartialDiagnosticAt> Notes,
                     const PartialDiagnosticAt *Reported);
  /// Whether the exception thrown at \p Thrown has been reported for the
  /// evaluation of the expression at \p Evaluated in the current
  /// instantiation; records it if not.
  bool reportedBefore(SourceLocation Evaluated, SourceLocation Thrown);
  /// The escaped exceptions reported: the evaluated expression's place, the
  /// throw and the point of instantiation.
  llvm::DenseSet<std::tuple<SourceLocation::UIntTy, SourceLocation::UIntTy,
                            SourceLocation::UIntTy>>
      ReportedEscapes;

public:
  /// Whether a kept member list of a class template, or a kept out-of-class
  /// definition of one of its members, is being read for a specialization
  /// (-fexperimental-macro-support).
  bool isReadingKeptClassCode() const { return !ClassMemberReads.empty(); }
  /// In template code parsed at an instantiation, the
  /// number of elements of the pack \p Pack (a template parameter pack or a
  /// function parameter pack), if it is known.
  UnsignedOrNone packSizeAtInstantiation(const NamedDecl *Pack) const;
  /// The element of a pack expansion the template code being parsed is a
  /// copy for, if any.
  UnsignedOrNone templateCodePackIndex() const {
    return InnermostTemplateCode ? InnermostTemplateCode->PackIndex
                                 : std::nullopt;
  }

  /// A static block, whose 'static' is at \p StaticLoc, is parsed
  /// as the body of a function or a lambda declared there.
  void noteStaticBlock(SourceLocation StaticLoc) {
    StaticBlocks.insert(StaticLoc.getRawEncoding());
  }
  /// The static data member that runs a static block of a class is named at
  /// \p NameLoc. It may be a member of an unnamed class, which a block may be
  /// in, though a declared static data member may not.
  void noteStaticBlockRunner(SourceLocation NameLoc) {
    StaticBlockRunners.insert(NameLoc.getRawEncoding());
  }
  bool isStaticBlockRunner(SourceLocation NameLoc) const {
    return StaticBlockRunners.contains(NameLoc.getRawEncoding());
  }
  /// Whether the decision if the runner \p Var of a static block joins the
  /// initializers of the module \p M waits for the end of the translation
  /// unit: its class is unnamed and may get a typedef name for linkage after
  /// it, and the decision depends on its linkage. Then it is noted.
  bool deferStaticBlockRunnerInit(VarDecl *Var, Module *M);
  /// At the end of the translation unit: decides for the runners
  /// deferStaticBlockRunnerInit noted.
  void addDeferredStaticBlockRunnerInits();
  /// Whether \p FD is the function or lambda call operator that the block of
  /// a static block is parsed as: a return or a coroutine keyword in it
  /// would leave the block or act on the enclosing function.
  bool isStaticBlockFunction(const FunctionDecl *FD) const;

  /// The specialization whose member the declarator being matched with its
  /// template headers declares, if token injection added that member to the
  /// specialization, an implicit instantiation: the member is its alone, and
  /// is defined as a member of an explicitly specialized class is, without
  /// 'template<>' (Sema::MatchTemplateParametersToScopeSpecifier).
  const ClassTemplateSpecializationDecl *AddedMemberOwner = nullptr;
  /// The specialization \p SS names if \p Name is a member token injection
  /// added to it and it is an implicit instantiation; else null.
  const ClassTemplateSpecializationDecl *
  addedMemberOwner(const CXXScopeSpec &SS, DeclarationName Name);

  /// Whether \p RD may have members that are not known yet: it has a
  /// dependent base.
  bool hasUnknownMembers(const CXXRecordDecl *RD) const {
    return RD->hasAnyDependentBases();
  }

  /// \name Lookup in template code that waits
  /// Unqualified and namespace-qualified names in tokens of a template that
  /// wait for the instantiation (a dependent expression) are looked up as
  /// of the point
  /// where the tokens start: a namespace-scope declaration made after it
  /// is not found, nor a using-directive or using-declaration at namespace
  /// scope after it, nor a hidden friend that a namespace-scope declaration
  /// after it makes visible. Argument-dependent lookup is not limited.
  /// The point (a lookup mark) is a position in the ASTContext's
  /// allocator, which allocates declarations in the order they are made.
  ///@{

  /// The mark of tokens that start to wait here: the active one at this
  /// level of instantiation, if any (a call that waits inside a region
  /// parsed at its instantiation takes the region's), else the current
  /// point.
  uint64_t getLookupMarkNow();
  /// The site of tokens of a template that wait for its instantiation:
  /// InjectionSite::capture with the lookup mark getLookupMarkNow().
  InjectionSite captureWaitingSite(Scope *S, DeclContext *Context,
                                   unsigned TemplateDepth, SourceLocation Loc);
  /// Records the end of the definition of the templated class \p RD: code
  /// parsed at the instantiation of a class template sees the names
  /// declared by the whole definition of the template.
  void noteTemplatedClassEnd(const CXXRecordDecl *RD);
  /// If \p Notes (of an evaluation that failed) say that a
  /// std::meta::exception escaped, reports its message as the error, at its
  /// where() in user code, else at the declaration of the entity the
  /// exception carries, else at the user's call that reached the library,
  /// else at \p Fallback; followed by the notes of the calls in user code.
  /// \p AtCall (a macro, whose call is \p Fallback): a where() in the
  /// function that threw, the default one, gives the call instead, with a
  /// note at the throw. False otherwise.
  bool diagnoseEscapedMetaException(ArrayRef<PartialDiagnosticAt> Notes,
                                    SourceLocation Fallback,
                                    bool AtCall = false);
  /// If the first of \p Notes, those of an evaluation that failed, is the
  /// reason a library function gave at its call in a system header
  /// (std::meta::queue_resume_at), reports it as the error at \p At,
  /// followed by the notes of the calls in user code, and returns true.
  bool diagnoseLibraryFailure(ArrayRef<PartialDiagnosticAt> Notes,
                              SourceLocation At);
  /// Makes \p Mark (0: none) the active lookup mark for its lifetime. A
  /// mark applies only at the level of instantiation it was made active at:
  /// instantiations that the parse causes look up as usual. Declarations
  /// made during its lifetime (by the code parsed under it) are found.
  class LookupMarkScope {
  public:
    LookupMarkScope(SemaTokenInjection &TI, uint64_t Mark);
    ~LookupMarkScope();

  private:
    SemaTokenInjection &TI;
    uint64_t SavedMark;
    unsigned SavedLevel;
    uint64_t SavedStart;
  };
  /// A lookup mark is a point in the order in which a file added
  /// declarations of namespace scope (ASTContext::getTIDeclOrder): the file
  /// (0: this translation unit; else the module file index of the AST file,
  /// as in GlobalDeclID) and the order of the next declaration there.
  static uint64_t makeLookupMark(unsigned File, uint64_t Order) {
    return Order ? (uint64_t(File) << 48) | Order : 0;
  }
  /// The order of \p Mark, for the file that writes it (ASTWriterStmt): a
  /// mark of another file is before every declaration of the writing file.
  static uint64_t lookupMarkOrderInFile(uint64_t Mark) {
    if (!Mark)
      return 0;
    return Mark >> 48 ? 1 : Mark;
  }
  /// Adds the order of the declarations of an AST file (record
  /// TI_DECL_ORDERS): \p File as in makeLookupMark, \p Imports the files it
  /// imports (also indirectly), and for each declaration its order or, for
  /// a templated class, the end of its definition.
  void addImportedDeclOrders(
      unsigned File, ArrayRef<unsigned> Imports,
      ArrayRef<std::tuple<GlobalDeclID, uint64_t, bool>> Entries);
  /// Calls \p F for the end of the definition of each templated class of
  /// this translation unit (for TI_DECL_ORDERS).
  void forEachTemplatedClassEnd(
      llvm::function_ref<void(const Decl *, uint64_t)> F) const;
  /// Whether lookup finds \p D under the active lookup mark: a declaration
  /// whose (redeclaration) context is a namespace is found if one of its
  /// declarations that ordinary lookup finds (not a friend or block-scope
  /// declaration) was made before the mark, or by the code parsed under
  /// it, or if it is implicit (a builtin). A declaration of an AST file is
  /// before a mark of this translation unit, and before a mark of an AST
  /// file that imports it.
  bool isVisibleAtLookupMark(const NamedDecl *D) const {
    return !ActiveLookupMark || isVisibleAtLookupMarkSlow(D);
  }
  /// Template code read at an instantiation, and tokens
  /// injected into one, see what the template's definition sees. In an
  /// importer of the named module that defines the template, that includes
  /// the module's declarations that are not exported, which an AST file
  /// keeps in a lookup table of their module (searched only from a context
  /// of that module): while Sema's context is in such a template or one of
  /// its instantiations, those of \p DC named \p Name are loaded (and are
  /// visible there as in the instantiation of any template of that module).
  void loadTemplateModuleNames(const DeclContext *DC, DeclarationName Name);
  /// Whether a lookup mark is active at the current level.
  bool hasActiveLookupMark() const;

  /// Active while the parser reads a '(consteval { })' block of a
  /// template that is being defined. The block runs now, once, not at each
  /// instantiation: its lambda (and the lambdas in it) is not dependent,
  /// though template parameters are in scope, and the block's declaration
  /// stands outside of the template, so that no instantiation runs it again.
  /// With \p InPlace (a plain 'consteval { }' block) the declaration stays
  /// in the template, which keeps its class and access; an instantiation
  /// does not run it again (ranAtDefinition).
  class DefinitionBlockScope {
  public:
    DefinitionBlockScope(SemaTokenInjection &TI, bool Active,
                         bool InPlace = false)
        : TI(TI), Saved(TI.DefinitionBlock),
          SavedInPlace(TI.DefinitionBlockInPlace) {
      TI.DefinitionBlock = Active;
      TI.DefinitionBlockInPlace = InPlace;
    }
    ~DefinitionBlockScope() {
      TI.DefinitionBlock = Saved;
      TI.DefinitionBlockInPlace = SavedInPlace;
    }
    DefinitionBlockScope(const DefinitionBlockScope &) = delete;
    DefinitionBlockScope &operator=(const DefinitionBlockScope &) = delete;

  private:
    SemaTokenInjection &TI;
    bool Saved, SavedInPlace;
  };
  bool isParsingDefinitionBlock() const { return DefinitionBlock; }
  /// Whether the block of the DefinitionBlockScope stays in the template.
  bool definitionBlockStaysInPlace() const { return DefinitionBlockInPlace; }
  /// Whether \p Block, a plain block of a template, ran where the template is
  /// defined: by default, when its call depends on no template parameter.
  bool ranAtDefinition(const ConstevalBlockDecl *Block) const;
  /// The block of a DefinitionBlockScope has been parsed and is about to
  /// run: what its evaluation parses is not part of it. Returns whether the
  /// scope was active.
  bool takeDefinitionBlock() { return std::exchange(DefinitionBlock, false); }
  /// The evaluation of such a block, whose call is \p Call, failed
  /// or cannot be done. If the block has an expression, a variable or a type
  /// that depends on a template parameter, reports at the first of them that
  /// the parameter is not known where the block runs, and returns true.
  bool diagnoseDependentDefinitionBlock(const Expr *Call);
  /// The first token of \p Seq that names a template parameter pack of
  /// \p Pattern (or of a template enclosing it), or null.
  const Token *findPackName(const Decl *Pattern, const TokenSequence *Seq);
  /// Members added to a complete specialization of \p Pattern are parsed
  /// with the names of its template parameters bound to the arguments, which
  /// a pack cannot be. If the tokens \p Seq name a template parameter pack
  /// of \p Pattern, reports that this is not implemented yet and returns
  /// true.
  bool diagnosePackInSpecializationMembers(const Decl *Pattern,
                                           const TokenSequence *Seq);
  /// Reads the members \p Seq, added at \p At to the open specialization
  /// \p Instantiation of \p Pattern with \p Args, as template code of the
  /// class with the arguments known (with \p Access in effect), into a
  /// dependent copy of the pattern, which it returns: the specialization's
  /// new members are instantiated from it.
  CXXRecordDecl *readMembersAsTemplateCode(
      CXXRecordDecl *Instantiation, const CXXRecordDecl *Pattern,
      const TokenSequence *Seq, AccessSpecifier Access,
      const MultiLevelTemplateArgumentList &Args, SourceRange At);
  /// If \p RD is a copy that readMembersAsTemplateCode read members into,
  /// the specialization they are given to: a name not declared in the copy
  /// is looked up there, as in members parsed into the specialization; else
  /// null.
  CXXRecordDecl *givenMembersClass(const CXXRecordDecl *RD) const {
    return GivenMemberCopies.lookup(RD);
  }
  /// The field of a copy (readMembersAsTemplateCode) that the field \p F of
  /// a specialization was instantiated from (the pattern of its default
  /// member initializer), or null. Kept in AST files.
  FieldDecl *givenFieldPattern(const FieldDecl *F) const {
    return GivenFieldPatterns.lookup(F);
  }
  void noteGivenFieldPattern(const FieldDecl *F, FieldDecl *Pattern) {
    GivenFieldPatterns[F] = Pattern;
  }
  const llvm::DenseMap<const FieldDecl *, FieldDecl *> &
  givenFieldPatterns() const {
    return GivenFieldPatterns;
  }

private:
  llvm::DenseMap<const CXXRecordDecl *, CXXRecordDecl *> GivenMemberCopies;
  llvm::DenseMap<const FieldDecl *, FieldDecl *> GivenFieldPatterns;

public:
  /// Reports at the first expression, variable or type in \p S that depends
  /// on a template parameter that the parameter is not known there, and
  /// returns true; false if there is none.
  bool diagnoseFirstDependence(const Stmt *S);

  /// Active while template instantiation substitutes the operator
  /// expression \p Pattern of a template: the names in
  /// the expansion of an operator macro chosen for it are looked up as at
  /// the definition (substituteOperator). "Visible at the definition" is
  /// declared before the expression was parsed; in template code parsed at
  /// an instantiation, before the active lookup mark. Like a lookup mark, it
  /// applies only at the level of instantiation it was made active at.
  class OperatorDefinitionScope {
  public:
    OperatorDefinitionScope(SemaTokenInjection &TI, const Expr *Pattern);
    ~OperatorDefinitionScope();
    OperatorDefinitionScope(const OperatorDefinitionScope &) = delete;
    OperatorDefinitionScope &
    operator=(const OperatorDefinitionScope &) = delete;

  private:
    SemaTokenInjection &TI;
    uint64_t SavedMark;
    unsigned SavedLevel;
  };
  /// The mark of the definition for the operator expression being
  /// substituted at this level of instantiation (0: none).
  uint64_t getOperatorDefinitionMark() const;
  ///@}

  /// The expression \p E of the template code being parsed, substituted
  /// with the known arguments (unevaluated; errors are not reported). Null
  /// if no template code is parsed, if \p E names a pack whose element is
  /// not known or a local that is not instantiated yet, if the substitution
  /// fails, or if the result is still type-dependent.
  Expr *substituteKnown(Expr *E);

  /// The receiver \p E of a macro call in the template code being parsed,
  /// with its type known: as substituteKnown, or, for a
  /// local of the code itself whose type depends on a template parameter
  /// (auto u = t.same!();), an lvalue of the type it gets with the known
  /// arguments: its declared type substituted, or deduced from the known
  /// type of its initializer. Null if neither is known.
  Expr *knownReceiver(Expr *E);
  /// The type a local \p D of the template code being parsed (a variable or
  /// a function declaration, not a parameter) gets with the known
  /// arguments: its declared type substituted, or, for a variable with a
  /// placeholder type, deduced from the known type of its initializer. Null
  /// if \p D is no such local or its type is not known.
  QualType knownTypeOf(const ValueDecl *D);

  /// std::meta::source_location_of gave \p Loc, in an expansion: the latest
  /// such location at each file location, for the where() of an escaping
  /// std::meta::exception (diagnoseEscapedMetaException).
  void noteSourceLocationOf(SourceLocation Loc);

  /// A consteval block in template code parsed at an instantiation: its call
  /// is substituted with the arguments of the instantiation and the block is
  /// built and evaluated there. Null if the call is not known yet.
  Decl *buildKnownConstevalBlock(SourceLocation Loc, Expr *Call,
                                 AccessSpecifier AS = AS_none);
  /// The arguments \p Exprs of a call, substituted (a pack expansion among
  /// them gives one argument per element). False as for substituteKnown.
  /// \p Evaluated: in a potentially evaluated context, for arguments that
  /// become operands of the expansion (element tokens).
  bool substituteKnown(ArrayRef<Expr *> Exprs, SmallVectorImpl<Expr *> &Out,
                       bool Evaluated = false);
  /// The nested-name-specifier \p SS, substituted in place. False (\p SS
  /// unchanged) if it is not known.
  bool substituteKnown(CXXScopeSpec &SS);
  /// The template arguments \p In, substituted into \p Out.
  bool substituteKnown(const TemplateArgumentListInfo &In,
                       TemplateArgumentListInfo &Out);
  /// The splice \p Splice with its operand substituted; null if not known.
  SpliceSpecifier *substituteKnown(const SpliceSpecifier *Splice);
  /// The type-dependent operator expression \p E of the template code being
  /// parsed, just built in an OperatorMacroScope at its operator: substituted
  /// with the known arguments, so that overload resolution at the operator
  /// selects an operator macro for the operands' known types (it is then
  /// recorded in the scope and expanded by the parser, as outside of a
  /// template). Nothing happens if \p E is not known (substituteKnown).
  void selectKnownOperator(Expr *E);

  /// Whether an operator macro is declared in this translation unit or in
  /// an AST file it reads. Until then no operator can select one, and the
  /// probes for them are skipped: code without operator macros pays nothing.
  bool mayHaveOperatorMacros() const { return OperatorMacros; }
  void noteOperatorMacro() { OperatorMacros = true; }

  /// Kinds of macros whose calls the parser looks for only once a macro of
  /// the kind is declared in this translation unit or in an AST file it
  /// reads (a macro is declared before its calls). Until then a call of the
  /// kind cannot be valid, and code without such macros pays nothing for
  /// them.
  enum MacroKind : unsigned {
    /// Declared without '!', called by their name alone.
    PlainMacros = 1 << 0,
    /// Declared in a class: named through a qualifier, which may have
    /// template arguments.
    MemberMacros = 1 << 1,
    /// With a receiver (obj.name!(args)).
    ReceiverMacros = 1 << 2,
    /// Named by a keyword (kw!(args)).
    KeywordMacros = 1 << 3,
  };
  bool mayHaveMacros(MacroKind K) const { return MacroKinds & K; }
  unsigned getMacroKinds() const { return MacroKinds; }
  void noteMacros(unsigned Kinds) { MacroKinds |= Kinds; }
  /// The kinds of the macro \p FD declared in the form \p Form
  /// (TIMacroAttr::MacroForm), with a receiver of any type if
  /// \p AnyReceiver.
  unsigned macroKinds(const FunctionDecl *FD, unsigned Form,
                      bool AnyReceiver) const;
  /// Whether \p SS \p II, with \p SS dependent, names a type in the known
  /// scope: the name is then taken as if 'typename' had been written (as
  /// Sema::getTypeName).
  /// In template code read with the arguments known, whether the
  /// member \p Name of the dependent object type \p ObjectType is a template
  /// (a function, class, variable or alias template); std::nullopt if the
  /// type is not known.
  std::optional<bool> isKnownMemberTemplate(QualType ObjectType,
                                            DeclarationName Name,
                                            SourceLocation Loc);
  /// As isKnownMemberTemplate, for the name \p Name in the dependent scope
  /// \p SS; \p IsTypeTemplate, if given, is set to whether it is a class or
  /// alias template (a template-id of it is a type).
  std::optional<bool> isKnownTemplateName(const CXXScopeSpec &SS,
                                          DeclarationName Name,
                                          SourceLocation Loc,
                                          bool *IsTypeTemplate = nullptr);
  /// TokenInjectionHandler::DropAsIfBody, if there is a parser.
  bool dropAsIfBody(SourceLocation Loc) {
    return Handler && Handler->DropAsIfBody();
  }
  bool isKnownTypeName(const CXXScopeSpec &SS, const IdentifierInfo &II,
                       SourceLocation NameLoc);

  ///@}

  /// \name The hiding marker (SemaTokenInjection.cpp)
  /// \c new immediately before a declarator-id (\c auto \c new \c v \c =
  /// \c f(v);) marks a variable, or one structured binding, of a block scope
  /// of a function body. The marked declaration may redeclare a visible
  /// variable of the same name (also one of the same scope) and hides it from
  /// its point of declaration on; while its initializer is parsed, the name
  /// still denotes the earlier variable. Both are distinct objects. A marked
  /// declaration that hides nothing is an ordinary declaration.
  ///@{

  /// Diagnoses the hiding markers of \p D if \p D does not declare a
  /// variable of a block scope of a function body, and drops them. Called for
  /// every declarator (Sema::GetTypeForDeclarator), before any declaration is
  /// built from it.
  void checkHidingMarkers(Declarator &D);

  /// Whether a marked declaration whose redeclaration lookup found
  /// \p Previous (not yet filtered for the scope) hides a visible variable:
  /// then the new declaration is entered into its scope only when its
  /// initializer is complete (deferHidingDeclaration).
  bool hidesVisibleVariable(const LookupResult &Previous) const;

  /// Marks the declaration \p New, whose marker is at \p MarkerLoc, and
  /// drops the variables of its own scope from \p Previous (filtered for the
  /// scope), which it hides instead of redeclaring them.
  void markHidingDeclaration(NamedDecl *New, SourceLocation MarkerLoc,
                             LookupResult &Previous);

  /// Adds \p New to the current context now and to the scope \p S when its
  /// initializer is complete (finishHidingDeclaration).
  void deferHidingDeclaration(NamedDecl *New, Scope *S);

  /// The initializer of \p D is complete (Sema::FinalizeDeclaration): enters
  /// \p D into its scope if it was deferred.
  void finishHidingDeclaration(Decl *D);
  ///@}

private:
  /// getCalledMacro: the macro of each call, by the location of its name.
  llvm::DenseMap<SourceLocation::UIntTy, const FunctionDecl *> CalledMacros;
  /// In template code read with the arguments known, looks the macro name of
  /// \p R up in the specialization of the class the qualifier \p SS names
  /// or, unqualified, of each enclosing class from \p Sc.
  void lookupMacroInSpecialization(LookupResult &R, Scope *Sc, CXXScopeSpec &SS,
                                   SourceLocation NameLoc);
  /// name!(args) of \p Plain, a macro declared without '!': it is passed
  /// '( args )' (\p Bracketless: no brackets).
  MacroExpansion expandPlainMacroCall(Scope *Sc, FunctionDecl *Plain,
                                      SourceLocation NameLoc,
                                      ArrayRef<Token> Args, bool Bracketless,
                                      SourceRange Site);
  /// Arguments \p ArgExprs (or the receiver) of a macro call that depend on
  /// a template parameter: substituted with the known arguments, or, in a
  /// part read at the definition, replaced by plain tokens if the choice of
  /// the macro does not depend on them. False if the call waits.
  bool resolveDependentArguments(
      Scope *Sc, LookupResult &R, bool UseADL,
      const TemplateArgumentListInfo *TemplateArgs,
      const MacroReceiver *&Receiver, MacroReceiver &KnownReceiver,
      bool UnknownReceiver, const SmallVectorImpl<Expr *> &ADLArgs,
      unsigned Analyzed, SmallVectorImpl<Expr *> &ArgExprs, bool &PackArgs);
  /// Looks up the macro name \p MacroName qualified by \p SS into \p R:
  /// also in the specialization in template code read with the arguments
  /// known. False after a diagnostic (an ambiguous name, or one that depends
  /// on a template parameter).
  bool lookupMacroName(Scope *Sc, CXXScopeSpec &SS, LookupResult &R,
                       IdentifierInfo *MacroName, SourceLocation NameLoc);
  /// The receiver \p Receiver of a macro call: what argument-dependent
  /// lookup goes through at the definition (\p ADLArgs) or, if its type
  /// depends on a template parameter, the receiver with its known type
  /// (\p Known, which \p Receiver then points to); \p Unknown if not known.
  void knownMacroReceiver(const MacroReceiver *&Receiver, MacroReceiver &Known,
                          bool &Unknown, SmallVectorImpl<Expr *> &ADLArgs);
  /// The template arguments \p TemplateArgs of a macro call substituted with
  /// the known arguments (\p Known, which \p TemplateArgs then points to).
  /// False if some that depend on a template parameter are not known.
  bool knownTemplateArguments(const TemplateArgumentListInfo *&TemplateArgs,
                              TemplateArgumentListInfo &Known);
  /// The call of the selected macro \p Macro, found by \p R: the macro of
  /// the specialization in template code, then its implementation called
  /// with \p Args (or the element tokens of \p ArgExprs with \p PackArgs).
  MacroExpansion
  expandSelectedMacro(Scope *Sc, LookupResult &R, FunctionDecl *Macro,
                      IdentifierInfo *MacroName, SourceLocation NameLoc,
                      const MacroReceiver *Receiver, ArrayRef<Expr *> ArgExprs,
                      bool PackArgs, ArrayRef<Token> Args, SourceRange Site);
  /// The test-only builtins that parse tokens (SemaTokenInjectionTest.cpp).
  ExprResult CheckParseTestBuiltinCall(unsigned BuiltinID, CallExpr *TheCall);

  /// The test-only builtin that edits the class being defined
  /// (__builtin_ti_test_generic3, SemaClassMutation.cpp).
  ExprResult CheckClassMutationTestBuiltinCall(CallExpr *TheCall);

  /// A call of std::meta::\p Name at \p Loc; diagnoses a missing <meta>.
  /// The call ends at \p End (its closing parenthesis; \p Loc if invalid).
  ExprResult buildStdMetaCall(StringRef Name, SourceLocation Loc,
                              MultiExprArg Args,
                              SourceLocation End = SourceLocation());

  sema::TokenInjectionHandler *Handler = nullptr;
  std::unique_ptr<sema::EffectJournal> Journal;
  /// The macro definitions of preprocessor contexts.
  std::unique_ptr<PreprocessorMacros> PPMacros;
  PreprocessorMacros &preprocessorMacros();
  /// Shared with the token watcher of the preprocessor, which may outlive
  /// Sema.
  std::shared_ptr<TokenRecorder> Recorder;
  /// See mayHaveOperatorMacros.
  bool OperatorMacros = false;
  /// See mayHaveMacros.
  unsigned MacroKinds = 0;
  /// See noteStaticBlock.
  llvm::DenseSet<SourceLocation::UIntTy> StaticBlocks;
  /// See noteStaticBlockRunner.
  llvm::DenseSet<SourceLocation::UIntTy> StaticBlockRunners;
  /// See deferStaticBlockRunnerInit.
  SmallVector<std::pair<VarDecl *, Module *>, 0> DeferredRunnerInits;
  /// For each macro call being evaluated, innermost last: whether it is
  /// written with '->'.
  SmallVector<bool, 4> MacroCallArrows;
  /// isOperatorMacroBlock; OperatorMacroCall while ActOnOperatorMacro calls.
  llvm::SmallPtrSet<const ConstevalBlockDecl *, 4> OperatorMacroBlocks;
  bool OperatorMacroCall = false;
  /// The innermost operator expression being built by the parser.
  OperatorMacroScope *InnermostOperatorMacro = nullptr;
  /// The operator macro whose expansion is being read at an instantiation
  /// (substituteOperator).
  const FunctionDecl *ExpandingOperatorMacro = nullptr;
  /// The active lookup mark (0: none) and the level of instantiation
  /// (Sema::CodeSynthesisContexts) it applies at (LookupMarkScope).
  uint64_t ActiveLookupMark = 0;
  unsigned LookupMarkLevel = 0;
  /// The order of this translation unit at which the active lookup mark was
  /// made active (0: none): what is declared from there on was declared by
  /// the code parsed under the mark, and is found.
  uint64_t LookupMarkStart = 0;
  /// DefinitionBlockScope.
  bool DefinitionBlock = false;
  bool DefinitionBlockInPlace = false;
  /// OperatorDefinitionScope: the mark (0: none) and the level of
  /// instantiation it applies at.
  uint64_t OperatorDefinitionMark = 0;
  unsigned OperatorDefinitionLevel = 0;
  /// The lookup mark at the end of the definition of each templated class
  /// of this translation unit (noteTemplatedClassEnd).
  llvm::DenseMap<const Decl *, uint64_t> TemplatedClassEnds;
  /// Of the AST files (addImportedDeclOrders): the order of each
  /// declaration of namespace scope and the end of the definition of each
  /// templated class, by GlobalDeclID, and the files each file imports.
  llvm::DenseMap<uint64_t, uint64_t> ImportedDeclOrders;
  llvm::DenseMap<uint64_t, uint64_t> ImportedClassEnds;
  llvm::DenseMap<unsigned, SmallVector<unsigned, 4>> FileImports;
  /// The file (as in makeLookupMark) and order of \p D (0: unknown).
  std::pair<unsigned, uint64_t> declOrder(const Decl *D) const;
  /// Whether \p D, at the order \p At, comes before \p Mark.
  bool isBeforeMark(std::pair<unsigned, uint64_t> At, uint64_t Mark) const;
  /// The mark just after the declaration of \p D: of the declaration of
  /// namespace scope that contains it.
  uint64_t markAfter(const Decl *D) const;
  /// The mark of the end of the definition of \p Pattern: of the outermost
  /// templated class that encloses it, else markAfter.
  uint64_t definitionMark(const Decl *Pattern) const;
  /// The mark of the definition of the template that Sema's context
  /// instantiates (the active lookup mark in template code read there).
  uint64_t instantiatedDefinitionMark() const;
  bool isVisibleAtLookupMarkSlow(const NamedDecl *D) const;

  /// Calls the macro implementation found in \p R (named with \p CallSS) in
  /// the scope \p Sc with the token sequences \p ReceiverTokens and \p Args
  /// and evaluates the call (ActOnMacroCall, ActOnOperatorMacro); \p Name at
  /// \p NameLoc names the macro in diagnostics; \p TemplateArgs (null if
  /// none) are explicit template arguments of the implementation.
  const TokenSequence *callMacro(Scope *Sc, LookupResult &R,
                                 CXXScopeSpec &CallSS, DeclarationName Name,
                                 SourceLocation NameLoc,
                                 const TemplateArgumentListInfo *TemplateArgs,
                                 ArrayRef<Token> ReceiverTokens, bool IsArrow,
                                 ArrayRef<Token> Args, SourceRange Site,
                                 StringRef DumpKind,
                                 const ConstevalBlockDecl **Block = nullptr);
  const TokenSequence *
  callMacroNow(Scope *Sc, LookupResult &R, CXXScopeSpec &CallSS,
               DeclarationName Name, SourceLocation NameLoc,
               const TemplateArgumentListInfo *TemplateArgs,
               ArrayRef<Token> ReceiverTokens, bool IsArrow,
               ArrayRef<Token> Args, SourceRange Site, StringRef DumpKind,
               const ConstevalBlockDecl **Block);
  std::unique_ptr<TokenInjectionDump> InjectionDump;
  std::unique_ptr<TokenInjectionDump> ClassFinalDump;
  /// The innermost instantiation scope.
  InstantiationScope *InnermostInstantiation = nullptr;
  /// The parses at an instantiation going on, the member the
  /// last lookup in one skipped, and the blocks of templates being
  /// instantiated (innermost last).
  unsigned ParsesAtInstantiation = 0;
  NamedDecl *SkippedBaseMember = nullptr;
  /// The calls of the pattern blocks that run (innermost last): of a block
  /// being instantiated, or of a known block of a read.
  SmallVector<const Expr *, 2> PatternBlocks;
  /// Template code parsed at an instantiation.
  struct TemplateCodeParse {
    const MultiLevelTemplateArgumentList *Args;
    /// Sema's context while the tokens are parsed (in the pattern) and at
    /// the instantiation.
    DeclContext *Pattern;
    DeclContext *Instantiation;
    /// The local instantiation scope and the pack element being
    /// substituted at the instantiation.
    LocalInstantiationScope *Locals;
    UnsignedOrNone PackIndex;
    /// The type of this at the instantiation, if set apart from the
    /// context (a default member initializer).
    QualType ThisType;
    TemplateCodeParse *Prev;
    /// Whether a dependent name may leave out 'typename' and
    /// 'template' (a kept body: as recorded with it; template code parsed at
    /// an instantiation: yes).
    bool RelaxedNames = true;
  };
  TemplateCodeParse *InnermostTemplateCode = nullptr;
  /// While it lives, template code is parsed with the arguments known.
  class TemplateCodeReadScope;
  FunctionDecl *CompletionBody = nullptr;
  InjectionSite CompletionSite;
  /// The reads of kept bodies going on (innermost last): the function, its
  /// kept body, and what it had before.
  struct TemplateBodyRead {
    const FunctionDecl *FD;
    InjectedTokensStmt *Kept;
    Stmt *Body;
    SmallVector<Decl *, 8> Decls;
  };
  SmallVector<TemplateBodyRead, 2> TemplateBodyReads;
  /// Reads \p Toks at \p Site as the body of the pattern \p FD, kept as
  /// \p Kept (null for a body given to a specialization), with \p Args
  /// known (readTemplateBodyAt, readGivenBodyAt).
  bool readBodyAt(FunctionDecl *FD, InjectedTokensStmt *Kept,
                  ArrayRef<Token> Toks, const InjectionSite &Site,
                  const MultiLevelTemplateArgumentList &Args,
                  bool RelaxedNames);
  /// The reads of kept member lists going on: the copy, its pattern, and the
  /// expansions of the calls that ran once (by the location of the name).
  struct ClassMemberRead {
    CXXRecordDecl *Copy;
    llvm::function_ref<void(CXXRecordDecl *)> BeforeBlock;
    CXXRecordDecl *Pattern;
    /// The specialization, and the site of the read with the template
    /// parameters bound to its arguments (classMembersBeingRead).
    const CXXRecordDecl *Instantiation = nullptr;
    InjectionSite Bound;
    llvm::DenseMap<SourceLocation, const TokenSequence *> Once;
  };
  SmallVector<ClassMemberRead, 2> ClassMemberReads;
  SmallVectorImpl<OnceExpansion> *CollectingOnce = nullptr;
  /// Reads the kept out-of-class definition \p Kept of a member of \p Pattern
  /// into \p Copy.
  void readOutOfClassInto(CXXRecordDecl *Copy, CXXRecordDecl *Pattern,
                          Expr *Kept);
  /// Each copy and its pattern.
  SmallVector<std::pair<CXXRecordDecl *, CXXRecordDecl *>, 4> AllCopies;
  /// Each specialization whose member list was read, and its copy.
  llvm::DenseMap<const CXXRecordDecl *, CXXRecordDecl *> ClassMemberCopies;
  /// Runs \p Subst with Sema's state at the instantiation (unevaluated
  /// unless \p Evaluated, errors trapped); false if it failed or reported an
  /// error.
  bool withKnownArguments(llvm::function_ref<bool()> Subst,
                          bool Evaluated = false);
  /// The bindings of non-type template parameters and their arguments.
  llvm::DenseMap<const NamedDecl *, TemplateArgument> BoundParameters;
  /// Marked declarations whose initializer is being parsed, with the scope
  /// they enter afterwards.
  llvm::SmallDenseMap<NamedDecl *, Scope *, 4> PendingHiding;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMATOKENINJECTION_H
