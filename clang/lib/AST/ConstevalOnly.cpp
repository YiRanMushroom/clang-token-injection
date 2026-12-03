//===--- ConstevalOnly.cpp - P4101 consteval-only values ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The walk over evaluated values for consteval-only constituents (P4101R1
// [expr.const.const]); see ConstevalOnly.h. Written for this port; the rules
// follow P4101R1 and the GCC fork's consteval_only_value_p / consteval_only_p
// (gcc/cp/reflect.cc, commit 127bd0f4082), whose behaviour this matches (no
// code taken). Barry Revzin's brevzin/llvm-project@25fef1b0
// (Sema::APValueContainsConstevalOnlyValue) was read for comparison; unlike it,
// this walk classifies the targets of pointers and references by value
// (immediate objects), not by a consteval variable mark.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ConstevalOnly.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

namespace {

class Walker {
  const ASTContext &Ctx;
  ConstevalOnlyVisitor Visit;
  SmallVectorImpl<ConstevalOnlyPathEntry> &Path;
  /// Complete objects whose immediacy is being computed (cycles through
  /// pointers: `constexpr S s{&s};`). A cycle by itself does not make an
  /// object immediate, so an object in progress counts as not immediate.
  llvm::SmallPtrSetImpl<const void *> &InProgress;

public:
  Walker(const ASTContext &Ctx, ConstevalOnlyVisitor Visit,
         SmallVectorImpl<ConstevalOnlyPathEntry> &Path,
         llvm::SmallPtrSetImpl<const void *> &InProgress)
      : Ctx(Ctx), Visit(Visit), Path(Path), InProgress(InProgress) {}

  /// Returns false if the visitor stopped the walk.
  bool walk(const APValue &V, QualType T) {
    switch (V.getKind()) {
    case APValue::None:
    case APValue::Indeterminate:
    case APValue::Int:
    case APValue::Float:
    case APValue::FixedPoint:
    case APValue::ComplexInt:
    case APValue::ComplexFloat:
    // Vector and matrix elements are arithmetic.
    case APValue::Vector:
    case APValue::Matrix:
    case APValue::AddrLabelDiff:
      return true;

    case APValue::Reflection:
      if (V.getReflection().isNull())
        return true;
      return report(ConstevalOnlyKind::Reflection, V, T, nullptr);

    case APValue::LValue:
      return walkLValue(V, T);

    case APValue::MemberPointer: {
      // A pointer to a data member does not point to an object.
      const auto *FD =
          dyn_cast_if_present<FunctionDecl>(V.getMemberPointerDecl());
      if (FD && FD->isImmediateFunction())
        return report(ConstevalOnlyKind::FunctionPointer, V, T, FD);
      return true;
    }

    case APValue::Array: {
      QualType ElemT;
      if (!T.isNull())
        if (const ArrayType *AT = Ctx.getAsArrayType(T))
          ElemT = AT->getElementType();
      for (unsigned I = 0, N = V.getArrayInitializedElts(); I != N; ++I) {
        Path.push_back({nullptr, I});
        bool Continue = walk(V.getArrayInitializedElt(I), ElemT);
        Path.pop_back();
        if (!Continue)
          return false;
      }
      if (V.hasArrayFiller()) {
        Path.push_back({nullptr, V.getArrayInitializedElts()});
        bool Continue = walk(V.getArrayFiller(), ElemT);
        Path.pop_back();
        if (!Continue)
          return false;
      }
      return true;
    }

    case APValue::Struct: {
      const CXXRecordDecl *RD = T.isNull() ? nullptr : T->getAsCXXRecordDecl();
      if (RD)
        RD = RD->getDefinition();
      const CXXBaseSpecifier *Base = RD ? RD->bases_begin() : nullptr;
      for (unsigned I = 0, N = V.getStructNumBases(); I != N; ++I) {
        QualType BaseT = Base ? Base[I].getType() : QualType();
        Path.push_back({BaseT.isNull() ? nullptr : BaseT->getAsCXXRecordDecl(),
                        I});
        bool Continue = walk(V.getStructBase(I), BaseT);
        Path.pop_back();
        if (!Continue)
          return false;
      }
      auto Field = RD ? RD->field_begin() : RecordDecl::field_iterator();
      for (unsigned I = 0, N = V.getStructNumFields(); I != N; ++I) {
        const FieldDecl *FD = RD ? *Field++ : nullptr;
        Path.push_back({FD, I});
        bool Continue =
            walk(V.getStructField(I), FD ? FD->getType() : QualType());
        Path.pop_back();
        if (!Continue)
          return false;
      }
      return true;
    }

    case APValue::Union: {
      const FieldDecl *FD = V.getUnionField();
      if (!FD)
        return true;
      Path.push_back({FD, FD->getFieldIndex()});
      bool Continue = walk(V.getUnionValue(), FD->getType());
      Path.pop_back();
      return Continue;
    }
    }
    llvm_unreachable("unknown APValue kind");
  }

  /// Whether the complete object designated by \p B is an immediate object.
  bool isImmediateObject(APValue::LValueBase B) {
    if (const auto *VD = dyn_cast_if_present<VarDecl>(
            B.dyn_cast<const ValueDecl *>()))
      return isImmediateVariable(VD);
    if (const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            B.dyn_cast<const ValueDecl *>()))
      return valueHasConstituent(TPO, TPO->getValue(), TPO->getType());
    if (const auto *MTE = dyn_cast_if_present<MaterializeTemporaryExpr>(
            B.dyn_cast<const Expr *>()))
      if (const APValue *TV = MTE->getOrCreateValue(/*MayCreate=*/false))
        return valueHasConstituent(MTE, *TV, MTE->getType());
    // Functions (handled by the caller), string and compound literals,
    // typeid objects, dynamic allocations (which cannot outlive the
    // evaluation that made them).
    return false;
  }

  bool isImmediateVariable(const VarDecl *VD) {
    // A parameter has no value of its own: its initializer slot holds the
    // default argument, and the parameters CodeGen synthesizes have neither a
    // context nor redeclarations to walk (after a PCH, walking them would ask
    // the AST reader to complete a chain it cannot place).
    if (isa<ParmVarDecl, ImplicitParamDecl>(VD))
      return false;
    const VarDecl *Def = nullptr;
    if (!VD->getAnyInitializer(Def) || !Def)
      return false;
    EvaluatedStmt *ES = Def->getEvaluatedStmt();
    if (ES && ES->CheckedForConstevalOnly)
      return ES->HasConstevalOnlyValue;
    if (Def->getInit()->isValueDependent())
      return false;
    const APValue *Val = Def->getEvaluatedValue();
    if (!Val && Def->isUsableInConstantExpressions(Ctx))
      Val = Def->evaluateValue();
    if (!Val)
      return false;
    bool Result = valueHasConstituent(Def, *Val, Def->getType());
    // Cache only a result that does not depend on an object still in
    // progress (top level of the recursion).
    if (InProgress.empty()) {
      ES = Def->ensureEvaluatedStmt();
      ES->CheckedForConstevalOnly = true;
      ES->HasConstevalOnlyValue = Result;
    }
    return Result;
  }

private:
  bool walkLValue(const APValue &V, QualType T) {
    if (V.isNullPointer())
      return true;
    APValue::LValueBase B = V.getLValueBase();
    if (!B)
      return true;
    bool IsRef = !T.isNull() && T->isReferenceType();
    if (const auto *FD = dyn_cast_if_present<FunctionDecl>(
            B.dyn_cast<const ValueDecl *>())) {
      if (!FD->isImmediateFunction())
        return true;
      return report(IsRef ? ConstevalOnlyKind::FunctionReference
                          : ConstevalOnlyKind::FunctionPointer,
                    V, T, FD);
    }
    if (!isImmediateObject(B))
      return true;
    return report(IsRef ? ConstevalOnlyKind::ObjectReference
                        : ConstevalOnlyKind::ObjectPointer,
                  V, T, B.dyn_cast<const ValueDecl *>());
  }

  /// Whether the value \p V of the complete object \p Key has a
  /// consteval-only constituent (a nested walk with its own path).
  bool valueHasConstituent(const void *Key, const APValue &V, QualType T) {
    if (!InProgress.insert(Key).second)
      return false;
    SmallVector<ConstevalOnlyPathEntry, 8> NestedPath;
    bool Found = false;
    // A named lambda: the walker keeps only a function_ref to it.
    auto OnFound = [&](const ConstevalOnlyConstituent &) {
      Found = true;
      return false;
    };
    Walker Nested(Ctx, OnFound, NestedPath, InProgress);
    Nested.walk(V, T);
    InProgress.erase(Key);
    return Found;
  }

  bool report(ConstevalOnlyKind K, const APValue &V, QualType T,
              const ValueDecl *Entity) {
    return Visit(ConstevalOnlyConstituent{K, &V, T, Entity, Path});
  }
};

} // namespace

bool clang::visitConstevalOnlyConstituents(const ASTContext &Ctx,
                                           const APValue &V, QualType T,
                                           ConstevalOnlyVisitor Visit) {
  SmallVector<ConstevalOnlyPathEntry, 8> Path;
  llvm::SmallPtrSet<const void *, 4> InProgress;
  return Walker(Ctx, Visit, Path, InProgress).walk(V, T);
}

bool clang::hasConstevalOnlyConstituent(const ASTContext &Ctx,
                                        const APValue &V, QualType T) {
  return !visitConstevalOnlyConstituents(
      Ctx, V, T, [](const ConstevalOnlyConstituent &) { return false; });
}

std::optional<ConstevalOnlyConstituent> clang::findConstevalOnlyConstituent(
    const ASTContext &Ctx, const APValue &V, QualType T,
    SmallVectorImpl<ConstevalOnlyPathEntry> &PathStorage) {
  std::optional<ConstevalOnlyConstituent> Result;
  visitConstevalOnlyConstituents(
      Ctx, V, T, [&](const ConstevalOnlyConstituent &C) {
        PathStorage.assign(C.Path.begin(), C.Path.end());
        Result = C;
        Result->Path = PathStorage;
        return false;
      });
  return Result;
}

bool clang::isImmediateObject(const ASTContext &Ctx, APValue::LValueBase B) {
  SmallVector<ConstevalOnlyPathEntry, 8> Path;
  llvm::SmallPtrSet<const void *, 4> InProgress;
  return Walker(
             Ctx, [](const ConstevalOnlyConstituent &) { return true; }, Path,
             InProgress)
      .isImmediateObject(B);
}

bool clang::isImmediateVariable(const ASTContext &Ctx, const VarDecl *VD) {
  SmallVector<ConstevalOnlyPathEntry, 8> Path;
  llvm::SmallPtrSet<const void *, 4> InProgress;
  return Walker(
             Ctx, [](const ConstevalOnlyConstituent &) { return true; }, Path,
             InProgress)
      .isImmediateVariable(VD);
}

void clang::printConstevalOnlyPath(raw_ostream &OS,
                                   ArrayRef<ConstevalOnlyPathEntry> Path) {
  bool First = true;
  for (const ConstevalOnlyPathEntry &E : Path) {
    if (!E.D) {
      OS << '[' << E.Index << ']';
    } else if (const auto *FD = dyn_cast<FieldDecl>(E.D)) {
      if (!First)
        OS << '.';
      if (FD->getDeclName())
        OS << FD->getName();
      else
        OS << "<unnamed member " << E.Index << '>';
    } else {
      if (!First)
        OS << '.';
      OS << cast<NamedDecl>(E.D)->getName() << "::";
      First = true;
      continue;
    }
    First = false;
  }
}
