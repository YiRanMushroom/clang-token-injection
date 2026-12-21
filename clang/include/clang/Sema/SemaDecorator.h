//===--- SemaDecorator.h - Decorators @d (token injection) ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// Decorators '@d declaration' (clang/docs/TokenInjection.rst): the
/// decorators run on the declared entity while it is still open and return a
/// std::meta::decorator_result, whose operations take effect at once. The
/// parser decides when (TokenInjectionParser::DecoratedDeclaration); this part
/// of Sema calls the decorators and applies their results. What a declaration
/// carries persistently is its TIDecorators attribute; the state here is only
/// that of the runs in progress.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMADECORATOR_H
#define LLVM_CLANG_SEMA_SEMADECORATOR_H

#include "clang/AST/DeclID.h"
#include "clang/AST/DeclarationName.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/AST/TypeBase.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/Specifiers.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/PointerUnion.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include <memory>

namespace clang {
class APValue;
class ClassTemplateDecl;
class TypeAliasTemplateDecl;
class ClassTemplatePartialSpecializationDecl;
class VarTemplatePartialSpecializationDecl;
class RedeclarableTemplateDecl;
class VarTemplateSpecializationDecl;
class ClassTemplateSpecializationDecl;
class CXXMethodDecl;
class CXXRecordDecl;
class Decl;
class EnumConstantDecl;
class DeclContext;
class DeclaratorDecl;
class Expr;
enum class InjectedPosition;
class Declarator;
class FieldDecl;
class FriendDecl;
struct InjectionContext;
class FunctionDecl;
class ParmVarDecl;
class VarDecl;
class MultiLevelTemplateArgumentList;
class Scope;
class Sema;
class TemplateDecl;
class TIDecoratorsAttr;
class TIParameterRewriteAttr;
class TIGivenCodeAttr;
class Token;
class TokenSequence;
class QualType;
namespace sema {
struct MandatedEvaluation;
struct PendingInjection;
class TokenInjectionHandler;
} // namespace sema

class SemaDecorator {
public:
  explicit SemaDecorator(Sema &S) : S(S) {}


  /// Attaches the TIDecorators attribute (the decorators \p Decorators, in
  /// the order written, the first '@' at \p AtLoc) to the declaration \p D.
  /// False, after a diagnostic, if \p D cannot be decorated (a partial
  /// specialization): its decorators do not run.
  bool attach(Decl *D, ArrayRef<Expr *> Decorators, SourceLocation AtLoc,
              bool PerSpecialization, bool AfterTemplateHead);

  /// One operation of a decorator result (decorator_action).
  struct Operation {
    int Kind = 0;
    const TokenSequence *Tokens = nullptr;
    const Decl *Metafn = nullptr;
    DeclContext *Namespace = nullptr;
    /// add_members queued by a decorator of a member into its class
    /// (queue_injection(cls, tokens)): that class.
    CXXRecordDecl *MemberOf = nullptr;
    /// The call of queue_injection that queued it; the decorator otherwise.
    SourceLocation Site;
  };

  /// \name std::meta::replace
  /// A decorator of a declaration returns replace(tokens): the entity is
  /// discarded (SemaOpenEntity::discardEntity), the remaining decorators do
  /// not run on it, and at the end of the declaration the parser parses the
  /// tokens in its place (TokenInjectionParser::parseReplacement). Their
  /// first declaration must declare an entity of the same name and kind;
  /// it inherits what the decorators that ran queued for the entity and the
  /// rest of the replacing result, its own decorators run first, then those
  /// of the original that had not run.
  ///@{
  /// A base added by std::meta::add_base while the class's decorators ran.
  struct AddedBase {
    QualType Base;
    AccessSpecifier Access;
    bool Virtual;
    const TokenSequence *Init;
    SourceRange Site;
  };
  struct Replacement {
    /// The replaced declaration (its entity is discarded).
    Decl *Old = nullptr;
    const TokenSequence *Tokens = nullptr;
    /// The decorator that returned it.
    SourceLocation Site;
    /// What the new entity inherits, applied before its decorators run:
    /// define_outside and on_* operations queued for the old entity, in
    /// order.
    SmallVector<Operation, 4> Inherited;
    /// The decorators of the original that had not run.
    SmallVector<Expr *, 2> Rest;
    /// The number of replacements in a row this one ends (1: the first).
    unsigned Depth = 1;
  };
  /// The replacement a decorator of \p D returned, taken from Sema; null if
  /// there is none.
  std::unique_ptr<Replacement> takeReplacement(const Decl *D);
  /// Whether \p D was replaced by its decorators and the replacement is
  /// still to be parsed.
  bool isReplaced(const Decl *D) const;
  /// Whether \p New, the entity of the first declaration of the tokens of
  /// \p R (null if they have none), is of the name and kind of the replaced
  /// entity; an error otherwise. On success the annotations of the old
  /// entity are transferred to \p New (milestones-r1, annotations are kept
  /// after replacement), skipping equal ones it has.
  bool checkReplacement(const Replacement &R, Decl *New);
  ///@}

  /// Where the entity is when its decorators run.
  struct RunContext {
    /// A class at the '}' of its member-specification, with the parser
    /// there: add_members parses the tokens at the end of the
    /// member-specification, starting with the access \p Access in effect;
    /// after the run, \p Access is the access in effect after them.
    bool AtClassEnd = false;
    AccessSpecifier Access = AS_none;
    /// A variable whose initializer is still to be parsed: std::meta::
    /// set_initializer may give it one. False for a static data member
    /// declared in its class without 'inline' and without an initializer
    /// (an initializer belongs to its definition outside the class).
    bool InitializerPending = false;
    /// A class template specialization being instantiated:
    /// add_members parses the tokens as members of the specialization, as
    /// those of a consteval block of its pattern.
    bool Instantiating = false;
    /// Decorators (or metafunctions) that run on a specialization: of a
    /// class template, its members, a function or variable template. They
    /// may change only the specialization: no namespace injection.
    bool Specialization = false;
    /// A function run by a base's on_derived: the class is open,
    /// a replace rewrites it in place.
    bool InPlaceClass = false;
    /// The entity was declared before the decorated declaration, which
    /// declares no new declaration of it (a friend declaration naming a
    /// class declared earlier): it cannot be replaced.
    const Decl *DeclaredBefore = nullptr;
    /// A variable of a for-init, an init-statement, a condition or a
    /// range-for being instantiated from this pattern with StatementArgs
    /// (runOnStatementVariable): 'replace' parses its tokens as a
    /// declaration of that place.
    const VarDecl *StatementPattern = nullptr;
    const MultiLevelTemplateArgumentList *StatementArgs = nullptr;
  };

  /// Runs the decorators of the TIDecorators attribute of \p D, in the order
  /// written, on the entity \p D declares, each result applied before the
  /// next decorator runs. A decorator that fails stops the others; what the
  /// earlier ones did stays. What waits for the final entity (define_outside,
  /// on_finalize) is queued (flushFinal). If \p D is the first declaration
  /// of the tokens of the replacement \p R, what the new entity inherits is
  /// applied first, and the decorators of \p R that had not run follow its
  /// own.
  void run(Decl *D, RunContext &Ctx, Replacement *R = nullptr,
           ArrayRef<Operation> Before = {});
  /// Applies \p Ops, the operations of decorators that ran on the tokens of
  /// the declaration \p D, to the entity it declares, without
  /// running its decorators.
  void applyOperations(Decl *D, RunContext &Ctx, ArrayRef<Operation> Ops);

  /// \name Decorators on the tokens of a declaration
  ///@{
  /// The kinds of operation the parser acts on itself.
  enum : int {
    KeepKind = 0,
    DefineOutsideKind = 3,
    ReplaceKind = 10,
    DiscardKind = 11,
    ThenKind = 12
  };
  /// Whether the decorator \p Callable (a name of a function or of an
  /// overload set) takes a token sequence: it runs before the declaration
  /// is parsed.
  bool takesTokens(const Expr *Callable) const;
  /// Whether the metafunction \p Metafn takes a token sequence.
  bool takesTokens(const Decl *Metafn) const;
  /// Whether the candidates of the decorator \p Callable (the overloads of
  /// its name, or the operator() of its object) include both kinds, one
  /// taking an info and one taking a token sequence (an error).
  bool hasBothKinds(const Expr *Callable) const;

private:
  /// The functions the decorator \p Callable may call: the overloads it
  /// names, or the operator() of the object it is; empty if it is none of
  /// these.
  SmallVector<const Decl *, 4> candidatesOf(const Expr *Callable) const;

public:
  /// Calls the decorator \p Callable at \p Loc on the tokens \p Toks and
  /// reads its result into \p Ops. False after a diagnostic.
  bool callOnTokens(Expr *Callable, ArrayRef<Token> Toks, SourceLocation Loc,
                    SmallVectorImpl<Operation> &Ops);
  /// Runs the decorators \p Work, which take tokens, in order on \p Toks,
  /// the tokens of a parameter-declaration of a function in \p DC.
  /// replace() gives \p Toks new tokens (\p Replaced); discard(), or no
  /// tokens, leaves no parameter (\p Discarded). then() adds a decorator to
  /// \p Work, or one that takes a reflection to \p Info.
  void runOnParameterTokens(SmallVectorImpl<Expr *> &Work,
                            SmallVectorImpl<Token> &Toks, DeclContext *DC,
                            bool &Replaced, bool &Discarded,
                            SmallVectorImpl<Expr *> &Info);
  /// An expression that names \p Metafn at \p Loc in \p DC; null after a
  /// diagnostic.
  Expr *nameMetafunctionIn(DeclContext *DC, const Decl *Metafn,
                           SourceLocation Loc);
  ///@}

  /// The decorators of the block-scope declaration \p Pattern of
  /// a templated function, run on \p Inst, instantiated from it with \p
  /// Args (InjectedTokensForm::Declaration). Returns what stands for \p Inst
  /// after them: \p Inst, its replacement, or null if it was replaced by
  /// nothing.
  Decl *runOnLocalDeclaration(const Decl *Pattern, Decl *Inst,
                              const MultiLevelTemplateArgumentList &Args);
  /// \p New, instantiated from a declaration with the decorators
  /// \p A into a context that is still a template (a generic lambda in a
  /// template), gets them, substituted with \p Args, to run at its own
  /// instantiation.
  void keepForInstantiation(const TIDecoratorsAttr *A, Decl *New,
                            const MultiLevelTemplateArgumentList &Args);
  /// The decorators of the local variable \p Pattern
  /// of a templated function, run on \p Inst, instantiated from it with
  /// \p Args, before its initializer (std::meta::set_initializer may give
  /// it one): of a declaration statement of a block (BlockDeclarations; what
  /// they do to the block runs in TransformInjectedTokens), of a for-init,
  /// an init-statement, a condition or a range-for.
  void runOnStatementVariable(const VarDecl *Pattern, VarDecl *Inst,
                              const MultiLevelTemplateArgumentList &Args);
  /// What stands for the local variable \p Var after its decorators: \p Var
  /// or its replacement.
  Decl *localReplacementOf(Decl *Var) const;
  /// The declarations of the block-scope declaration statement whose
  /// instantiation runs their decorators (TransformInjectedTokens).
  llvm::SmallPtrSet<const Decl *, 4> BlockDeclarations;

  /// The decorators of the friend function \p Pattern of a class
  /// template, which names one function, ran once on it: the annotations it
  /// has now are the function's, not one set per specialization.
  void noteFriendAnnotations(const Decl *Pattern);
  /// Whether the annotation \p A of the friend function pattern \p Owner
  /// is put on an instantiation: once (noteFriendAnnotations), always for
  /// any other.
  bool takeFriendAnnotation(const Decl *Owner, const Attr *A);

  /// \name Per-specialization decorators
  /// Decorators written after a template-head, or on a member of a templated
  /// entity, run on each specialization: the decorators of the pattern are
  /// substituted with the specialization's template arguments and run on the
  /// specialization, once, where Clang instantiates it. Code they give it
  /// (set_body, set_initializer) is parsed as the specialization's, with the
  /// names of the template parameters bound to its arguments.
  ///@{
  /// The decorators of the member \p Member of a class template pattern (a
  /// member template: of its pattern) that run when a specialization of the
  /// class is instantiated, on the member's instantiation: those of a member
  /// that is not itself a template, and of a member template decorated
  /// before its template-head. Null if there are none.
  static const TIDecoratorsAttr *atClassInstantiation(const Decl *Member);
  /// Whether the instantiation of the member \p Member of a class template
  /// runs decorators: its own (atClassInstantiation), or those of the
  /// parameters of a member function.
  static bool decoratedAtClassInstantiation(const Decl *Member);
  /// While a class template specialization (or member class) is
  /// instantiated with \p Args: runs the decorators of its member
  /// \p NewMember, the instantiation of \p Member (a member with
  /// atClassInstantiation), at once, before the members after it are
  /// instantiated, as a member's decorators run as the member is parsed:
  /// a consteval block after it sees what they did. Returns
  /// false, running nothing, when the members' decorators wait for the end of
  /// the declaration of an explicit specialization (runAtClassInstantiation
  /// then defers them).
  bool runMemberAtClassInstantiation(Decl *Member, Decl *NewMember,
                                     const MultiLevelTemplateArgumentList &Args);
  /// Runs, while the class template specialization (or member class) \p Inst
  /// of \p Pattern with \p Args is instantiated, after its members and
  /// before its completion: the decorators of the members \p Members (each
  /// a member of \p Pattern with atClassInstantiation and its
  /// instantiation), in the order of declaration, unless \p MembersRun says
  /// that runMemberAtClassInstantiation ran them; then the decorators of
  /// \p Pattern; then the work queue of \p Inst.
  void runAtClassInstantiation(CXXRecordDecl *Inst,
                               const CXXRecordDecl *Pattern,
                               ArrayRef<std::pair<Decl *, Decl *>> Members,
                               const MultiLevelTemplateArgumentList &Args,
                               bool MembersRun);
  /// The members decorators of its member template, or template code that
  /// uses macros, gave every specialization: injected into \p CTS.
  void injectSpecializationMembers(ClassTemplateSpecializationDecl *CTS);
  /// The on_instantiation metafunctions of the template of \p CTS and the
  /// template code queue_meta_function added to it.
  void runTemplateHooks(ClassTemplateSpecializationDecl *CTS, RunContext &Ctx);
  /// The default member initializers given to or removed from the
  /// instantiated \p Members of \p Inst.
  void applyGivenInitializers(CXXRecordDecl *Inst,
                              ArrayRef<std::pair<Decl *, Decl *>> Members);
  /// Sema::InstantiateFunctionDefinition: if a decorator gave the
  /// specialization \p FD a body (set_body), parses it as the definition of
  /// \p FD and returns true; false if there is none.
  bool defineSpecializationFromSetBody(FunctionDecl *FD);
  /// The specialization \p D of a function or variable template (also of a
  /// member template) is used (Sema::MarkFunctionReferenced, before its
  /// definition is instantiated; a variable template specialization when it
  /// is named): runs the decorators written after the template-head of its
  /// template on it, once. Nothing for an
  /// explicit specialization, which is an entity of its own.
  void specializationUsed(Decl *D);
  /// Sema::InstantiateVariableInitializer, for the variable \p Var (a
  /// variable template specialization, or a static data member of a class
  /// template specialization) instantiated from \p Pattern with \p Args: its
  /// decorators run first if they have not run (a static data member's
  /// initializer may be instantiated with its declaration, before the
  /// decorators of the other members); then, if a decorator gave it an
  /// initializer, that is parsed as \p Var's (none for an empty one) and the
  /// result is true.
  bool initializeSpecialization(VarDecl *Var, const VarDecl *Pattern,
                                const MultiLevelTemplateArgumentList &Args);
  /// Sema::InstantiateInClassInitializer: if a decorator of the member
  /// \p Field of a class template specialization gave it a default member
  /// initializer, parses it as \p Field's (instantiated from \p Pattern with
  /// \p Args) and returns true.
  bool
  initializeFieldSpecialization(SourceLocation PointOfInstantiation,
                                FieldDecl *Field, const FieldDecl *Pattern,
                                const MultiLevelTemplateArgumentList &Args);
  ///@}

  /// \name Specializations of decorated templates
  /// An explicit specialization is an entity of its own: none of the
  /// decorators of its template run on it, also not those written on a
  /// member in the class template for an explicit specialization of that
  /// member. A decorated class template may have
  /// partial specializations, and a decorator on a partial specialization
  /// runs once, at its declaration.
  ///@{
  /// While the declaration of an explicit specialization ('template <>') is
  /// parsed: the member decorators of a class instantiated by it outside a
  /// function body and a class definition (the nested-name-specifier of
  /// 'template <> int S<char>::m()' instantiates S<char>) wait for the end
  /// of the declaration, and then do not run on the member it explicitly
  /// specialized.
  class ExplicitSpecializationScope {
  public:
    explicit ExplicitSpecializationScope(SemaDecorator &SD);
    ~ExplicitSpecializationScope();

  private:
    SemaDecorator &SD;
  };
  ///@}

  /// \name The work queue of a class
  /// At the '}' of every class, after its own decorators and before its
  /// completion: the on_class_completing
  /// metafunctions attached to it (by its members' decorators while its body
  /// was parsed, then by its own), and the on_derived metafunctions of its
  /// bases (direct and indirect, the most basic first, each once), called
  /// with a reflection of the class. What is attached during a round runs in
  /// the next one, at most 256 rounds.
  ///@{
  void runWorkQueue(CXXRecordDecl *RD, RunContext &Ctx);
  ///@}

  /// After the work queue of \p RD: the members of \p RD that discard()
  /// takes away and that are part of its layout (non-static data members,
  /// anonymous unions, virtual functions) are removed from it. The other
  /// discarded members are hidden after their processing (runFinal).
  void removeDiscardedMembers(CXXRecordDecl *RD);

  /// \name What waits for the final entity
  /// define_outside (also queue_injection(ts), queue_injection(ns, ts) in a
  /// decorator) and on_finalize run after the decorated declaration (for a
  /// member: after the outermost enclosing class); a declaration's before
  /// what its members queued. The on_finalize
  /// metafunctions of a declaration run first, then its define_outside.
  ///@{
  /// A decorated declaration begins ...
  void hold() { HoldAt.push_back(Finals.size()); }
  /// ... and ends.
  void release() { HoldAt.pop_back(); }
  /// Runs what waits, in order, unless a decorated declaration being parsed
  /// holds it.
  void flushFinal();
  /// flushFinal for the entities declared in a block only (the members of
  /// the class whose member function body is parsed wait for the class).
  void flushLocalFinals();
  ///@}

  /// The definition \p Def of an entity was completed (a class at its '}',
  /// a function with its body, a variable defined): what waited for the
  /// definition of the entity (on_definition; on_finalize of a class
  /// declaration that is not its definition) is queued, to run
  /// where what waits for final entities runs.
  void definitionDone(Decl *Def);

  /// \name What waits for another translation unit
  /// on_substitution, on_instantiation and on_derived metafunctions and the
  /// template code of class templates wait for specializations or derived
  /// classes, which a translation unit that uses the AST file (a PCH, a
  /// preamble, a module) forms: the AST file keeps them (ASTWriter, record
  /// DECORATOR_HOOKS) and the reader adds them back.
  ///@{
  enum class SavedKind : unsigned {
    /// Entity: the template (canonical); Metafn.
    Substitution,
    /// Entity: the pattern of the class template (canonical); Metafn.
    Instantiation,
    /// Entity: the class (canonical; a class template's pattern); Metafn.
    Derived,
    /// Entity: the class template (canonical); Op.
    SpecializationMembers,
    /// Entity: the pattern of the class template (canonical); Op
    /// (queue_meta_function).
    TemplateAddition,
    /// Metafn ran for the specialization Entity, or for the alias template
    /// specialization Type (canonical).
    SubstitutionRun,
    /// Entity: a class declared, not defined (definitionKey); Op waits for
    /// its definition (on_finalize, on_definition, define_outside).
    AwaitingDefinition,
    /// The decorators of the specialization of the alias template Entity
    /// for Args ran; Result is what it names when they replaced it, else
    /// null.
    AliasSpecialization,
    /// Entity: a class with bases (for on_derived attached later).
    ClassWithBases,
    /// Entity: a field of a specialization instantiated from the field
    /// Metafn of members given to it as template code
    /// (SemaTokenInjection::givenFieldPattern).
    GivenFieldPattern,
  };
  struct Saved {
    SavedKind Kind;
    const Decl *Entity = nullptr;
    const Decl *Metafn = nullptr;
    QualType Type{};
    /// Of AliasSpecialization.
    SmallVector<TemplateArgument, 2> Args{};
    QualType Result{};
    /// Of SpecializationMembers, TemplateAddition and AwaitingDefinition:
    /// Kind, Tokens, Metafn, Namespace and Site.
    Operation Op{};
    SourceLocation Loc{};
  };
  /// Calls \p F for each entry that this translation unit made (those read
  /// from an AST file are in that file).
  void forEachSaved(llvm::function_ref<void(const Saved &)> F) const;
  /// Adds an entry read from an AST file.
  void addSaved(const Saved &E);
  /// Adds a ClassWithBases entry of an AST file, by its ID: the class is read
  /// only when an on_derived attached later looks at the classes derived
  /// before (an importer does not read every class with bases at the import).
  void addImportedClassWithBases(GlobalDeclID ID) {
    ImportedClassesWithBases.push_back(ID);
  }
  /// What identifies an operation waiting for a definition among those of
  /// its entity.
  static const void *awaitingId(const Operation &Op);
  ///@}

  /// \name on_substitution
  ///@{
  /// A specialization: its canonical declaration; of an alias template, its
  /// canonical type.
  using SpecializationKey = llvm::PointerUnion<const Decl *, const Type *>;
  /// Whether a template has on_substitution metafunctions: only then need
  /// the places where specializations are formed call specializationFormed.
  bool hasSubstitutionHooks() const { return !SubstitutionHooks.empty(); }
  /// While a declaration of an explicit specialization of a function
  /// template is matched with the templates (Sema::
  /// CheckFunctionTemplateSpecialization): what deduction forms there is no
  /// specialization made from the primary template.
  bool MatchingExplicitSpecialization = false;
  /// The specialization \p Key (its canonical declaration; of an alias
  /// template, its canonical type) of the template \p TD was formed (named,
  /// or produced by substitution, also only to try something), at \p Loc:
  /// the on_substitution metafunctions of \p TD that have not run for it run
  /// now, with a reflection of \p Spec (a function or variable
  /// specialization) or of the type \p T (class and alias templates). What
  /// they inject is parsed at once. Nothing while it is dependent.
  void specializationFormed(TemplateDecl *TD, Decl *Spec, QualType T,
                            SpecializationKey Key, SourceLocation Loc);

  /// The specialization \p Sugared of the alias template \p TD, which names
  /// \p Aliased, was formed for the first time (decorated as a
  /// variable template): its decorators written after the template-head run
  /// now, with a reflection of \p Sugared. Returns what the specialization
  /// names: \p Aliased, or the type of the alias a decorator replaced it
  /// with (the same for every later use).
  QualType aliasSpecializationFormed(TypeAliasTemplateDecl *TD,
                                     ArrayRef<TemplateArgument> Converted,
                                     QualType Sugared, QualType Aliased,
                                     SourceLocation Loc);
  ///@}

  /// std::meta::queue_meta_function(r, ^^fn), when the consteval
  /// block ends: calls the metafunction \p Fn on the entity the declaration
  /// \p D declares and applies its result as that of an on_finalize
  /// function: the entity counts as complete (add_members only what an
  /// on_finalize function may add; replace, discard and on_class_completing are
  /// errors), and on a template on_instantiation is attached. \p Site is the
  /// call of queue_meta_function.
  void applyMetaFunction(Decl *D, const FunctionDecl *Fn, SourceLocation Site);

  /// Whether a decorator of the entity \p D declares is running (only it
  /// may remove an annotation of the entity).
  bool isDecorating(const Decl *D) const;
  /// Whether a decorator (or a hook) is running.
  bool isRunningAny() const { return !Running.empty(); }

  /// std::meta::is_open: whether the entity \p D declares (a template: its
  /// pattern) may still be changed by its own decorators: a class being
  /// defined; a function without a body, a variable or data member without
  /// an initializer, while its decorators run or its class is being defined
  /// (a member function also while its body waits for the end of the
  /// class). Deleted, defaulted, implicit and builtin functions are not open.
  bool isOpen(const Decl *D) const;

  /// \name std::meta::set_body and std::meta::set_initializer
  ///@{
  /// Code given to an entity by its own decorators: the tokens and the call
  /// of set_body (a function body) or set_initializer (an initializer; an
  /// empty sequence removes it).
  struct GivenCode {
    const TokenSequence *Tokens = nullptr;
    SourceLocation Site;
  };
  /// Gives the function \p FD the body \p Tokens, set at \p Site, if \p FD is
  /// the declaration whose decorators are running and it is open; the body it
  /// had before goes to \p Old. False (nothing done) otherwise.
  bool setBody(const FunctionDecl *FD, const TokenSequence *Tokens,
               SourceLocation Site, GivenCode &Old);
  /// Gives the variable, non-static data member or function parameter \p D
  /// the initializer \p Tokens, as setBody does for a function body: it is
  /// parsed in place of the written one (a variable's decorators run before
  /// its initializer, a data member's before its default member initializer,
  /// which waits for the end of the class; the default arguments of a
  /// function wait for its decorators). A parameter is the function's own
  /// while the function's decorators run, and its own while its decorators
  /// run.
  bool setInitializer(const DeclaratorDecl *D, const TokenSequence *Tokens,
                      SourceLocation Site, GivenCode &Old);
  /// The function \p FD has just been declared: runs the decorators of its
  /// parameters, in the order of the parameters, each on the reflection
  /// std::meta::parameters_of gives for its parameter; then has the default
  /// arguments that waited for them parsed. Those of a templated function
  /// run on its instantiations.
  void runParameterDecorators(FunctionDecl *FD);
  /// The call operator \p CallOp of a lambda in template code has been
  /// instantiated from \p Pattern: runs the decorators of the parameters of
  /// \p Pattern on those of \p CallOp. Those of a generic lambda run on each
  /// specialization of its call operator (specializationUsed).
  void lambdaInstantiated(const CXXMethodDecl *Pattern, CXXMethodDecl *CallOp);
  /// The parameter-declaration-clause of the member function declarator \p D
  /// had parameters rewritten by token decorators or macros, written as
  /// \p Written: kept for the function \p D declares (takeWrittenParameters).
  void noteWrittenParameters(const Declarator &D, const TokenSequence *Written);
  /// Gives the function \p FD that \p D declares the parameters noted for
  /// \p D, if any (TIWrittenParameters).
  void takeWrittenParameters(const Declarator &D, FunctionDecl *FD);
  /// \p FD is declared: a definition of a member function outside its class
  /// writes the rewritten parameters with the tokens of the declaration in
  /// the class; an error otherwise.
  void checkWrittenParameters(FunctionDecl *FD);
  /// The block-scope function declaration \p FD in template code has been
  /// instantiated from \p Pattern: runs the decorators of the parameters of
  /// \p Pattern on those of \p FD.
  void localFunctionInstantiated(const FunctionDecl *Pattern, FunctionDecl *FD);
  /// Whether a decorator of the parameter \p Param is running, on any
  /// declaration of its function.
  bool isDecoratingParameter(const ParmVarDecl *Param) const;
  /// The undo of setBody and setInitializer: \p D gets \p Old back (none if
  /// its tokens are null).
  void restoreCode(const Decl *D, GivenCode Old);
  /// The body set for \p FD, or null: the parser parses it in place of the
  /// written one, and function_body_of / body_tokens_of give it.
  std::optional<GivenCode> getSetBody(const FunctionDecl *FD) const;
  /// The initializer set for the variable, data member or parameter \p D,
  /// or null.
  std::optional<GivenCode> getSetInitializer(const Decl *D) const;
  /// The default argument \p Param wrote, cached by the parser (in its
  /// class, or deferred for its function's decorators): its tokens after
  /// '=', for std::meta::decl_of while it is not parsed.
  void recordUnparsedDefaultArgument(const ParmVarDecl *Param,
                                     const TokenSequence *Tokens) {
    UnparsedDefaultArgs[Param] = Tokens;
  }
  const TokenSequence *
  getUnparsedDefaultArgument(const ParmVarDecl *Param) const {
    return UnparsedDefaultArgs.lookup(Param);
  }
  ///@}

private:
  llvm::DenseMap<const ParmVarDecl *, const TokenSequence *>
      UnparsedDefaultArgs;
  /// Whether the specialization \p Spec is made from a partial
  /// specialization.
  bool madeFromPartial(const Decl *Spec);
  /// The member decorators of a class instantiated in the declaration of an
  /// explicit specialization (ExplicitSpecializationScope).
  struct DeferredMembers {
    CXXRecordDecl *Inst;
    SmallVector<std::pair<Decl *, Decl *>, 4> Members;
  };
  struct ExplicitSpecializationFrame {
    /// The parser's scope when the declaration began.
    const Scope *At;
    SmallVector<DeferredMembers, 1> Deferred;
  };
  /// Whether the member decorators of a class instantiated now wait for the
  /// end of the explicit specialization being declared.
  bool defersMemberDecorators() const;
  SmallVector<ExplicitSpecializationFrame, 1> ExplicitSpecializations;
  /// Runs the decorators of the members \p Members of the specialization
  /// \p Inst (runAtClassInstantiation), except on the members that are
  /// explicit specializations.
  void runMemberDecorators(ArrayRef<std::pair<Decl *, Decl *>> Members,
                           const MultiLevelTemplateArgumentList &Args,
                           RunContext &Ctx, bool SkipExplicit);
  /// Runs the decorators of the parameters of \p Pattern on the
  /// corresponding parameters of \p FD, its instantiation with \p Args, in
  /// the order of the parameters; each on one parameter once.
  void runInstantiatedParameterDecorators(
      const FunctionDecl *Pattern, FunctionDecl *FD,
      const MultiLevelTemplateArgumentList &Args, RunContext &Ctx);
  /// The parameters of a specialization of a function that stand for one
  /// parameter of the function's pattern: \p Count from the \p First; the
  /// expansion of a pack if \p Expansion.
  struct ParameterPlace {
    unsigned First = 0;
    unsigned Count = 0;
    bool Expansion = false;
  };
  /// The places of the parameters of \p FD, the instantiation of \p Pattern
  /// with \p Args, one for each parameter of \p Pattern; false if a pack's
  /// expansion is not known.
  bool placeInstantiatedParameters(const FunctionDecl *Pattern,
                                   const FunctionDecl *FD,
                                   const MultiLevelTemplateArgumentList &Args,
                                   SmallVectorImpl<ParameterPlace> &Places);
  /// The parameters of \p Pattern that decorators taking tokens rewrite
  /// for each specialization (TIParameterRewrite): runs them for \p FD, its
  /// instantiation with \p Args, whose parameters are at \p Places. If one
  /// changes its parameter-declaration, \p FD gets the parameters read from
  /// the new tokens, the type they make and its body as written, read again
  /// with them; \p Places then holds the places of the new parameters.
  /// Decorators that take a reflection brought in by then() run on the first
  /// parameter in its place. False after an error.
  bool rewriteInstantiatedParameters(const FunctionDecl *Pattern,
                                     FunctionDecl *FD,
                                     const MultiLevelTemplateArgumentList &Args,
                                     RunContext &Ctx,
                                     SmallVectorImpl<ParameterPlace> &Places);
  /// The parameters a rewrite gives a specialization's member function: as
  /// instantiated, and for a variadic pattern also as read (template code,
  /// the pattern's own where kept), which a body given to it is read with.
  struct RewrittenParameters {
    SmallVector<ParmVarDecl *, 2> Instantiated;
    SmallVector<ParmVarDecl *, 2> AsRead;
  };
  /// The parameters of \p FD that the \p I-th parameter of \p Pattern, at
  /// \p Place, gives, into \p New (none: taken away); \p Kept if they are its
  /// instantiation. Decorators that take a reflection, brought in by then(),
  /// go to \p Info.
  bool rewriteInstantiatedParameter(const FunctionDecl *Pattern,
                                    FunctionDecl *FD, unsigned I,
                                    const ParameterPlace &Place,
                                    const MultiLevelTemplateArgumentList &Args,
                                    RewrittenParameters &New,
                                    SmallVectorImpl<Expr *> &Info, bool &Kept);
  /// The parameter-declaration of \p Pattern with a macro on it, as written
  /// (\p A), read for its instantiation \p FD, into \p New.
  bool readWrittenParameter(const TIParameterRewriteAttr *A,
                            const FunctionDecl *Pattern, FunctionDecl *FD,
                            const MultiLevelTemplateArgumentList &Args,
                            RewrittenParameters &New);
  /// Gives \p New the decorators of \p A, substituted with \p Args, to run
  /// on each specialization made from \p New or once on \p New.
  void giveDecorators(const TIDecoratorsAttr *A, Decl *New,
                      const MultiLevelTemplateArgumentList &Args,
                      bool PerSpecialization);
  /// The instantiations with \p Args of the parameters \p Params read as
  /// template code, a pack expanded into its elements, into \p Out, with
  /// the decorators written on them.
  bool instantiateParameters(ArrayRef<ParmVarDecl *> Params,
                             const MultiLevelTemplateArgumentList &Args,
                             SourceLocation Loc,
                             SmallVectorImpl<ParmVarDecl *> &Out);
  /// The parameters \p Toks give the member function \p FD of a
  /// specialization of the class of \p Pattern, read there with \p Args;
  /// false after an error.
  bool parseSpecializationParameters(ArrayRef<Token> Toks,
                                     const FunctionDecl *Pattern,
                                     FunctionDecl *FD,
                                     const MultiLevelTemplateArgumentList &Args,
                                     SourceLocation Site,
                                     RewrittenParameters &Out);
  /// Makes \p Params the parameters of \p FD, and its type the one they
  /// give.
  void setParameters(FunctionDecl *FD, ArrayRef<ParmVarDecl *> Params);
  /// The specializations' member functions whose parameters a rewrite
  /// changed with no body written in the class to read again (canonical).
  llvm::SmallPtrSet<const FunctionDecl *, 4> RewrittenWithoutBody;
  /// Reads the initializer \p G given to a specialization of a variadic
  /// \p Pattern as the initializer of \p Pattern (template code, with
  /// \p Args known).
  bool readGivenInitializer(const GivenCode &G, DeclaratorDecl *Pattern,
                            const MultiLevelTemplateArgumentList &Args);
  /// The initializer \p G given to the specialization \p Var, or the member
  /// \p Field of one, of a variadic \p Pattern: read as the pattern's
  /// (readGivenInitializer) and instantiated as Clang instantiates an
  /// initializer.
  void instantiateGivenInitializer(const GivenCode &G, VarDecl *Var,
                                   VarDecl *Pattern,
                                   const MultiLevelTemplateArgumentList &Args);
  void instantiateGivenInitializer(const GivenCode &G,
                                   SourceLocation PointOfInstantiation,
                                   FieldDecl *Field, FieldDecl *Pattern,
                                   const MultiLevelTemplateArgumentList &Args);
  /// The type-id \p Toks a replacement gives a specialization of \p Pattern
  /// (null: an explicit specialization), the entity \p Entity, whose
  /// arguments are \p Args: read in \p IC, which binds them, or for a
  /// variadic pattern as template code, and instantiated. Null after an
  /// error.
  TypeSourceInfo *
  parseSpecializationType(ArrayRef<Token> Toks, const InjectionContext &IC,
                          const Decl *Pattern, Decl *Entity,
                          const MultiLevelTemplateArgumentList &Args,
                          SourceLocation Site);
  /// The body \p G given to the specialization \p FD of a variadic
  /// \p Pattern: read as the pattern's body (template code, its packs as
  /// written) and instantiated as Clang instantiates a definition.
  void instantiateGivenBody(const GivenCode &G, FunctionDecl *FD,
                            FunctionDecl *Pattern,
                            const MultiLevelTemplateArgumentList &Args);
  /// The specialization whose given body, read as its pattern's, is being
  /// instantiated (instantiateGivenBody).
  const FunctionDecl *GivenBodyInstantiation = nullptr;
  /// The variable or member whose given initializer, read as its pattern's,
  /// is being instantiated (instantiateGivenInitializer).
  const Decl *GivenInitializerInstantiation = nullptr;
  /// The parameters of the specializations of variadic patterns that a
  /// rewrite changed, as read (RewrittenParameters::AsRead).
  llvm::DenseMap<const FunctionDecl *, SmallVector<ParmVarDecl *, 4>>
      RewrittenAsRead;
  /// Gives the specialization \p FD, whose parameters were rewritten, the
  /// body as written of the definition of \p Pattern (TIWrittenBody); false
  /// if \p Pattern has no such definition yet.
  bool giveWrittenBody(const FunctionDecl *Pattern, FunctionDecl *FD);
  /// noteWrittenParameters: the declarator, its name's location and the
  /// tokens.
  struct PendingWritten {
    const Declarator *D = nullptr;
    SourceLocation NameLoc;
    const TokenSequence *Written = nullptr;
  } PendingWrittenParameters;
  /// The parameters a rewrite gave specializations' member functions: their
  /// default arguments are their own.
  llvm::SmallPtrSet<const ParmVarDecl *, 4> RewriteGiven;
  /// The on_substitution metafunctions of each template (canonical), in the
  /// order they were attached.
  llvm::DenseMap<const Decl *,
                 SmallVector<std::pair<const Decl *, SourceLocation>, 1>>
      SubstitutionHooks;
  /// The specializations (keys of specializationFormed) each metafunction
  /// ran for.
  llvm::DenseSet<std::pair<const Decl *, SpecializationKey>> SubstitutionsRun;
  /// The results of on_substitution functions, applied when the
  /// specialization (canonical) is instantiated, as the result of an
  /// on_instantiation function is.
  llvm::DenseMap<const Decl *, SmallVector<Operation, 2>> SubstitutionResults;
  /// Whether the results still waiting when an AST file is written were
  /// diagnosed (the file is written once, its state walked more than once).
  mutable bool DiagnosedWaitingResults = false;
  /// Takes the results of on_substitution functions waiting for \p Spec.
  SmallVector<Operation, 2> takeSubstitutionResults(const Decl *Spec);
  /// The entries of SubstitutionsRun read from AST files.
  llvm::DenseSet<std::pair<const Decl *, SpecializationKey>> ReadSubstitutionsRun;
  /// The hooks read from AST files.
  llvm::DenseSet<std::pair<const Decl *, const Decl *>> ReadHooks;
  /// The template code read from AST files.
  llvm::SmallPtrSet<const TokenSequence *, 4> ReadTokens;
  /// The operations waiting for a definition read from AST files: their
  /// tokens, or their metafunction.
  llvm::DenseSet<std::pair<const Decl *, const void *>> ReadAwaiting;
  /// The entries of AliasSpecializations read from AST files.
  llvm::DenseSet<const void *> ReadAliasSpecializations;
  /// The alias template specializations whose decorators ran, by canonical
  /// type: what each names when a decorator replaced it, else null.
  llvm::DenseMap<const void *, QualType> AliasSpecializations;
  /// The key of the specialization of \p TD for \p Args in
  /// AliasSpecializations: its canonical type.
  const void *aliasSpecializationKey(TypeAliasTemplateDecl *TD,
                                     ArrayRef<TemplateArgument> Args) const;
  /// Attaches the on_substitution metafunction \p Metafn to the template
  /// \p Entity, and runs it for the specializations formed before; false
  /// after a diagnostic.
  bool attachOnSubstitution(Decl *Entity, const Decl *Metafn,
                            SourceLocation Loc);
  /// The members add_members gave to a member class
  /// template of a class template specialization (E<X>::MT, canonical), from
  /// a decorator before its head, run when E<X> was instantiated; E<X>::MT
  /// is only declared then, so they are added to each of its
  /// specializations when that is instantiated (template code of the
  /// template). Also those of a class template that use macros, with
  /// -fexperimental-macro-support (read for each
  /// specialization, as a kept member list is).
  llvm::DenseMap<const ClassTemplateDecl *, SmallVector<Operation, 1>>
      SpecializationMembers;
  /// The on_instantiation metafunctions of each template (its pattern,
  /// canonical), in the order they were attached.
  llvm::DenseMap<const Decl *,
                 SmallVector<std::pair<const Decl *, SourceLocation>, 1>>
      InstantiationHooks;
  /// Attaches the on_instantiation metafunction \p Metafn to the class
  /// template \p Entity; false after a diagnostic.
  bool attachOnInstantiation(Decl *Entity, const Decl *Metafn,
                             SourceLocation Loc, bool Specialization);

  /// Runs the decorators \p Items (as in TIDecorators) of the declaration
  /// \p D on the entity \p Entity: run() for written decorators, and for
  /// those substituted for a specialization.
  void runDecorators(Decl *D, Decl *Entity, ArrayRef<Expr *> Items,
                     RunContext &Ctx, ArrayRef<Operation> Inherited = {});
  /// Applies the operations \p Ops of a decorator's result to \p Entity
  /// (of \p D); what waits for the final entity goes into \p Later.
  bool applyDecoratorResult(Decl *D, Decl *Entity, ArrayRef<Operation> Ops,
                            RunContext &Ctx, SmallVectorImpl<Operation> &Later);
  /// Takes the then() operations out of \p Ops: their metafunctions, named
  /// for \p D, go into \p Next; false if one could not be named.
  bool takeThenOperations(Decl *D, SmallVectorImpl<Operation> &Ops,
                          SmallVectorImpl<Expr *> &Next);
  /// Whether replace on \p Entity replaces it in place (a specialization, a
  /// class being defined) rather than by a new declaration.
  bool replacesInPlace(const RunContext &Ctx, const Decl *Entity) const;
  /// Whether \p Op, a replace, is the only operation of \p Ops that acts on
  /// the entity; an error otherwise.
  bool checkReplaceAlone(const Operation &Op, ArrayRef<Operation> Ops);
  /// Whether \p D, replaced by \p Op, is the first declaration of
  /// \p Entity; an error otherwise.
  bool checkFirstDeclaration(Decl *D, Decl *Entity, const Operation &Op,
                             const RunContext &Ctx);
  /// The hooks attached to the replaced class \p RD go to its replacement
  /// \p R; what came from its members is dropped.
  void passClassHooks(CXXRecordDecl *RD, Replacement &R);
  /// The decorator of \p D at \p Site returned the replacement \p Tokens
  /// with the other operations \p Ops: discards the entity \p Entity and
  /// records the replacement, with what waits for it, \p Later, and the
  /// decorators that had not run, \p Rest. False after a diagnostic.
  bool replace(Decl *D, Decl *Entity, const Operation &Op,
               ArrayRef<Operation> Ops, RunContext &Ctx,
               SmallVectorImpl<Operation> &Later, ArrayRef<Expr *> Rest);
  /// replace for a specialization: the members of the class
  /// being instantiated are those of the class in the tokens; the entity
  /// stays, and the decorators after the replacing one go on with it. For a
  /// member of the class being instantiated: the member goes,
  /// the first declaration of the tokens is injected in its place, and \p D
  /// and \p Entity become the new member.
  /// replace on the specialization \p VS of a variable template: its type,
  /// specifiers and initializer become those of the variable the tokens
  /// declare.
  QualType replaceAliasSpecialization(TypeAliasTemplateDecl *TD,
                                      const MultiLevelTemplateArgumentList &Args,
                                      const Operation &Op);
  bool replaceVarSpecialization(VarTemplateSpecializationDecl *VS,
                                const Operation &Op,
                                SmallVectorImpl<Operation> &Later);
  /// Where the name of \p VS stands in the replacing declaration \p Decl:
  /// an entity token for it; none, diagnosed, if it is not there or is
  /// spelled as the template's name.
  std::optional<size_t> specializationNameAt(ArrayRef<Token> Decl,
                                             VarTemplateSpecializationDecl *VS,
                                             SourceLocation Site);
  /// Sets \p IC to where the type of a replacement of \p VS is read; false,
  /// diagnosed, if \p VS has no pattern.
  bool specializationTypeContext(VarTemplateSpecializationDecl *VS,
                                 SourceLocation Site, InjectionContext &IC);
  /// Gives \p VS the type \p TSI and the specifiers of its replacement.
  void redeclareVarSpecialization(VarTemplateSpecializationDecl *VS,
                                  TypeSourceInfo *TSI, bool Constexpr,
                                  bool Inline, SourceLocation Site);

public:
  /// Whether \p VS was replaced: its type is that of the tokens,
  /// not the template's.
  bool isReplacedVarSpecialization(const VarDecl *VS) const;
  /// The metafunctions of on_instantiation, run as decorators after the
  /// template-head, and of a base's on_derived, run as decorators of the
  /// class: they may return void. The value is the action (the expansion
  /// log names the hook).
  llvm::DenseMap<const Expr *, int> HookCallees;
  /// The round of the work queue running (from 1; 0: none), for the
  /// expansion log.
  unsigned WorkQueueRound = 0;
  /// While a metafunction applied with queue_meta_function runs.
  unsigned MetaFunctionDepth = 0;
  /// The classes with bases, at their end (for on_derived attached later).
  SmallVector<CXXRecordDecl *, 8> ClassesWithBases;
  /// Those of AST files, not read yet (addImportedClassWithBases).
  SmallVector<GlobalDeclID, 0> ImportedClassesWithBases;
  /// The on_instantiation metafunctions of the template whose pattern is
  /// \p Pattern, named for a run on \p D (as hooks).
  void instantiationHookCallees(const Decl *Pattern, Decl *D,
                                SmallVectorImpl<Expr *> &Out);

private:
  /// replace (\p Op, of \p Ops) on \p Entity, the entity of \p D, at a
  /// specialization or in a class being defined; \p D and \p Entity become
  /// the replacement's.
  bool replaceSpecialization(Decl *&D, Decl *&Entity, const Operation &Op,
                             ArrayRef<Operation> Ops, RunContext &Ctx,
                             SmallVectorImpl<Operation> &Later,
                             SmallVectorImpl<Expr *> &Decorators);
  /// The tokens of a replace operation: where their first declaration
  /// begins and ends, and the handler that parses them.
  struct ReplacementTokens {
    sema::TokenInjectionHandler *Handler;
    ArrayRef<Token> Tokens;
    size_t Begin, End;
  };
  /// The tokens of \p Op, which replaces \p Old (\p InStatement: a
  /// variable of a statement place); none, diagnosed, if they declare
  /// nothing or are nested too deep.
  std::optional<ReplacementTokens> replacementTokens(const Operation &Op,
                                                     const NamedDecl *Old,
                                                     bool InStatement = false);
  /// The tokens \p Rest after the first declaration of the tokens of \p Op,
  /// if any, go on as a define_outside operation in \p Later.
  void deferRest(const Operation &Op, ArrayRef<Token> Rest,
                 SmallVectorImpl<Operation> &Later);
  /// checkReplacement for \p New replacing \p Old by the decorator at
  /// \p Site.
  bool checkReplacedBy(Decl *Old, SourceLocation Site, Decl *New);
  /// Applies the operations of \p Ops other than \p Op and keep to the
  /// replacement \p Entity (of \p D).
  bool applyOtherOperations(Decl *D, Decl *Entity, const Operation &Op,
                            ArrayRef<Operation> Ops, RunContext &Ctx,
                            SmallVectorImpl<Operation> &Later);
  /// replace on a variable of a for-init, an init-statement, a condition or
  /// a range-for of a function template specialization.
  bool replaceStatementVariable(Decl *&D, Decl *&Entity, const Operation &Op,
                                RunContext &Ctx);
  /// replace on a block-scope declaration of a function template
  /// specialization: the tokens are parsed in its place in the instantiated
  /// body.
  bool replaceLocalDeclaration(Decl *&D, Decl *&Entity, const Operation &Op,
                               SmallVectorImpl<Operation> &Later);
  /// replace on a member of the class \p Class being instantiated (with
  /// \p AsFriend, a friend function declared there): the member goes, and
  /// the tokens are injected into \p Class in its access.
  bool replaceInstantiatedMember(Decl *&D, Decl *&Entity, const Operation &Op,
                                 CXXRecordDecl *Class, FriendDecl *AsFriend,
                                 SmallVectorImpl<Operation> &Later);
  /// replace on the enumerator \p EC of an enumeration being instantiated:
  /// \p EC is removed and the enumerators of the tokens declared in its
  /// place (InjectedPosition::Enumerators).
  bool replaceEnumerator(EnumConstantDecl *EC, Decl *&D, Decl *&Entity,
                         const Operation &Op, ArrayRef<Operation> Ops,
                         RunContext &Ctx, SmallVectorImpl<Operation> &Later);
  /// The class \p RD, being defined (a specialization being instantiated,
  /// or an explicit specialization), gets the definition of the tokens of
  /// \p Op in place: its members and bases go, the head and body of the
  /// tokens are parsed into it. The decorators in the tokens that take
  /// tokens run first, on them (\p TokenOps); the others are appended to
  /// \p Decorators.
  bool replaceClassInPlace(CXXRecordDecl *RD, const Operation &Op,
                           RunContext &Ctx, SmallVectorImpl<Operation> &Later,
                           SmallVectorImpl<Expr *> &Decorators,
                           SmallVectorImpl<Operation> &TokenOps);
  /// Where the parts of a class definition in replacing tokens are: the
  /// decorators and attributes before the class-key (from PrefixBegin), the
  /// class-key, the attributes after it, 'final', the base clause and the
  /// braces of the member list.
  struct ClassDefinitionTokens {
    size_t PrefixBegin = 0, KeyIdx = 0, AttrBegin = 0, AttrEnd = 0;
    size_t BaseBegin = 0, BaseEnd = 0, Open = 0, Close = 0;
    const Token *Final = nullptr;
  };
  /// Reads the definition of \p RD in the tokens \p T of a replace at
  /// \p Site; none, diagnosed, if they are no definition of it.
  std::optional<ClassDefinitionTokens> readClassDefinition(ArrayRef<Token> T,
                                                           CXXRecordDecl *RD,
                                                           SourceLocation Site);
  /// Parses the part \p Head of a class head in replacing tokens in the scope
  /// of \p RD; the decorators found go into \p Found.
  bool parseClassHead(CXXRecordDecl *RD, ArrayRef<Token> Head,
                      SourceLocation Site, SmallVectorImpl<Expr *> &Found);
  /// Runs the decorators \p Written of replacing tokens that take tokens on
  /// the declaration \p Decl; those that do not go into \p Info. When one
  /// replaces the tokens again (\p Next), those after it go into \p Carried.
  bool runClassTokenDecorators(CXXRecordDecl *RD, ArrayRef<Expr *> Written,
                               ArrayRef<Token> Decl,
                               SmallVectorImpl<Expr *> &Info,
                               SmallVectorImpl<Expr *> &Carried,
                               SmallVectorImpl<Operation> &TokenOps,
                               const TokenSequence *&Next);
  /// Empties the definition of \p RD for its replacement: its members go,
  /// with what came from them; \p Final: the replacement is final.
  void resetClassDefinition(CXXRecordDecl *RD, const Token *Final);
  /// Defines \p RD from the tokens \p T read as \p CD: its head, then its
  /// members; what follows the definition goes where define_outside puts it.
  bool defineClassFromTokens(CXXRecordDecl *RD, const Operation &Op,
                             ArrayRef<Token> T, const ClassDefinitionTokens &CD,
                             RunContext &Ctx,
                             SmallVectorImpl<Operation> &Later);
  /// Whether \p Entity is an explicit specialization of a class template
  /// whose definition is being parsed.
  static bool isExplicitClassSpecialization(const Decl *Entity);
  /// What waits for the definition of an entity (definitionDone), by
  /// definitionKey: on_finalize operations, in order.
  llvm::DenseMap<const Decl *, SmallVector<Operation, 1>> AwaitingDefinition;
  /// The key of \p D in AwaitingDefinition: the canonical declaration (of the
  /// templated declaration of a template).
  static const Decl *definitionKey(const Decl *D);
  /// Whether the entity \p D declares has a definition, or is being defined.
  static bool hasDefinitionNow(const Decl *D);
  /// The metafunction \p Op.Metafn of an on_definition (or on_finalize) of
  /// the entity of \p D runs when the entity is defined: at once (with what
  /// waits for the final entity, \p Later) if it is, else when it gets its
  /// definition.
  void attachOnDefinition(Decl *D, const Operation &Op,
                          SmallVectorImpl<Operation> &Later);
  /// The tokens of the declaration \p D as they stand: as
  /// written after its decorators, what has been parsed of it, completed
  /// (a class being defined gets its '}' and ';'); empty if none were
  /// recorded.
  void declarationTokens(const Decl *D, SmallVectorImpl<Token> &Out) const;
  /// The tokens of \p D as written, recorded or lexed again; the range
  /// recorded for its declaration, if there is one.
  std::optional<TokenRecorder::Range>
  writtenDeclarationTokens(const Decl *D, const TokenRecorder &R,
                           SmallVectorImpl<Token> &Out) const;
  /// Appends the body of a function or the initializer of a variable \p D
  /// cached after its recorded declaration \p Range; whether it was a body.
  bool appendCachedBodyOrInitializer(const Decl *D, const TokenRecorder &R,
                                     std::optional<TokenRecorder::Range> Range,
                                     SmallVectorImpl<Token> &Out) const;
  /// Inserts the bases added to \p Tag by its decorators after the bases
  /// written in its tokens \p Out.
  void insertAddedBases(const TagDecl *Tag, SmallVectorImpl<Token> &Out) const;
  /// Completes the tokens \p Out of the class \p Tag being defined (of
  /// \p D) as it is now: with the bases and members its decorators added,
  /// closed at \p End.
  void completeClassBeingDefined(const Decl *D, const TagDecl *Tag,
                                 SourceLocation End,
                                 SmallVectorImpl<Token> &Out) const;
  /// Calls the metafunction \p Callable, which takes a token sequence and
  /// was brought in by then() after \p D was parsed, on the tokens of \p D
  /// as they stand.
  bool callLate(const Decl *D, Expr *Callable, SmallVectorImpl<Operation> &Ops);
  /// The replacements recorded and not yet taken.
  SmallVector<std::unique_ptr<Replacement>, 1> Replacements;
  /// The Depth of the replacement whose first declaration's decorators are
  /// running; 0 outside.
  unsigned ReplaceDepth = 0;
  /// The decorators of \p A substituted with \p Args, for the specialization
  /// \p Spec, into \p Out; false after a diagnostic.
  bool substitute(const TIDecoratorsAttr *A, Decl *Spec,
                  const MultiLevelTemplateArgumentList &Args,
                  SmallVectorImpl<Expr *> &Out);
  bool substitute(ArrayRef<Expr *> Decorators, SourceLocation Loc, Decl *Spec,
                  const MultiLevelTemplateArgumentList &Args,
                  SmallVectorImpl<Expr *> &Out);
  /// Runs the decorators \p A of a pattern, substituted with \p Args, on its
  /// specialization \p Spec, unless they ran on it already.
  void runOnSpecialization(const TIDecoratorsAttr *A, Decl *Spec,
                           const MultiLevelTemplateArgumentList &Args,
                           RunContext &Ctx,
                           Decl *Key = nullptr);
  /// Parses the code \p G given to the specialization \p Owner (instantiated
  /// from \p Pattern with \p Args) at the injected position \p Pos, with
  /// the names of the template parameters bound.
  void parseGivenCode(const GivenCode &G, Decl *Owner, const Decl *Pattern,
                      const MultiLevelTemplateArgumentList &Args,
                      InjectedPosition Pos);

  /// What is called.
  enum class Mode {
    /// A decorator of the declaration, on the open entity.
    Decorator,
    /// A metafunction of on_finalize, on the final entity.
    Final,
    /// A metafunction of the work queue of an open class
    /// (on_class_completing, on_derived), on the class.
    Queue,
    /// A metafunction of on_substitution, on a specialization just formed.
    Substitution,
  };

  /// What waits for the final entity of the declaration \p D: its
  /// define_outside and on_finalize operations, in order.
  struct Final {
    Decl *D;
    SmallVector<Operation, 2> Ops;
    /// The depth of generated declarations it was queued at (GenDepth).
    unsigned Depth = 0;
    /// Queued by a decorator that ran on a specialization
    /// (RunContext::Specialization).
    bool Specialization = false;
  };

  /// An on_class_completing metafunction attached to a class being defined.
  struct Hook {
    const CXXRecordDecl *Class;
    const Decl *Metafn;
    SourceLocation Loc;
    /// Attached by the decorator of a member of the class (its work does not
    /// go over to a replacement of the class).
    bool FromMember = false;
    /// Run by a base's on_derived: a decorator of the class.
    bool Derived = false;
  };

  /// Calls \p Callable (a decorator, or a metafunction for \p M) on the
  /// entity \p Entity, for the declaration \p D, and collects the operations
  /// of its result and of what it queued into \p Ops. False after a
  /// diagnostic. With \p EntityType, the argument is a reflection of that
  /// type instead. \p AppliedAt: for Mode::Substitution, the
  /// on_substitution that applied the metafunction. With \p Returned, the
  /// operations of the result go there and \p Ops gets only what was queued.
  bool call(Decl *D, Decl *Entity, Expr *Callable, Mode M,
            SmallVectorImpl<Operation> &Ops,
            const QualType *EntityType = nullptr,
            SourceLocation AppliedAt = SourceLocation(),
            SmallVectorImpl<Operation> *Returned = nullptr);
  /// What a run of \p Callable in mode \p M is called in the injection
  /// dump.
  std::string runKind(Mode M, const Expr *Callable) const;
  /// The argument of a decorator or hook on \p Entity (\p EntityType: on
  /// that type): its reflection; null if it could not be formed.
  Expr *entityReflection(Decl *Entity, const QualType *EntityType,
                         SourceLocation Loc);
  /// Whether \p ResultTy is a result \p Callable may return in mode \p M;
  /// an error otherwise.
  bool checkResultType(Mode M, const Expr *Callable, QualType ResultTy,
                       SourceLocation Loc, SourceLocation AppliedAt);
  /// Reports that the call at \p Loc on the entity at \p EntityLoc was not
  /// a constant expression, unless \p Result already did.
  void diagnoseNotConstant(const sema::MandatedEvaluation &Result,
                           SourceLocation EntityLoc, SourceLocation Loc);
  /// An expression that names the metafunction \p Metafn, at \p Loc, in the
  /// context of \p D; null after a diagnostic.
  Expr *nameMetafunction(Decl *D, const Decl *Metafn, SourceLocation Loc);
  /// The operations of what a decorator (or decorator macro, or metafunction
  /// for \p M) of \p D queued with queue_injection, \p Queued, appended to
  /// \p Ops, located at \p Site (the decorator, or the call of the
  /// metafunction), as the operations of its result are: false after a
  /// diagnostic.
  bool queuedOperations(Decl *D, ArrayRef<sema::PendingInjection> Queued,
                        Mode M, SourceLocation Site,
                        SmallVectorImpl<Operation> &Ops);
  /// Reads the chain of the decorator result \p V (of type \p RD) into
  /// \p Ops.
  bool readResult(const APValue &V, const CXXRecordDecl *RD,
                  SourceLocation Loc, SmallVectorImpl<Operation> &Ops);
  /// add_members (\p Op) on \p D (the class \p RD, if it is one; with
  /// \p DeclarationOnly, a declaration that is not its definition).
  bool addMembers(Decl *D, CXXRecordDecl *RD, bool DeclarationOnly,
                  const Operation &Op, RunContext &Ctx);
  /// Parses the members of \p Op at the end of the member-specification of
  /// \p RD, from the access \p Access.
  bool addMembersAtClassEnd(sema::TokenInjectionHandler *H, CXXRecordDecl *RD,
                            AccessSpecifier Access, const Operation &Op);
  /// on_class_completing (\p Op) on \p D: queued on the class being
  /// defined, or, when that moment has passed, run after this step.
  bool queueClassCompleting(Decl *D, Decl *Entity, CXXRecordDecl *RD,
                            bool DeclarationOnly, const Operation &Op, Mode M,
                            SmallVectorImpl<Operation> &Later);
  /// Applies \p Op of a decorator of \p D (or of a work queue metafunction
  /// of the class \p D, \p M), on the open entity \p Entity; what waits for
  /// the final entity is appended to \p Later.
  bool applyOpen(Decl *D, Decl *Entity, const Operation &Op, Mode M,
                 RunContext &Ctx, SmallVectorImpl<Operation> &Later);
  /// Attaches the on_derived metafunction \p Metafn to the class \p Entity
  /// (a class template: its pattern); false after a diagnostic.
  bool attachOnDerived(Decl *Entity, const Decl *Metafn, SourceLocation Loc);
  /// Appends to \p Items the on_derived metafunctions of the bases of
  /// \p RD, direct and indirect, the most basic first, that are not in
  /// \p Seen.
  void collectOnDerived(const CXXRecordDecl *RD,
                        llvm::SmallPtrSetImpl<const Decl *> &Seen,
                        SmallVectorImpl<Hook> &Items);
  /// The hooks of one round of the work queue of \p RD into \p Items: those
  /// attached to it so far and the on_derived of its bases not yet run.
  void takeRound(CXXRecordDecl *RD,
                 llvm::SmallPtrSetImpl<const Decl *> &SeenDerived,
                 SmallVectorImpl<Hook> &Items);
  /// Runs \p Callee, a base's on_derived metafunction, on \p RD as a
  /// decorator; false if it replaced \p RD.
  bool runDerivedHook(CXXRecordDecl *RD, Expr *Callee, const RunContext &Ctx);
  /// Runs \p Callee, the on_class_completing metafunction of \p Items[K],
  /// on \p RD; the metafunctions then() names follow it in \p Items. False
  /// if the call failed.
  bool runCompletingHook(CXXRecordDecl *RD, Expr *Callee,
                         SmallVectorImpl<Hook> &Items, unsigned K,
                         RunContext &Ctx, SmallVectorImpl<Operation> &Later);
  /// Queues \p Ops, which wait for the final entity of \p D: before what the
  /// members of the innermost decorated declaration queued, or at the end if
  /// \p AtEnd.
  void queueFinal(Decl *D, ArrayRef<Operation> Ops, bool AtEnd,
                  bool Specialization = false);
  /// Removes what waits for the final entities of the members of the class
  /// \p RD (and of their members).
  void dropMemberFinals(const CXXRecordDecl *RD);
  /// Whether discard() may take the entity \p Entity of \p D away;
  /// an error at \p Site otherwise.
  bool checkDiscard(Decl *D, Decl *Entity, SourceLocation Site);
  /// The members that discard() takes away from each class being defined
  /// (removeDiscardedMembers).
  llvm::DenseMap<const CXXRecordDecl *, SmallVector<Decl *, 2>>
      DiscardedMembers;
  /// Runs what waits for the final entity of \p F.D.
  void runFinal(const Final &F);
  /// The metafunctions still to run on a final entity, with where each was
  /// named.
  using MetafunctionQueue =
      SmallVectorImpl<std::pair<const Decl *, SourceLocation>>;
  /// Applies \p Op, returned by a metafunction run on the final entity
  /// \p Entity of \p F: more metafunctions go into \p Queue, define_outside
  /// into \p Outside.
  void applyFinalResult(const Final &F, Decl *Entity, const Operation &Op,
                        MetafunctionQueue &Queue,
                        SmallVectorImpl<Operation> &Outside);
  /// define_outside (\p Op) of the final declaration \p D: right after it,
  /// in its namespace or the block it was declared in.
  void defineOutside(Decl *D, const Operation &Op);
  /// define_outside of a declaration in a block: the tokens are parsed into
  /// that block.
  void defineInLocalBlock(const Operation &Op);
  /// discard() (at \p Site) of the final entity \p Entity: hidden from name
  /// lookup.
  void discardAfterFinal(Decl *Entity, SourceLocation Site);
  /// Parses \p Seq, injected at \p Site, as declarations of \p NS.
  /// Parses the tokens of the add_members (or queue_injection into the
  /// class) \p Op of an on_finalize metafunction as members added to the
  /// complete class \p RD (SemaOpenEntity::addMembersToCompleteClass).
  void addToCompleteClass(CXXRecordDecl *RD, const Operation &Op);
  /// What the decorators of a class (its canonical declaration) added to it:
  /// add_members results and add_base calls.
  llvm::DenseMap<const Decl *, SmallVector<Operation, 1>> AddedMembers;
  llvm::DenseMap<const Decl *, SmallVector<AddedBase, 1>> AddedBases;
  /// The tokens of the declaration \p D lexed again from its source range.
  void lexDeclaration(const Decl *D, SmallVectorImpl<Token> &Out) const;

public:
  /// Whether a base of \p RD, direct or not, has on_derived metafunctions.
  bool hasDerivedHooksFrom(const CXXRecordDecl *RD);
  /// std::meta::add_base added a base to the open class \p RD; kept if its
  /// decorators are running (a replacement gets it).
  void noteAddedBase(CXXRecordDecl *RD, QualType Base, AccessSpecifier Access,
                     bool Virtual, const TokenSequence *Init, SourceRange Site);

private:
  /// Template code added to a class template by queue_meta_function,
  /// parsed into its complete specialization \p Spec.
  void addToSpecialization(ClassTemplateSpecializationDecl *Spec,
                           const Operation &Op);
  /// That template code, for each class template (its pattern, canonical).
  llvm::DenseMap<const CXXRecordDecl *, SmallVector<Operation, 1>>
      TemplateAdditions;
  llvm::SmallPtrSet<const TokenSequence *, 4> TemplateAdditionTokens;
  /// \p From: the entity the tokens come from (at an instantiation, they
  /// are attached to the template's module).
  void parseOutside(const TokenSequence *Seq, DeclContext *NS,
                    SourceLocation Site, const Decl *From = nullptr);
  /// Whether the declarations of \p Seq may be generated one level deeper
  /// than GenDepth (-fexpansion-depth=); if not, an error at the code that
  /// generates them (the first token of \p Seq, else \p Site).
  bool generatedDepthOk(const TokenSequence *Seq, SourceLocation Site);

  Sema &S;
  /// What waits for final entities, in the order it runs.
  SmallVector<Final, 4> Finals;
  /// For each decorated declaration being parsed, the length of Finals when
  /// it began: what it queues goes there.
  SmallVector<unsigned, 4> HoldAt;
  bool Flushing = false;
  /// The declarations whose own decorators are running (canonical), the
  /// innermost last.
  SmallVector<const Decl *, 2> Running;
  /// Those of them that are variables whose initializer is still to be
  /// parsed (RunContext::InitializerPending).
  SmallVector<const Decl *, 2> InitPending;
  /// The key of \p D in Given: its canonical declaration; for a parameter,
  /// the parameter of the canonical declaration of its function (a
  /// parameter has one reflection whatever declaration it came from).
  static const Decl *givenKey(const Decl *D);
  /// What the decorators did to \p D, a canonical declaration: the implicit
  /// attribute \p A, kept with \p D in an AST file (Attr.td, TIDecoratorsRan
  /// and those after it). Added once, never changed; for a declaration from
  /// an AST file the AST writer is told, so that an AST file written now has
  /// it too.
  void mark(const Decl *D, Attr *A);
  /// Marks \p D (canonical) as a specialization whose decorators ran; false
  /// if they had run already.
  bool markRun(const Decl *D);
  /// The code set_body or set_initializer gave \p D (givenKey): the last
  /// TIGivenCode mark, unless it withdraws the code.
  const TIGivenCodeAttr *givenCode(const Decl *D) const;
  /// A block-scope declaration replaced at its instantiation, and its
  /// replacement (runOnLocalDeclaration).
  llvm::DenseMap<const Decl *, Decl *> LocalReplacements;
  /// The decorators of friends that name an entity not depending
  /// on the template's parameters, by where they are written, that ran in a
  /// member list read at an instantiation (they run at the first read only).
  llvm::DenseSet<unsigned> IndependentFriendsRun;
  /// Whether \p D (canonical) or the template it declares is a declaration
  /// whose own decorators are running.
  bool isRunning(const Decl *D) const;
  /// Gives \p D (canonical) the code \p Tokens (setBody, setInitializer).
  void give(const Decl *D, const TokenSequence *Tokens, SourceLocation Site,
            GivenCode &Old);
  /// How deeply the declarations being parsed were generated by decorators:
  /// each define_outside and add_members parses one level deeper (the
  /// declarations in it are decorated in turn).
  unsigned GenDepth = 0;
  /// The on_class_completing metafunctions of the classes being defined, in
  /// the order they were attached.
  SmallVector<Hook, 4> Completing;
  /// Hooks attached for a moment that has passed: on_class_completing
  /// for a class that is complete. They run when the step that attached them
  /// has finished (drainPassed), as on_finalize metafunctions of the class.
  SmallVector<std::pair<CXXRecordDecl *, Operation>, 2> PassedHooks;
  void drainPassed();
  /// The on_derived metafunctions of each class (the canonical declaration;
  /// a class template's pattern), in the order they were attached.
  llvm::DenseMap<const CXXRecordDecl *, SmallVector<std::pair<const Decl *, SourceLocation>, 1>>
      DerivedHooks;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMADECORATOR_H
