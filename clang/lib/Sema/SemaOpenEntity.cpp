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
#include "clang/AST/Attr.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclContextInternals.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/CXXFieldCollector.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/SaveAndRestore.h"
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

size_t OpenClass::fieldListSize() const {
  return InstantiatedFields ? InstantiatedFields->size()
                            : Collector->getNumFields(Segment);
}

void OpenClass::truncateFields(size_t N) {
  if (InstantiatedFields)
    InstantiatedFields->truncate(N);
  else
    Collector->Truncate(Segment, N);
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
  checkAddedBaseInits(RD);
  Frozen[RD] = RD->saveDefinitionData();
}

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
  // A definition from a module merged into it (the same class defined in a
  // header and in an imported module) merges the definition data, also of
  // two definitions that differ (an ODR violation, such as a header seen
  // with other macros); that is no change by token injection. When the
  // definition here is visible, the merge records no module with it
  // (ASTReader::mergeDefinitionVisibility), but the merged definition stays
  // a redeclaration of the class.
  if (RD->isFromASTFile() ||
      !getASTContext().getModulesWithMergedDefinition(RD).empty() ||
      llvm::any_of(RD->redecls(),
                   [](const auto *R) { return R->isFromASTFile(); }))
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
  if (Addition && Addition->RD == FD->getParent())
    return;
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

bool SemaOpenEntity::addBase(OpenClass &OC, CXXBaseSpecifier *Base,
                             OverridePairs *NewOverrides) {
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
  for (CXXMethodDecl *MD : RD->methods()) {
    if (isa<CXXConstructorDecl>(MD) || MD->isStatic())
      continue;
    // The new overrides follow the ones recorded before.
    unsigned Old = MD->size_overridden_methods();
    S.AddOverriddenMethods(RD, MD);
    if (NewOverrides)
      for (const CXXMethodDecl *O :
           llvm::drop_begin(MD->overridden_methods(), Old))
        NewOverrides->push_back({MD->getCanonicalDecl(), O});
  }
  if (ReadTracker)
    --ReadTracker->Refreshing;
  // Also clears IsParsingBaseSpecifiers.
  RD->recomputeDefinitionData(KeepAbstract);
  return !Invalid;
}

bool SemaOpenEntity::appendBase(OpenClass &OC, QualType Base,
                                AccessSpecifier AS, bool Virtual,
                                const TokenSequence *Init,
                                const InjectionSite &Site, SourceRange Range,
                                OverridePairs &NewOverrides) {
  CXXRecordDecl *RD = OC.getClass();
  ASTContext &C = getASTContext();
  TypeSourceInfo *TInfo = C.getTrivialTypeSourceInfo(Base, Range.getBegin());
  CXXBaseSpecifier *Spec = SemaRef.CheckBaseSpecifier(
      RD, Range, Virtual, AS, TInfo, /*EllipsisLoc=*/SourceLocation());
  if (!Spec)
    return false;
  bool OK = addBase(OC, Spec, &NewOverrides);
  if (Init && !Init->empty())
    AddedBaseInits[RD->getCanonicalDecl()].push_back(
        {C.getCanonicalType(Base).getUnqualifiedType(), Init,
         std::make_shared<InjectionSite>(Site), Range});
  return OK;
}

void SemaOpenEntity::removeLastBase(
    CXXRecordDecl *RD, const CXXRecordDecl::DefinitionDataSnapshot &Saved,
    ArrayRef<std::pair<const CXXMethodDecl *, const CXXMethodDecl *>>
        Overrides) {
  assert(getOpenClass(RD) && RD->getNumBases() &&
         "a base is removed from an open class that has one");
  ASTContext &C = getASTContext();
  QualType Last =
      C.getCanonicalType((RD->bases_end() - 1)->getType()).getUnqualifiedType();
  SmallVector<CXXBaseSpecifier *, 8> Keep;
  for (const CXXBaseSpecifier &B :
       llvm::make_range(RD->bases_begin(), RD->bases_end() - 1))
    Keep.push_back(new (C) CXXBaseSpecifier(B));
  RD->setBases(Keep.data(), Keep.size());
  RD->restoreDefinitionData(Saved);
  // The members that override a virtual function of the base no longer do.
  for (auto [MD, Overridden] : Overrides)
    C.removeOverriddenMethod(MD, Overridden);
  auto I = AddedBaseInits.find(RD->getCanonicalDecl());
  if (I != AddedBaseInits.end() && !I->second.empty() &&
      I->second.back().Base == Last)
    I->second.pop_back();
}

bool SemaOpenEntity::addAddedBaseInitializers(
    CXXConstructorDecl *Ctor, ArrayRef<CXXCtorInitializer *> Written,
    SmallVectorImpl<CXXCtorInitializer *> &All) {
  if (AddedBaseInits.empty() || !Ctor->isUserProvided())
    return false;
  CXXRecordDecl *RD = Ctor->getParent();
  auto I = AddedBaseInits.find(RD->getCanonicalDecl());
  if (I == AddedBaseInits.end())
    return false;
  Sema &S = SemaRef;
  ASTContext &C = getASTContext();
  bool Any = false;
  for (const AddedBaseInit &A : I->second) {
    // A constructor that names the base keeps its own initializer.
    if (llvm::any_of(Written, [&](const CXXCtorInitializer *W) {
          return W->isBaseInitializer() &&
                 C.hasSameUnqualifiedType(QualType(W->getBaseClass(), 0),
                                          A.Base);
        }))
      continue;
    sema::TokenInjectionHandler *H =
        S.TokenInjection().requireTokenInjectionHandler(A.Range.getBegin());
    if (!H)
      return Any;
    // Parsed in the constructor: its members and parameters, with the
    // template-parameter frames of the site where add_base was called.
    InjectionContext Ctx(*A.Site);
    Ctx.Context = Ctor;
    InjectionSite::Frame Params;
    for (ParmVarDecl *P : Ctor->parameters())
      if (P->getDeclName())
        Params.Decls.push_back(P);
    Ctx.Frames.push_back(std::move(Params));
    InjectedResult Result;
    SmallVector<Token, 16> Toks(A.Init->tokens());
    if (!H->ParseInjected(InjectedPosition::MemInitializer, Toks, Ctx,
                          Result) ||
        Result.Expr.isInvalid() || !Result.Expr.get())
      continue;
    MemInitResult MI = S.BuildBaseInitializer(
        A.Base, C.getTrivialTypeSourceInfo(A.Base, A.Range.getBegin()),
        Result.Expr.get(), RD, /*EllipsisLoc=*/SourceLocation());
    if (MI.isInvalid())
      continue;
    if (!Any)
      All.assign(Written.begin(), Written.end());
    Any = true;
    All.push_back(MI.get());
  }
  return Any;
}

void SemaOpenEntity::checkAddedBaseInits(const CXXRecordDecl *RD) {
  auto I = AddedBaseInits.find(RD->getCanonicalDecl());
  if (I == AddedBaseInits.end() || RD->isInvalidDecl())
    return;
  Sema &S = SemaRef;
  ASTContext &C = getASTContext();
  // Only user-provided constructors use the initializers: an implicit or
  // defaulted default constructor, and constructors inherited from another
  // base, would not.
  enum { ImplicitDefault, DefaultedDefault, Inherited };
  for (const AddedBaseInit &A : I->second) {
    auto Report = [&](SourceLocation Loc, unsigned Kind,
                      QualType From = QualType()) {
      S.Diag(Loc, diag::err_ti_added_base_init_unused)
          << Kind << RD << A.Base << (From.isNull() ? A.Base : From);
      S.Diag(Loc, diag::note_ti_added_base_init_fix) << (Kind == Inherited);
    };
    bool ImplicitReported = false;
    if (RD->needsImplicitDefaultConstructor()) {
      Report(RD->getLocation(), ImplicitDefault);
      ImplicitReported = true;
    }
    for (const CXXConstructorDecl *Ctor : RD->ctors()) {
      if (!Ctor->isDefaultConstructor() || Ctor->isDeleted() ||
          Ctor->isUserProvided())
        continue;
      if (Ctor->isImplicit()) {
        if (!ImplicitReported)
          Report(RD->getLocation(), ImplicitDefault);
        ImplicitReported = true;
      } else {
        Report(Ctor->getLocation(), DefaultedDefault);
      }
    }
    llvm::SmallPtrSet<const BaseUsingDecl *, 2> Seen;
    for (const Decl *D : RD->decls())
      if (const auto *Shadow = dyn_cast<ConstructorUsingShadowDecl>(D)) {
        const CXXRecordDecl *From = Shadow->getNominatedBaseClass();
        if (!From || !Seen.insert(Shadow->getIntroducer()).second ||
            C.hasSameUnqualifiedType(C.getCanonicalTagType(From), A.Base))
          continue;
        Report(Shadow->getIntroducer()->getLocation(), Inherited,
               C.getCanonicalTagType(From));
      }
  }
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
FriendDecl *SemaOpenEntity::friendDeclarationOf(const CXXRecordDecl *Cls,
                                               const Decl *D) {
  const Decl *Tpl = nullptr;
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    Tpl = FD->getDescribedFunctionTemplate();
  for (Decl *M : Cls->decls())
    if (auto *FrD = dyn_cast<FriendDecl>(M))
      if (NamedDecl *F = FrD->getFriendDecl(); F && (F == D || F == Tpl))
        return FrD;
  return nullptr;
}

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
  bool KeepAbstract;
  {
    PrefixReadScope Prefix(*this);
    KeepAbstract = hasExplicitAbstract(RD);
  }
  for (Decl *D : Members) {
    // An earlier removal (an undo of a nested evaluation) may have removed
    // it already.
    if (RD->containsDecl(D))
      removeFromClass(RD, &OC, D);
  }
  RD->recomputeDefinitionData(KeepAbstract);
}

void SemaOpenEntity::removeTrailingMembers(OpenClass &OC, Decl *LastBefore) {
  CXXRecordDecl *RD = OC.getClass();
  SmallVector<Decl *, 8> Tail;
  for (Decl *D = LastBefore ? LastBefore->getNextDeclInContext()
                            : *RD->decls_begin();
       D; D = D->getNextDeclInContext())
    Tail.push_back(D);
  for (size_t I = Tail.size(); I--;) {
    forgetMember(RD, nullptr, Tail[I]);
    RD->removeDecl(Tail[I], I ? Tail[I - 1] : LastBefore);
  }
}

void SemaOpenEntity::removeFromClass(CXXRecordDecl *RD, OpenClass *OC,
                                     Decl *D) {
  forgetMember(RD, OC, D);
  RD->removeDecl(D);
}

void SemaOpenEntity::declaredByAnonymousRecord(RecordDecl *Anon,
                                               SmallVectorImpl<Decl *> &Out) {
  // The object follows the anonymous struct or union, then the names of its
  // members (BuildAnonymousStructOrUnion).
  Decl *Object = Anon->getNextDeclInContext();
  auto *VD = dyn_cast_or_null<ValueDecl>(Object);
  if (!VD || VD->getType()->getAsRecordDecl() != Anon)
    return;
  Out.push_back(Object);
  for (Decl *D = Object->getNextDeclInContext(); D;
       D = D->getNextDeclInContext()) {
    auto *IFD = dyn_cast<IndirectFieldDecl>(D);
    if (!IFD || *IFD->chain_begin() != Object)
      break;
    Out.push_back(IFD);
  }
}

void SemaOpenEntity::forgetMember(CXXRecordDecl *RD, OpenClass *OC, Decl *D) {
  Sema &S = SemaRef;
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
  if (auto *FD = dyn_cast<FieldDecl>(D); FD && OC) {
    bool Removed = OC->removeField(FD);
    assert(Removed && "a field of an open class is in its field list");
    (void)Removed;
  }
  markRemovedMember(D);
  if (auto *Friend = dyn_cast<FriendDecl>(D)) {
    if (NamedDecl *ND = Friend->getFriendDecl()) {
      markRemovedMember(ND);
      unlinkFriend(ND);
    }
  }
}

/// Removes \p ND from the innermost scope from \p Sc out that declares it,
/// and from name lookup.
static void removeFromScopes(Sema &S, Scope *Sc, NamedDecl *ND) {
  for (; Sc; Sc = Sc->getParent()) {
    if (Sc->isDeclScope(ND)) {
      Sc->RemoveDecl(ND);
      S.IdResolver.RemoveDecl(ND);
      return;
    }
  }
}

void SemaOpenEntity::discardEntity(Decl *D, bool Replaced, SourceLocation Loc) {
  Sema &S = SemaRef;
  Decl *Pattern = D;
  if (auto *TD = dyn_cast<TemplateDecl>(D))
    Pattern = TD->getTemplatedDecl();
  // Nothing of a replaced entity is emitted (a variable defined without its
  // initializer, a class whose member functions were not parsed).
  DiscardedEntities.push_back(D);
  for (Decl *X : {D, Pattern})
    if (X && !X->hasAttr<TIDiscardedAttr>())
      X->addAttr(TIDiscardedAttr::CreateImplicit(S.Context, Replaced, Loc));
  // The friend functions first declared in a class go with it: hidden in
  // their namespace, they would be found by argument-dependent lookup.
  if (auto *RD = dyn_cast_or_null<CXXRecordDecl>(Pattern))
    for (Decl *M : RD->decls())
      if (auto *Friend = dyn_cast<FriendDecl>(M))
        if (NamedDecl *ND = Friend->getFriendDecl();
            ND && !ND->getPreviousDecl()) {
          markRemovedMember(ND);
          unlinkFriend(ND);
        }
  // The enumerators of an unscoped enumeration are names of its scope: they
  // go with it.
  if (auto *ED = dyn_cast_or_null<EnumDecl>(Pattern); ED && !ED->isScoped())
    for (EnumConstantDecl *EC : ED->enumerators()) {
      removeFromScopes(S, S.getCurScope(), EC);
      unlinkFriend(EC);
    }
  // So are the members of an anonymous union outside a class.
  if (auto *Anon = dyn_cast<RecordDecl>(D);
      Anon && Anon->isAnonymousStructOrUnion() &&
      !isa<CXXRecordDecl>(Anon->getDeclContext())) {
    SmallVector<Decl *, 4> Declared;
    declaredByAnonymousRecord(Anon, Declared);
    for (Decl *X : Declared)
      if (auto *IFD = dyn_cast<IndirectFieldDecl>(X)) {
        removeFromScopes(S, S.getCurScope(), IFD);
        unlinkFriend(IFD);
      }
  }
  // A class first declared by a friend declaration is hidden in its
  // namespace; the tokens that replace it declare a new one.
  if (isa<TagDecl>(D) && D->getFriendObjectKind() != Decl::FOK_None)
    unlinkFriend(cast<NamedDecl>(D));
  DeclContext *DC = D->getLexicalDeclContext();
  if (auto *Cls = dyn_cast<CXXRecordDecl>(DC)) {
    // A friend function is a member of the class only through its friend
    // declaration; removing that one takes the function out of
    // its namespace too.
    Decl *Member = D;
    if (D->getFriendObjectKind() != Decl::FOK_None)
      if (FriendDecl *FrD = friendDeclarationOf(Cls, D))
        Member = FrD;
    // A class template being defined has no layout to recompute (a friend
    // of it is replaced where the template is defined).
    if (OpenClass *OC = getOpenClass(Cls); OC && !Cls->isDependentContext()) {
      removeMembers(*OC, Member);
      return;
    }
    if ((Member != D || Cls->isDependentContext()) &&
        Cls->containsDecl(Member)) {
      removeFromClass(Cls, nullptr, Member);
      return;
    }
  }
  if (auto *ND = dyn_cast<NamedDecl>(D))
    removeFromScopes(S, S.getCurScope(), ND);
  if (DC->containsDecl(D))
    DC->removeDecl(D);
  markRemovedMember(D);
}

void SemaOpenEntity::diagnoseCannotInjectInto(const CXXRecordDecl *RD,
                                              SourceLocation Loc) {
  Diag(Loc, diag::err_ti_inject_into_class) << RD;
  unsigned Why = !RD->hasDefinition()           ? 0
                 : RD->isLambda()               ? 1
                 : RD->isLocalClass()           ? 2
                 : RD->isDependentContext()     ? 3
                 : RD->isAnonymousStructOrUnion() ||
                         !(RD->getIdentifier() ||
                           RD->getTypedefNameForAnonDecl())
                     ? 4
                     : 5;
  if (Why != 5)
    Diag(RD->getLocation(), diag::note_ti_cannot_inject_into_class)
        << RD << Why;
}

void SemaOpenEntity::injectFromOutside(CXXRecordDecl *RD, ArrayRef<Token> Toks,
                                       SourceLocation Loc) {
  if (Toks.empty())
    return;
  if (OpenClass *OC = getOpenClass(RD)) {
    OC->Outside.push_back({SmallVector<Token, 16>(Toks.begin(), Toks.end()),
                           Loc});
    ++NumOutside;
    return;
  }
  if (!canAddToCompleteClass(RD)) {
    diagnoseCannotInjectInto(RD, Loc);
    return;
  }
  InjectionSite Site;
  Site.Loc = Loc;
  Site.Context = RD;
  addMembersToCompleteClass(RD, Toks, Site,
                            RD->isClass() ? AS_private : AS_public);
}

void SemaOpenEntity::injectQueuedFromOutsideImpl(CXXRecordDecl *RD,
                                                 AccessSpecifier AS) {
  OpenClass *OC = getOpenClass(RD);
  // (What the parse injects from outside again waits for the next member.)
  if (!OC || OC->Outside.empty())
    return;
  SmallVector<OpenClass::OutsideInjection, 1> Queued(
      std::make_move_iterator(OC->Outside.begin()),
      std::make_move_iterator(OC->Outside.end()));
  OC->Outside.clear();
  NumOutside -= Queued.size();
  for (OpenClass::OutsideInjection &E : Queued) {
    InjectionSite Site;
    Site.Loc = E.Loc;
    Site.Context = RD;
    addMembers(*OC, E.Toks, Site, AS);
  }
}

bool SemaOpenEntity::canAddToCompleteClass(const CXXRecordDecl *RD) {
  // A class template specialization qualifies if it is not dependent; a
  // template pattern and the members of a dependent class are dependent
  // contexts.
  return RD->isCompleteDefinition() && !RD->isBeingDefined() &&
         !RD->isLambda() && !RD->isAnonymousStructOrUnion() &&
         !RD->isDependentContext() && !RD->isLocalClass() &&
         (RD->getIdentifier() || RD->getTypedefNameForAnonDecl());
}

bool SemaOpenEntity::addMembersToCompleteClass(CXXRecordDecl *RD,
                                               ArrayRef<Token> Toks,
                                               const InjectionSite &Site,
                                               AccessSpecifier AS) {
  assert(canAddToCompleteClass(RD) && "members cannot be added to the class");
  sema::TokenInjectionHandler *Handler =
      SemaRef.TokenInjection().requireTokenInjectionHandler(Site.Loc);
  if (!Handler)
    return false;
  CompleteAddition A;
  A.RD = RD;
  A.Checked = nullptr;
  for (Decl *D : RD->decls())
    A.Checked = D;
  // The class was open with token injection on, so it was frozen at its
  // completion; otherwise (a class of a module, say) its data now is that.
  auto F = Frozen.find(RD);
  A.Then = F != Frozen.end() ? F->second : RD->saveDefinitionData();
  A.Before = RD->saveDefinitionData();
  A.HasObjectMember = RD->hasObjectMember();
  A.HasVolatileMember = RD->hasVolatileMember();
  A.ArgPassing = RD->getArgPassingRestrictions();
  A.HasUninitializedExplicitInitFields =
      RD->hasUninitializedExplicitInitFields();
  llvm::SaveAndRestore SaveAddition(Addition, &A);
  // Members are injected into the complete class: a member-specification
  // of its own (the parser checks each member-declaration with
  // checkCompleteClassAddition), whose late-parsed parts follow at once.
  InjectionContext Ctx(Site);
  Ctx.Owner = RD;
  Ctx.Access = AS;
  InjectedResult Result;
  bool OK = Handler->ParseInjected(InjectedPosition::MemberSpecification,
                                   Toks, Ctx, Result);
  // What the late-parsed parts declared (implicit special members) and
  // what the parser did not check after an error.
  checkCompleteClassAddition();
  checkFrozenClass(RD);
  return OK;
}

/// The note after an error about something that cannot be added to the
/// complete class \p RD.
static void noteCompletion(Sema &S, const CXXRecordDecl *RD) {
  S.Diag(RD->getLocation(), diag::note_ti_complete_class_since)
      << RD
      << (RD->getTemplateSpecializationKind() == TSK_ImplicitInstantiation);
}

namespace {
/// What would change the layout, the special members or the virtual
/// functions of a complete class (the select of
/// err_ti_complete_class_addition).
enum CompleteClassAdditionKind {
  NonStaticDataMember,
  VirtualFunction,
  Overrider,
  Constructor,
  Destructor,
  CopyAssignment,
  MoveAssignment,
  UsingDeclaration,
  AssignmentOperator,
  Allowed
};
} // namespace

/// The kind of the member \p D, declared in a complete class.
static CompleteClassAdditionKind classifyCompleteClassAddition(const Decl *D) {
  CompleteClassAdditionKind What = Allowed;
  const auto *Record = dyn_cast<CXXRecordDecl>(D);
  if (isa<FieldDecl>(D) || (Record && Record->isAnonymousStructOrUnion()))
    What = NonStaticDataMember;
  else if (isa<BaseUsingDecl, UsingPackDecl, UnresolvedUsingValueDecl,
               UnresolvedUsingTypenameDecl>(D))
    What = UsingDeclaration;
  else if (const auto *MD =
               dyn_cast_or_null<CXXMethodDecl>(D->getAsFunction())) {
    if (isa<CXXConstructorDecl>(MD))
      What = Constructor;
    else if (isa<CXXDestructorDecl>(MD))
      What = Destructor;
    else if (MD->isCopyAssignmentOperator())
      What = CopyAssignment;
    else if (MD->isMoveAssignmentOperator())
      What = MoveAssignment;
    else if (MD->getOverloadedOperator() == OO_Equal)
      // Any assignment operator, not only copy and move.
      What = AssignmentOperator;
    else if (MD->isVirtualAsWritten())
      What = VirtualFunction;
    else if (MD->size_overridden_methods())
      What = Overrider;
  }
  return What;
}

bool SemaOpenEntity::rejectCompleteClassFunction(FunctionDecl *FD) {
  if (!Addition || FD->getDeclContext() != Addition->RD)
    return false;
  CompleteClassAdditionKind What = classifyCompleteClassAddition(FD);
  if (What == Allowed)
    return false;
  SemaRef.Diag(FD->getLocation(), diag::err_ti_complete_class_addition)
      << What << Addition->RD;
  noteCompletion(SemaRef, Addition->RD);
  Addition->Rejected.insert(FD);
  return true;
}

bool SemaOpenEntity::rejectCompleteClassMember(Decl *D) {
  CXXRecordDecl *RD = Addition->RD;
  Sema &S = SemaRef;
  // Rejected when it was declared (rejectCompleteClassFunction).
  if (Addition->Rejected.count(D) ||
      (D->getAsFunction() && Addition->Rejected.count(D->getAsFunction())))
    return true;
  CompleteClassAdditionKind What = classifyCompleteClassAddition(D);
  if (What != Allowed) {
    S.Diag(D->getLocation(), diag::err_ti_complete_class_addition)
        << What << RD;
    noteCompletion(S, RD);
    return true;
  }

  // A name the class already has may be added again (another overload, a
  // member hiding one of a base).
  return false;
}

bool SemaOpenEntity::rejectLimitedAdditions(CXXRecordDecl *RD, OpenClass &OC,
                                            Decl *After) {
  SmallVector<Decl *, 4> New;
  for (Decl *D = After ? After->getNextDeclInContext()
                       : (RD->decls_empty() ? nullptr : *RD->decls_begin());
       D; D = D->getNextDeclInContext())
    New.push_back(D);
  SmallVector<Decl *, 4> Rejected;
  for (Decl *D : New) {
    if (D->isImplicit())
      continue;
    CompleteClassAdditionKind What = classifyCompleteClassAddition(D);
    if (What == Allowed)
      continue;
    SemaRef.Diag(D->getLocation(), diag::err_ti_limited_class_addition)
        << What << RD;
    Rejected.push_back(D);
  }
  if (Rejected.empty())
    return false;
  for (Decl *D : New)
    if (D->isImplicit() && isa<FieldDecl, IndirectFieldDecl, UsingShadowDecl>(D))
      Rejected.push_back(D);
  for (Decl *D : Rejected) {
    auto *TD = dyn_cast<TagDecl>(D);
    if (!TD || !TD->isCompleteDefinition())
      D->setInvalidDecl();
    removeFromClass(RD, &OC, D);
  }
  return true;
}

void SemaOpenEntity::checkCompleteClassAddition() {
  assert(Addition && "members are being added to a complete class");
  CompleteAddition &A = *Addition;
  CXXRecordDecl *RD = A.RD;
  // The declarations of the member-declaration just parsed.
  SmallVector<Decl *, 4> New;
  for (Decl *D = A.Checked ? A.Checked->getNextDeclInContext()
                           : (RD->decls_empty() ? nullptr
                                                : *RD->decls_begin());
       D; D = D->getNextDeclInContext())
    New.push_back(D);
  A.Item.clear();
  A.Item.insert(New.begin(), New.end());
  SmallVector<Decl *, 4> Rejected;
  for (Decl *D : New) {
    // Implicit declarations are checked with what they belong to.
    if (D->isImplicit())
      continue;
    if (rejectCompleteClassMember(D))
      Rejected.push_back(D);
  }
  if (!Rejected.empty()) {
    // The implicit parts of a rejected member go with it: the field of an
    // anonymous struct or union and its indirect fields, the shadows of a
    // using-declaration; and the implicit member functions Sema declared
    // during the item (a lookup of the constructor name declares the
    // implicit constructors, a using-declaration the inherited ones): the
    // record of the lazily declared special members goes back to before the
    // item (below), so they are declared again when needed.
    for (Decl *D : New)
      if (D->isImplicit() && isa<FieldDecl, IndirectFieldDecl, UsingShadowDecl,
                                 CXXMethodDecl>(D))
        Rejected.push_back(D);
    for (Decl *D : Rejected) {
      // A complete class (an anonymous union) is not marked invalid: it is
      // complete; removing it is enough.
      auto *TD = dyn_cast<TagDecl>(D);
      if (!TD || !TD->isCompleteDefinition())
        D->setInvalidDecl();
      removeFromClass(RD, /*OC=*/nullptr, D);
    }
  }
  for (Decl *D : New)
    if (!llvm::is_contained(Rejected, D)) {
      A.Added.insert(D);
      A.Checked = D;
    }
  A.Item.clear();

  // The definition data keeps its value from the completion, except the
  // record of the implicit special members declared lazily since: their
  // value before the rejected members, which may have declared special
  // members (DeclaredSpecialMembers and the bits that go with it).
  CXXRecordDecl::DefinitionDataSnapshot Now = RD->saveDefinitionData();
  const CXXRecordDecl::DefinitionDataSnapshot &Lazy =
      Rejected.empty() ? Now : A.Before;
  CXXRecordDecl::DefinitionDataSnapshot Kept = Now;
#define FIELD(Name, Width, Merge)                                              \
  Kept.Name = isUpdatedByLazyImplicitMembers(DefinitionBit::Name) ? Lazy.Name  \
                                                                  : A.Then.Name;
#include "clang/AST/CXXRecordDeclDefinitionBits.def"
  RD->restoreDefinitionData(Kept);
  A.Before = Kept;
  RD->setHasObjectMember(A.HasObjectMember);
  RD->setHasVolatileMember(A.HasVolatileMember);
  RD->setArgPassingRestrictions(A.ArgPassing);
  RD->setHasUninitializedExplicitInitFields(
      A.HasUninitializedExplicitInitFields);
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
