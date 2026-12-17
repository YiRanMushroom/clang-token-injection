//===--- SemaOpenEntity.h - Classes open to token injection -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Open classes of the token injection extension: one sema::OpenClass per
/// class being defined (parsed or instantiated) while token injection is on,
/// and the only entry points that add members or bases to such a class or
/// remove a member from it. Reached as Sema::OpenEntity().
///
/// A class is open while CXXRecordDecl::isBeingDefined(): nothing computed at
/// completion (layout, implicit special members, abstractness, the final
/// overriders) exists yet, so an edit needs no invalidation. The OpenClass
/// owns what the class's completion and late parse consume: the list of
/// fields that ActOnFields lays out, and the late-parsed parts (member
/// function bodies, default arguments, default member initializers,
/// exception specifications) of the members added to it. Design:
/// recon/clang/spikes/class-openness.md §4 and
/// recon/clang/spikes/spike-c-late-parts-instantiation.md.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMAOPENENTITY_H
#define LLVM_CLANG_SEMA_SEMAOPENENTITY_H

#include "clang/AST/DeclCXX.h"
#include "clang/Basic/Specifiers.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/SemaBase.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include <memory>

namespace clang {
class CXXBaseSpecifier;
class CXXConstructorDecl;
class CXXCtorInitializer;
class CXXFieldCollector;
class CXXRecordDecl;
class Decl;
class FieldDecl;
class FunctionDecl;
class NamedDecl;
class Token;
class TokenSequence;
struct InjectionSite;
class SemaOpenEntity;
class FriendDecl;

namespace sema {
class OpenReadTracker;

/// When the late-parsed parts of the members added to an open class are
/// parsed.
enum class LatePartsMode {
  /// A parsed class: they join the class's own, which the parser parses
  /// after the class's completion.
  JoinOuter,
  /// A class template specialization: SemaOpenEntity::finishInstantiatedClass
  /// parses them after the specialization's completion.
  AtCompletion,
};

/// The parser's state for the late-parsed parts of the members added to a
/// specialization (LatePartsMode::AtCompletion). Made, filled and run by the
/// parser (sema::TokenInjectionHandler); opaque to Sema.
class LateParts {
public:
  virtual ~LateParts();
};

/// A class being defined while token injection is on.
class OpenClass {
public:
  CXXRecordDecl *getClass() const { return RD; }
  LatePartsMode getLatePartsMode() const { return Mode; }

  /// The parser's state for the late-parsed parts (AtCompletion), made by the
  /// parser at the first addition.
  LateParts *getLateParts() const { return Late.get(); }
  void setLateParts(std::unique_ptr<LateParts> L) { Late = std::move(L); }

  /// The fields that ActOnFields will lay out, so far, include a field that
  /// is not a member: one that redeclares a member (invalid).
  /// The length of the field list, for truncateFields.
  size_t fieldListSize() const;
  /// Takes out the fields added after the list had \p N entries (an undo of
  /// a parse that added them; one that redeclares a member included).
  void truncateFields(size_t N);

private:
  friend class ::clang::SemaOpenEntity;
  OpenClass(CXXRecordDecl *RD, LatePartsMode Mode) : RD(RD), Mode(Mode) {}

  /// The fields that ActOnFields lays out at completion.
  void addField(FieldDecl *FD);
  bool removeField(FieldDecl *FD);

  CXXRecordDecl *RD;
  LatePartsMode Mode;
  /// A parsed class: its segment of the field collector.
  CXXFieldCollector *Collector = nullptr;
  unsigned Segment = 0;
  /// A specialization: the field list of Sema::InstantiateClassImpl.
  SmallVectorImpl<Decl *> *InstantiatedFields = nullptr;
  std::unique_ptr<LateParts> Late;
  /// Spec 15.1: tokens injected by code outside the class while it is being
  /// defined, for right after the member being read
  /// (SemaOpenEntity::injectFromOutside).
  struct OutsideInjection {
    SmallVector<Token, 16> Toks;
    SourceLocation Loc;
  };
  SmallVector<OutsideInjection, 0> Outside;
};

} // namespace sema

class SemaOpenEntity : public SemaBase {
public:
  SemaOpenEntity(Sema &S);
  ~SemaOpenEntity();

  /// The OpenClass of \p RD while \p RD is being defined with token injection
  /// on; null otherwise.
  sema::OpenClass *getOpenClass(const CXXRecordDecl *RD) const;

  /// Whether \p RD is complete but its OpenClass has not retired yet: from
  /// its completion in ActOnFields through CheckCompletedCXXClass (and the
  /// late-parsed parts that follow). The checks that an open class defers
  /// to its completion run then.
  bool isCompleting(const CXXRecordDecl *RD) const {
    return RD->isCompleteDefinition() && Open.count(RD);
  }

  /// \name Lifecycle (called only with token injection on)
  ///@{
  /// A class whose member-specification is parsed (or built by Sema, as
  /// define_aggregate does): from ActOnStartCXXMemberDeclarations, after the
  /// field collector started the class's segment ...
  void beginParsedClass(CXXRecordDecl *RD);
  /// ... to ActOnTagFinishDefinition, before the segment is dropped.
  void endParsedClass(CXXRecordDecl *RD);

  /// A class template specialization: from Sema::InstantiateClassImpl,
  /// before its member walk; \p Fields is the list it passes to ActOnFields.
  sema::OpenClass &beginInstantiatedClass(CXXRecordDecl *RD,
                                          SmallVectorImpl<Decl *> &Fields);
  /// Right after CheckCompletedCXXClass of the specialization: parses the
  /// late-parsed parts of the members added to it, then retires \p OC.
  void finishInstantiatedClass(sema::OpenClass &OC);
  ///@}

  /// Adds the field \p FD, just declared, to the fields of its class
  /// (ActOnCXXMemberDeclarator, anonymous structs and unions). A field
  /// declared in a complete class that members are being added to is not
  /// added: checkCompleteClassAddition rejects it.
  void addField(FieldDecl *FD);

  /// \name Edits of an open class
  /// The mechanism only: the callers check who may make the edit, and when,
  /// and record it in the effect journal if it is an effect of a constant
  /// evaluation.
  ///@{

  /// Spec 15.1: \p Toks, relocated to \p Loc, injected into \p RD by code
  /// outside it (queue_injection(^^RD, ...) from a consteval block, or from a
  /// decorator or hook of another entity). A class being defined gets them
  /// right after the member being read (injectQueuedFromOutside, at its end);
  /// a complete one as an addition to a complete class; one that cannot be
  /// added to is an error.
  void injectFromOutside(CXXRecordDecl *RD, ArrayRef<Token> Toks,
                         SourceLocation Loc);
  /// After a member-declaration of \p RD: what injectFromOutside queued,
  /// parsed as member-declarations with the access \p AS in effect there.
  void injectQueuedFromOutside(CXXRecordDecl *RD, AccessSpecifier AS) {
    if (NumOutside)
      injectQueuedFromOutsideImpl(RD, AS);
  }
  /// The error that \p RD cannot get members injected at \p Loc, with a note
  /// saying why.
  void diagnoseCannotInjectInto(const CXXRecordDecl *RD, SourceLocation Loc);

  /// Parses \p Toks as member-declarations of the open class, starting with
  /// access \p AS, at \p Site (its template-parameter frames). Returns false
  /// when the tokens had errors.
  bool addMembers(sema::OpenClass &OC, ArrayRef<Token> Toks,
                  const InjectionSite &Site, AccessSpecifier AS);

  /// \name Additions to a complete class
  /// After its completion, members that change neither its layout nor its
  /// special members or virtual functions can still be added to a class
  /// (GCC "Additions to a complete class"; the callers check who may add:
  /// the on_finalize metafunctions of its own decorators and of the
  /// decorators of its members).
  ///@{
  /// Whether members can be added to the complete class \p RD: a named
  /// class that is not a closure, an anonymous struct or union, a local
  /// class, a template or a member of a dependent class.
  static bool canAddToCompleteClass(const CXXRecordDecl *RD);
  /// Parses \p Toks as member-declarations added to the complete class \p RD
  /// (canAddToCompleteClass), starting with access \p AS, at \p Site; their
  /// late-parsed parts are parsed at once. Members that may not be added
  /// (checkCompleteClassAddition) are rejected; the definition data of
  /// \p RD keeps its value from the completion. Returns false when the tokens
  /// had errors.
  bool addMembersToCompleteClass(CXXRecordDecl *RD, ArrayRef<Token> Toks,
                                 const InjectionSite &Site,
                                 AccessSpecifier AS);
  /// The complete class that members are being added to, if any.
  CXXRecordDecl *getCompleteClassAddition() const {
    return Addition ? Addition->RD : nullptr;
  }
  /// Called by the parser after each member-declaration added to the
  /// complete class: diagnoses and removes the members just declared that
  /// may not be added (non-static data members, virtual functions and
  /// overriders, constructors, destructors, copy and move assignment
  /// operators, using-declarations, and names already declared in the
  /// class or one of its bases), and restores the definition data of the
  /// class to its value at completion.
  void checkCompleteClassAddition();
  /// Called by Sema::ActOnFunctionDeclarator before the redeclaration
  /// checks of \p FD: a constructor, destructor, copy or move assignment
  /// operator or virtual function declared in the complete class of the
  /// current addition is diagnosed then, so that it neither conflicts with
  /// nor causes the declaration of implicit special members; the caller
  /// makes it invalid, checkCompleteClassAddition removes it. Returns true
  /// if \p FD is rejected.
  bool rejectCompleteClassFunction(FunctionDecl *FD);
  /// Spec 15.3: members added to the open class \p RD by a metafunction
  /// applied with queue_meta_function, declared after \p After: those 15.1
  /// does not allow are diagnosed and removed.
  /// Returns true if any was rejected.
  bool rejectLimitedAdditions(CXXRecordDecl *RD, sema::OpenClass &OC,
                              Decl *After);
  ///@}

  /// Adds \p Base (made by Sema::CheckBaseSpecifier for the class) to the
  /// bases of the open class, which is neither a lambda nor dependent.
  /// Recomputes the definition data, and the functions that the members
  /// declared so far override; if \p NewOverrides is given, appends to it
  /// the overrides recorded (method, overridden method). Returns false if the
  /// bases are invalid (for example a duplicate), after a diagnostic.
  using OverridePairs =
      SmallVector<std::pair<const CXXMethodDecl *, const CXXMethodDecl *>, 2>;
  bool addBase(sema::OpenClass &OC, CXXBaseSpecifier *Base,
               OverridePairs *NewOverrides = nullptr);

  /// \name Bases added by std::meta::add_base
  ///@{
  /// Appends a direct base of type \p Base with access \p AS to the open
  /// class (addBase). A non-empty \p Init is the default initializer of the
  /// base: the user-provided constructors of the class that do not name the
  /// base initialize it with it, parsed at \p Site (its template-parameter
  /// frames) in the constructor's scope. \p NewOverrides: as for addBase.
  /// Returns false after a diagnostic.
  bool appendBase(sema::OpenClass &OC, QualType Base, AccessSpecifier AS,
                  bool Virtual, const TokenSequence *Init,
                  const InjectionSite &Site, SourceRange Range,
                  OverridePairs &NewOverrides);
  /// Undoes the last appendBase to the open class \p RD (an evaluation that
  /// failed); \p Saved is the definition data before it, \p Overrides the
  /// overrides it recorded.
  void removeLastBase(CXXRecordDecl *RD,
                      const CXXRecordDecl::DefinitionDataSnapshot &Saved,
                      ArrayRef<std::pair<const CXXMethodDecl *,
                                         const CXXMethodDecl *>>
                          Overrides);
  /// Sema::SetCtorInitializers: if \p Ctor is user-provided and its class has
  /// bases added with an initializer that \p Written does not name, sets
  /// \p All to \p Written followed by their initializers and returns true.
  bool addAddedBaseInitializers(CXXConstructorDecl *Ctor,
                                ArrayRef<CXXCtorInitializer *> Written,
                                SmallVectorImpl<CXXCtorInitializer *> &All);
  ///@}

  /// Whether removeMember supports \p ND: an explicit member declaration,
  /// other than a using-declaration or using-shadow declaration and an
  /// anonymous struct or union or one of its members.
  static bool canRemoveMember(const NamedDecl *ND);

  /// Removes the member \p ND (canRemoveMember) from the open class.
  void removeMember(sema::OpenClass &OC, NamedDecl *ND);

  /// Removes the declarations \p Members of the open class, in order (any
  /// kind; those no longer in the class are skipped): from lookup and the
  /// class scope, from the fields the class lays out and the unused private
  /// field candidates; the function a friend declaration declared leaves its
  /// namespace's lookup. The parser does not parse their late-parsed parts.
  /// Then recomputes the class's definition data.
  void removeMembers(sema::OpenClass &OC, ArrayRef<Decl *> Members);

  /// std::meta::replace and std::meta::discard (T4-REPLACE): the entity
  /// \p D (a template, not its pattern) of a decorated declaration leaves
  /// its scope. Its name is unbound (the scopes being parsed, the
  /// IdResolver, the lookup of its context; a member of an open class as
  /// removeMembers does), it leaves the declarations of its context, and it
  /// is marked removed, so the parser skips its late-parsed parts (a class
  /// takes its members along). The functions first declared as friends in
  /// a class leave the lookup of their namespace. \p Replaced (replace):
  /// nothing of it is emitted (TIDiscardedAttr), the site being \p Loc.
  void discardEntity(Decl *D, bool Replaced, SourceLocation Loc);

  /// The declarations discardEntity took out of their contexts, in order.
  /// Tools show them as written: clangd traverses them with the declarations
  /// of the main file (the decorators, the body a replacement dropped).
  ArrayRef<Decl *> discardedEntities() const { return DiscardedEntities; }

  /// The friend declaration in \p Cls that declares the function (or the
  /// function template of the function) \p D; null if there is none.
  static FriendDecl *friendDeclarationOf(const CXXRecordDecl *Cls,
                                         const Decl *D);

  /// Whether \p D, or a class that contains it, was removed: the parser skips
  /// its late-parsed parts.
  bool isRemovedMember(const Decl *D) const {
    return !RemovedMembers.empty() && isRemovedMemberSlow(D);
  }
  ///@}

  /// \name The freeze of completed classes
  /// When an open class retires, after its completion, its definition data
  /// (the bits of CXXRecordDeclDefinitionBits.def) is saved: what was
  /// computed at completion (layout facts, triviality, abstractness, the
  /// codegen-relevant isCLike()) must not change afterwards, except for the
  /// bits that Sema updates when it declares an implicit special member
  /// lazily. In assertion builds, a change asserts, naming the bit.
  ///@{

  /// Checks the definition data of \p RD against its value at completion,
  /// if \p RD was open.
  void checkFrozenClass(const CXXRecordDecl *RD) const;
  /// Checks every class that was open (at the end of the translation unit).
  void checkFrozenClasses() const;
  ///@}

  /// \name Read tracking (-ftoken-injection-verify-open-reads)
  /// A verify mode, in any C++ mode, with or without token injection: while
  /// a class is being defined, up to the start of its completion
  /// (ActOnFields), the reads of its definition data through the property
  /// getters of CXXRecordDecl are recorded (CXXRecordReadObserver). A read
  /// whose answer changed afterwards, before the completion, is an error
  /// ("open read: ..."): its reader acted on a part of the class that a
  /// later member, or an injection, made wrong. Design:
  /// recon/clang/spikes/class-openness.md 4.5.2.
  ///@{

  /// From ActOnStartCXXMemberDeclarations and Sema::InstantiateClassImpl ...
  void beginReadTracking(CXXRecordDecl *RD);
  /// ... to the start of ActOnFields: reports the reads whose answer
  /// changed.
  void endReadTracking(CXXRecordDecl *RD);

  /// The reads made while a PrefixReadScope lives are not recorded: the
  /// reader wants the answer for the members declared so far (and is
  /// correct if a later member changes it).
  class PrefixReadScope {
  public:
    explicit PrefixReadScope(SemaOpenEntity &OE) : OE(OE) { ++OE.PrefixReads; }
    ~PrefixReadScope() { --OE.PrefixReads; }
    PrefixReadScope(const PrefixReadScope &) = delete;
    PrefixReadScope &operator=(const PrefixReadScope &) = delete;

  private:
    SemaOpenEntity &OE;
  };

  /// Around a search of the bases of \p RD for \p Name (a name lookup in
  /// Sema::LookupQualifiedName, the overridden methods in
  /// Sema::AddOverriddenMethods): the search is recorded as a read of the
  /// name, not of the list of bases. A base added later that declares the
  /// name changes the answer ([basic.scope.class]): an error at the next
  /// lookup of the name or at the end. The other readers of the bases
  /// (overriding, derived-to-base checks, layout) are checked by the number
  /// of bases.
  class BaseLookupScope {
  public:
    BaseLookupScope(SemaOpenEntity &OE, const CXXRecordDecl *RD,
                    DeclarationName Name)
        : OE(OE.ReadTracker ? &OE : nullptr), RD(RD), Name(Name) {
      if (this->OE)
        this->OE->beginBaseLookup();
    }
    ~BaseLookupScope() {
      if (OE)
        OE->endBaseLookup(RD, Name);
    }
    BaseLookupScope(const BaseLookupScope &) = delete;
    BaseLookupScope &operator=(const BaseLookupScope &) = delete;

  private:
    SemaOpenEntity *OE;
    const CXXRecordDecl *RD;
    DeclarationName Name;
  };
  ///@}

private:
  void injectQueuedFromOutsideImpl(CXXRecordDecl *RD, AccessSpecifier AS);
  /// The number of open classes with tokens injected from outside waiting.
  unsigned NumOutside = 0;

private:
  sema::OpenClass &create(CXXRecordDecl *RD, sema::LatePartsMode Mode);
  void retire(const CXXRecordDecl *RD);
  void markRemovedMember(const Decl *D);
  /// Removes \p D from its class \p RD (lookup, the scopes being parsed,
  /// the field list of \p OC if any) and marks it removed.
  void removeFromClass(CXXRecordDecl *RD, sema::OpenClass *OC, Decl *D);
  /// What removeFromClass does besides taking \p D out of the member list.
  void forgetMember(CXXRecordDecl *RD, sema::OpenClass *OC, Decl *D);

public:
  /// Takes out the members of the open class \p OC declared after \p
  /// LastBefore (all of them if it is null), in time proportional to their
  /// number: the undo of a parse that added them, which restores the
  /// definition data and the field list itself (FIX-A5-CLASS-TRIAL).
  void removeTrailingMembers(sema::OpenClass &OC, Decl *LastBefore);

private:
  /// Whether the member \p D, just declared in the complete class of the
  /// current addition, may not be added; diagnoses it.
  bool rejectCompleteClassMember(Decl *D);
  bool isRemovedMemberSlow(const Decl *D) const;
  void beginBaseLookup();
  void endBaseLookup(const CXXRecordDecl *RD, DeclarationName Name);
  /// At completion: an implicit or defaulted default constructor, or a
  /// constructor inherited from another base, would not use the initializer
  /// of a base added by add_base (GCC cp_check_added_base_inits).
  void checkAddedBaseInits(const CXXRecordDecl *RD);

  /// A base added by add_base with an initializer.
  struct AddedBaseInit {
    QualType Base;
    const TokenSequence *Init;
    std::shared_ptr<const InjectionSite> Site;
    SourceRange Range;
  };
  llvm::DenseMap<const CXXRecordDecl *, SmallVector<AddedBaseInit, 1>>
      AddedBaseInits;

  llvm::DenseMap<const CXXRecordDecl *, std::unique_ptr<sema::OpenClass>>
      Open;
  llvm::SmallPtrSet<const Decl *, 4> RemovedMembers;

  /// The addition to a complete class in progress
  /// (addMembersToCompleteClass).
  struct CompleteAddition {
    CXXRecordDecl *RD;
    /// The last declaration of RD checked (or the last one before the
    /// addition); null if there was none.
    Decl *Checked;
    /// The declarations added so far (and accepted).
    llvm::SmallPtrSet<const Decl *, 8> Added;
    /// The declarations of the member-declaration being checked.
    llvm::SmallPtrSet<const Decl *, 4> Item;
    /// The functions rejected when they were declared.
    llvm::SmallPtrSet<const Decl *, 2> Rejected;
    /// The definition data of RD at its completion, and before the
    /// member-declaration being checked.
    CXXRecordDecl::DefinitionDataSnapshot Then, Before;
    /// The RecordDecl bits that a member can change, at the start.
    bool HasObjectMember, HasVolatileMember,
        HasUninitializedExplicitInitFields;
    RecordArgPassingKind ArgPassing;
  };
  CompleteAddition *Addition = nullptr;
  /// The definition data of each class that was open, saved when it retired.
  llvm::DenseMap<const CXXRecordDecl *, CXXRecordDecl::DefinitionDataSnapshot>
      Frozen;
  /// With -ftoken-injection-verify-open-reads: the observer of the reads.
  std::unique_ptr<sema::OpenReadTracker> ReadTracker;
  /// The number of live PrefixReadScopes.
  unsigned PrefixReads = 0;
  friend class sema::OpenReadTracker;

  SmallVector<Decl *, 0> DiscardedEntities;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAOPENENTITY_H
