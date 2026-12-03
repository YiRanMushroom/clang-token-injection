//===----- SemaReflection.h - Semantic analysis for C++26 reflection ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares semantic analysis for C++26 reflection (P2996 and the
/// papers built on it). The type-id form of '^^' stays in Sema
/// (Sema::BuildCXXReflectExpr(TypeSourceInfo *)).
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMAREFLECTION_H
#define LLVM_CLANG_SEMA_SEMAREFLECTION_H

#include "clang/AST/Reflection.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"

namespace clang {

class CXXScopeSpec;
class NamedDecl;
class UnqualifiedId;
class UnresolvedLookupExpr;

class SemaReflection : public SemaBase {
public:
  SemaReflection(Sema &S);

  // ===== R1: reflect-expressions ('^^') =====

  /// '^^' followed by a reflection-name or an id-expression ('^^x',
  /// '^^ns::f', '^^C', '^^T::m', '^^template X').
  ExprResult ActOnCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceLocation TemplateKWLoc,
                                 CXXScopeSpec &SS, UnqualifiedId &Id);

  /// '^^::'.
  ExprResult ActOnCXXReflectGlobalNamespace(SourceLocation CaretCaretLoc,
                                            SourceLocation ColonColonLoc);

  /// Builds a reflect-expression designating the entity that the declaration
  /// \p D (found by lookup, or the result of template instantiation)
  /// declares. Diagnoses declarations that cannot be reflected.
  /// \p IsReflectionName says whether the operand was written as a
  /// reflection-name (an identifier, possibly qualified, without template
  /// arguments), which matters for using-declarations and overload sets.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceRange OperandRange, NamedDecl *D,
                                 bool IsReflectionName, bool IsQualified);

  /// Builds a reflect-expression of a template name.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceRange OperandRange, TemplateName Name);

  /// Builds a reflect-expression whose operand is an id-expression: a
  /// DeclRefExpr, an UnresolvedLookupExpr naming one function or a template,
  /// or (in a template) a dependent id-expression kept until instantiation.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc, Expr *E);

private:
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 UnresolvedLookupExpr *ULE);
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAREFLECTION_H
