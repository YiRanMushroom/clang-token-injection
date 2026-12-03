//===--- SemaMetaTypes.cpp - Sema for metafunctions: Types ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the types, traits and layout metafunction builtins (G5): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaTypesCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

std::optional<bool> MetaSemaImpl::evaluateTypeTrait(TypeTrait Kind,
                                                    ArrayRef<QualType> Args,
                                                    SourceLocation Loc) {
  return std::nullopt; // Stub until G5.
}

QualType MetaSemaImpl::transformType(UnaryTransformType::UTTKind Kind,
                                     QualType T, SourceLocation Loc) {
  return QualType(); // Stub until G5.
}
