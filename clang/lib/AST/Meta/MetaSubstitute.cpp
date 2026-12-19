//===--- MetaSubstitute.cpp - Metafunctions: Substitute -------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The substitute, extract and reflect_constant metafunction builtins:
// can_substitute, substitute ([meta.reflection.substitute]), reflect_constant,
// reflect_object, reflect_function ([meta.reflection.result]), extract
// ([meta.reflection.extract]), constant_of and object_of
// ([meta.reflection.queries]).
// Builtins: clang/include/clang/Basic/BuiltinsMetaSubstitute.td.
//
// Origins: adapted from bloomberg/clang-p2996, branch p2996, commit
// 562409c7942 (clang/lib/AST/ExprConstantMeta.cpp:3467-3713
// CanActAsTemplateArg, TArgFromReflection, substitute; 3715-3962 extract;
// 5676-5757 reflect_result). Changes:
// - values and objects become template arguments as expressions holding their
//   value (ConstantExpr), so that Sema converts them to the parameter's type;
// - can_substitute and substitute share one path; a substitution failure
//   (SFINAE) makes the template-id invalid instead of being diagnosed;
// - whether a value can be a template argument is decided on the value itself
//   (isTemplateArgumentValue) instead of by evaluating a synthesized
//   expression; class values become template parameter objects as in the fork;
// - extract follows [meta.reflection.extract] of P2996R13: qualification and
//   function pointer conversions, array-to-pointer conversion of objects;
//   objects and variables are read by evaluations nested in the running one
//   instead of reaching up the call stack, so a variable of the
//   running evaluation cannot be extracted; a class value is returned as the
//   object, which <meta> copies;
// - constant_of and object_of are new.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticAST.h"

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// Objects and values
//===----------------------------------------------------------------------===//

/// An lvalue designating the object \p D (a variable with static storage
/// duration, a function or a template parameter object).
static APValue makeDeclLValue(const ValueDecl *D) {
  return APValue(APValue::LValueBase(D), CharUnits::Zero(),
                 ArrayRef<APValue::LValuePathEntry>(),
                 /*OnePastTheEnd=*/false);
}

/// The type of the object that \p LV designates (its base's type along the
/// path, with the qualifiers of the enclosing objects), or a null type if it
/// cannot be determined.
static QualType typeOfLValue(const ASTContext &C, const APValue &LV) {
  QualType T = LV.getLValueBase().getType();
  if (T.isNull() || !LV.hasLValuePath())
    return QualType();
  for (const APValue::LValuePathEntry &Entry : LV.getLValuePath()) {
    if (const ArrayType *AT = C.getAsArrayType(T)) {
      T = AT->getElementType();
      continue;
    }
    unsigned CVR = T.getCVRQualifiers();
    const Decl *D = Entry.getAsBaseOrMember().getPointer();
    if (const auto *FD = dyn_cast<FieldDecl>(D)) {
      if (FD->isMutable())
        CVR &= ~Qualifiers::Const;
      T = FD->getType().withCVRQualifiers(CVR);
    } else {
      T = QualType(C.getCanonicalTagType(cast<CXXRecordDecl>(D)))
              .withCVRQualifiers(CVR);
    }
  }
  return T;
}

/// Whether the pointer or reference value \p LV may be the value of a constant
/// template argument ([temp.arg.nontype]): null (if \p AllowNull), or the
/// address of a function or of an object with static storage duration that
/// is not (a subobject of) a temporary, a string literal, a typeid result or
/// __func__.
static bool isTemplateArgumentLValue(const APValue &LV, bool AllowNull) {
  if (LV.isNullPointer())
    return AllowNull;
  APValue::LValueBase Base = LV.getLValueBase();
  if (const ValueDecl *VD = Base.dyn_cast<const ValueDecl *>()) {
    if (const auto *Var = dyn_cast<VarDecl>(VD))
      return Var->hasGlobalStorage();
    return true;
  }
  return false;
}

/// Whether \p V may be the value of a constant template argument: every
/// subobject is initialized, and every pointer and reference in it satisfies
/// isTemplateArgumentLValue.
static bool isTemplateArgumentValue(const APValue &V) {
  switch (V.getKind()) {
  case APValue::None:
  case APValue::Indeterminate:
  case APValue::AddrLabelDiff:
    return false;
  case APValue::LValue:
    return isTemplateArgumentLValue(V, /*AllowNull=*/true);
  case APValue::Struct:
    for (unsigned I = 0, N = V.getStructNumBases(); I != N; ++I)
      if (!isTemplateArgumentValue(V.getStructBase(I)))
        return false;
    for (unsigned I = 0, N = V.getStructNumFields(); I != N; ++I)
      if (!isTemplateArgumentValue(V.getStructField(I)))
        return false;
    return true;
  case APValue::Union:
    return !V.getUnionField() || isTemplateArgumentValue(V.getUnionValue());
  case APValue::Array:
    for (unsigned I = 0, N = V.getArrayInitializedElts(); I != N; ++I)
      if (!isTemplateArgumentValue(V.getArrayInitializedElt(I)))
        return false;
    return !V.hasArrayFiller() || isTemplateArgumentValue(V.getArrayFiller());
  default:
    return true;
  }
}

/// A glvalue of type \p T designating the object \p LV.
static Expr *makeObjectExpr(ASTContext &C, SourceLocation Loc, QualType T,
                            const APValue &LV) {
  auto *OVE = new (C) OpaqueValueExpr(Loc, T, VK_LValue);
  return ConstantExpr::Create(C, OVE, LV);
}

/// A glvalue naming the variable \p VD (the object it refers to, for a
/// reference).
static Expr *makeVarRef(ASTContext &C, SourceLocation Loc, const VarDecl *VD) {
  auto *V = const_cast<VarDecl *>(VD);
  return DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(), V,
                             /*RefersToEnclosingVariableOrCapture=*/false, Loc,
                             VD->getType().getNonReferenceType(), VK_LValue);
}

/// The value of the member \p FD in \p V, the value of its class object;
/// null, reported, if it is a member of a union that is not active.
static const APValue *memberValue(MetaContext &Ctx, const APValue *V,
                                  const FieldDecl *FD) {
  if (!V->isUnion())
    return &V->getStructField(FD->getFieldIndex());
  if (V->getUnionField() != FD) {
    const FieldDecl *Active = V->getUnionField();
    Ctx.fail(diag::note_constexpr_access_inactive_union_member)
        << /*read of*/ 0 << FD << !Active << Active;
    return nullptr;
  }
  return &V->getUnionValue();
}

/// The value of the direct non-virtual base \p Base in \p V, the value of
/// an object of class type \p T.
static const APValue *baseValue(QualType T, const APValue *V,
                                const CXXRecordDecl *Base) {
  const auto *RD = T->getAsCXXRecordDecl();
  assert(RD && V->isStruct() &&
         "a base subobject of an object that is not a class");
  unsigned I = 0;
  for (const CXXBaseSpecifier &B : RD->bases()) {
    if (declaresSameEntity(B.getType()->getAsCXXRecordDecl(), Base))
      break;
    ++I;
  }
  assert(I != V->getStructNumBases() && "a base that is not a direct base");
  return &V->getStructBase(I);
}

/// The value of the subobject that the path of the lvalue \p LV designates
/// in \p V, the value of its complete object of type \p T; null, reported,
/// if it is a member of a union that is not active.
static const APValue *walkLValuePath(MetaContext &Ctx, QualType T,
                                     const APValue *V, const APValue &LV) {
  ASTContext &C = Ctx.getASTContext();
  // An object that can be reflected is within its complete object, which
  // has no virtual base (it is usable in constant expressions).
  if (!LV.hasLValuePath()) {
    assert(LV.getLValueOffset().isZero() && "an object outside its array");
    return V;
  }
  for (APValue::LValuePathEntry E : LV.getLValuePath()) {
    if (const ArrayType *AT = C.getAsArrayType(T)) {
      uint64_t I = E.getAsArrayIndex();
      assert(V->isArray() && I < V->getArraySize() &&
             "an element outside its array");
      V = I < V->getArrayInitializedElts() ? &V->getArrayInitializedElt(I)
                                           : &V->getArrayFiller();
      T = AT->getElementType();
      continue;
    }
    const Decl *D = E.getAsBaseOrMember().getPointer();
    if (const auto *FD = dyn_cast<FieldDecl>(D)) {
      V = memberValue(Ctx, V, FD);
      if (!V)
        return nullptr;
      T = FD->getType();
      continue;
    }
    assert(!E.getAsBaseOrMember().getInt() && "a virtual base subobject");
    const auto *Base = cast<CXXRecordDecl>(D);
    V = baseValue(T, V, Base);
    T = C.getCanonicalTagType(Base);
  }
  return V;
}

static bool readObjectValue(MetaContext &Ctx, const APValue &LV,
                            APValue &Result);

/// Reads the value of the object the glvalue \p GL designates, as an
/// evaluation nested in the running one.
static bool readValue(MetaContext &Ctx, Expr *GL, APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  if (!GL->getType()->isRecordType() && !GL->getType()->isArrayType()) {
    Expr *E = ImplicitCastExpr::Create(C, GL->getType().getUnqualifiedType(),
                                       CK_LValueToRValue, GL, nullptr,
                                       VK_PRValue, FPOptionsOverride());
    return Ctx.evaluateNested(E, ConstantExprKind::Normal, Result);
  }
  // A class or array object (there is no lvalue-to-rvalue conversion of
  // these types): the object is found by a nested evaluation, its value is
  // read from the value of its complete object, a variable usable in
  // constant expressions or a template parameter object.
  APValue LV;
  if (!Ctx.evaluateNested(GL, ConstantExprKind::Normal, LV))
    return false;
  return readObjectValue(Ctx, LV, Result);
}

/// Reads the value of the object the lvalue \p LV designates from the value
/// its complete object holds: a variable usable in constant expressions, a
/// template parameter object, an unnamed global constant or a
/// lifetime-extended temporary. Nothing is evaluated.
static bool readObjectValue(MetaContext &Ctx, const APValue &LV,
                            APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  assert(LV.isLValue() && "an object is designated by an lvalue");
  const ValueDecl *Base = LV.getLValueBase().dyn_cast<const ValueDecl *>();
  const APValue *V = nullptr;
  QualType T;
  if (const auto *VD = dyn_cast_if_present<VarDecl>(Base)) {
    if (!VD->isUsableInConstantExpressions(C)) {
      Ctx.fail(diag::note_constexpr_ltor_non_constexpr) << VD;
      return false;
    }
    V = const_cast<VarDecl *>(VD)->evaluateValue();
    T = VD->getType().getNonReferenceType();
  } else if (const auto *TPO =
                 dyn_cast_if_present<TemplateParamObjectDecl>(Base)) {
    V = &TPO->getValue();
    T = TPO->getType();
  } else if (const auto *UGC =
                 dyn_cast_if_present<UnnamedGlobalConstantDecl>(Base)) {
    // The object of __builtin_source_location() (std::source_location).
    V = &UGC->getValue();
    T = UGC->getType();
  } else if (const auto *MTE = dyn_cast_if_present<MaterializeTemporaryExpr>(
                 LV.getLValueBase().dyn_cast<const Expr *>())) {
    // A temporary whose lifetime a variable extends ([expr.const]): its
    // value is kept with the temporary.
    if (MTE->getStorageDuration() != SD_Static ||
        !MTE->isUsableInConstantExpressions(C)) {
      Ctx.fail(diag::note_constexpr_access_static_temporary) << 0; // read of
      return false;
    }
    V = MTE->getOrCreateValue(/*MayCreate=*/false);
    T = MTE->getType();
  }
  // reflect_object gives no other complete objects (not a string literal or
  // a typeid object: they cannot be template arguments).
  assert(V && "an object whose complete object has no value");
  V = walkLValuePath(Ctx, T, V, LV);
  if (!V)
    return false;
  Result = *V;
  return true;
}

/// Instantiates the declaration \p D if it is a specialization (variable
/// template specializations, members of class template specializations).
static void ensureInstantiated(MetaContext &Ctx, const Decl *D) {
  if (MetaSema *MS = Ctx.getMetaSema())
    MS->ensureInstantiated(const_cast<Decl *>(D), SourceRange(Ctx.getLoc()));
}

/// Sets \p LV to the object that the variable \p VD declares or refers to.
/// \p R is the reflection being queried, for diagnostics.
static bool objectOfVariable(MetaContext &Ctx, ReflectionValue R,
                             const VarDecl *VD, APValue &LV) {
  ensureInstantiated(Ctx, VD);
  if (VD->getType()->isReferenceType())
    return Ctx.evaluateNested(makeVarRef(Ctx.getASTContext(), Ctx.getLoc(), VD),
                              ConstantExprKind::Normal, LV);
  if (!VD->hasGlobalStorage()) {
    Ctx.fail(diag::metafn_cannot_query_property) << 1 << describeReflection(R);
    return false;
  }
  LV = makeDeclLValue(VD);
  return true;
}

/// Appends an index 0 to the lvalue \p LV of an array: the array-to-pointer
/// conversion.
static bool decayArray(const APValue &LV, APValue &Result) {
  if (!LV.hasLValuePath())
    return false;
  SmallVector<APValue::LValuePathEntry, 4> Path(LV.getLValuePath());
  Path.push_back(APValue::LValuePathEntry::ArrayIndex(0));
  Result = APValue(LV.getLValueBase(), LV.getLValueOffset(), Path,
                   /*OnePastTheEnd=*/false);
  return true;
}

/// Whether a qualification conversion converts the pointer type \p From to
/// \p To ([conv.qual], for pointers).
static bool isQualificationConvertible(const ASTContext &C, QualType From,
                                       QualType To) {
  if (!C.hasSimilarType(From, To))
    return false;
  bool ConstSoFar = true;
  while (true) {
    const auto *FP = From->getAs<PointerType>();
    const auto *TP = To->getAs<PointerType>();
    if (!FP || !TP)
      return true;
    From = FP->getPointeeType();
    To = TP->getPointeeType();
    Qualifiers FQ = From.getQualifiers(), TQ = To.getQualifiers();
    if (!TQ.compatiblyIncludes(FQ, C))
      return false;
    if (FQ != TQ && !ConstSoFar)
      return false;
    ConstSoFar &= TQ.hasConst();
  }
}

/// Whether a value of pointer type \p U can be extracted as a \p T
/// ([meta.reflection.extract] extract-value): T and U are similar or both
/// function pointer types, and U converts to T.
static bool isPointerExtractable(const ASTContext &C, QualType U, QualType T) {
  if (!T->isPointerType())
    return false;
  if (C.hasSameType(U, T))
    return true;
  QualType UP = U->getPointeeType(), TP = T->getPointeeType();
  if (UP->isFunctionType() && TP->isFunctionType()) {
    // A function pointer conversion drops noexcept.
    const auto *UF = UP->getAs<FunctionProtoType>();
    const auto *TF = TP->getAs<FunctionProtoType>();
    return C.hasSameFunctionTypeIgnoringExceptionSpec(UP, TP) && UF && TF &&
           (UF->isNothrow() || !TF->isNothrow());
  }
  return isQualificationConvertible(C, U, T);
}

//===----------------------------------------------------------------------===//
// reflect_constant, reflect_object, reflect_function
//===----------------------------------------------------------------------===//

bool meta::reflectConstant(MetaContext &Ctx, QualType T, const APValue &Val,
                           ReflectionValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  T = T.getUnqualifiedType();
  APValue V = Val;
  if (!T->isStructuralType()) {
    // A type made structural by a std::meta::structural_interface: the
    // value is formed as for a template argument.
    MetaSema *MS = Ctx.getMetaSema();
    if (!MS || !MS->isStructuralType(Ctx.getLoc(), T)) {
      Ctx.fail(diag::metafn_value_not_structural_type) << T;
      return false;
    }
    auto Eval = [&](const Expr *E, APValue &Out) {
      return Ctx.evaluateNested(E, ConstantExprKind::Normal, Out);
    };
    auto Err = [&](unsigned Which, QualType Ty, StringRef A, StringRef B) {
      Ctx.fail(diag::metafn_structural_interface_value)
          << Which << Ty << A << B;
    };
    if (!MS->formStructuralValue(Ctx.getLoc(), T, V, Eval, Err))
      return false;
  }
  if (!isTemplateArgumentValue(V)) {
    Ctx.fail(diag::metafn_result_not_representable) << 0;
    return false;
  }
  // A class value is represented by its template parameter object.
  if (T->isRecordType()) {
    const TemplateParamObjectDecl *TPO = C.getTemplateParamObjectDecl(T, V);
    Result =
        ReflectionValue::makeObject(C, TPO->getType(), makeDeclLValue(TPO));
    return true;
  }
  Result = ReflectionValue::makeValue(C, T, V);
  return true;
}

/// reflect_object(o): the reflection of the object the lvalue \p LV (of type
/// \p T) designates.
static bool reflectObject(MetaContext &Ctx, QualType T, const APValue &LV,
                          ReflectionValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  APValue::LValueBase Base = LV.getLValueBase();
  if (!isTemplateArgumentLValue(LV, /*AllowNull=*/false) ||
      LV.isLValueOnePastTheEnd() ||
      isa_and_present<FunctionDecl>(Base.dyn_cast<const ValueDecl *>())) {
    Ctx.fail(diag::metafn_result_not_representable) << 1;
    return false;
  }
  QualType ObjTy = typeOfLValue(C, LV);
  Result = ReflectionValue::makeObject(C, ObjTy.isNull() ? T : ObjTy, LV);
  return true;
}

/// reflect_function(f): the reflection of the function the lvalue \p LV
/// designates.
static bool reflectFunction(MetaContext &Ctx, const APValue &LV,
                            ReflectionValue &Result) {
  const auto *FD = dyn_cast_if_present<FunctionDecl>(
      LV.getLValueBase().dyn_cast<const ValueDecl *>());
  if (!FD || !LV.hasLValuePath() || !LV.getLValuePath().empty()) {
    Ctx.fail(diag::metafn_result_not_representable) << 1;
    return false;
  }
  Result = ReflectionValue::makeDeclaration(FD);
  return true;
}

//===----------------------------------------------------------------------===//
// extract
//===----------------------------------------------------------------------===//

static bool failCannotExtract(MetaContext &Ctx, int What, ReflectionValue R) {
  Ctx.fail(diag::metafn_cannot_extract) << What << describeReflection(R);
  return false;
}

/// extract<T> of a reflection of an entity of type \p U, which does not
/// match \p T (\p What: a value, an object or an enumerator).
static bool failMismatch(MetaContext &Ctx, int What, QualType U, bool AsRef,
                         QualType T) {
  Ctx.fail(diag::metafn_extract_type_mismatch) << What << U << AsRef << T;
  return false;
}

/// The object a reflection of an object, or of the variable \p VD, represents
/// (\p LV) and its type (\p U); \p What for the diagnostic of a variable not
/// usable in constant expressions.
static bool extractedObject(MetaContext &Ctx, ReflectionValue R,
                            const VarDecl *VD, int What, APValue &LV,
                            QualType &U) {
  if (R.isObject()) {
    LV = R.castAsConstant()->getValue();
    U = R.castAsConstant()->getType();
    return true;
  }
  ensureInstantiated(Ctx, VD);
  if (!VD->isUsableInConstantExpressions(Ctx.getASTContext()))
    return failCannotExtract(Ctx, What, R);
  if (!objectOfVariable(Ctx, R, VD, LV))
    return false;
  U = VD->getType().getNonReferenceType();
  return true;
}

/// extract-ref: the object a reflection of an object or variable represents,
/// as the reference type \p T.
static bool extractRef(MetaContext &Ctx, QualType T, ReflectionValue R,
                       const ValueDecl *D, APValue &Result) {
  const auto *VD = dyn_cast_if_present<VarDecl>(D);
  if (!R.isObject() && !VD)
    return failCannotExtract(Ctx, 1, R);
  APValue LV;
  QualType U;
  if (!extractedObject(Ctx, R, VD, 1, LV, U))
    return false;
  ASTContext &C = Ctx.getASTContext();
  QualType P = T->getAs<ReferenceType>()->getPointeeType();
  if (!C.hasSameUnqualifiedType(U, P) || !P.isAtLeastAsQualifiedAs(U, C))
    return failMismatch(Ctx, 1, U, /*AsRef=*/true, T);
  Result = std::move(LV);
  return true;
}

/// The declaration a pointer to the member \p D of the class \p Cls points
/// to: \p D, or for a member of an anonymous union or struct (a member of
/// the class around it, [class.union.anon]) its indirect field in that
/// class, which \p Cls is set to. Null if there is no such class.
static const ValueDecl *pointedMember(const ValueDecl *D,
                                      const CXXRecordDecl *&Cls) {
  if (!Cls->isAnonymousStructOrUnion())
    return D;
  while (Cls->isAnonymousStructOrUnion() &&
         isa<CXXRecordDecl>(Cls->getParent()))
    Cls = cast<CXXRecordDecl>(Cls->getParent());
  const IndirectFieldDecl *Indirect = nullptr;
  for (const NamedDecl *ND : Cls->lookup(D->getDeclName()))
    if (const auto *IFD = dyn_cast<IndirectFieldDecl>(ND);
        IFD && IFD->getAnonField() == D)
      Indirect = IFD;
  if (!Indirect || Cls->isAnonymousStructOrUnion())
    return nullptr;
  return Indirect;
}

/// extract-member-or-function for a non-static data member or an implicit
/// object member function \p D: a pointer to the member.
static bool extractMember(MetaContext &Ctx, QualType T, ReflectionValue R,
                          const ValueDecl *D, APValue &Result) {
  if (const auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isBitField())
    return failCannotExtract(Ctx, 2, R);
  const auto *Cls = cast<CXXRecordDecl>(D->getDeclContext());
  const ValueDecl *Member = pointedMember(D, Cls);
  if (!Member)
    return failCannotExtract(Ctx, 2, R);
  ASTContext &C = Ctx.getASTContext();
  QualType MPT =
      C.getMemberPointerType(D->getType(), /*Qualifier=*/std::nullopt, Cls);
  if (!C.hasSameType(MPT, T)) {
    Ctx.fail(diag::metafn_extract_entity_type_mismatch)
        << T << describeReflection(R) << MPT;
    return false;
  }
  Result = APValue(Member, /*IsDerivedMember=*/false,
                   ArrayRef<const CXXRecordDecl *>());
  return true;
}

/// extract-member-or-function for any other function \p FD: a pointer to it.
static bool extractFunction(MetaContext &Ctx, QualType T, ReflectionValue R,
                            const FunctionDecl *FD, APValue &Result) {
  ensureInstantiated(Ctx, FD);
  ASTContext &C = Ctx.getASTContext();
  QualType PT = C.getPointerType(FD->getType());
  if (!C.hasSameType(PT, T)) {
    Ctx.fail(diag::metafn_extract_entity_type_mismatch)
        << T << describeReflection(R) << PT;
    return false;
  }
  Result = makeDeclLValue(FD);
  return true;
}

/// Whether R, a reflection of an object or of the variable \p D, is of class
/// type and extracted from native code: the value the object already holds,
/// of any class type that crosses (std::optional, std::string, ...), not
/// formed into a constant by reflect_constant.
static bool isHeldClassObject(MetaContext &Ctx, ReflectionValue R,
                              const ValueDecl *D) {
  if (Ctx.getEvaluatorKind() != EvaluatorKind::Direct)
    return false;
  QualType U = R.isObject() ? R.castAsConstant()->getType()
                            : D->getType().getNonReferenceType();
  return U->isRecordType();
}

/// extract-value of a class object for native code (isHeldClassObject).
static bool extractHeldObject(MetaContext &Ctx, QualType T, ReflectionValue R,
                              const ValueDecl *D, APValue &Result) {
  APValue LV;
  QualType U;
  if (!extractedObject(Ctx, R, dyn_cast_if_present<VarDecl>(D), 0, LV, U))
    return false;
  if (!Ctx.getASTContext().hasSameType(T.getUnqualifiedType(),
                                       U.getUnqualifiedType()))
    return failMismatch(Ctx, 1, U, /*AsRef=*/false, T);
  return readObjectValue(Ctx, LV, Result);
}

/// extract-value of the constant \p V of type \p U (an object of that type
/// with \p IsObject), as a \p T.
static bool extractConstant(MetaContext &Ctx, QualType T, QualType U,
                            const APValue &V, bool IsObject, int What,
                            APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  QualType TU = T.getUnqualifiedType(), UU = U.getUnqualifiedType();
  if (IsObject && U->isArrayType()) {
    // The array-to-pointer conversion of the object.
    QualType Elem = C.getAsArrayType(U)->getElementType();
    const auto *PT = T->getAs<PointerType>();
    if (!PT || !C.hasSameUnqualifiedType(PT->getPointeeType(), Elem) ||
        !PT->getPointeeType().isAtLeastAsQualifiedAs(Elem, C) ||
        !decayArray(V, Result))
      return failMismatch(Ctx, What, U, /*AsRef=*/false, T);
    return true;
  }
  if (UU->isPointerType() ? !isPointerExtractable(C, UU, TU)
                          : !C.hasSameType(TU, UU))
    return failMismatch(Ctx, What, U, /*AsRef=*/false, T);
  if (!IsObject || TU->isRecordType()) {
    Result = V;
    return true;
  }
  return readValue(Ctx, makeObjectExpr(C, Ctx.getLoc(), U, V), Result);
}

/// extract-value: the value, or the value of the object, R represents.
static bool extractValueOf(MetaContext &Ctx, QualType T, ReflectionValue R,
                           const ValueDecl *D, APValue &Result) {
  if (R.isValue())
    return extractConstant(Ctx, T, R.castAsConstant()->getType(),
                           R.castAsConstant()->getValue(), /*IsObject=*/false,
                           /*What=*/0, Result);
  if (R.isObject() || isa_and_present<VarDecl>(D)) {
    if (isHeldClassObject(Ctx, R, D))
      return extractHeldObject(Ctx, T, R, D, Result);
    // extract-value<T>(constant_of(r)) ([meta.reflection.extract]): the value
    // must be one reflect_constant can represent (a structural type; an array
    // becomes its reflect_constant_array object).
    ReflectionValue Constant;
    if (!constantOf(Ctx, R, Constant))
      return false;
    return extractConstant(Ctx, T, Constant.castAsConstant()->getType(),
                           Constant.castAsConstant()->getValue(),
                           Constant.isObject(), /*What=*/1, Result);
  }
  if (const auto *ECD = dyn_cast_if_present<EnumConstantDecl>(D))
    return extractConstant(Ctx, T, ECD->getType(), APValue(ECD->getInitVal()),
                           /*IsObject=*/false, /*What=*/2, Result);
  return failCannotExtract(Ctx, 0, R);
}

/// extract<T>(R). For a reference type T and for a class type T, \p Result is
/// an lvalue designating the object; otherwise it is the value.
static bool extract(MetaContext &Ctx, QualType T, ReflectionValue R,
                    APValue &Result) {
  if (R.isAnnotation()) {
    // extract<T>(constant_of(r)).
    ReflectionValue Constant;
    return annotationConstant(Ctx, R, Constant) &&
           extract(Ctx, T, Constant, Result);
  }
  const ValueDecl *D = R.isDeclaration() ? R.castAsDeclaration() : nullptr;
  if (isa_and_present<BindingDecl>(D)) {
    Ctx.fail(diag::metafn_extract_structured_binding);
    return false;
  }
  if (T->isReferenceType())
    return extractRef(Ctx, T, R, D, Result);
  // extract-member-or-function: a pointer to a non-static data member or an
  // implicit object member function; a pointer to any other function.
  if (D) {
    const auto *MD = dyn_cast<CXXMethodDecl>(D);
    if (isa<FieldDecl>(D) || (MD && MD->isImplicitObjectMemberFunction()))
      return extractMember(Ctx, T, R, D, Result);
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      return extractFunction(Ctx, T, R, FD, Result);
  }
  return extractValueOf(Ctx, T, R, D, Result);
}

bool meta::extractValue(MetaContext &Ctx, QualType T, ReflectionValue R,
                        APValue &Result) {
  return extract(Ctx, T, R, Result);
}

//===----------------------------------------------------------------------===//
// constant_of, object_of
//===----------------------------------------------------------------------===//

/// object_of(R): the object a reflection of an object or variable represents.
static bool objectOf(MetaContext &Ctx, ReflectionValue R,
                     ReflectionValue &Result) {
  if (R.isObject()) {
    Result = R;
    return true;
  }
  const auto *VD =
      dyn_cast_if_present<VarDecl>(R.isDeclaration() ? R.getDecl() : nullptr);
  if (!VD)
    return failExpectedReflection(Ctx, "an object or a variable", R);
  APValue LV;
  if (!objectOfVariable(Ctx, R, VD, LV))
    return false;
  ASTContext &C = Ctx.getASTContext();
  QualType T = typeOfLValue(C, LV);
  if (T.isNull())
    T = VD->getType().getNonReferenceType();
  Result = ReflectionValue::makeObject(C, T, LV);
  return true;
}

/// The reflection of the value \p V of an array of type \p AT:
/// reflect_constant_array([: R :]), the reflect_constant of each element
/// made into a template parameter object of type const T[n] (P2996R13
/// [meta.reflection.extract]).
static bool reflectArrayConstant(MetaContext &Ctx, const ArrayType *AT,
                                 const APValue &V, ReflectionValue &Result) {
  assert(V.isArray() && "the value of an array is not an array");
  QualType ElemTy = AT->getElementType().getUnqualifiedType();
  SmallVector<ReflectionValue, 16> Elems;
  for (unsigned I = 0, N = V.getArraySize(); I != N; ++I) {
    const APValue &E = I < V.getArrayInitializedElts()
                           ? V.getArrayInitializedElt(I)
                           : V.getArrayFiller();
    ReflectionValue ER;
    if (!reflectConstant(Ctx, ElemTy, E, ER))
      return false;
    Elems.push_back(ER);
  }
  return reflectConstantArray(Ctx, ElemTy, Elems, Result);
}

/// constant_of(R): the reflection of the value of what R represents, as by
/// reflect_constant (a function: R itself).
bool meta::constantOf(MetaContext &Ctx, ReflectionValue R,
                      ReflectionValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  if (R.isValue()) {
    Result = R;
    return true;
  }
  if (R.isAnnotation())
    return annotationConstant(Ctx, R, Result);
  Expr *GL = nullptr;
  if (R.isObject()) {
    GL = makeObjectExpr(C, Ctx.getLoc(), R.castAsConstant()->getType(),
                        R.castAsConstant()->getValue());
  } else if (R.isDeclaration()) {
    const ValueDecl *D = R.castAsDeclaration();
    if (const auto *ECD = dyn_cast<EnumConstantDecl>(D))
      return reflectConstant(Ctx, ECD->getType(), APValue(ECD->getInitVal()),
                             Result);
    if (isa<FunctionDecl>(D)) {
      Result = R;
      return true;
    }
    if (const auto *VD = dyn_cast<VarDecl>(D)) {
      ensureInstantiated(Ctx, VD);
      GL = makeVarRef(C, Ctx.getLoc(), VD);
    }
  }
  if (!GL)
    return failExpectedReflection(
        Ctx, "a value, an object, a variable, an enumerator or a function", R);
  APValue V;
  if (!readValue(Ctx, GL, V))
    return false;
  if (const ArrayType *AT = C.getAsArrayType(GL->getType()))
    return reflectArrayConstant(Ctx, AT, V, Result);
  return reflectConstant(Ctx, GL->getType(), V, Result);
}

//===----------------------------------------------------------------------===//
// substitute, can_substitute
//===----------------------------------------------------------------------===//

/// Sets \p Out to the template argument that the reflection \p R stands for:
/// a type, a template, a value or object (an expression holding it), or a
/// variable or function (an id-expression naming it).
static bool makeTemplateArgument(MetaContext &Ctx, ReflectionValue R,
                                 TemplateArgument &Out) {
  ASTContext &C = Ctx.getASTContext();
  SourceLocation Loc = Ctx.getLoc();
  switch (R.getKind()) {
  case ReflectionKind::Type:
    Out = TemplateArgument(R.castAsType());
    return true;
  case ReflectionKind::Template:
    Out = TemplateArgument(R.castAsTemplate());
    return true;
  case ReflectionKind::Value:
  case ReflectionKind::Object: {
    const ReflectedConstant *K = R.castAsConstant();
    auto *OVE = new (C) OpaqueValueExpr(Loc, K->getType(),
                                        K->isObject() ? VK_LValue : VK_PRValue);
    Out = TemplateArgument(ConstantExpr::Create(C, OVE, K->getValue()),
                           /*IsCanonical=*/false);
    return true;
  }
  case ReflectionKind::Declaration: {
    auto *D = const_cast<ValueDecl *>(R.castAsDeclaration());
    if (isa<FieldDecl>(D) || D->isInvalidDecl())
      break;
    ensureInstantiated(Ctx, D);
    bool IsEnumerator = isa<EnumConstantDecl>(D);
    Expr *E =
        DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(), D,
                            /*RefersToEnclosingVariableOrCapture=*/false, Loc,
                            D->getType().getNonReferenceType(),
                            IsEnumerator ? VK_PRValue : VK_LValue);
    Out = TemplateArgument(E, /*IsCanonical=*/false);
    return true;
  }
  default:
    break;
  }
  Ctx.fail(diag::metafn_cannot_be_arg) << describeReflection(R) << 1;
  return false;
}

/// The reflection of TD<TArgs...>, whose argument list is valid for \p TD;
/// false if the substitution fails.
static bool substituted(MetaSema &MS, ASTContext &C, TemplateDecl *TD,
                        ArrayRef<TemplateArgument> TArgs, SourceLocation Loc,
                        ReflectionValue &Result) {
  auto Type = [&](QualType T) {
    if (T.isNull())
      return false;
    Result = ReflectionValue::makeType(T);
    return true;
  };
  if (auto *CTD = dyn_cast<ClassTemplateDecl>(TD))
    return Type(MS.substitute(CTD, TArgs, Loc));
  if (auto *TATD = dyn_cast<TypeAliasTemplateDecl>(TD))
    return Type(MS.substitute(TATD, TArgs, Loc));
  if (auto *BTD = dyn_cast<BuiltinTemplateDecl>(TD))
    return Type(MS.substitute(BTD, TArgs, Loc));
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD)) {
    FunctionDecl *FD = MS.substitute(FTD, TArgs, Loc);
    if (!FD || FD->getReturnType()->isUndeducedType())
      return false;
    Result = ReflectionValue::makeDeclaration(FD);
    return true;
  }
  if (auto *VTD = dyn_cast<VarTemplateDecl>(TD)) {
    VarDecl *VD = MS.substitute(VTD, TArgs, Loc);
    if (!VD)
      return false;
    Result = ReflectionValue::makeDeclaration(VD);
    return true;
  }
  auto *CSE = dyn_cast_if_present<ConceptSpecializationExpr>(
      MS.substitute(cast<ConceptDecl>(TD), TArgs, Loc));
  if (!CSE)
    return false;
  Result = ReflectionValue::makeValue(
      C, C.BoolTy, APValue(C.MakeIntValue(CSE->isSatisfied(), C.BoolTy)));
  return true;
}

/// Substitutes \p Args into \p Templ. Sets \p Valid to whether Templ<Args...>
/// is a valid template-id and, if it is, \p Result to its reflection. Fails
/// if \p Templ is not a template or an argument cannot be a template
/// argument.
static bool substitute(MetaContext &Ctx, ReflectionValue Templ,
                       ArrayRef<ReflectionValue> Args, bool &Valid,
                       ReflectionValue &Result) {
  Valid = false;
  if (!Templ.isTemplate())
    return failExpectedReflection(Ctx, "a template", Templ);
  TemplateDecl *TD = Templ.castAsTemplate().getAsTemplateDecl();
  if (!TD || TD->isInvalidDecl())
    return failExpectedReflection(Ctx, "a template", Templ);
  // A template template parameter is replaced before anything is evaluated;
  // the builtin templates are members of the global namespace (members_of).
  assert((isa<ClassTemplateDecl, TypeAliasTemplateDecl, FunctionTemplateDecl,
              VarTemplateDecl, ConceptDecl, BuiltinTemplateDecl>(TD)) &&
         "a kind of template that cannot be substituted");

  SmallVector<TemplateArgument, 8> TArgs;
  TArgs.reserve(Args.size());
  for (ReflectionValue R : Args) {
    TemplateArgument Arg;
    if (!makeTemplateArgument(Ctx, R, Arg))
      return false;
    TArgs.push_back(Arg);
  }

  MetaSema *MS = Ctx.requireMetaSema();
  if (!MS)
    return false;
  SourceLocation Loc = Ctx.getLoc();
  Valid = MS->checkTemplateArgumentList(TD, TArgs,
                                        /*SuppressDiagnostics=*/true, Loc) &&
          substituted(*MS, Ctx.getASTContext(), TD, TArgs, Loc, Result);
  return true;
}

bool meta::substituteTemplate(MetaContext &Ctx, ReflectionValue Templ,
                              ArrayRef<ReflectionValue> Args,
                              ReflectionValue &Result) {
  bool Valid;
  if (!substitute(Ctx, Templ, Args, Valid, Result))
    return false;
  if (!Valid) {
    Ctx.fail(diag::note_meta_invalid_template_id)
        << Templ.castAsTemplate().getAsTemplateDecl();
    return false;
  }
  return true;
}

bool meta::canSubstituteTemplate(MetaContext &Ctx, ReflectionValue Templ,
                                 ArrayRef<ReflectionValue> Args, bool &Result) {
  ReflectionValue Ignored;
  return substitute(Ctx, Templ, Args, Result, Ignored);
}

//===----------------------------------------------------------------------===//
// Dispatch
//===----------------------------------------------------------------------===//

/// Reads the \p Count reflections that pointer argument \p ArgNo points to.
static bool readReflections(MetaContext &Ctx, unsigned ArgNo, uint64_t Count,
                            SmallVectorImpl<ReflectionValue> &Out) {
  SmallVector<APValue, 8> Values;
  if (!Ctx.readArray(ArgNo, Count, Values))
    return false;
  for (const APValue &V : Values)
    Out.push_back(V.getReflection());
  return true;
}

bool meta::evaluateMetaSubstitute(unsigned BuiltinID, MetaContext &Ctx,
                                  ArrayRef<MetaArg> Args, APValue &Result,
                                  bool &Handled) {
  ReflectionValue R;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_can_substitute:
  case Builtin::BI__builtin_meta_substitute: {
    Handled = true;
    SmallVector<ReflectionValue, 8> TArgs;
    if (!readReflections(Ctx, 1, Args[2].getInt().getZExtValue(), TArgs))
      return false;
    if (BuiltinID == Builtin::BI__builtin_meta_can_substitute) {
      bool Valid;
      if (!canSubstituteTemplate(Ctx, Args[0].getReflection(), TArgs, Valid))
        return false;
      Result = Ctx.makeBool(Valid);
      return true;
    }
    if (!substituteTemplate(Ctx, Args[0].getReflection(), TArgs, R))
      return false;
    break;
  }
  case Builtin::BI__builtin_meta_reflect_constant:
    Handled = true;
    if (!reflectConstant(Ctx, Args[0].getType(), Args[0].getValue(), R))
      return false;
    break;
  case Builtin::BI__builtin_meta_reflect_object:
    Handled = true;
    if (!reflectObject(Ctx, Args[0].getType(), Args[0].getValue(), R))
      return false;
    break;
  case Builtin::BI__builtin_meta_reflect_function:
    Handled = true;
    if (!reflectFunction(Ctx, Args[0].getValue(), R))
      return false;
    break;
  case Builtin::BI__builtin_meta_extract: {
    Handled = true;
    QualType T = Args[0]
                     .getType()
                     ->getPointeeType()
                     ->castAs<FunctionProtoType>()
                     ->getReturnType();
    return extract(Ctx, T, Args[1].getReflection(), Result);
  }
  case Builtin::BI__builtin_meta_constant_of:
    Handled = true;
    if (!constantOf(Ctx, Args[0].getReflection(), R))
      return false;
    break;
  case Builtin::BI__builtin_meta_object_of:
    Handled = true;
    if (!objectOf(Ctx, Args[0].getReflection(), R))
      return false;
    break;
  default:
    return false;
  }
  Result = APValue(R);
  return true;
}
