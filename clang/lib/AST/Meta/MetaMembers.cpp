//===--- MetaMembers.cpp - Metafunctions: Members -------------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The members, scopes and templates metafunction builtins (G3), for the
// bytecode constant evaluator (the classic one has no writeElement).
// Builtins: clang/include/clang/Basic/BuiltinsMetaMembers.td.
//
// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp: type_of (lines 3036-3104), parent_of
// (3106-3175), underlying_entity_of (3177-3217, as dealias), template_of
// (3429-3473), has_template_arguments (5278-5320), and the iteration
// primitives get_begin/next_enumerator_decl_of (2318-2408), get_ith_base_of
// (2410-2472), get_ith_template_argument_of (2474-2535) and
// get_begin/next_member_decl_of (2537-2650), rewritten as one native gather.
// The gather and has_parent are adapted from brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3daea842, same file: members_gather
// (lines 2959-3190, commit ab125a55, "Gather member queries natively"),
// has_parent (4159-4183, commit 43fcdbff), and the members and bases of a
// class being defined (2305-2378, 2444-2535, commit a80384de).
//
// Differences from the fork: results are ReflectionValues (a member is
// reflected as makeDeclReflection gives it, not as a raw declaration that
// map_decl_to_entity later converts); errors go through MetaContext::fail
// (an incomplete class gives a note instead of failing silently); the
// gather walks the declarations directly instead of calling the
// metafunctions one by one; access is checked through the G4 hook
// meta::isAccessibleIn, and only when the context is not unchecked;
// template_of and template_arguments_of require has_template_arguments (an
// alias of a specialization is an alias); implicit deduction guides are not
// members; unnamed bit-fields are not non-static data members (the standard;
// the fork lists them).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclLookups.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/SourceManager.h"

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// Scalar queries
//===----------------------------------------------------------------------===//

/// desugarType keeping cv-qualifiers and references, aliases removed: the
/// type a query reports.
static QualType reportedType(QualType T, bool DropCV = false) {
  return desugarType(T, /*UnwrapAliases=*/true, DropCV, /*DropRefs=*/false);
}

// Adapted from clang-p2996 type_of.
static bool evaluateTypeOf(MetaContext &Ctx, ReflectionValue R,
                           APValue &Result) {
  QualType T;
  switch (R.getKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::Macro:
    Ctx.fail(diag::metafn_no_associated_property)
        << describeReflection(R) << 0;
    return false;
  case ReflectionKind::Object:
  case ReflectionKind::Value:
    T = reportedType(R.castAsConstant()->getType());
    break;
  case ReflectionKind::Declaration: {
    const ValueDecl *VD = R.castAsDeclaration();
    if (!declarationHasType(Ctx, VD)) {
      Ctx.fail(diag::metafn_cannot_query_property)
          << 0 << describeReflection(R);
      return false;
    }
    // The exception specification is part of a function's type.
    if (const auto *FD = dyn_cast<FunctionDecl>(VD))
      if (MetaSema *Sema = Ctx.getMetaSema())
        Sema->ensureInstantiationOfExceptionSpec(Ctx.getLoc(),
                                                 const_cast<FunctionDecl *>(FD));
    T = reportedType(VD->getType());
    break;
  }
  case ReflectionKind::Parameter:
    T = reportedType(R.castAsParameter()->getType(), /*DropCV=*/true);
    break;
  case ReflectionKind::BaseSpecifier:
    T = reportedType(R.castAsBaseSpecifier()->getBaseSpecifier()->getType());
    break;
  case ReflectionKind::DataMemberSpec:
    T = reportedType(R.castAsDataMemberSpec()->getInfo().Type);
    break;
  case ReflectionKind::Annotation: {
    // [meta.reflection.queries]: type_of(constant_of(r)) (R7).
    ReflectionValue Constant;
    return annotationConstant(Ctx, R, Constant) &&
           evaluateTypeOf(Ctx, Constant, Result);
  }
  }
  Result = APValue(ReflectionValue::makeType(T));
  return true;
}

/// Whether \p D has C language linkage (it then has no parent).
static bool isExternCDecl(const Decl *D) {
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    return FD->isExternC();
  if (const auto *VD = dyn_cast<VarDecl>(D))
    return VD->isExternC();
  return false;
}

/// The declaration whose parent parent_of(R) reports, for the reflections
/// other than base specifiers; sets \p HasProperty to false for the
/// reflections that have no parent at all (values, objects, descriptions,
/// annotations, the null reflection, the global namespace). The result may be
/// null: a type without a declaration.
static const Decl *getParentQueryDecl(ReflectionValue R, bool &HasProperty) {
  HasProperty = true;
  switch (R.getKind()) {
  case ReflectionKind::Type: {
    // A specialization is reflected through its template; an alias of one
    // is an alias.
    QualType T = R.castAsType();
    if (isTemplateSpecialization(T))
      if (TemplateName TName = findTemplateOfType(T); !TName.isNull())
        return TName.getAsTemplateDecl();
    return findTypeDecl(T);
  }
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (TemplateName TName = findTemplateOfDecl(D); !TName.isNull())
      return TName.getAsTemplateDecl();
    return D;
  }
  case ReflectionKind::Template:
    return R.castAsTemplate().getAsTemplateDecl();
  case ReflectionKind::Parameter:
    return R.castAsParameter();
  case ReflectionKind::Namespace:
    if (isa<TranslationUnitDecl>(R.castAsNamespace()))
      break;
    return R.castAsNamespace();
  case ReflectionKind::BaseSpecifier:
    llvm_unreachable("handled by the callers");
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::Macro:
    break;
  }
  HasProperty = false;
  return nullptr;
}

// Adapted from clang-p2996 parent_of.
static bool evaluateParentOf(MetaContext &Ctx, ReflectionValue R,
                             APValue &Result) {
  ReflectionValue Parent;
  if (R.isBaseSpecifier()) {
    // The derived class.
    Parent = makeDeclReflection(Ctx.getASTContext(),
                                R.castAsBaseSpecifier()->getDerived());
  } else {
    bool HasProperty;
    const Decl *D = getParentQueryDecl(R, HasProperty);
    if (!HasProperty) {
      Ctx.fail(diag::metafn_no_associated_property)
          << describeReflection(R) << 1;
      return false;
    }
    if (!parentOf(Ctx, R, D, Parent))
      return false;
  }
  Result = APValue(Parent);
  return true;
}

// Adapted from brevzin has_parent: whether parent_of(R) is a constant
// expression, by the same rules (without evaluating parent_of, whose
// failures would otherwise have to be swallowed).
static bool evaluateHasParent(MetaContext &Ctx, ReflectionValue R,
                              APValue &Result) {
  bool Has = true;
  if (!R.isBaseSpecifier()) {
    const Decl *D = getParentQueryDecl(R, Has);
    Has = Has && D && !isExternCDecl(D);
  }
  Result = Ctx.makeBool(Has);
  return true;
}

// Adapted from clang-p2996 underlying_entity_of ([meta.reflection.queries]
// dealias): the entity a type alias or namespace alias denotes, through
// aliases of aliases; any other reflection is its own result.
static bool evaluateDealias(MetaContext &Ctx, ReflectionValue R,
                            APValue &Result) {
  if (R.isType())
    R = ReflectionValue::makeType(reportedType(R.castAsType()));
  else if (R.isNamespace())
    if (const auto *A = dyn_cast<NamespaceAliasDecl>(R.castAsNamespace()))
      R = ReflectionValue::makeNamespace(A->getNamespace());
  Result = APValue(R);
  return true;
}

// Adapted from clang-p2996 has_template_arguments (the builtin itself is
// G2's predicate; this is the precondition of template_of and
// template_arguments_of).
static bool isSpecializationWithArgs(ReflectionValue R) {
  if (R.isType())
    return isTemplateSpecialization(R.castAsType());
  if (R.isDeclaration()) {
    const ValueDecl *D = R.castAsDeclaration();
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      return FD->getTemplateSpecializationArgs() != nullptr;
    return isa<VarTemplateSpecializationDecl>(D);
  }
  return false;
}

// Adapted from clang-p2996 template_of.
static bool evaluateTemplateOf(MetaContext &Ctx, ReflectionValue R,
                               APValue &Result) {
  TemplateName TName;
  if (isSpecializationWithArgs(R))
    TName = R.isType() ? findTemplateOfType(R.castAsType())
                       : findTemplateOfDecl(R.castAsDeclaration());
  if (TName.isNull())
    return failExpectedReflection(Ctx, "a template specialization", R);
  Result = APValue(ReflectionValue::makeTemplate(TName));
  return true;
}

//===----------------------------------------------------------------------===//
// The gather (members_of, bases_of, ..., template_arguments_of)
//===----------------------------------------------------------------------===//

/// Prepares the class \p RD for a member or base query (\p What: 0 bases, 1
/// members, as metafn_cannot_introspect_type selects) and returns its
/// definition. A class being defined (a consteval block in its
/// member-specification) shows what it has declared so far and is left as it
/// is; any other class is instantiated if need be, must be complete, and
/// gets its implicit members declared for a member query (adapted from
/// brevzin, commit a80384de). Returns null after failing the evaluation.
static CXXRecordDecl *prepareClass(MetaContext &Ctx, MetaSema &Sema,
                                   CXXRecordDecl *RD, unsigned What) {
  CXXRecordDecl *Def = RD->getDefinition();
  if (Def && Def->isBeingDefined())
    return Def;
  if (Sema.ensureInstantiated(RD, Ctx.getCallRange()))
    Def = RD->getDefinition();
  else
    Def = nullptr;
  if (!Def || !Def->isCompleteDefinition()) {
    Ctx.fail(diag::metafn_cannot_introspect_type) << What << 0;
    return nullptr;
  }
  if (What == 1)
    Sema.ensureDeclarationOfImplicitMembers(Def);
  return Def;
}

/// The class or enumeration type \p R reflects (aliases removed), or null.
static TagDecl *getReflectedTag(ReflectionValue R) {
  if (!R.isType())
    return nullptr;
  return R.castAsType().getCanonicalType()->getAsTagDecl();
}

/// Whether \p D, visited by member iteration, is left out of members_of:
/// the deduction guides the compiler declares for class template argument
/// deduction (they appear in the template's scope only once CTAD has been
/// used).
static bool isImplicitDeductionGuide(const Decl *D) {
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  return isa<CXXDeductionGuideDecl>(D) && D->isImplicit();
}

namespace {
/// One gather: the query's state and its output.
class Gatherer {
  MetaContext &Ctx;
  ReflectionValue R;
  ReflectionValue Scope;
  ReflectionValue Designating;
  SmallVectorImpl<ReflectionValue> &Out;

public:
  Gatherer(MetaContext &Ctx, ReflectionValue R, ReflectionValue Scope,
           ReflectionValue Designating, SmallVectorImpl<ReflectionValue> &Out)
      : Ctx(Ctx), R(R), Scope(Scope), Designating(Designating), Out(Out) {}

  /// Appends \p M unless the access context excludes it (only class members
  /// and bases are checked). Returns false after failing.
  bool addChecked(ReflectionValue M, bool IsClassMemberOrBase) {
    if (IsClassMemberOrBase && !Scope.isNull()) {
      bool Accessible;
      if (!isAccessibleIn(Ctx, M, Scope, Designating, Accessible))
        return false;
      if (!Accessible)
        return true;
    }
    Out.push_back(M);
    return true;
  }

  /// The class R reflects, prepared for query \p What (0 bases, 1 members);
  /// null after failing (the precondition: R is a class type).
  CXXRecordDecl *getClass(MetaSema &Sema, unsigned What) {
    auto *RD = dyn_cast_or_null<CXXRecordDecl>(getReflectedTag(R));
    if (!RD) {
      if (R.isType())
        Ctx.fail(diag::metafn_cannot_introspect_type) << What << 1;
      else
        failExpectedReflection(Ctx, "a class type", R);
      return nullptr;
    }
    return prepareClass(Ctx, Sema, RD, What);
  }

  // Adapted from clang-p2996 get_ith_base_of.
  bool bases(MetaSema &Sema) {
    CXXRecordDecl *RD = getClass(Sema, 0);
    if (!RD)
      return false;
    const ASTContext &C = Ctx.getASTContext();
    for (unsigned I = 0, N = RD->getNumBases(); I != N; ++I)
      if (!addChecked(ReflectionValue::makeBaseSpecifier(C, RD, I),
                      /*IsClassMemberOrBase=*/true))
        return false;
    return true;
  }

  /// Appends the member \p D unless query \p Kind (see members()) filters it
  /// out. Returns false after failing.
  bool addMember(Decl *D, unsigned Kind, bool InClass) {
    if (isImplicitDeductionGuide(D))
      return true;
    // A macro declaration, also a macro template (behavior.md 5.4a).
    const Decl *Pattern = D;
    if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
      Pattern = FTD->getTemplatedDecl();
    ReflectionValue M =
        Pattern->hasAttr<TIMacroAttr>()
            ? ReflectionValue::makeMacro(cast<FunctionDecl>(Pattern))
            : makeDeclReflection(Ctx.getASTContext(), D);
    if (M.isNull())
      return true;
    if (Kind == 1 && !(M.isDeclaration() && isa<VarDecl>(D)))
      return true;
    // An unnamed bit-field is not a member ([class.bit]): members_of lists
    // it, nonstatic_data_members_of does not.
    if (Kind == 2 && !(M.isDeclaration() && isa<FieldDecl>(D) &&
                       !cast<FieldDecl>(D)->isUnnamedBitField()))
      return true;
    return addChecked(M, InClass);
  }

  // Adapted from clang-p2996 get_begin_member_decl_of and
  // get_next_member_decl_of (with map_decl_to_entity). \p Kind filters the
  // members: 0 all, 1 static data members, 2 non-static data members. Only
  // members_of (Kind 0) accepts a namespace.
  bool members(MetaSema &Sema, unsigned Kind) {
    if (TagDecl *TD = getReflectedTag(R); TD && isa<EnumDecl>(TD)) {
      // (The fork adds metafn_members_of_enum; the error funnel keeps one
      // note per failure.)
      Ctx.fail(diag::metafn_cannot_introspect_type) << 1 << 1;
      return false;
    }
    if (R.isNamespace() && Kind == 0)
      return namespaceMembers(Sema);
    if (!R.isType() && Kind == 0)
      return failExpectedReflection(Ctx, "a class type or a namespace", R);
    CXXRecordDecl *RD = getClass(Sema, 1);
    if (!RD)
      return false;
    for (Decl *D = findIterableMember(Sema, *RD->decls_begin(), true); D;
         D = findIterableMember(Sema, D, false))
      if (!addMember(D, Kind, /*InClass=*/true))
        return false;
    return true;
  }

  /// The entities that the using-declarations and using-enum-declarations of
  /// the namespace R reflects name, in declaration order, each once: what
  /// the namespace has as names without their being members of it (the C
  /// library in std, std::execution::par in libstdc++). Those of its inline
  /// namespaces are not included (the caller enters them, as for members).
  /// Internal: std.all exports these names (recon/spec/behavior.md 5.5).
  bool usingDeclared(MetaSema &Sema) {
    if (!R.isNamespace())
      return failExpectedReflection(Ctx, "a namespace", R);
    Decl *NS = const_cast<Decl *>(R.castAsNamespace());
    if (auto *A = dyn_cast<NamespaceAliasDecl>(NS))
      NS = A->getNamespace();
    SmallVector<DeclContext *, 8> Blocks;
    for (Decl *B = NS->getMostRecentDecl(); B; B = B->getPreviousDecl())
      Blocks.push_back(cast<DeclContext>(B));
    llvm::SmallPtrSet<const Decl *, 32> Seen;
    // A linkage specification or an export declaration in a block is not a
    // scope: its declarations are the namespace's.
    auto Visit = [&](auto &Self, DeclContext *DC) -> bool {
      for (Decl *D : DC->decls()) {
        if (isa<LinkageSpecDecl, ExportDecl>(D)) {
          if (!Self(Self, cast<DeclContext>(D)))
            return false;
          continue;
        }
        auto *Shadow = dyn_cast<UsingShadowDecl>(D);
        if (!Shadow)
          continue;
        NamedDecl *Target = Shadow->getTargetDecl();
        if (Target->hasAttr<TIMacroAttr>())
          continue; // A macro is not reflected (as in members_of).
        // The declaration that stands for the entity in members_of.
        Decl *Entity = isa<EnumConstantDecl>(Target) ? Target : nullptr;
        if (!Entity)
          for (Decl *I = Target->getMostRecentDecl(); I;
               I = I->getPreviousDecl())
            if (isReflectableDecl(Sema, I))
              Entity = I;
        if (!Entity || !Seen.insert(Entity).second)
          continue;
        if (!addMember(Entity, /*Kind=*/0, /*InClass=*/false))
          return false;
      }
      return true;
    };
    for (DeclContext *Block : llvm::reverse(Blocks))
      if (!Visit(Visit, Block))
        return false;
    return true;
  }

  /// The members of the namespace R reflects, in declaration order (as GCC):
  /// the declarations in its blocks, and the members whose declarations all
  /// lie outside them (a class first declared by an elaborated-type-specifier
  /// in a member function of a class of the namespace; a friend function
  /// later defined with a qualified name). Trunk lists those only in the
  /// lookup table of the namespace (the fork chains them in DeclContext).
  bool namespaceMembers(MetaSema &Sema) {
    Decl *NS = const_cast<Decl *>(R.castAsNamespace());
    if (auto *A = dyn_cast<NamespaceAliasDecl>(NS))
      NS = A->getNamespace();
    DeclContext *Primary = cast<DeclContext>(NS)->getPrimaryContext();
    auto IsThisNamespace = [&](const DeclContext *DC) {
      return DC->getRedeclContext()->getPrimaryContext() == Primary;
    };
    SmallVector<Decl *, 32> Ds;

    // The declarations in the blocks: findIterableMember goes on from a block
    // to the previous ones, so start in the last block that has declarations.
    DeclContext *Block = cast<DeclContext>(NS->getMostRecentDecl());
    while (Block->decls_empty() && isa<NamespaceDecl>(Block) &&
           cast<NamespaceDecl>(Block)->getPreviousDecl())
      Block = cast<NamespaceDecl>(Block)->getPreviousDecl();
    for (Decl *D = findIterableMember(Sema, *Block->decls_begin(), true); D;
         D = findIterableMember(Sema, D, false))
      Ds.push_back(D);
    size_t NumInBlocks = Ds.size();

    // The members declared only elsewhere, unless every declaration is a
    // friend declaration (such a member is not visible: GCC omits it).
    for (DeclContextLookupResult Found : Primary->lookups())
      for (NamedDecl *ND : Found) {
        if (!IsThisNamespace(ND->getDeclContext()))
          continue; // A member of an inline namespace, an enumerator, ...
        bool InBlock = false, Visible = false;
        for (Decl *RD : ND->redecls()) {
          InBlock |= IsThisNamespace(RD->getLexicalDeclContext());
          Visible |= RD->getFriendObjectKind() == Decl::FOK_None;
        }
        Decl *First = ND->getCanonicalDecl();
        if (!InBlock && Visible && isReflectableDecl(Sema, First))
          Ds.push_back(First);
      }

    // The blocks are normally walked in source order already, so check that
    // (adjacent declarations mostly share a file: cheap) instead of sorting,
    // and merge in the few members declared elsewhere.
    const SourceManager &SM = Ctx.getASTContext().getSourceManager();
    auto Before = [&](const Decl *A, const Decl *B) {
      SourceLocation LA = A->getLocation(), LB = B->getLocation();
      if (LA.isInvalid() || LB.isInvalid())
        return LA.isInvalid() && LB.isValid();
      return SM.isBeforeInTranslationUnit(LA, LB);
    };
    auto Mid = Ds.begin() + NumInBlocks;
    if (!std::is_sorted(Ds.begin(), Mid, Before)) {
      llvm::stable_sort(Ds, Before);
    } else if (Mid != Ds.end()) {
      std::stable_sort(Mid, Ds.end(), Before);
      std::inplace_merge(Ds.begin(), Mid, Ds.end(), Before);
    }
    for (Decl *D : Ds)
      if (!addMember(D, /*Kind=*/0, /*InClass=*/false))
        return false;
    return true;
  }

  // Adapted from clang-p2996 get_begin_enumerator_decl_of and
  // get_next_enumerator_decl_of.
  bool enumerators() {
    auto *ED = dyn_cast_or_null<EnumDecl>(getReflectedTag(R));
    if (ED && !ED->getDefinition()) {
      MetaSema *Sema = Ctx.requireMetaSema();
      if (!Sema)
        return false;
      Sema->requireCompleteType(Ctx.getLoc(),
                                Ctx.getASTContext().getCanonicalTagType(ED));
    }
    if (ED)
      ED = ED->getDefinition();
    if (!ED)
      return failExpectedReflection(
          Ctx, "an enumeration type with a reachable definition", R);
    for (const EnumConstantDecl *E : ED->enumerators())
      Out.push_back(ReflectionValue::makeDeclaration(E));
    return true;
  }

  // Adapted from clang-p2996 get_ith_template_argument_of.
  bool templateArguments() {
    SmallVector<TemplateArgument, 4> TArgs;
    bool IsSpecialization =
        isSpecializationWithArgs(R) &&
        (R.isType() ? getTemplateArgumentsFromType(R.castAsType(), TArgs)
                    : getTemplateArgumentsFromDecl(R.castAsDeclaration(),
                                                   TArgs));
    if (!IsSpecialization)
      return failExpectedReflection(Ctx, "a template specialization", R);
    for (const TemplateArgument &Arg : TArgs) {
      ReflectionValue A;
      if (!reflectTemplateArgument(Ctx, Arg, A))
        return false;
      Out.push_back(A);
    }
    return true;
  }
};
} // namespace

bool meta::gatherMembers(MetaContext &Ctx, ReflectionValue R, MemberQuery Q,
                         ReflectionValue Scope, ReflectionValue Designating,
                         SmallVectorImpl<ReflectionValue> &Out) {
  Gatherer G(Ctx, R, Scope, Designating, Out);
  switch (Q) {
  case MemberQuery::Enumerators:
    return G.enumerators();
  case MemberQuery::TemplateArguments:
    return G.templateArguments();
  case MemberQuery::Parameters:
    return gatherParameters(Ctx, R, Out);
  case MemberQuery::Annotations:
    return gatherAnnotations(Ctx, R, Scope, Out);
  case MemberQuery::Members:
  case MemberQuery::Bases:
  case MemberQuery::StaticDataMembers:
  case MemberQuery::NonstaticDataMembers:
  case MemberQuery::Subobjects:
  case MemberQuery::UsingDeclared:
    break;
  }

  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  switch (Q) {
  case MemberQuery::Members:
    return G.members(*Sema, 0);
  case MemberQuery::Bases:
    return G.bases(*Sema);
  case MemberQuery::StaticDataMembers:
    return G.members(*Sema, 1);
  case MemberQuery::NonstaticDataMembers:
    return G.members(*Sema, 2);
  case MemberQuery::Subobjects:
    return G.bases(*Sema) && G.members(*Sema, 2);
  case MemberQuery::UsingDeclared:
    return G.usingDeclared(*Sema);
  case MemberQuery::Enumerators:
  case MemberQuery::TemplateArguments:
  case MemberQuery::Parameters:
  case MemberQuery::Annotations:
    break;
  }
  llvm_unreachable("handled above");
}

/// size_t __builtin_meta_members_gather(info *dst, size_t capacity, info r,
///                                      unsigned query, info scope,
///                                      info designating_class)
/// Adapted from brevzin members_gather (the count; with a non-null dst, the
/// reflections written there as well).
static bool evaluateMembersGather(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  const APValue &Dst = Args[0].getValue();
  bool HasDst = !(Dst.isLValue() && Dst.isNullPointer());
  uint64_t Capacity = Args[1].getInt().getZExtValue();
  uint64_t Query = Args[3].getInt().getZExtValue();
  if (Query > static_cast<unsigned>(MemberQuery::Last))
    return Ctx.failUnsupported();

  SmallVector<ReflectionValue, 16> Out;
  if (!gatherMembers(Ctx, Args[2].getReflection(),
                     static_cast<MemberQuery>(Query), Args[4].getReflection(),
                     Args[5].getReflection(), Out))
    return false;

  if (HasDst) {
    // <meta> passes the count the first call gave.
    if (Capacity != Out.size()) {
      Ctx.failHard(diag::note_meta_invalid_array_argument)
          << 1 << Ctx.getBuiltinName() << static_cast<unsigned>(Out.size());
      return false;
    }
    for (unsigned I = 0, N = Out.size(); I != N; ++I)
      if (!Ctx.writeElement(0, I, APValue(Out[I])))
        return false;
  }
  Result = Ctx.makeInt(Out.size());
  return true;
}

bool meta::evaluateMetaMembers(unsigned BuiltinID, MetaContext &Ctx,
                               ArrayRef<MetaArg> Args, APValue &Result,
                               bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_type_of:
    return evaluateTypeOf(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_parent_of:
    return evaluateParentOf(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_has_parent:
    return evaluateHasParent(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_dealias:
    return evaluateDealias(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_template_of:
    return evaluateTemplateOf(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_members_gather:
    return evaluateMembersGather(Ctx, Args, Result);
  default:
    Handled = false;
    return false;
  }
}
