//===--- SemaOpenEntity.cpp - Classes open to token injection -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the open classes of the token injection extension
// (SemaOpenEntity.h): their lifecycle, their field lists, and the edits of an
// open class. The edits (add_base, the removal of a member) follow the
// phase-0 spike S3 of this project (branch spike/class-mutation, commit
// 8134ee660a7e); the removal also serves the undo of added members (effect
// journal, spike branch spike/effects, commits 3423b7166800 and
// 32002e6e5adb).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaOpenEntity.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclContextInternals.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/CXXFieldCollector.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;
using namespace clang::sema;

LateParts::~LateParts() = default;

void OpenClass::addField(FieldDecl *FD) {
  if (InstantiatedFields)
    InstantiatedFields->push_back(FD);
  else
    Collector->Add(FD, Segment);
}

bool OpenClass::removeField(FieldDecl *FD) {
  if (!InstantiatedFields)
    return Collector->Remove(FD, Segment);
  auto I = llvm::find(*InstantiatedFields, FD);
  if (I == InstantiatedFields->end())
    return false;
  InstantiatedFields->erase(I);
  return true;
}

namespace clang::sema {
/// The observer of the reads of the classes being defined
/// (-ftoken-injection-verify-open-reads).
class OpenReadTracker final : public CXXRecordReadObserver {
public:
  explicit OpenReadTracker(SemaOpenEntity &OE) : OE(OE) {}

  void definitionDataRead(const CXXRecordDecl *RD,
                          CXXRecordDecl::DefinitionField F, unsigned Mask,
                          unsigned Value) override;
  void begin(const CXXRecordDecl *RD);
  void finish(const CXXRecordDecl *RD);
  void baseLookup(const CXXRecordDecl *RD, DeclarationName Name);

  /// The number of name lookups searching bases (BaseLookupScope): they
  /// read the names, not the number of bases.
  unsigned BaseLookups = 0;
  /// While nonzero, a name read replaces the earlier reads of the name
  /// without a report: their reader runs again (SemaOpenEntity::addBase).
  unsigned Refreshing = 0;

private:
  /// The bits of the definition data, then its lists.
  static constexpr unsigned NumFields =
      static_cast<unsigned>(CXXRecordDecl::DefinitionField::NumFriends) + 1;
  /// The reads of one field since its value last changed: the bits read and
  /// their value, and the member declared last at the first of them.
  struct Read {
    unsigned Value = 0;
    unsigned Mask = 0;
    const Decl *After = nullptr;
  };
  /// A name looked up in the bases: what the bases declare with that name
  /// (sorted), and the member declared last at the lookup.
  struct NameRead {
    SmallVector<const NamedDecl *, 2> Found;
    const Decl *After = nullptr;
  };
  struct ClassReads {
    Read Fields[NumFields];
    llvm::DenseMap<DeclarationName, NameRead> Names;
  };

  SmallVector<const NamedDecl *, 2> findInBases(const CXXRecordDecl *RD,
                                                DeclarationName Name);
  void report(const CXXRecordDecl *RD, unsigned Field, const Read &R,
              unsigned Now, bool AtEnd) const;
  void reportName(const CXXRecordDecl *RD, DeclarationName Name,
                  const NameRead &R, ArrayRef<const NamedDecl *> Now,
                  bool AtEnd) const;
  void noteAfter(const Decl *After) const;

  SemaOpenEntity &OE;
  llvm::DenseMap<const CXXRecordDecl *, std::unique_ptr<ClassReads>> Classes;
};
} // namespace clang::sema

static const char *const DefinitionFieldNames[] = {
#define FIELD(Name, Width, Merge) #Name,
#include "clang/AST/CXXRecordDeclDefinitionBits.def"
    "NumBases", "NumVBases", "NumConversions", "NumFriends",
};
static_assert(std::size(DefinitionFieldNames) ==
                  static_cast<unsigned>(
                      CXXRecordDecl::DefinitionField::NumFriends) +
                      1,
              "one name per field of the definition data");

/// The current value of \p Field of the definition data of \p RD, whose
/// bits are \p Data.
static unsigned
getDefinitionField(const CXXRecordDecl *RD,
                   const CXXRecordDecl::DefinitionDataSnapshot &Data,
                   unsigned Field) {
  auto F = static_cast<CXXRecordDecl::DefinitionField>(Field);
  switch (F) {
#define FIELD(Name, Width, Merge)                                              \
  case CXXRecordDecl::DefinitionField::Name:                                   \
    return Data.Name;
#include "clang/AST/CXXRecordDeclDefinitionBits.def"
  case CXXRecordDecl::DefinitionField::NumBases:
  case CXXRecordDecl::DefinitionField::NumVBases:
  case CXXRecordDecl::DefinitionField::NumConversions:
  case CXXRecordDecl::DefinitionField::NumFriends:
    return RD->getDefinitionListLength(F);
  }
  llvm_unreachable("not a field of the definition data");
}

void OpenReadTracker::begin(const CXXRecordDecl *RD) {
  Classes[RD] = std::make_unique<ClassReads>();
}

void OpenReadTracker::definitionDataRead(const CXXRecordDecl *RD,
                                         CXXRecordDecl::DefinitionField F,
                                         unsigned Mask, unsigned Value) {
  if (OE.PrefixReads || !RD->isBeingDefined())
    return;
  if (BaseLookups && (F == CXXRecordDecl::DefinitionField::NumBases ||
                      F == CXXRecordDecl::DefinitionField::NumVBases))
    return;
  auto I = Classes.find(RD);
  if (I == Classes.end())
    return;
  unsigned Field = static_cast<unsigned>(F);
  Read &R = I->second->Fields[Field];
  if ((R.Value ^ Value) & R.Mask) {
    report(RD, Field, R, Value, /*AtEnd=*/false);
    R = Read();
  }
  if (!R.Mask)
    for (const Decl *D : RD->decls())
      R.After = D;
  R.Mask |= Mask;
  R.Value = Value;
}

void OpenReadTracker::finish(const CXXRecordDecl *RD) {
  auto I = Classes.find(RD);
  if (I == Classes.end())
    return;
  CXXRecordDecl::DefinitionDataSnapshot Now = RD->saveDefinitionData();
  for (unsigned Field = 0; Field != NumFields; ++Field) {
    const Read &R = I->second->Fields[Field];
    unsigned Value = getDefinitionField(RD, Now, Field);
    if ((R.Value ^ Value) & R.Mask)
      report(RD, Field, R, Value, /*AtEnd=*/true);
  }
  for (const auto &[Name, R] : I->second->Names) {
    SmallVector<const NamedDecl *, 2> Found = findInBases(RD, Name);
    if (Found != R.Found)
      reportName(RD, Name, R, Found, /*AtEnd=*/true);
  }
  Classes.erase(I);
}

/// What the bases of \p RD, direct and indirect, declare with the name
/// \p Name: the answer of a lookup of the name in the bases, as far as an
/// added base can change it. The injected-class-name of a base is left out:
/// it names the base, which the name named before it was added.
SmallVector<const NamedDecl *, 2>
OpenReadTracker::findInBases(const CXXRecordDecl *RD, DeclarationName Name) {
  SmallVector<const NamedDecl *, 2> Found;
  // RD itself is seen: with invalid circular bases (error recovery) it can
  // be its own indirect base.
  llvm::SmallPtrSet<const CXXRecordDecl *, 8> Seen{RD};
  SmallVector<const CXXRecordDecl *, 8> Work{RD};
  ++BaseLookups;
  while (!Work.empty()) {
    const CXXRecordDecl *C = Work.pop_back_val();
    for (const CXXBaseSpecifier &B : C->bases()) {
      const CXXRecordDecl *Base = B.getType()->getAsCXXRecordDecl();
      if (!Base || !(Base = Base->getDefinition()) ||
          !Seen.insert(Base).second)
        continue;
      for (const NamedDecl *D : Base->lookup(Name)) {
        const auto *Rec = dyn_cast<CXXRecordDecl>(D);
        if (!(Rec && Rec->isInjectedClassName()))
          Found.push_back(D);
      }
      Work.push_back(Base);
    }
  }
  --BaseLookups;
  llvm::sort(Found);
  Found.erase(llvm::unique(Found), Found.end());
  return Found;
}

void OpenReadTracker::baseLookup(const CXXRecordDecl *RD,
                                 DeclarationName Name) {
  if (OE.PrefixReads || !RD->isBeingDefined())
    return;
  auto I = Classes.find(RD);
  if (I == Classes.end())
    return;
  SmallVector<const NamedDecl *, 2> Found = findInBases(RD, Name);
  auto [It, New] = I->second->Names.try_emplace(Name);
  NameRead &R = It->second;
  if (!New && Found == R.Found)
    return;
  if (!New && !Refreshing)
    reportName(RD, Name, R, Found, /*AtEnd=*/false);
  R.Found = std::move(Found);
  R.After = nullptr;
  for (const Decl *D : RD->decls())
    R.After = D;
}

void SemaOpenEntity::beginBaseLookup() { ++ReadTracker->BaseLookups; }

void SemaOpenEntity::endBaseLookup(const CXXRecordDecl *RD,
                                   DeclarationName Name) {
  --ReadTracker->BaseLookups;
  ReadTracker->baseLookup(RD->getDefinition(), Name);
}

void OpenReadTracker::report(const CXXRecordDecl *RD, unsigned Field,
                             const Read &R, unsigned Now, bool AtEnd) const {
  // A verify mode: an error, so that the farm sees the test fail, but no
  // diagnostic of the .td files (it is not a diagnostic of the language).
  ASTContext &Ctx = OE.getASTContext();
  DiagnosticsEngine &Diags = Ctx.getDiagnostics();
  std::string Property = DefinitionFieldNames[Field];
  if (R.Mask != ~0u)
    llvm::raw_string_ostream(Property) << " & " << llvm::format_hex(R.Mask, 4);
  std::string Class;
  llvm::raw_string_ostream OS(Class);
  RD->getNameForDiagnostic(OS, Ctx.getPrintingPolicy(), /*Qualified=*/true);
  Diags.Report(RD->getLocation(),
               Diags.getCustomDiagID(
                   DiagnosticsEngine::Error,
                   "open read: %0 of class '%1' was read as %2 while the class "
                   "was being defined, and is %3 %select{at a later read|at "
                   "the end of its member specification}4"))
      << Property << Class << (R.Value & R.Mask) << (Now & R.Mask) << AtEnd;
  noteAfter(R.After);
}

void OpenReadTracker::noteAfter(const Decl *After) const {
  DiagnosticsEngine &Diags = OE.getASTContext().getDiagnostics();
  const auto *Injected = dyn_cast_or_null<CXXRecordDecl>(After);
  if (After && !(Injected && Injected->isInjectedClassName()))
    Diags.Report(After->getLocation(),
                 Diags.getCustomDiagID(DiagnosticsEngine::Note,
                                       "read after this member was declared"));
}

void OpenReadTracker::reportName(const CXXRecordDecl *RD, DeclarationName Name,
                                 const NameRead &R,
                                 ArrayRef<const NamedDecl *> Now,
                                 bool AtEnd) const {
  ASTContext &Ctx = OE.getASTContext();
  DiagnosticsEngine &Diags = Ctx.getDiagnostics();
  std::string Class;
  llvm::raw_string_ostream OS(Class);
  RD->getNameForDiagnostic(OS, Ctx.getPrintingPolicy(), /*Qualified=*/true);
  Diags.Report(RD->getLocation(),
               Diags.getCustomDiagID(
                   DiagnosticsEngine::Error,
                   "open read: lookup of '%0' in the bases of class '%1' "
                   "found %2 declarations while the class was being defined, "
                   "and finds %3 %select{at a later lookup|at the end of its "
                   "member specification}4"))
      << Name.getAsString() << Class << unsigned(R.Found.size())
      << unsigned(Now.size()) << AtEnd;
  for (const NamedDecl *D : Now)
    if (!llvm::is_contained(R.Found, D)) {
      Diags.Report(D->getLocation(),
                   Diags.getCustomDiagID(DiagnosticsEngine::Note,
                                         "now also finds this declaration"));
      break;
    }
  noteAfter(R.After);
}

SemaOpenEntity::SemaOpenEntity(Sema &S) : SemaBase(S) {
  if (getLangOpts().TokenInjectionVerifyOpenReads) {
    ReadTracker = std::make_unique<OpenReadTracker>(*this);
    getASTContext().setCXXRecordReadObserver(ReadTracker.get());
  }
}

SemaOpenEntity::~SemaOpenEntity() {
  if (ReadTracker)
    getASTContext().setCXXRecordReadObserver(nullptr);
}

void SemaOpenEntity::beginReadTracking(CXXRecordDecl *RD) {
  if (!ReadTracker || RD->isLambda())
    return;
  RD->setTrackDefinitionDataReads(true);
  ReadTracker->begin(RD->getDefinition());
}

void SemaOpenEntity::endReadTracking(CXXRecordDecl *RD) {
  if (!ReadTracker || !RD->hasDefinition() || !RD->tracksDefinitionDataReads())
    return;
  RD->setTrackDefinitionDataReads(false);
  ReadTracker->finish(RD->getDefinition());
}

OpenClass *SemaOpenEntity::getOpenClass(const CXXRecordDecl *RD) const {
  if (!RD->isBeingDefined())
    return nullptr;
  auto I = Open.find(RD);
  return I == Open.end() ? nullptr : I->second.get();
}

OpenClass &SemaOpenEntity::create(CXXRecordDecl *RD, LatePartsMode Mode) {
  assert(getLangOpts().TokenInjection && RD->isBeingDefined() &&
         "open classes exist with token injection, while being defined");
  std::unique_ptr<OpenClass> &Slot = Open[RD];
  assert(!Slot && "the class is already open");
  Slot.reset(new OpenClass(RD, Mode));
  return *Slot;
}

void SemaOpenEntity::retire(const CXXRecordDecl *RD) {
  bool Erased = Open.erase(RD);
  assert(Erased && "the class was not open");
  (void)Erased;
  assert(RD->isCompleteDefinition() && "a class retires after its completion");
  Frozen[RD] = RD->saveDefinitionData();
}

#ifndef NDEBUG
namespace {
/// The bits of CXXRecordDeclDefinitionBits.def.
enum class DefinitionBit {
#define FIELD(Name, Width, Merge) Name,
#include "clang/AST/CXXRecordDeclDefinitionBits.def"
};
} // namespace

/// Whether Sema updates \p B after the completion of a class, when it
/// declares an implicit special member of the class lazily
/// (Sema::DeclareImplicit*, through CXXRecordDecl::addedMember): the record
/// of which special members are declared, and values that the getters
/// already derive at completion from needsImplicit* and
/// needsOverloadResolutionFor* (the overload resolution that declaring the
/// member performs decides them).
static bool isUpdatedByLazyImplicitMembers(DefinitionBit B) {
  switch (B) {
  // Which special members are declared, and which of those are trivial.
  case DefinitionBit::DeclaredSpecialMembers:
  case DefinitionBit::DeclaredNonTrivialSpecialMembers:
  case DefinitionBit::DeclaredNonTrivialSpecialMembersForCall:
  case DefinitionBit::HasTrivialSpecialMembers:
  case DefinitionBit::HasTrivialSpecialMembersForCall:
  case DefinitionBit::HasDeclaredCopyConstructorWithConstParam:
  case DefinitionBit::HasDeclaredCopyAssignmentWithConstParam:
  // The implicit default constructor (hasConstexprDefaultConstructor() and
  // hasConstexprNonCopyMoveConstructor() include it while undeclared).
  case DefinitionBit::HasDefaultedDefaultConstructor:
  case DefinitionBit::HasConstexprDefaultConstructor:
  case DefinitionBit::HasConstexprNonCopyMoveConstructor:
  // setImplicit*IsDeleted, when needsOverloadResolutionFor*.
  case DefinitionBit::DefaultedCopyConstructorIsDeleted:
  case DefinitionBit::DefaultedMoveConstructorIsDeleted:
  case DefinitionBit::DefaultedCopyAssignmentIsDeleted:
  case DefinitionBit::DefaultedMoveAssignmentIsDeleted:
  case DefinitionBit::DefaultedDestructorIsDeleted:
  case DefinitionBit::DefaultedDestructorIsConstexpr:
    return true;
  default:
    return false;
  }
}
#endif

void SemaOpenEntity::checkFrozenClass(const CXXRecordDecl *RD) const {
#ifndef NDEBUG
  auto I = Frozen.find(RD);
  if (I == Frozen.end() || RD->isInvalidDecl())
    return;
  // The snapshot is of the definition RD. A new definition of the class
  // (error recovery for an explicit specialization of a member class after
  // its instantiation: TagDecl::startDefinition gives the whole redeclaration
  // chain new definition data) replaces it; the new definition is frozen when
  // it retires.
  if (RD->getDefinition() != RD)
    return;
  const CXXRecordDecl::DefinitionDataSnapshot &Then = I->second;
  CXXRecordDecl::DefinitionDataSnapshot Now = RD->saveDefinitionData();
  bool Changed = false;
#define FIELD(Name, Width, Merge)                                              \
  if (Now.Name != Then.Name &&                                                 \
      !isUpdatedByLazyImplicitMembers(DefinitionBit::Name)) {                 \
    llvm::errs() << "token injection: the definition data bit " #Name         \
                 << " of class '" << RD->getQualifiedNameAsString()            \
                 << "' changed after its completion, from " << Then.Name      \
                 << " to " << Now.Name << "\n";                                \
    Changed = true;                                                            \
  }
#include "clang/AST/CXXRecordDeclDefinitionBits.def"
  assert(!Changed && "the definition data of a class changed after its "
                     "completion (SemaOpenEntity.h, the freeze)");
  (void)Changed;
#else
  (void)RD;
#endif
}

void SemaOpenEntity::checkFrozenClasses() const {
#ifndef NDEBUG
  for (const auto &Entry : Frozen)
    checkFrozenClass(Entry.first);
#endif
}

void SemaOpenEntity::beginParsedClass(CXXRecordDecl *RD) {
  OpenClass &OC = create(RD, LatePartsMode::JoinOuter);
  OC.Collector = SemaRef.FieldCollector.get();
  OC.Segment = OC.Collector->getNumClasses() - 1;
}

void SemaOpenEntity::endParsedClass(CXXRecordDecl *RD) { retire(RD); }

OpenClass &
SemaOpenEntity::beginInstantiatedClass(CXXRecordDecl *RD,
                                       SmallVectorImpl<Decl *> &Fields) {
  OpenClass &OC = create(RD, LatePartsMode::AtCompletion);
  OC.InstantiatedFields = &Fields;
  return OC;
}

void SemaOpenEntity::finishInstantiatedClass(OpenClass &OC) {
  assert(OC.getClass()->isCompleteDefinition() &&
         "late parts are parsed after the completion");
  OC.InstantiatedFields = nullptr;
  // Only members added by injected tokens have late parts here, so the
  // parser that parsed them is still there.
  if (OC.getLateParts())
    SemaRef.TokenInjection().getTokenInjectionHandler()->finishInjectedClass(
        OC);
  retire(OC.getClass());
}

void SemaOpenEntity::addField(FieldDecl *FD) {
  OpenClass *OC = getOpenClass(cast<CXXRecordDecl>(FD->getParent()));
  assert(OC && "fields are declared in an open class");
  OC->addField(FD);
}

bool SemaOpenEntity::addMembers(OpenClass &OC, ArrayRef<Token> Toks,
                                const InjectionSite &Site, AccessSpecifier AS) {
  sema::TokenInjectionHandler *Handler =
      SemaRef.TokenInjection().requireTokenInjectionHandler(Site.Loc);
  if (!Handler)
    return false;
  InjectionContext Ctx(Site);
  Ctx.Owner = OC.getClass();
  Ctx.Access = AS;
  Ctx.OpenClass = &OC;
  InjectedResult Result;
  return Handler->ParseInjected(InjectedPosition::MemberSpecification, Toks,
                                Ctx, Result);
}

/// The Microsoft 'abstract' class-virt-specifier sets Abstract directly
/// (ActOnStartCXXMemberDeclarations). While the class is being defined the
/// only other source is a pure virtual member, so this must be asked before
/// an edit.
static bool hasExplicitAbstract(const CXXRecordDecl *RD) {
  return RD->isAbstract() &&
         llvm::none_of(RD->methods(), [](const CXXMethodDecl *M) {
           return M->isPureVirtual();
         });
}

bool SemaOpenEntity::addBase(OpenClass &OC, CXXBaseSpecifier *Base) {
  CXXRecordDecl *RD = OC.getClass();
  assert(!RD->isLambda() && !RD->isDependentContext() &&
         "bases are added to a class that is neither a lambda nor dependent");
  Sema &S = SemaRef;
  bool KeepAbstract;
  {
    PrefixReadScope Prefix(*this);
    KeepAbstract = hasExplicitAbstract(RD);
  }
  // Attach all bases again: AttachBaseSpecifiers diagnoses a duplicate (and
  // keeps the other bases) and calls setBases, whose flags only accumulate;
  // they are recomputed below.
  SmallVector<CXXBaseSpecifier *, 8> All;
  bool Invalid;
  {
    PrefixReadScope Prefix(*this);
    for (const CXXBaseSpecifier &B : RD->bases())
      All.push_back(new (getASTContext()) CXXBaseSpecifier(B));
    All.push_back(Base);
    Invalid = S.AttachBaseSpecifiers(RD, All);
  }
  // Members declared before the base was added may override its virtual
  // functions. AddOverriddenMethods skips the overrides already recorded.
  // This repeats the readers of the bases among the earlier members: their
  // reads of the names are replaced.
  if (ReadTracker)
    ++ReadTracker->Refreshing;
  for (CXXMethodDecl *MD : RD->methods())
    if (!isa<CXXConstructorDecl>(MD) && !MD->isStatic())
      S.AddOverriddenMethods(RD, MD);
  if (ReadTracker)
    --ReadTracker->Refreshing;
  // Also clears IsParsingBaseSpecifiers.
  RD->recomputeDefinitionData(KeepAbstract);
  return !Invalid;
}

bool SemaOpenEntity::canRemoveMember(const NamedDecl *ND) {
  if (isa<IndirectFieldDecl, UsingShadowDecl, BaseUsingDecl, UsingPackDecl>(
          ND))
    return false;
  if (const auto *FD = dyn_cast<FieldDecl>(ND);
      FD && FD->isAnonymousStructOrUnion())
    return false;
  if (const auto *RD = dyn_cast<CXXRecordDecl>(ND);
      RD && RD->isAnonymousStructOrUnion())
    return false;
  return !ND->isImplicit();
}

void SemaOpenEntity::removeMember(OpenClass &OC, NamedDecl *ND) {
  assert(canRemoveMember(ND) && "removeMember does not support this member");
  Decl *D = ND;
  removeMembers(OC, D);
}

/// A friend declaration declares (or redeclares) a function or a function
/// template in the enclosing namespace, which only the FriendDecl holds:
/// remove it from that namespace's lookup table, putting back the
/// declaration it replaced there. (It stays in a redeclaration chain it
/// joined.)
static void unlinkFriend(NamedDecl *ND) {
  DeclContext *DC =
      ND->getDeclContext()->getRedeclContext()->getPrimaryContext();
  StoredDeclsMap *Map = DC->getLookupPtr();
  if (!Map)
    return;
  auto Pos = Map->find(ND->getDeclName());
  if (Pos == Map->end() ||
      !llvm::is_contained(Pos->second.getLookupResult(), ND))
    return;
  Pos->second.remove(ND);
  if (auto *Prev = dyn_cast_or_null<NamedDecl>(ND->getPreviousDecl()))
    Pos->second.addOrReplaceDecl(Prev);
}

void SemaOpenEntity::removeMembers(OpenClass &OC, ArrayRef<Decl *> Members) {
  CXXRecordDecl *RD = OC.getClass();
  assert(getOpenClass(RD) == &OC && !RD->isLambda() &&
         !RD->isDependentContext() && "members are removed from an open class");
  Sema &S = SemaRef;
  bool KeepAbstract;
  {
    PrefixReadScope Prefix(*this);
    KeepAbstract = hasExplicitAbstract(RD);
  }
  for (Decl *D : Members) {
    // An earlier removal (an undo of a nested evaluation) may have removed
    // it already.
    if (!RD->containsDecl(D))
      continue;
    if (auto *ND = dyn_cast<NamedDecl>(D)) {
      // Unqualified lookup inside the member specification goes through the
      // class Scope and the IdResolver; qualified lookup goes through the
      // StoredDeclsMap, which DeclContext::removeDecl updates.
      for (Scope *Sc = S.getCurScope(); Sc; Sc = Sc->getParent()) {
        if (Sc->isDeclScope(ND)) {
          Sc->RemoveDecl(ND);
          S.IdResolver.RemoveDecl(ND);
          break;
        }
      }
      S.UnusedPrivateFields.remove(ND);
    }
    if (auto *FD = dyn_cast<FieldDecl>(D)) {
      bool Removed = OC.removeField(FD);
      assert(Removed && "a field of an open class is in its field list");
      (void)Removed;
    }
    RD->removeDecl(D);
    markRemovedMember(D);
    if (auto *Friend = dyn_cast<FriendDecl>(D)) {
      if (NamedDecl *ND = Friend->getFriendDecl()) {
        markRemovedMember(ND);
        unlinkFriend(ND);
      }
    }
  }
  RD->recomputeDefinitionData(KeepAbstract);
}

void SemaOpenEntity::markRemovedMember(const Decl *D) {
  RemovedMembers.insert(D);
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const NamedDecl *Pattern = TD->getTemplatedDecl())
      RemovedMembers.insert(Pattern);
}

bool SemaOpenEntity::isRemovedMemberSlow(const Decl *D) const {
  while (D) {
    if (RemovedMembers.contains(D))
      return true;
    D = dyn_cast_or_null<CXXRecordDecl>(D->getLexicalDeclContext());
  }
  return false;
}
