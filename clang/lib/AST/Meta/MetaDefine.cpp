//===--- MetaDefine.cpp - Metafunctions: Define ---------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The data member description, define_aggregate and P3491 metafunction
// builtins (R5): data_member_spec, define_aggregate
// ([meta.reflection.define.aggregate]), reflect_constant_array (the core of
// reflect_constant_array, reflect_constant_string and define_static_*,
// [meta.define.static]) and is_string_literal ([meta.string.literal]).
// Builtins: clang/include/clang/Basic/BuiltinsMetaDefine.td.
//
// Origins: data_member_spec and define_aggregate are adapted from
// bloomberg/clang-p2996, branch p2996, commit 562409c7942
// (clang/lib/AST/ExprConstantMeta.cpp:5759-5888 data_member_spec, 6104-6188
// define_aggregate). Changes:
// - the checks of data_member_options that the fork's <meta> makes
//   (libcxx/include/meta:2422-2500) are made here, as P2996R13 specifies them:
//   an unnamed member must be a bit-field (the fork invents "__N" names), an
//   unnamed bit-field cannot be cv-qualified, keywords are not names;
// - define_aggregate rejects type aliases, cv-qualified types and classes
//   being defined, accepts several members named '_', requires complete
//   member types, and checks the injection rule ([expr.const]: no class or
//   function scope encloses exactly one of the consteval block and the class)
//   before it defines the class, not afterwards;
// - errors go through MetaContext::fail (std::meta::exception where C++26
//   exceptions are available); a call outside a consteval block, and the
//   injection rule, fail hard (the program is ill-formed).
// reflect_constant_array and is_string_literal are new: the fork builds the
// arrays of define_static_* as variable template specializations in <meta>;
// P3491 specifies template parameter objects of array type.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/SemaProxy.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/IdentifierTable.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/UnicodeCharRanges.h"

using namespace clang;
using namespace clang::meta;

namespace clang {
// The identifier character tables of the lexer (clang/lib/Lex/UnicodeCharSets.h).
extern const llvm::sys::UnicodeCharSet::CharRanges GeneratedXIDStartRanges;
extern const llvm::sys::UnicodeCharSet::CharRanges GeneratedXIDContinueRanges;
} // namespace clang

//===----------------------------------------------------------------------===//
// data_member_spec
//===----------------------------------------------------------------------===//

/// Whether the UTF-8 text \p Name is an identifier ([lex.name]): a nondigit
/// or XID_Start character, then nondigits, digits and XID_Continue characters.
static bool isIdentifier(StringRef Name) {
  static const llvm::sys::UnicodeCharSet XIDStart(GeneratedXIDStartRanges);
  static const llvm::sys::UnicodeCharSet XIDContinue(
      GeneratedXIDContinueRanges);
  if (Name.empty())
    return false;
  const auto *Cur = reinterpret_cast<const llvm::UTF8 *>(Name.begin());
  const auto *End = reinterpret_cast<const llvm::UTF8 *>(Name.end());
  bool First = true;
  while (Cur != End) {
    llvm::UTF32 CP;
    if (*Cur < 0x80) {
      CP = *Cur++;
      bool Ok = (CP >= 'a' && CP <= 'z') || (CP >= 'A' && CP <= 'Z') ||
                CP == '_' || (!First && CP >= '0' && CP <= '9');
      if (!Ok)
        return false;
    } else {
      if (llvm::convertUTF8Sequence(&Cur, End, &CP, llvm::strictConversion) !=
          llvm::conversionOK)
        return false;
      // XID_Continue does not repeat the characters of XID_Start.
      if (!XIDStart.contains(CP) && (First || !XIDContinue.contains(CP)))
        return false;
    }
    First = false;
  }
  return true;
}

enum DataMemberSpecProblem {
  DMS_NoNameNoWidth,
  DMS_BitFieldType,
  DMS_BitFieldAlignment,
  DMS_BitFieldNoUniqueAddress,
  DMS_NegativeWidth,
  DMS_NamedZeroWidth,
  DMS_UnnamedCV,
  DMS_AlignmentNotPowerOf2,
  DMS_AlignmentTooSmall,
  DMS_NotObjectOrReference,
  DMS_UnnamedAnnotations,
  DMS_AnnotationType,
};

/// type_of(R) if has-type(R), else null: the type an element of
/// data_member_options::annotations is checked for (P3795R2).
static QualType typeOfForAnnotation(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Value:
  case ReflectionKind::Object:
    return R.castAsConstant()->getType();
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (isa<CXXConstructorDecl, CXXDestructorDecl>(D))
      return QualType();
    return D->getType();
  }
  case ReflectionKind::Parameter:
    return R.castAsParameter()->getType().getUnqualifiedType();
  case ReflectionKind::BaseSpecifier:
    return R.castAsBaseSpecifier()->getBaseSpecifier()->getType();
  case ReflectionKind::DataMemberSpec:
    return R.castAsDataMemberSpec()->getInfo().Type;
  case ReflectionKind::Annotation:
    return cast<CXX26AnnotationAttr>(R.castAsAnnotation())
        ->getArg()
        ->getType()
        .getUnqualifiedType();
  default:
    return QualType();
  }
}

/// data_member_spec(type, name, name_len, has_name, has_alignment, alignment,
/// has_width, width, no_unique_address, annotations, n_annotations): <meta>
/// passes data_member_options decomposed; the name is a char or char8_t
/// string (UTF-8 either way).
static bool evaluateDataMemberSpec(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                   APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  ReflectionValue TypeR = Args[0].getReflection();
  if (!TypeR.isType())
    return failExpectedReflection(Ctx, "a type", TypeR);
  QualType T = TypeR.castAsType();
  QualType DT = desugarType(T, /*UnwrapAliases=*/true, /*DropCV=*/false,
                            /*DropRefs=*/false);
  auto Fail = [&](DataMemberSpecProblem P, uint64_t A = 0, uint64_t B = 0) {
    Ctx.fail(diag::note_meta_data_member_spec_invalid) << P << DT << A << B;
    return false;
  };
  if (!DT->isObjectType() && !DT->isReferenceType())
    return Fail(DMS_NotObjectOrReference);

  DataMemberSpecInfo Info;
  Info.Type = T;
  bool HasName = Args[3].getBool();
  if (HasName) {
    std::string Name;
    if (!Ctx.readString(1, Args[2].getInt().getZExtValue(), Name))
      return false;
    if (!isIdentifier(Name)) {
      Ctx.fail(diag::metafn_name_invalid_identifier) << Name;
      return false;
    }
    IdentifierInfo &II = C.Idents.get(Name);
    if (II.isKeyword(Ctx.getLangOpts()) || II.isCPlusPlusOperatorKeyword() ||
        II.getTokenID() != tok::identifier) {
      Ctx.fail(diag::note_meta_name_is_keyword) << Name;
      return false;
    }
    Info.Name = &II;
  }

  bool HasAlignment = Args[4].getBool();
  int64_t Alignment = Args[5].getInt().getExtValue();
  bool HasWidth = Args[6].getBool();
  int64_t Width = Args[7].getInt().getExtValue();
  Info.NoUniqueAddress = Args[8].getBool();

  uint64_t NumAnnotations = Args[10].getInt().getZExtValue();
  if (!HasName && !HasWidth)
    return Fail(DMS_NoNameNoWidth);
  if (!HasName && NumAnnotations)
    return Fail(DMS_UnnamedAnnotations);
  if (HasWidth) {
    if (!DT->isIntegralOrEnumerationType())
      return Fail(DMS_BitFieldType);
    if (HasAlignment)
      return Fail(DMS_BitFieldAlignment);
    if (Info.NoUniqueAddress)
      return Fail(DMS_BitFieldNoUniqueAddress);
    if (Width < 0)
      return Fail(DMS_NegativeWidth);
    if (Width == 0 && HasName)
      return Fail(DMS_NamedZeroWidth);
    if (!HasName && (DT.isConstQualified() || DT.isVolatileQualified()))
      return Fail(DMS_UnnamedCV);
    Info.BitWidth = static_cast<uint64_t>(Width);
  }
  if (HasAlignment) {
    if (Alignment <= 0 ||
        !llvm::isPowerOf2_64(static_cast<uint64_t>(Alignment)))
      return Fail(DMS_AlignmentNotPowerOf2, static_cast<uint64_t>(Alignment));
    // The alignment of a reference member is that of a pointer.
    QualType AlignTy = DT->isReferenceType() ? C.VoidPtrTy : DT;
    if (!AlignTy->isIncompleteType()) {
      uint64_t Min = C.getTypeAlignInChars(AlignTy).getQuantity();
      if (static_cast<uint64_t>(Alignment) < Min)
        return Fail(DMS_AlignmentTooSmall, static_cast<uint64_t>(Alignment),
                    Min);
    }
    Info.Alignment = static_cast<uint64_t>(Alignment);
  }

  // P3795R2: each annotation has a non-array object type; the description
  // holds constant_of of each.
  SmallVector<APValue, 4> AnnotationArgs;
  if (NumAnnotations && !Ctx.readArray(9, NumAnnotations, AnnotationArgs))
    return false;
  SmallVector<ReflectionValue, 4> Annotations;
  for (uint64_t I = 0; I != NumAnnotations; ++I) {
    ReflectionValue AR = AnnotationArgs[I].getReflection();
    QualType AT = typeOfForAnnotation(AR);
    if (AT.isNull() || !AT->isObjectType() || AT->isArrayType())
      return Fail(DMS_AnnotationType, I);
    ReflectionValue K;
    if (!constantOf(Ctx, AR, K))
      return false;
    Annotations.push_back(K);
  }
  Info.Annotations = Annotations;

  Result = APValue(ReflectionValue::makeDataMemberSpec(
      ReflectedDataMemberSpec::get(C, Info)));
  return true;
}

//===----------------------------------------------------------------------===//
// define_aggregate
//===----------------------------------------------------------------------===//

/// The closest enclosing class or function of \p DC (inclusive), or the
/// translation unit: the scopes the injection rule compares (clang-p2996
/// findInjectionCone). The chain of class and function scopes above a cone
/// is determined by the cone, so two scopes have the same enclosing class and
/// function scopes exactly if their cones are equal.
static const Decl *findInjectionCone(const DeclContext *DC) {
  for (; DC; DC = DC->getParent())
    if (isa<RecordDecl, FunctionDecl, TranslationUnitDecl>(DC))
      return cast<Decl>(DC);
  llvm_unreachable("a declaration context outside a translation unit");
}

enum DefineAggregateTargetProblem {
  DAT_NotClass,
  DAT_Alias,
  DAT_CVQualified,
  DAT_BeingDefined,
};

/// define_aggregate(class_type, mdescrs, n).
static bool evaluateDefineAggregate(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                    APValue &Result) {
  // An effect: refused (without a note) in evaluations that may not have
  // effects (architecture.md 4.2).
  SemaProxy *SP = Ctx.getSemaProxy();
  if (!SP)
    return false;

  ReflectionValue TargetR = Args[0].getReflection();
  if (!TargetR.isType())
    return failExpectedReflection(Ctx, "a class type", TargetR);
  QualType T = TargetR.castAsType();
  auto FailTarget = [&](DefineAggregateTargetProblem P) {
    Ctx.fail(diag::note_meta_define_aggregate_target) << T << P;
    return false;
  };
  if (isTypeAliasAsReflectionName(T))
    return FailTarget(DAT_Alias);
  QualType DT = desugarType(T, /*UnwrapAliases=*/false, /*DropCV=*/false,
                            /*DropRefs=*/false);
  auto *RD = DT->getAsCXXRecordDecl();
  if (!RD || DT->isReferenceType())
    return FailTarget(DAT_NotClass);
  if (DT.hasQualifiers())
    return FailTarget(DAT_CVQualified);
  if (RD->isBeingDefined())
    return FailTarget(DAT_BeingDefined);
  if (RD->hasDefinition()) {
    Ctx.fail(diag::metafn_already_complete_type) << T;
    return false;
  }

  // The member descriptions.
  uint64_t N = Args[2].getInt().getZExtValue();
  SmallVector<APValue, 8> Values;
  if (!Ctx.readArray(1, N, Values))
    return false;
  MetaSema *MS = Ctx.requireMetaSema();
  if (!MS)
    return false;
  SmallVector<const ReflectedDataMemberSpec *, 8> Specs;
  llvm::StringSet<> Names;
  for (const APValue &V : Values) {
    ReflectionValue R = V.getReflection();
    if (!R.isDataMemberSpec())
      return failExpectedReflection(Ctx, "a description of a data member", R);
    const ReflectedDataMemberSpec *Spec = R.castAsDataMemberSpec();
    QualType MT = Spec->getInfo().Type;
    if (!MT->isReferenceType() && !MS->requireCompleteType(Ctx.getLoc(), MT)) {
      Ctx.fail(diag::note_meta_define_aggregate_incomplete_member) << MT;
      return false;
    }
    if (const IdentifierInfo *II = Spec->getInfo().Name;
        II && II->getName() != "_" && !Names.insert(II->getName()).second) {
      Ctx.fail(diag::metafn_duplicate_member_names) << II->getName();
      return false;
    }
    Specs.push_back(Spec);
  }

  // Only a consteval block may produce an injected declaration, and no class
  // or function scope may enclose exactly one of the block and the class.
  const ConstevalBlockDecl *Block = SP->getConstevalBlock();
  if (!Block) {
    Ctx.failHard(diag::metafn_injected_decl_non_plainly_consteval);
    return false;
  }
  const Decl *BlockCone = findInjectionCone(Block->getDeclContext());
  const Decl *ClassCone = findInjectionCone(RD->getDeclContext());
  if (BlockCone != ClassCone) {
    const Decl *Problem =
        isa<TranslationUnitDecl>(BlockCone) ? ClassCone : BlockCone;
    Ctx.failHard(diag::note_meta_injected_decl_outside_cone)
        << T << isa<FunctionDecl>(Problem) << cast<NamedDecl>(Problem);
    return false;
  }

  if (!MS->defineAggregate(RD, Specs, const_cast<ConstevalBlockDecl *>(Block),
                           Ctx.getLoc()))
    return false;
  Result = APValue(ReflectionValue::makeType(T));
  return true;
}

//===----------------------------------------------------------------------===//
// reflect_constant_array, is_string_literal
//===----------------------------------------------------------------------===//

/// The value that \p R, a reflect_constant result, represents (a value, or
/// the value of a template parameter object), and its type; null otherwise.
static const APValue *getConstantValue(ReflectionValue R, QualType &Type) {
  if (R.isValue()) {
    Type = R.castAsConstant()->getType();
    return &R.castAsConstant()->getValue();
  }
  if (!R.isObject())
    return nullptr;
  const APValue &LV = R.castAsConstant()->getValue();
  if (!LV.isLValue() || !LV.getLValueOffset().isZero() ||
      (LV.hasLValuePath() && !LV.getLValuePath().empty()))
    return nullptr;
  const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
      LV.getLValueBase().dyn_cast<const ValueDecl *>());
  if (!TPO)
    return nullptr;
  Type = TPO->getType().getUnqualifiedType();
  return &TPO->getValue();
}

/// reflect_constant_array(T, elems, n): the template parameter object of type
/// const T[n] whose elements are the values elems[i] represent (n > 0).
static bool evaluateReflectConstantArray(MetaContext &Ctx,
                                         ArrayRef<MetaArg> Args,
                                         APValue &Result) {
  ReflectionValue TypeR = Args[0].getReflection();
  if (!TypeR.isType())
    return failExpectedReflection(Ctx, "a type", TypeR);
  QualType T = desugarType(TypeR.castAsType(), /*UnwrapAliases=*/true,
                           /*DropCV=*/true, /*DropRefs=*/false);
  // The elements are reflect_constant results: formed already (chapter 16).
  MetaSema *MS = T->isStructuralType() ? nullptr : Ctx.getMetaSema();
  if (!T->isStructuralType() && (!MS || !MS->isStructuralType(Ctx.getLoc(), T))) {
    Ctx.fail(diag::metafn_value_not_structural_type) << T;
    return false;
  }
  uint64_t N = Args[2].getInt().getZExtValue();
  SmallVector<APValue, 16> Elems;
  if (!Ctx.readArray(1, N, Elems))
    return false;
  SmallVector<ReflectionValue, 16> Refls;
  for (const APValue &E : Elems)
    Refls.push_back(E.getReflection());
  ReflectionValue R;
  if (!meta::reflectConstantArray(Ctx, T, Refls, R))
    return false;
  Result = APValue(R);
  return true;
}

bool meta::reflectConstantArray(MetaContext &Ctx, QualType T,
                                ArrayRef<ReflectionValue> Elems,
                                ReflectionValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  uint64_t N = Elems.size();
  if (N == 0) {
    // <meta> gives the std::array<T, 0> object for an empty range.
    Ctx.fail(diag::metafn_result_not_representable) << 1;
    return false;
  }
  APValue Array(APValue::UninitArray(), N, N);
  for (uint64_t I = 0; I != N; ++I) {
    QualType ElemTy;
    const APValue *V = getConstantValue(Elems[I], ElemTy);
    if (!V || !C.hasSameUnqualifiedType(ElemTy, T)) {
      Ctx.fail(diag::metafn_result_not_representable) << 0;
      return false;
    }
    Array.getArrayInitializedElt(I) = *V;
  }
  QualType ArrTy = C.getConstantArrayType(
      T, llvm::APInt(C.getTypeSize(C.getSizeType()), N), nullptr,
      ArraySizeModifier::Normal, 0);
  const TemplateParamObjectDecl *TPO =
      C.getTemplateParamObjectDecl(ArrTy, Array);
  APValue LV(APValue::LValueBase(TPO), CharUnits::Zero(),
             ArrayRef<APValue::LValuePathEntry>(), /*OnePastTheEnd=*/false);
  Result = ReflectionValue::makeObject(C, TPO->getType(), LV);
  return true;
}

/// reflect_constant_array_of(T, p, n, zero_terminated): reflect_constant_array
/// of the values p[0], ..., p[n - 1] (and T() when zero_terminated), T an
/// arithmetic or enumeration type, read in one go.
static bool evaluateReflectConstantArrayOf(MetaContext &Ctx,
                                           ArrayRef<MetaArg> Args,
                                           APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  ReflectionValue TypeR = Args[0].getReflection();
  if (!TypeR.isType())
    return failExpectedReflection(Ctx, "a type", TypeR);
  QualType T = desugarType(TypeR.castAsType(), /*UnwrapAliases=*/true,
                           /*DropCV=*/true, /*DropRefs=*/false);
  uint64_t N = Args[2].getInt().getZExtValue();
  bool Terminated = Args[3].getInt().getBoolValue();
  QualType ElemTy = Ctx.getCall()
                        ->getArg(1)
                        ->getType()
                        ->getPointeeType()
                        .getUnqualifiedType();
  if (!C.hasSameUnqualifiedType(ElemTy, T) || N + Terminated == 0) {
    Ctx.fail(diag::metafn_result_not_representable) << (N + Terminated ? 0 : 1);
    return false;
  }
  APValue Array(APValue::UninitArray(), N + Terminated, N + Terminated);
  // Bytes in one read; other elements one at a time.
  bool Bytes = C.getTypeSizeInChars(T).isOne() &&
               (T->isIntegerType() || T->isEnumeralType()) && !T->isBooleanType();
  if (Bytes && N) {
    std::string S;
    if (!Ctx.readString(1, N, S))
      return false;
    llvm::APSInt V(8, T->isUnsignedIntegerOrEnumerationType());
    for (uint64_t I = 0; I != N; ++I) {
      V = (unsigned char)S[I];
      Array.getArrayInitializedElt(I) = APValue(V);
    }
  } else {
    for (uint64_t I = 0; I != N; ++I)
      if (!Ctx.readElement(1, I, Array.getArrayInitializedElt(I)))
        return false;
  }
  if (Terminated) {
    APValue &Z = Array.getArrayInitializedElt(N);
    if (T->isRealFloatingType())
      Z = APValue(llvm::APFloat::getZero(C.getFloatTypeSemantics(T)));
    else
      Z = APValue(C.MakeIntValue(0, T));
  }
  QualType ArrTy = C.getConstantArrayType(
      T, llvm::APInt(C.getTypeSize(C.getSizeType()), N + Terminated), nullptr,
      ArraySizeModifier::Normal, 0);
  const TemplateParamObjectDecl *TPO =
      C.getTemplateParamObjectDecl(ArrTy, Array);
  APValue LV(APValue::LValueBase(TPO), CharUnits::Zero(),
             ArrayRef<APValue::LValuePathEntry>(), /*OnePastTheEnd=*/false);
  Result = APValue(ReflectionValue::makeObject(C, TPO->getType(), LV));
  return true;
}

/// is_string_literal(p): whether p points into a string literal object.
static bool evaluateIsStringLiteral(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                    APValue &Result) {
  const APValue &P = Args[0].getValue();
  bool IsLiteral = false;
  if (P.isLValue() && !P.isNullPointer())
    if (const Expr *Base = P.getLValueBase().dyn_cast<const Expr *>())
      IsLiteral = isa<StringLiteral, PredefinedExpr>(Base);
  Result = Ctx.makeBool(IsLiteral);
  return true;
}

bool meta::evaluateMetaDefine(unsigned BuiltinID, MetaContext &Ctx,
                              ArrayRef<MetaArg> Args, APValue &Result,
                              bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_data_member_spec:
    Handled = true;
    return evaluateDataMemberSpec(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_define_aggregate:
    Handled = true;
    return evaluateDefineAggregate(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_reflect_constant_array:
    Handled = true;
    return evaluateReflectConstantArray(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_reflect_constant_array_of:
    Handled = true;
    return evaluateReflectConstantArrayOf(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_is_string_literal:
    Handled = true;
    return evaluateIsStringLiteral(Ctx, Args, Result);
  default:
    return false;
  }
}
