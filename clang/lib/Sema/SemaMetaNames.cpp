//===--- SemaMetaNames.cpp - Sema for metafunctions: Names ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the names and source locations metafunction builtins (G1): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaNamesCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                               bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_u8identifier_of:
  case Builtin::BI__builtin_meta_u8display_string_of:
    // Declared returning const char * (builtin prototypes have no char8_t).
    Handled = true;
    TheCall->setType(S.Context.getPointerType(S.Context.Char8Ty.withConst()));
    return false;
  case Builtin::BI__builtin_meta_source_location_of: {
    // Returns what __builtin_source_location() returns: a pointer to a
    // std::source_location::__impl object, from which <meta> makes the
    // std::source_location with source_location::current(ptr). The type is
    // found (and its absence diagnosed) as for __builtin_source_location().
    Handled = true;
    // With a library whose source_location has no __impl (the MS STL),
    // <meta> declares std::meta::__location in its place (exception.h).
    if (NamespaceDecl *Meta = S.lookupStdMetaNamespace())
      for (NamedDecl *ND :
           Meta->lookup(&S.Context.Idents.get("__location")))
        if (auto *RD = dyn_cast<CXXRecordDecl>(ND);
            RD && RD->isCompleteDefinition()) {
          TheCall->setType(S.Context.getPointerType(
              S.Context.getCanonicalTagType(RD).withConst()));
          return false;
        }
    ExprResult SL =
        S.ActOnSourceLocExpr(SourceLocIdentKind::SourceLocStruct,
                             TheCall->getBeginLoc(), TheCall->getEndLoc());
    if (SL.isInvalid())
      return true;
    TheCall->setType(SL.get()->getType());
    return false;
  }
  default:
    return false;
  }
}
