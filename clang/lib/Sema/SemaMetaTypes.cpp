//===--- SemaMetaTypes.cpp - Sema for metafunctions: Types ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the types, traits and layout metafunction builtins (G5): the checks
// of their calls and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaTypesCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                               bool &Handled) {
  return false;
}

// The trait is built as the corresponding __is_* / __has_* expression would
// be, in a SFINAE context: an ill-formed use (an incomplete type where the
// trait needs a complete one) is an error of the metafunction call, not of
// the program.
std::optional<bool> MetaSemaImpl::evaluateTypeTrait(TypeTrait Kind,
                                                    ArrayRef<QualType> Args,
                                                    SourceLocation Loc) {
  SmallVector<TypeSourceInfo *, 4> TInfos;
  for (QualType T : Args)
    TInfos.push_back(S.Context.getTrivialTypeSourceInfo(T, Loc));
  Sema::SFINAETrap Trap(S);
  ExprResult R = S.BuildTypeTrait(Kind, Loc, TInfos, Loc);
  if (R.isInvalid() || Trap.hasErrorOccurred())
    return std::nullopt;
  const auto *TTE = cast<TypeTraitExpr>(R.get());
  if (TTE->isValueDependent())
    return std::nullopt;
  return TTE->getBoolValue();
}

// As the corresponding __remove_cv(T) / __decay(T) / ... type, in a SFINAE
// context (make_signed of bool is ill-formed, say).
QualType MetaSemaImpl::transformType(UnaryTransformType::UTTKind Kind,
                                     QualType T, SourceLocation Loc) {
  Sema::SFINAETrap Trap(S);
  QualType R = S.BuildUnaryTransformType(T, Kind, Loc);
  if (R.isNull() || Trap.hasErrorOccurred())
    return QualType();
  return R;
}
