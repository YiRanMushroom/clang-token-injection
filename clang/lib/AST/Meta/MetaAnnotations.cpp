//===--- MetaAnnotations.cpp - Metafunctions: Annotations -----------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The annotations (P3394) metafunction builtins (R7), for both constant
// evaluators. Builtins: clang/include/clang/Basic/BuiltinsMetaAnnotations.td.
//
// annotations_of and annotations_of_with_type are query 8 of the native gather
// (meta::MemberQuery::Annotations, MetaMembers.cpp): gatherAnnotations below.
// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp:6713-6795 (get_ith_annotation_of,
// is_annotation); the order and the set of declarations follow the working
// draft ([meta.reflection.annotation]) instead of the fork, which lists the
// most recent declaration first.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"
#include "llvm/ADT/STLExtras.h"

using namespace clang;
using namespace clang::meta;

namespace {
/// Collects the annotations of declarations, optionally only those of one
/// type.
class AnnotationCollector {
  ASTContext &C;
  /// annotations_of_with_type: the type (without cv); null for annotations_of.
  QualType Filter;
  SmallVectorImpl<ReflectionValue> &Out;

  /// The annotation \p A, written at \p Ordinal on \p Owner (or on its
  /// \p BaseIndex-th base-specifier).
  void add(const CXX26AnnotationAttr *A, const Decl *Owner, unsigned BaseIndex,
           unsigned Ordinal) {
    if (A->isInherited() || A->isRemoved() || A->getArg()->isValueDependent())
      return;
    if (!Filter.isNull() &&
        !C.hasSameUnqualifiedType(A->getArg()->getType(), Filter))
      return;
    Out.push_back(ReflectionValue::makeAnnotation(
        ReflectedAnnotation::get(C, Owner, BaseIndex, Ordinal)));
  }

public:
  AnnotationCollector(ASTContext &C, QualType Filter,
                      SmallVectorImpl<ReflectionValue> &Out)
      : C(C), Filter(Filter), Out(Out) {}

  /// The annotations written on the declaration \p D itself, in source order.
  /// Copies inherited from an earlier declaration are not annotations of
  /// \p D; uninstantiated (dependent) annotations have no value yet.
  void addOwn(const Decl *D) {
    unsigned Ordinal = 0;
    for (const auto *A : D->specific_attrs<CXX26AnnotationAttr>())
      add(A, D, ReflectedAnnotation::NoBase, Ordinal++);
  }

  /// The annotations of the \p Index-th base-specifier of \p Derived, in
  /// source order.
  void addBase(const CXXRecordDecl *Derived, unsigned Index) {
    Derived = Derived->getDefinition();
    unsigned Ordinal = 0;
    for (const Attr *A : (Derived->bases_begin() + Index)->attrs())
      if (const auto *Annot = dyn_cast<CXX26AnnotationAttr>(A))
        add(Annot, Derived, Index, Ordinal++);
  }

  /// The annotations of every declaration of the entity \p D declares, the
  /// first declaration first.
  void addRedecls(const Decl *D) {
    SmallVector<const Decl *, 4> Decls;
    for (const Decl *R = D->getMostRecentDecl(); R; R = R->getPreviousDecl())
      Decls.push_back(R);
    for (const Decl *R : llvm::reverse(Decls))
      addOwn(R);
  }

  /// The annotations of the function parameter \p PVD: those of its
  /// declaration in each declaration of its function.
  void addParameter(const ParmVarDecl *PVD) {
    const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
    if (!FD) {
      addOwn(PVD);
      return;
    }
    unsigned Index = PVD->getFunctionScopeIndex();
    SmallVector<const FunctionDecl *, 4> Decls;
    for (const FunctionDecl *R = FD->getMostRecentDecl(); R;
         R = R->getPreviousDecl())
      Decls.push_back(R);
    for (const FunctionDecl *R : llvm::reverse(Decls))
      if (Index < R->getNumParams())
        addOwn(R->getParamDecl(Index));
  }
};
} // namespace

static constexpr const char *AnnotatableEntity =
    "a type, type alias, variable, function, function parameter, namespace, "
    "enumerator, direct base class relationship, or non-static data member";

/// The type annotations_of_with_type filters by (\p Type, null for
/// annotations_of): a complete type, compared without cv (the type of an
/// annotation is that of its value, without const).
static bool annotationFilter(MetaContext &Ctx, ReflectionValue Type,
                             QualType &Filter) {
  if (Type.isNull())
    return true;
  if (!Type.isType())
    return failExpectedReflection(Ctx, "a type or type alias", Type);
  Filter = Type.castAsType();
  MetaSema *Sema = Ctx.getMetaSema();
  bool Complete = Sema ? Sema->requireCompleteType(Ctx.getLoc(), Filter)
                       : !Filter->isIncompleteType();
  if (!Complete)
    return failExpectedReflection(Ctx, "a complete type", Type);
  Filter = Ctx.getASTContext().getCanonicalType(Filter).getUnqualifiedType();
  return true;
}

bool meta::gatherAnnotations(MetaContext &Ctx, ReflectionValue R,
                             ReflectionValue Type,
                             SmallVectorImpl<ReflectionValue> &Out) {
  ASTContext &C = Ctx.getASTContext();
  MetaSema *Sema = Ctx.getMetaSema();

  QualType Filter;
  if (!annotationFilter(Ctx, Type, Filter))
    return false;

  AnnotationCollector Collect(C, Filter, Out);
  switch (R.getKind()) {
  case ReflectionKind::Type: {
    QualType T = R.castAsType();
    // A type alias, a class or an enumeration: the annotations of each of its
    // declarations; other types have none. A class template specialization
    // gets its annotations when it is instantiated.
    NamedDecl *D = findTypeDecl(T);
    if (!D)
      return true;
    if (isa<TagDecl>(D) && Sema)
      Sema->requireCompleteType(Ctx.getLoc(), T);
    Collect.addRedecls(D);
    return true;
  }
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (const auto *PVD = dyn_cast<ParmVarDecl>(D)) {
      // A parameter variable (^^p in the body, variable_of): the annotations
      // of that declaration only.
      Collect.addOwn(PVD);
      return true;
    }
    if (isa<VarDecl, FunctionDecl, EnumConstantDecl, FieldDecl>(D)) {
      Collect.addRedecls(D);
      return true;
    }
    return failExpectedReflection(Ctx, AnnotatableEntity, R);
  }
  case ReflectionKind::Parameter:
    Collect.addParameter(R.castAsParameter());
    return true;
  case ReflectionKind::Namespace:
    // The annotations of each namespace-definition (reopenings included); the
    // global namespace has none.
    if (!isa<TranslationUnitDecl>(R.castAsNamespace()))
      Collect.addRedecls(R.castAsNamespace());
    return true;
  case ReflectionKind::BaseSpecifier:
    // A direct base class relationship: the annotations of its
    // base-specifier.
    Collect.addBase(R.castAsBaseSpecifier()->getDerived(),
                    R.castAsBaseSpecifier()->getIndex());
    return true;
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
    break;
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    // Members of a namespace or class that are not annotatable: none (a
    // walk over members_of needs no filter).
    return true;
  }
  return failExpectedReflection(Ctx, AnnotatableEntity, R);
}

bool meta::annotationConstant(MetaContext &Ctx, ReflectionValue R,
                              ReflectionValue &Result) {
  const auto *A = cast<CXX26AnnotationAttr>(R.castAsAnnotation());
  QualType T = A->getArg()->getType().getUnqualifiedType();
  // The underlying constant was computed by reflect_constant semantics when
  // the annotation was built (Sema): reflect it as reflect_constant does (a
  // value, or the template parameter object of a class type).
  return reflectConstant(Ctx, T, A->getValue(), Result);
}

bool meta::evaluateMetaAnnotations(unsigned BuiltinID, MetaContext &Ctx,
                                   ArrayRef<MetaArg> Args, APValue &Result,
                                   bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_annotation:
    Handled = true;
    Result = Ctx.makeBool(Args[0].getReflection().isAnnotation());
    return true;
  default:
    return false;
  }
}
