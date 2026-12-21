//===--- TokenInjectionHandler.h - Sema asks the parser to parse tokens ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares sema::TokenInjectionHandler, through which Sema asks the
/// parser to parse saved tokens now, in a given context, while the parser may
/// be in the middle of parsing something else (an instantiation, a constant
/// evaluation, a tentative parse). The class and its method ParseAsExpression
/// come from llvm/llvm-project#208877 (Sirraide, iterating expansion
/// statements, head cbdaf27d8dd7), adapted: one class with the methods of
/// token injection, declared here instead of Sema.h and owned by the parser.
/// Standard C++ uses it too, so the parser installs it in every language
/// mode.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_TOKENINJECTIONHANDLER_H
#define LLVM_CLANG_SEMA_TOKENINJECTIONHANDLER_H

#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/Specifiers.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/Ownership.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"

namespace clang {

class ConstevalBlockDecl;
class CXXRecordDecl;
class Decl;
class FunctionDecl;
class DeclContext;
class Expr;
class NamedDecl;
class Scope;
class Stmt;
class Token;
class TokenSequence;
namespace sema {
class OpenClass;
} // namespace sema

/// Where injected tokens are parsed: the context and the names that are in
/// scope there in addition to those of the context's enclosing classes and
/// namespaces (which are found through the DeclContext chain).
struct InjectionSite {
  /// One Scope of the chain at the site, other than a class or namespace
  /// scope.
  struct Frame {
    /// A template-parameter scope. These are entered after the enclosing
    /// namespaces, before the first enclosing class or function.
    bool IsTemplateParams = false;
    /// Scope::BreakScope, Scope::ContinueScope and Scope::SwitchScope of a
    /// scope inside the innermost function.
    unsigned Flags = 0;
    /// The names declared in the scope.
    SmallVector<NamedDecl *, 4> Decls;
  };

  /// The innermost context of the site (a function, class or namespace).
  DeclContext *Context = nullptr;
  /// The frames, outermost first.
  SmallVector<Frame, 4> Frames;
  /// The template parameter depth of declarations made by the tokens.
  unsigned TemplateDepth = 0;
  SourceLocation Loc;
  /// For tokens of a template that wait for its instantiation: the point as of
  /// which names are looked up at namespace scope
  /// (SemaTokenInjection::LookupMarkScope); 0 for none.
  uint64_t LookupMark = 0;
  /// The tokens are parsed at an instantiation, as non-dependent code of the
  /// specialization: unqualified names do not find members of its dependent
  /// bases (CXXBaseSpecifier::isTIDependentInTemplate).
  bool AtInstantiation = false;

  /// Records the site of the Scope chain \p S (the parser's current scope)
  /// whose innermost context is \p Context.
  static InjectionSite capture(Scope *S, DeclContext *Context,
                               unsigned TemplateDepth, SourceLocation Loc);
};

/// The grammar position at which injected tokens are parsed
/// (ParseInjected). Each position parses its tokens to their end.
enum class InjectedPosition {
  /// statement-seq of a block inside the function InjectionContext::Context.
  StatementSeq,
  /// member-specification of the class InjectionContext::Owner.
  MemberSpecification,
  /// declaration-seq of the namespace (or translation unit)
  /// InjectionContext::Owner.
  DeclarationSeq,
  /// One expression at the site.
  Expression,
  /// The function-body (ctor-initializer_opt compound-statement, or
  /// function-try-block) that defines the function InjectionContext::Owner,
  /// which is declared and not defined. The position enters the Sema state
  /// of the definition itself; the site supplies the template-parameter
  /// frames.
  FunctionBody,
  /// The initializer ('= initializer-clause', '( expression-list )' or a
  /// braced-init-list) of the variable InjectionContext::Owner, which is
  /// declared without one and is not a local variable; no tokens: the
  /// variable is default-initialized. Sema's current context is the
  /// variable's for the duration; the site supplies the template-parameter
  /// frames.
  Initializer,
  /// The initializer of a mem-initializer ('( expression-list_opt )' or a
  /// braced-init-list) at the site, in a constructor. The caller builds the
  /// mem-initializer for its member or base from InjectedResult::Expr.
  MemInitializer,
  /// An expression-list (initializer-clauses, possibly none) at the site.
  ExpressionList,
  /// The expansion of a decorator macro: decorators and
  /// attribute-specifiers, nothing else, parsed in place where the parser
  /// is when the decorators of InjectionContext::Owner run. The
  /// attributes apply to Owner; the decorators are returned in
  /// InjectedResult::Exprs, as the TIDecorators attribute stores them.
  Decorators,
  /// The head of the class InjectionContext::Owner after its decorators and
  /// before its body, when a replacement gives the class a new definition in
  /// place: decorators and attribute-specifiers (the
  /// attributes apply to Owner, the decorators are returned in
  /// InjectedResult::Exprs), then a base-clause, which gives Owner its
  /// bases. Names are looked up in InjectionContext::Context, the scope of
  /// the class, with the frames of the site.
  ClassHead,
  /// A type-id (the type of a variable template specialization that
  /// 'replace' declares again). The result is
  /// InjectedResult::Type.
  TypeId,
  /// An enumerator-list (its enumerators separated by commas, a trailing
  /// comma allowed), appended to the enumeration InjectionContext::Owner,
  /// which is being defined: the enumerator of a specialization that
  /// 'replace' declares again. The enumerators are
  /// returned in InjectedResult::Decls.
  Enumerators,
  /// The declaration of one local variable of a statement place,
  /// at the site in the function being instantiated: of a for-init, an
  /// init-statement or a condition, or of a range-for whose range is parsed
  /// (InjectionContext::StatementEnd is ':'). What follows the declaration
  /// in the tokens is a syntax error there. The variable is returned in
  /// InjectedResult::Decls.
  StatementVariable,
  /// A parameter-declaration-clause without '...', of the member function
  /// InjectionContext::Owner of the class InjectionContext::Context: the
  /// parameters a decorator gave a specialization's member in place of one.
  /// They are returned in InjectedResult::Decls; their default arguments are
  /// parsed with them.
  Parameters,
};

/// Where and how injected tokens are parsed: the site (its context, frames,
/// template depth and location) and what the tokens belong to.
struct InjectionContext : InjectionSite {
  InjectionContext() = default;
  explicit InjectionContext(const InjectionSite &Site) : InjectionSite(Site) {}

  /// The entity the parsed tokens become part of: the class
  /// (MemberSpecification), the namespace or translation unit
  /// (DeclarationSeq), the function (FunctionBody), the variable
  /// (Initializer). Unused by the other positions, whose tokens belong to the
  /// site's context.
  Decl *Owner = nullptr;
  /// The access of the first member-declarations (MemberSpecification).
  AccessSpecifier Access = AS_none;
  /// DeclarationSeq: the module the declarations are attached to, if not the
  /// current one: tokens inserted at an instantiation of a template of
  /// another module (SemaTokenInjection::instantiationModule).
  Module *AttachTo = nullptr;
  /// MemberSpecification: the open class Owner, which receives the fields
  /// and the late-parsed parts of the members (SemaOpenEntity.h). Null for
  /// members added to the complete class Owner
  /// (SemaOpenEntity::addMembersToCompleteClass).
  sema::OpenClass *OpenClass = nullptr;
  /// The tokens are parsed where the parser is, as if they followed what it
  /// has just parsed (the drain after a consteval block): in its current
  /// scope, class and Sema state, which they may change (names they declare
  /// stay visible after them). The site is not rebuilt; Context and Owner
  /// are the parser's current context. DeclarationSeq, MemberSpecification
  /// (of the class being parsed) and StatementSeq only; Decorators is always
  /// parsed in place.
  bool InPlace = false;
  /// StatementVariable: the token that ends the declaration in that place:
  /// ':' of a range-for, ')' of the condition of an if, a switch or a
  /// while, ';' otherwise.
  tok::TokenKind StatementEnd = tok::semi;
  /// Expression: the operator macro whose result the tokens are, selected
  /// at the operator at \c OperatorLoc. The tokens must be exactly one
  /// expression.
  const FunctionDecl *OperatorMacro = nullptr;
  SourceLocation OperatorLoc;
  /// StatementSeq: if set, called with what each statement of the sequence
  /// produced (a consteval block: itself and what it injected) as soon as it
  /// is parsed, before the next one is, instead of collecting the statements
  /// in InjectedResult::Stmts.
  llvm::function_ref<void(ArrayRef<Stmt *>)> OnStatement;
  /// Decorators: the attribute-specifiers among the tokens are not applied
  /// to Owner but returned in InjectedResult::Attributes (the expansion of
  /// a decorator macro: they apply after all expansions).
  bool DeferAttributes = false;
};

/// What a parse of injected tokens produced, by position.
struct InjectedResult {
  /// StatementSeq: the statements, in order.
  SmallVector<Stmt *, 8> Stmts;
  /// Expression: the expression; MemInitializer: the initializer (a
  /// ParenListExpr or an InitListExpr). Invalid after an error.
  ExprResult Expr;
  /// ExpressionList: the expressions, in order. Decorators: the decorators,
  /// in order (a decorator macro is two entries, see TIDecorators).
  SmallVector<clang::Expr *, 4> Exprs;
  /// MemberSpecification: the access in effect after the tokens (an
  /// access-specifier in them changes it).
  AccessSpecifier Access = AS_none;
  /// Decorators with InjectionContext::DeferAttributes: the tokens of the
  /// attribute-specifiers, in order.
  SmallVector<Token, 0> Attributes;
  /// TypeId: the type; null after an error.
  TypeSourceInfo *Type = nullptr;
  /// Enumerators: the enumerators declared, in order.
  SmallVector<Decl *, 2> Decls;
};

struct InjectionSource;

namespace sema {

struct PendingInjection;

/// Implemented by the parser (TokenInjectionParser), which registers itself
/// with SemaTokenInjection for its lifetime.
///
/// Nested parses of injected tokens go through the one entry point
/// ParseInjected (finishInjectedClass completes the member-specification
/// position for class template specializations). A nested parse saves the
/// parser state, rebuilds the Scope chain of the site, parses the tokens to
/// their end, restores the state and returns false when the tokens had
/// errors. The parser's diagnostics in the tokens are followed by Sema's
/// instantiation notes. Sema state (the current context, function scope,
/// expression evaluation context) is the caller's: the parse uses the one
/// Sema has, except where a position says otherwise.
class TokenInjectionHandler {
protected:
  TokenInjectionHandler() = default;

public:
  virtual ~TokenInjectionHandler();

  /// Parses \p Toks at position \p Pos in the context \p Ctx, adding what
  /// they produce to \p Result. Returns false when the tokens had errors.
  virtual bool ParseInjected(InjectedPosition Pos, ArrayRef<Token> Toks,
                             const InjectionContext &Ctx,
                             InjectedResult &Result) = 0;

  /// Not a parse of tokens: parses the late-parsed parts (member function
  /// bodies, default arguments, default member initializers, exception
  /// specifications) of the members that ParseInjected added to the class
  /// template specialization \p OC (sema::LatePartsMode::AtCompletion). Sema
  /// calls it once, after the specialization's completion.
  virtual void finishInjectedClass(sema::OpenClass &OC) = 0;

  /// Parses the tokens \p Seq, injected at \p Site by the instantiation of a
  /// consteval block of a template:
  /// - \p Target a namespace: its declarations; a class: an error (as for a
  ///   parsed block);
  /// - otherwise into \p At.Context, the context of the instantiated block:
  ///   members of the class template specialization being instantiated (its
  ///   OpenClass; \p Access is the access in effect at the block on entry,
  ///   and after the tokens on return), or statements of the function being
  ///   instantiated, passed to \p OnStatement one statement after the other
  ///   as they are parsed (InjectionContext::OnStatement).
  /// The frames of \p At bind the names of the template parameters to their
  /// arguments and name the locals visible at the block; the tokens are parsed
  /// as non-dependent code in Sema's current state, the instantiation's.
  virtual void InjectAtInstantiation(Decl *Target, const TokenSequence *Seq,
                                     SourceRange Site, const InjectionSite &At,
                                     AccessSpecifier &Access,
                                     llvm::function_ref<void(ArrayRef<Stmt *>)>
                                         OnStatement) = 0;

  /// The tokens \p Seq of a define_outside of an entity declared
  /// in the block being parsed, parsed there as statements, after the
  /// declaration (onBlockStatementEnd puts them after its statement).
  virtual void defineInBlock(const TokenSequence *Seq, SourceLocation Site) = 0;

  /// Not a parse: the end of the first declaration of the tokens \p Toks of
  /// a replacement, after the access-specifiers before it; \p Begin receives
  /// where the declaration begins.
  virtual size_t replacementDeclarationEnd(ArrayRef<Token> Toks,
                                           size_t &Begin,
                                           bool InStatement = false) = 0;

  /// Parses the default arguments of the function \p FD, just declared,
  /// that waited for the decorators of its parameters: those written, or
  /// those std::meta::set_initializer gave.
  virtual void parseParameterDefaultArguments(FunctionDecl *FD) = 0;
  /// The default argument of the parameter \p From that waits for its
  /// decorators waits for those of each of \p To, its instantiations,
  /// instead.
  virtual void moveParameterDefaultArgument(const ParmVarDecl *From,
                                            ArrayRef<ParmVarDecl *> To) = 0;

  /// Parses the fixed tokens \p Seq of an InjectedTokensExpr,
  /// written at \p Site, as one expression where the template that contains
  /// it is being instantiated: in Sema's current context and state, with the
  /// names of \p At (as for InjectAtInstantiation). Invalid after an error.
  /// \p OperatorMacro: the operator macro whose result \p Seq is, selected at
  /// the operator at \p At; the tokens must be exactly one expression.
  virtual ExprResult InjectExpressionAtInstantiation(
      const TokenSequence *Seq, SourceRange Site, const InjectionSite &At,
      const FunctionDecl *OperatorMacro = nullptr) = 0;

  /// With -fexperimental-macro-support, parses the kept tokens
  /// \p Toks of the body of the function template pattern \p Pattern (from
  /// '{', ':' or 'try') as its body, as template code with the names of
  /// \p At, where a specialization of it is being instantiated.
  virtual void ReadTemplateBodyAtInstantiation(FunctionDecl *Pattern,
                                               ArrayRef<Token> Toks,
                                               const InjectionSite &At) = 0;
  /// Parses the kept member list \p Toks of a class template
  /// into \p Copy, a dependent copy of the pattern, as the member
  /// specification between \p Braces, at \p At. \p Bases: the kept base
  /// clause from its ':', if any.
  virtual void ReadClassMembersAtInstantiation(CXXRecordDecl *Copy,
                                               ArrayRef<Token> Bases,
                                               ArrayRef<Token> Toks,
                                               const InjectionSite &At,
                                               SourceRange Braces) = 0;
  /// With -fexperimental-macro-support, whether the tokens \p Toks
  /// use a macro, a block or a decorator, so that, as template code, they
  /// are kept and read for each specialization.
  virtual bool TokensUseMacros(ArrayRef<Token> Toks) = 0;
  /// Parses the kept body \p Toks
  /// of \p FD, a member function injected into a class template
  /// specialization, at the site \p At of the injection, now that the
  /// function is used.
  virtual void ReadInjectedBody(FunctionDecl *FD, ArrayRef<Token> Toks,
                                const InjectionSite &At) = 0;
  /// Parses the kept out-of-class member definition \p Toks (from
  /// its 'template') at \p At, a namespace.
  virtual void ReadOutOfClassDefinition(ArrayRef<Token> Toks,
                                        const InjectionSite &At) = 0;

  /// With -fexperimental-macro-support, the parse has reached a
  /// dependent name that leaves out 'typename' or 'template', in a function
  /// template's or generic lambda's body read at its definition (one with no
  /// macro or block). That parse is dropped and the body kept, to be read at
  /// each instantiation, where what the name is is known. Returns true if
  /// it was dropped (diagnostics are suppressed until the body ends).
  virtual bool DropAsIfBody() = 0;

  /// The result of a well-formedness trial: whether no error was diagnosed
  /// before the parser reached the cut-off; whether the parse stopped inside
  /// a construct (a class, a function, a declaration) instead of between two
  /// declarations or statements, so that tokens after it would continue it.
  struct WellFormedTrial {
    bool OK;
    bool Open;
  };

  /// is_well_formed and try_queue_injection: between
  /// BeginWellFormedTrials and EndWellFormedTrials, diagnostics are withheld
  /// (errors inside template instantiations are reported at the end), and
  /// each RunWellFormedTrial parses the tokens of \p Before, then those of
  /// \p Seq (if any), where the evaluation of \p Source puts what it queues
  /// (\p Place: its namespace, class or function), followed by a cut-off
  /// token (code completion's). The caller keeps or undoes what a trial
  /// declared (EffectJournal). Sessions nest.
  virtual void BeginWellFormedTrials(const clang::InjectionSource &Source,
                                     DeclContext *Place, SourceRange Site) = 0;
  virtual WellFormedTrial RunWellFormedTrial(ArrayRef<PendingInjection> Before,
                                             const TokenSequence *Seq,
                                             SourceRange Site) = 0;
  virtual void EndWellFormedTrials() = 0;

  /// The input session of the evaluation of \p Source (0: none),
  /// and the token \p Offset tokens into the session \p Session.
  virtual unsigned inputSession(const clang::InjectionSource &Source) {
    return 0;
  }
  virtual TokenInjectionSema::InputRead
  inputToken(unsigned Session, unsigned Offset, Token &Tok) {
    return TokenInjectionSema::InputRead::Gone;
  }


  /// Parse 'Code' as a single expression. Any identifier token whose name is
  /// equal to a key in 'Replacements' will be replaced with the corresponding
  /// token in the map before parsing.
  ///
  /// (Ours:) The code is lexed with macro expansion, as the expansion of a
  /// macro at \p InjectionLoc, and parsed in Sema's current context; the
  /// names of the outer parse are not visible. Errors do not make the result
  /// invalid.
  virtual ExprResult
  ParseAsExpression(StringRef Code, const llvm::StringMap<Token> &Replacements,
                    SourceLocation InjectionLoc) = 0;
};

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_TOKENINJECTIONHANDLER_H
