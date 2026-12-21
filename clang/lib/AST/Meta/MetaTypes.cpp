//===--- MetaTypes.cpp - Metafunctions: Types -----------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The types, traits and layout metafunction builtins.
// Builtins: clang/include/clang/Basic/BuiltinsMetaTypes.td.
//
// The layout queries (offset_of, size_of, bit_size_of, alignment_of) and the
// type queries (is_complete_type, is_enumerable_type, is_structural_type)
// are adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp:6188-6456 (offset_of ... alignment_of),
// 4912-5029 (is_complete_type, is_enumerable_type) and 2652
// (is_structural_type): one function per metafunction there, one function
// here, on ReflectionValue instead of the fork's APValue reflections. Where
// the fork and the working draft ([meta.reflection.layout],
// [meta.reflection.queries]) disagree, this follows the draft:
//   - size_of and alignment_of are not constant for a function type, a
//     variable of reference type, a bit-field, a data member description
//     with a width, a function or an enumerator; alignment_of of a value is
//     not constant;
//   - size_of and alignment_of of a direct base class relationship are those
//     of the base class type;
//   - an opaque enumeration declaration is not enumerable;
//   - offset_of of a member or base of a class that is not complete is not
//     constant (the fork computes the layout of an incomplete class).
//
// New (the fork computes the traits in <meta> with substitute): the type
// traits and transformations, evaluated by Sema (MetaSema::evaluateTypeTrait,
// MetaSema::transformType) from two tables, rank, extent and type_order.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/MetaDirect.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/BuiltinTraits.h"
#include "clang/Basic/Builtins.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>

using namespace clang;
using namespace clang::meta;

namespace {

//===----------------------------------------------------------------------===//
// Traits and transformations
//===----------------------------------------------------------------------===//

/// Traits that Sema has no builtin for, computed here.
enum class OwnTrait : uint8_t {
  None,
  IsNullPointer,
  IsReflection,
  IsStructural
};

struct TraitEntry {
  const char *Name;
  TypeTrait Kind;
  OwnTrait Own;
};

#define SEMA_TRAIT(Name, Kind) {Name, Kind, OwnTrait::None}
#define OWN_TRAIT(Name, Own) {Name, UTT_IsVoid, OwnTrait::Own}

/// The boolean traits, in the order of enum class __type_trait in
/// clang/lib/Headers/cxx/__meta/types.h. The arity is the Sema trait's
/// (getTypeTraitArity: 1, 2, or 0 for one or more); own traits are unary.
const TraitEntry Traits[] = {
    // Primary type categories.
    SEMA_TRAIT("is_void_type", UTT_IsVoid),
    OWN_TRAIT("is_null_pointer_type", IsNullPointer),
    SEMA_TRAIT("is_integral_type", UTT_IsIntegral),
    SEMA_TRAIT("is_floating_point_type", UTT_IsFloatingPoint),
    SEMA_TRAIT("is_array_type", UTT_IsArray),
    SEMA_TRAIT("is_pointer_type", UTT_IsPointer),
    SEMA_TRAIT("is_lvalue_reference_type", UTT_IsLvalueReference),
    SEMA_TRAIT("is_rvalue_reference_type", UTT_IsRvalueReference),
    SEMA_TRAIT("is_member_object_pointer_type", UTT_IsMemberObjectPointer),
    SEMA_TRAIT("is_member_function_pointer_type", UTT_IsMemberFunctionPointer),
    SEMA_TRAIT("is_enum_type", UTT_IsEnum),
    SEMA_TRAIT("is_union_type", UTT_IsUnion),
    SEMA_TRAIT("is_class_type", UTT_IsClass),
    SEMA_TRAIT("is_function_type", UTT_IsFunction),
    OWN_TRAIT("is_reflection_type", IsReflection),
    // Composite type categories.
    SEMA_TRAIT("is_reference_type", UTT_IsReference),
    SEMA_TRAIT("is_arithmetic_type", UTT_IsArithmetic),
    SEMA_TRAIT("is_fundamental_type", UTT_IsFundamental),
    SEMA_TRAIT("is_object_type", UTT_IsObject),
    SEMA_TRAIT("is_scalar_type", UTT_IsScalar),
    SEMA_TRAIT("is_compound_type", UTT_IsCompound),
    SEMA_TRAIT("is_member_pointer_type", UTT_IsMemberPointer),
    // Type properties.
    SEMA_TRAIT("is_const_type", UTT_IsConst),
    SEMA_TRAIT("is_volatile_type", UTT_IsVolatile),
    SEMA_TRAIT("is_trivially_copyable_type", UTT_IsTriviallyCopyable),
    SEMA_TRAIT("is_standard_layout_type", UTT_IsStandardLayout),
    SEMA_TRAIT("is_empty_type", UTT_IsEmpty),
    SEMA_TRAIT("is_polymorphic_type", UTT_IsPolymorphic),
    SEMA_TRAIT("is_abstract_type", UTT_IsAbstract),
    SEMA_TRAIT("is_final_type", UTT_IsFinal),
    SEMA_TRAIT("is_aggregate_type", UTT_IsAggregate),
    OWN_TRAIT("is_structural_type", IsStructural),
    SEMA_TRAIT("is_signed_type", UTT_IsSigned),
    SEMA_TRAIT("is_unsigned_type", UTT_IsUnsigned),
    SEMA_TRAIT("is_bounded_array_type", UTT_IsBoundedArray),
    SEMA_TRAIT("is_unbounded_array_type", UTT_IsUnboundedArray),
    SEMA_TRAIT("is_scoped_enum_type", UTT_IsScopedEnum),
    SEMA_TRAIT("is_constructible_type", TT_IsConstructible),
    SEMA_TRAIT("is_trivially_constructible_type", TT_IsTriviallyConstructible),
    SEMA_TRAIT("is_nothrow_constructible_type", TT_IsNothrowConstructible),
    SEMA_TRAIT("is_assignable_type", BTT_IsAssignable),
    SEMA_TRAIT("is_trivially_assignable_type", BTT_IsTriviallyAssignable),
    SEMA_TRAIT("is_nothrow_assignable_type", BTT_IsNothrowAssignable),
    SEMA_TRAIT("is_destructible_type", UTT_IsDestructible),
    SEMA_TRAIT("is_trivially_destructible_type", UTT_IsTriviallyDestructible),
    SEMA_TRAIT("is_nothrow_destructible_type", UTT_IsNothrowDestructible),
    SEMA_TRAIT("is_implicit_lifetime_type", UTT_IsImplicitLifetime),
    SEMA_TRAIT("has_virtual_destructor", UTT_HasVirtualDestructor),
    SEMA_TRAIT("has_unique_object_representations",
               UTT_HasUniqueObjectRepresentations),
    SEMA_TRAIT("reference_constructs_from_temporary",
               BTT_ReferenceConstructsFromTemporary),
    SEMA_TRAIT("reference_converts_from_temporary",
               BTT_ReferenceConvertsFromTemporary),
    // Type relations.
    SEMA_TRAIT("is_same_type", BTT_IsSame),
    SEMA_TRAIT("is_base_of_type", BTT_IsBaseOf),
    SEMA_TRAIT("is_virtual_base_of_type", BTT_IsVirtualBaseOf),
    SEMA_TRAIT("is_convertible_type", BTT_IsConvertible),
    SEMA_TRAIT("is_nothrow_convertible_type", BTT_IsNothrowConvertible),
    SEMA_TRAIT("is_layout_compatible_type", BTT_IsLayoutCompatible),
    SEMA_TRAIT("is_pointer_interconvertible_base_of_type",
               BTT_IsPointerInterconvertibleBaseOf),
};

#undef SEMA_TRAIT
#undef OWN_TRAIT

/// Transformations that Sema has no UnaryTransformType for, computed here.
enum class OwnTransform : uint8_t { None, AddConst, AddVolatile, AddCV };

struct TransformEntry {
  const char *Name;
  UnaryTransformType::UTTKind Kind;
  OwnTransform Own;
};

#define SEMA_TRANSFORM(Name, Kind)                                             \
  {Name, UnaryTransformType::Kind, OwnTransform::None}
#define OWN_TRANSFORM(Name, Own)                                               \
  {Name, UnaryTransformType::RemoveCV, OwnTransform::Own}

/// The transformations, in the order of enum class __type_transform in
/// clang/lib/Headers/cxx/__meta/types.h.
const TransformEntry Transforms[] = {
    SEMA_TRANSFORM("remove_const", RemoveConst),
    SEMA_TRANSFORM("remove_volatile", RemoveVolatile),
    SEMA_TRANSFORM("remove_cv", RemoveCV),
    OWN_TRANSFORM("add_const", AddConst),
    OWN_TRANSFORM("add_volatile", AddVolatile),
    OWN_TRANSFORM("add_cv", AddCV),
    SEMA_TRANSFORM("remove_reference", RemoveReference),
    SEMA_TRANSFORM("add_lvalue_reference", AddLvalueReference),
    SEMA_TRANSFORM("add_rvalue_reference", AddRvalueReference),
    SEMA_TRANSFORM("make_signed", MakeSigned),
    SEMA_TRANSFORM("make_unsigned", MakeUnsigned),
    SEMA_TRANSFORM("remove_extent", RemoveExtent),
    SEMA_TRANSFORM("remove_all_extents", RemoveAllExtents),
    SEMA_TRANSFORM("remove_pointer", RemovePointer),
    SEMA_TRANSFORM("add_pointer", AddPointer),
    SEMA_TRANSFORM("remove_cvref", RemoveCVRef),
    SEMA_TRANSFORM("decay", Decay),
    SEMA_TRANSFORM("underlying_type", EnumUnderlyingType),
};

#undef SEMA_TRANSFORM
#undef OWN_TRANSFORM

/// The type \p R represents (a type or a type alias), or fails the
/// evaluation.
bool getType(MetaContext &Ctx, ReflectionValue R, QualType &T) {
  if (!R.isType())
    return failExpectedReflection(Ctx, "a type", R);
  T = R.castAsType();
  return true;
}

/// "'T1', 'T2'" for the note of a trait that cannot be applied.
std::string describeTypes(const ASTContext &C, ArrayRef<QualType> Types) {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  for (size_t I = 0; I != Types.size(); ++I)
    OS << (I ? ", '" : "'") << Types[I].getAsString(C.getPrintingPolicy())
       << "'";
  return Out;
}

bool failNotApplicable(MetaContext &Ctx, StringRef Name,
                       ArrayRef<QualType> Types) {
  Ctx.fail(diag::note_meta_type_trait_not_applicable)
      << Name << describeTypes(Ctx.getASTContext(), Types);
  return false;
}

bool evaluateOwnTrait(MetaContext &Ctx, OwnTrait Own, QualType T, bool &Value) {
  switch (Own) {
  case OwnTrait::IsNullPointer:
    Value = T->isNullPtrType();
    return true;
  case OwnTrait::IsReflection:
    Value = T->isMetaInfoType();
    return true;
  case OwnTrait::IsStructural: {
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema)
      return false;
    // A class template specialization is instantiated if it can be; an
    // incomplete class is not structural.
    Value = Sema->requireCompleteType(Ctx.getLoc(), T) &&
            Sema->isStructuralType(Ctx.getLoc(), T);
    return true;
  }
  case OwnTrait::None:
    break;
  }
  llvm_unreachable("not an own trait");
}

/// __builtin_meta_type_trait(kind, types, count).
/// Whether the trait \p Entry asks about the type itself (its properties,
/// what it can be constructed or converted from), so that a placeholder type
/// has no answer; the categories, cv and
/// is_same_type are answered for a placeholder as for any type.
bool needsConcreteType(const TraitEntry &Entry) {
  if (Entry.Own != OwnTrait::None)
    return Entry.Own == OwnTrait::IsStructural;
  switch (Entry.Kind) {
  case UTT_IsTriviallyCopyable:
  case UTT_IsStandardLayout:
  case UTT_IsEmpty:
  case UTT_IsPolymorphic:
  case UTT_IsAbstract:
  case UTT_IsFinal:
  case UTT_IsAggregate:
  case TT_IsConstructible:
  case TT_IsTriviallyConstructible:
  case TT_IsNothrowConstructible:
  case BTT_IsAssignable:
  case BTT_IsTriviallyAssignable:
  case BTT_IsNothrowAssignable:
  case UTT_IsDestructible:
  case UTT_IsTriviallyDestructible:
  case UTT_IsNothrowDestructible:
  case UTT_IsImplicitLifetime:
  case UTT_HasVirtualDestructor:
  case UTT_HasUniqueObjectRepresentations:
  case BTT_ReferenceConstructsFromTemporary:
  case BTT_ReferenceConvertsFromTemporary:
  case BTT_IsBaseOf:
  case BTT_IsVirtualBaseOf:
  case BTT_IsConvertible:
  case BTT_IsNothrowConvertible:
  case BTT_IsLayoutCompatible:
  case BTT_IsPointerInterconvertibleBaseOf:
    return true;
  default:
    return false;
  }
}

/// Reads the \p Count reflections of types of argument 1 into \p Types;
/// false after failing.
bool readTraitTypes(MetaContext &Ctx, uint64_t Count,
                    SmallVectorImpl<QualType> &Types) {
  SmallVector<APValue, 4> Elements;
  if (!Ctx.readArray(1, Count, Elements))
    return false;
  for (const APValue &E : Elements) {
    QualType T;
    if (!getType(Ctx, E.getReflection(), T))
      return false;
    Types.push_back(T);
  }
  return true;
}

bool evaluateTypeTrait(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                       APValue &Result) {
  uint64_t Kind = Args[0].getInt().getZExtValue();
  // <meta> passes the kinds of its own table, with their arity; a direct
  // call of the builtin may pass anything.
  if (Kind >= std::size(Traits)) {
    Ctx.fail(diag::note_meta_invalid_kind_argument)
        << 1 << Ctx.getBuiltinName() << 0;
    return false;
  }
  const TraitEntry &Entry = Traits[Kind];

  uint64_t Count = Args[2].getInt().getZExtValue();
  unsigned Arity =
      Entry.Own == OwnTrait::None ? getTypeTraitArity(Entry.Kind) : 1;
  if (Arity ? Count != Arity : Count == 0) {
    Ctx.fail(diag::note_meta_invalid_type_count_argument)
        << 3 << Ctx.getBuiltinName() << static_cast<unsigned>(Count)
        << (Arity == 0) << (Arity ? Arity : 1);
    return false;
  }

  SmallVector<QualType, 4> Types;
  if (!readTraitTypes(Ctx, Count, Types))
    return false;
  if (needsConcreteType(Entry))
    for (QualType T : Types)
      if (getPlaceholderType(T.getNonReferenceType()))
        return failNotApplicable(Ctx, Entry.Name, Types);

  bool Value = false;
  if (Entry.Own != OwnTrait::None) {
    if (!evaluateOwnTrait(Ctx, Entry.Own, Types[0], Value))
      return false;
  } else {
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema)
      return false;
    std::optional<bool> V =
        Sema->evaluateTypeTrait(Entry.Kind, Types, Ctx.getLoc());
    if (!V)
      return failNotApplicable(Ctx, Entry.Name, Types);
    Value = *V;
  }
  Result = Ctx.makeBool(Value);
  return true;
}

/// __builtin_meta_type_transform(kind, type).
bool evaluateTypeTransform(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                           APValue &Result) {
  uint64_t Kind = Args[0].getInt().getZExtValue();
  if (Kind >= std::size(Transforms)) {
    Ctx.fail(diag::note_meta_invalid_kind_argument)
        << 1 << Ctx.getBuiltinName() << 1;
    return false;
  }
  const TransformEntry &Entry = Transforms[Kind];

  QualType T;
  if (!getType(Ctx, Args[1].getReflection(), T))
    return false;

  QualType R;
  if (Entry.Own != OwnTransform::None) {
    // [meta.trans.cv]: no effect on references and function types.
    R = T;
    if (!T->isReferenceType() && !T->isFunctionType()) {
      if (Entry.Own != OwnTransform::AddVolatile)
        R = R.withConst();
      if (Entry.Own != OwnTransform::AddConst)
        R = R.withVolatile();
    }
  } else {
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema)
      return false;
    R = Sema->transformType(Entry.Kind, T, Ctx.getLoc());
    if (R.isNull())
      return failNotApplicable(Ctx, Entry.Name, T);
    if (const auto *UT = dyn_cast<UnaryTransformType>(R.getTypePtr()))
      R = UT->getUnderlyingType().withFastQualifiers(
          R.getLocalFastQualifiers());
  }
  // The type, not an alias of it (as dealias).
  R = desugarType(R, /*UnwrapAliases=*/true, /*DropCV=*/false,
                  /*DropRefs=*/false);
  Result = APValue(ReflectionValue::makeType(R));
  return true;
}

/// __builtin_meta_rank(type) ([meta.unary.prop.query]).
bool evaluateRank(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result) {
  QualType T;
  if (!getType(Ctx, Args[0].getReflection(), T))
    return false;
  const ASTContext &C = Ctx.getASTContext();
  uint64_t Rank = 0;
  while (const ArrayType *AT = C.getAsArrayType(T)) {
    ++Rank;
    T = AT->getElementType();
  }
  Result = Ctx.makeInt(Rank);
  return true;
}

/// __builtin_meta_extent(type, i) ([meta.unary.prop.query]).
bool evaluateExtent(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result) {
  QualType T;
  if (!getType(Ctx, Args[0].getReflection(), T))
    return false;
  uint64_t Dim = Args[1].getInt().getZExtValue();
  const ASTContext &C = Ctx.getASTContext();
  uint64_t Extent = 0;
  for (uint64_t I = 0;; ++I) {
    const ArrayType *AT = C.getAsArrayType(T);
    if (!AT)
      break;
    if (I == Dim) {
      if (const auto *CAT = dyn_cast<ConstantArrayType>(AT))
        Extent = CAT->getZExtSize();
      break;
    }
    T = AT->getElementType();
  }
  Result = Ctx.makeInt(Extent);
  return true;
}

/// __builtin_meta_type_order(t1, t2): -1, 0 or 1. Copied from the evaluation
/// of __builtin_type_order (EvaluateTypeOrder in
/// clang/lib/Sema/SemaTypeTraits.cpp): the order of the mangled names.
bool evaluateTypeOrder(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                       APValue &Result) {
  QualType L, R;
  if (!getType(Ctx, Args[0].getReflection(), L) ||
      !getType(Ctx, Args[1].getReflection(), R))
    return false;
  ASTContext &C = Ctx.getASTContext();
  int Order = 0;
  if (!C.hasSameType(L, R)) {
    std::unique_ptr<MangleContext> MC(C.createMangleContext());
    SmallString<64> LName, RName;
    llvm::raw_svector_ostream LOut(LName), ROut(RName);
    MC->mangleCanonicalTypeName(L, LOut);
    MC->mangleCanonicalTypeName(R, ROut);
    int Cmp = LName.compare(RName);
    Order = Cmp < 0 ? -1 : Cmp > 0 ? 1 : 0;
  }
  Result = Ctx.makeInt(
      llvm::APSInt::get(Order).extOrTrunc(C.getIntWidth(Ctx.getResultType())));
  return true;
}

//===----------------------------------------------------------------------===//
// Type queries
//===----------------------------------------------------------------------===//

/// __builtin_meta_is_complete_type(r): false if r is not a type.
bool evaluateIsCompleteType(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                            APValue &Result) {
  ReflectionValue R = Args[0].getReflection();
  if (!R.isType()) {
    Result = Ctx.makeBool(false);
    return true;
  }
  QualType T = R.castAsType();
  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  // Through aliases, so that a specialization named by an alias is
  // instantiated (clang-p2996).
  T = desugarType(T, /*UnwrapAliases=*/true, /*DropCV=*/false,
                  /*DropRefs=*/false);
  // A placeholder type is not complete.
  Result = Ctx.makeBool(!getPlaceholderType(T) &&
                        Sema->requireCompleteType(Ctx.getLoc(), T));
  return true;
}

/// __builtin_meta_is_placeholder(r), __builtin_meta_is_decltype_auto(r):
/// whether r is a placeholder type, cv ignored; whether it is
/// decltype(auto). False if r is not a type.
bool evaluateIsPlaceholder(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                           APValue &Result, bool DecltypeAuto) {
  ReflectionValue R = Args[0].getReflection();
  const DeducedType *DT =
      R.isType() ? getPlaceholderType(R.castAsType()) : nullptr;
  bool Value = DT != nullptr;
  if (DecltypeAuto) {
    const auto *AT = dyn_cast_or_null<AutoType>(DT);
    Value = AT && AT->isDecltypeAuto();
  }
  Result = Ctx.makeBool(Value);
  return true;
}

/// __builtin_meta_is_enumerable_type(r): a class type that is complete and
/// not being defined, or an enumeration type with a reachable definition
/// whose enum-specifier does not contain the point of evaluation; false
/// otherwise (also if r is not a type).
bool evaluateIsEnumerableType(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  ReflectionValue R = Args[0].getReflection();
  if (!R.isType()) {
    Result = Ctx.makeBool(false);
    return true;
  }
  QualType T = R.castAsType();
  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  T = desugarType(T, /*UnwrapAliases=*/true, /*DropCV=*/false,
                  /*DropRefs=*/false);
  bool Value = false;
  if (const auto *ED = T->getAsEnumDecl()) {
    Sema->requireCompleteType(Ctx.getLoc(), T);
    const EnumDecl *Def = ED->getDefinition();
    Value = Def && !Def->isBeingDefined();
  } else if (const auto *RD = T->getAsRecordDecl()) {
    Value = Sema->requireCompleteType(Ctx.getLoc(), T) &&
            !RD->getDefinition()->isBeingDefined();
  }
  Result = Ctx.makeBool(Value);
  return true;
}

//===----------------------------------------------------------------------===//
// Layout
//===----------------------------------------------------------------------===//

/// Indices of metafn_cannot_query_property.
enum PropertyIndex { PropSize = 3, PropAlignment = 4 };

/// The type whose size or alignment a type reflection asks for: for a
/// reference type, a pointer to the referenced type
/// ([meta.reflection.layout]: size_of(add_pointer(r))). Fails for an
/// incomplete type (instantiating a specialization first) and for a function
/// type.
bool getCompleteObjectType(MetaContext &Ctx, QualType T, PropertyIndex Prop,
                           QualType &Out) {
  if (const auto *RT = T->getAs<ReferenceType>()) {
    Out = Ctx.getASTContext().getPointerType(RT->getPointeeType());
    return true;
  }
  if (T->isFunctionType()) {
    Ctx.fail(diag::metafn_cannot_query_property)
        << static_cast<int>(Prop) << "a function type";
    return false;
  }
  if (getPlaceholderType(T)) {
    Ctx.fail(diag::metafn_cannot_query_property)
        << static_cast<int>(Prop) << "a placeholder type";
    return false;
  }
  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  if (!Sema->requireCompleteType(Ctx.getLoc(), T)) {
    // "cannot introspect the {alignment|size} of an incomplete type".
    Ctx.fail(diag::metafn_cannot_introspect_type)
        << (Prop == PropSize ? 4 : 3) << 0;
    return false;
  }
  Out = T;
  return true;
}

/// The size or alignment query is not constant for \p R.
bool failProperty(MetaContext &Ctx, PropertyIndex Prop, ReflectionValue R) {
  Ctx.fail(diag::metafn_cannot_query_property)
      << static_cast<int>(Prop) << describeReflection(R);
  return false;
}

bool failBitField(MetaContext &Ctx, PropertyIndex Prop) {
  Ctx.fail(diag::metafn_cannot_query_property)
      << static_cast<int>(Prop) << "a bit-field";
  return false;
}

/// The variable or non-static data member of a reflection whose size or
/// alignment is asked for (not a reference variable, not a bit-field unless
/// \p AllowBitField), or fails.
bool getSizedDecl(MetaContext &Ctx, ReflectionValue R, PropertyIndex Prop,
                  bool AllowBitField, const ValueDecl *&Out) {
  const ValueDecl *D = R.castAsDeclaration();
  if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (VD->getType()->isReferenceType()) {
      Ctx.fail(diag::metafn_cannot_query_property)
          << static_cast<int>(Prop) << "a variable of reference type";
      return false;
    }
  } else if (const auto *FD = dyn_cast<FieldDecl>(D)) {
    if (FD->isBitField() && !AllowBitField)
      return failBitField(Ctx, Prop);
  } else {
    return failProperty(Ctx, Prop, R);
  }
  Out = D;
  return true;
}

/// The size in bytes of what \p R represents ([meta.reflection.layout]
/// size_of); for a bit-field (only with \p AllowBitField) its width in bits
/// is stored in \p BitWidth instead.
bool getSizeOf(MetaContext &Ctx, ReflectionValue R, bool AllowBitField,
               uint64_t &Size, std::optional<uint64_t> &BitWidth) {
  const ASTContext &C = Ctx.getASTContext();
  QualType T;
  switch (R.getKind()) {
  case ReflectionKind::Type:
    if (!getCompleteObjectType(Ctx, R.castAsType(), PropSize, T))
      return false;
    break;
  case ReflectionKind::Declaration: {
    const ValueDecl *D;
    if (!getSizedDecl(Ctx, R, PropSize, AllowBitField, D))
      return false;
    if (const auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isBitField()) {
      BitWidth = FD->getBitWidthValue();
      return true;
    }
    if (!getCompleteObjectType(Ctx, D->getType(), PropSize, T))
      return false;
    break;
  }
  case ReflectionKind::Value:
  case ReflectionKind::Object:
    T = R.castAsConstant()->getType();
    break;
  case ReflectionKind::BaseSpecifier:
    T = R.castAsBaseSpecifier()->getBaseSpecifier()->getType();
    break;
  case ReflectionKind::DataMemberSpec: {
    const DataMemberSpecInfo &Info = R.castAsDataMemberSpec()->getInfo();
    if (Info.BitWidth) {
      if (!AllowBitField)
        return failBitField(Ctx, PropSize);
      BitWidth = *Info.BitWidth;
      return true;
    }
    if (!getCompleteObjectType(Ctx, Info.Type, PropSize, T))
      return false;
    break;
  }
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    return failProperty(Ctx, PropSize, R);
  }
  Size = C.getTypeSizeInChars(T).getQuantity();
  return true;
}

/// __builtin_meta_size_of(r).
bool evaluateSizeOf(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result) {
  uint64_t Size = 0;
  std::optional<uint64_t> BitWidth;
  if (!getSizeOf(Ctx, Args[0].getReflection(), /*AllowBitField=*/false, Size,
                 BitWidth))
    return false;
  Result = Ctx.makeInt(Size);
  return true;
}

/// __builtin_meta_bit_size_of(r): the width of a bit-field, else CHAR_BIT
/// times the size.
bool evaluateBitSizeOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                       APValue &Result) {
  uint64_t Size = 0;
  std::optional<uint64_t> BitWidth;
  if (!getSizeOf(Ctx, Args[0].getReflection(), /*AllowBitField=*/true, Size,
                 BitWidth))
    return false;
  Result = Ctx.makeInt(BitWidth ? *BitWidth
                                : Size * Ctx.getASTContext().getCharWidth());
  return true;
}

/// The alignment of the object \p RC: of its variable if it is a complete
/// variable, else of its type.
uint64_t objectAlignment(const ASTContext &C, const ReflectedConstant *RC) {
  const APValue &LV = RC->getValue();
  if (const auto *VD = LV.getLValueBase().dyn_cast<const ValueDecl *>();
      VD && LV.hasLValuePath() && LV.getLValuePath().empty() &&
      !LV.isLValueOnePastTheEnd())
    return C.getDeclAlign(VD).getQuantity();
  return C.getTypeAlignInChars(RC->getType()).getQuantity();
}

/// __builtin_meta_alignment_of(r).
bool evaluateAlignmentOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                         APValue &Result) {
  ReflectionValue R = Args[0].getReflection();
  const ASTContext &C = Ctx.getASTContext();
  QualType T;
  switch (R.getKind()) {
  case ReflectionKind::Type:
    if (!getCompleteObjectType(Ctx, R.castAsType(), PropAlignment, T))
      return false;
    break;
  case ReflectionKind::Declaration: {
    // The alignment of the variable, or of the member subobject.
    const ValueDecl *D;
    if (!getSizedDecl(Ctx, R, PropAlignment, /*AllowBitField=*/false, D))
      return false;
    Result = Ctx.makeInt(C.getDeclAlign(D).getQuantity());
    return true;
  }
  case ReflectionKind::Object:
    Result = Ctx.makeInt(objectAlignment(C, R.castAsConstant()));
    return true;
  case ReflectionKind::BaseSpecifier:
    T = R.castAsBaseSpecifier()->getBaseSpecifier()->getType();
    break;
  case ReflectionKind::DataMemberSpec: {
    const DataMemberSpecInfo &Info = R.castAsDataMemberSpec()->getInfo();
    if (Info.BitWidth)
      return failBitField(Ctx, PropAlignment);
    if (Info.Alignment) {
      Result = Ctx.makeInt(*Info.Alignment);
      return true;
    }
    if (!getCompleteObjectType(Ctx, Info.Type, PropAlignment, T))
      return false;
    break;
  }
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    return failProperty(Ctx, PropAlignment, R);
  }
  Result = Ctx.makeInt(C.getTypeAlignInChars(T).getQuantity());
  return true;
}

/// The offset in bits of the subobject of a non-static data member, unnamed
/// bit-field or direct base class relationship from the beginning of a
/// complete object of its class.
bool getBitOffsetOf(MetaContext &Ctx, ReflectionValue R, uint64_t &Offset) {
  const ASTContext &C = Ctx.getASTContext();
  const RecordDecl *Parent = nullptr;
  const FieldDecl *FD = nullptr;
  const ReflectedBaseSpecifier *Base = nullptr;
  if (R.isDeclaration() && (FD = dyn_cast<FieldDecl>(R.castAsDeclaration())))
    Parent = FD->getParent();
  else if (R.isBaseSpecifier() && (Base = R.castAsBaseSpecifier()))
    Parent = Base->getDerived();
  else
    return failExpectedReflection(
        Ctx,
        "a non-static data member, unnamed bit-field or direct base class "
        "relationship",
        R);

  if (!Parent->isCompleteDefinition() || Parent->isBeingDefined() ||
      Parent->isInvalidDecl()) {
    // "cannot introspect the members of an incomplete type".
    Ctx.fail(diag::metafn_cannot_introspect_type) << 1 << 0;
    return false;
  }
  if (FD) {
    // A member that discard() removed from the layout (spec 11.5).
    if (!Parent->containsDecl(const_cast<FieldDecl *>(FD))) {
      return failExpectedReflection(
          Ctx,
          "a non-static data member its class has, not one discard() "
          "removed",
          R);
    }
    Offset = getBitOffsetOfField(C, FD);
    return true;
  }
  const CXXBaseSpecifier *BS = Base->getBaseSpecifier();
  if (BS->isVirtual() && Base->getDerived()->isAbstract()) {
    Ctx.fail(diag::metafn_offset_virtual_base_of_abstract);
    return false;
  }
  Offset = getOffsetOfBase(C, Base->getDerived(), BS).getQuantity() *
           C.getCharWidth();
  return true;
}

/// __builtin_meta_offset_of(r) and __builtin_meta_bit_offset_of(r): the
/// bytes and the remaining bits of offset_of(r).
bool evaluateOffsetOf(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result,
                      bool Bits) {
  uint64_t Offset = 0;
  if (!getBitOffsetOf(Ctx, Args[0].getReflection(), Offset))
    return false;
  uint64_t CharWidth = Ctx.getASTContext().getCharWidth();
  Result = Ctx.makeInt(Bits ? Offset % CharWidth : Offset / CharWidth);
  return true;
}

} // namespace

bool meta::evaluateMetaTypes(unsigned BuiltinID, MetaContext &Ctx,
                             ArrayRef<MetaArg> Args, APValue &Result,
                             bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_type_trait:
    return evaluateTypeTrait(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_type_transform:
    return evaluateTypeTransform(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_rank:
    return evaluateRank(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_extent:
    return evaluateExtent(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_type_order:
    return evaluateTypeOrder(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_is_complete_type:
    return evaluateIsCompleteType(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_is_enumerable_type:
    return evaluateIsEnumerableType(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_is_placeholder:
    return evaluateIsPlaceholder(Ctx, Args, Result, /*DecltypeAuto=*/false);
  case Builtin::BI__builtin_meta_is_decltype_auto:
    return evaluateIsPlaceholder(Ctx, Args, Result, /*DecltypeAuto=*/true);
  case Builtin::BI__builtin_meta_offset_of:
    return evaluateOffsetOf(Ctx, Args, Result, /*Bits=*/false);
  case Builtin::BI__builtin_meta_bit_offset_of:
    return evaluateOffsetOf(Ctx, Args, Result, /*Bits=*/true);
  case Builtin::BI__builtin_meta_size_of:
    return evaluateSizeOf(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_alignment_of:
    return evaluateAlignmentOf(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_bit_size_of:
    return evaluateBitSizeOf(Ctx, Args, Result);
  default:
    Handled = false;
    return false;
  }
}

//===----------------------------------------------------------------------===//
// The kinds by name (clang/AST/MetaDirect.h: the native queries)
//===----------------------------------------------------------------------===//

std::optional<unsigned> meta::typeTraitKind(StringRef Name) {
  for (unsigned I = 0; I != std::size(Traits); ++I)
    if (Name == Traits[I].Name)
      return I;
  return std::nullopt;
}

std::optional<unsigned> meta::typeTransformKind(StringRef Name) {
  for (unsigned I = 0; I != std::size(Transforms); ++I)
    if (Name == Transforms[I].Name)
      return I;
  return std::nullopt;
}
