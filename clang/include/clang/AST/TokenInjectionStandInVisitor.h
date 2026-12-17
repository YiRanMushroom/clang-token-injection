//===--- TokenInjectionStandInVisitor.h - Stand-ins in a traversal -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A RecursiveASTVisitor that walks the parsed code standing for code the
// parser kept or rewrote (TokenInjectionStandIn.h): a kept body by its
// instantiation's, the members of a kept member list by a specialization's,
// a `static { }` block by the code written in it.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONSTANDINVISITOR_H
#define LLVM_CLANG_AST_TOKENINJECTIONSTANDINVISITOR_H

#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/TokenInjectionStandIn.h"

namespace clang {

template <class Derived>
class TokenInjectionStandInVisitor : public RecursiveASTVisitor<Derived> {
  using Base = RecursiveASTVisitor<Derived>;

public:
  bool TraverseStmt(Stmt *S, typename Base::DataRecursionQueue *Queue = nullptr) {
    if (Stmt *StandIn = getKeptBodyStandIn(S))
      S = StandIn;
    return Base::TraverseStmt(S, Queue);
  }
  bool TraverseDecl(Decl *D) {
    if (D)
      if (Stmt *Block = getStaticBlockCode(D))
        return this->getDerived().TraverseStmt(Block);
    return Base::TraverseDecl(D);
  }
  bool TraverseCXXRecordDecl(CXXRecordDecl *RD) {
    if (!Base::TraverseCXXRecordDecl(RD))
      return false;
    if (CXXRecordDecl *StandIn = getKeptMembersStandIn(RD))
      for (Decl *D : StandIn->decls())
        if (!this->getDerived().TraverseDecl(D))
          return false;
    return true;
  }
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENINJECTIONSTANDINVISITOR_H
