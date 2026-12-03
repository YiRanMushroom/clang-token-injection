//===--- SemaMetaAnnotations.cpp - Sema for metafunctions: Annotations ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the annotations (P3394) metafunction builtins (R7): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaAnnotationsCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

Attr *MetaSemaImpl::annotate(Decl *TargetDecl, const APValue &Value,
                             Decl *ContainingDecl,
                             SourceLocation DefinitionLoc) {
  return nullptr; // Stub until R7.
}

AttributeCommonInfo *MetaSemaImpl::synthesizeAnnotation(Expr *CE,
                                                        SourceLocation Loc) {
  return nullptr; // Stub until R7.
}
