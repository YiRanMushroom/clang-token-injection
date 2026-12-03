//===--- SemaMetaDefine.cpp - Sema for metafunctions: Define --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the define_aggregate and define_static_* metafunction builtins (R5): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaDefineCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

CXXRecordDecl *MetaSemaImpl::defineAggregate(
    CXXRecordDecl *IncompleteDecl,
    ArrayRef<const ReflectedDataMemberSpec *> MemberSpecs, Decl *ContainingDecl,
    SourceLocation DefinitionLoc) {
  return nullptr; // Stub until R5.
}
