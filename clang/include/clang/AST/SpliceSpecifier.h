//===- SpliceSpecifier.h - C++26 splice-specifiers --------------*- C++ -*-===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares SpliceSpecifier, a C++26 splice-specifier '[: r :]' or
// splice-specialization-specifier '[: r :]<args>'.
//
// Adapted from Bloomberg's clang-p2996 fork as rebased onto trunk by Barry
// Revzin (brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3dae, clang/include/clang/AST/SpliceSpecifier.h): the operand is held
// as a Stmt so that splice expressions can expose it as their child, and the
// dependence is computed from the operand and template arguments instead of a
// separate dependence kind.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_SPLICESPECIFIER_H
#define LLVM_CLANG_AST_SPLICESPECIFIER_H

#include "clang/AST/DependenceFlags.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"

namespace clang {

class ASTContext;
struct ASTTemplateArgumentListInfo;
class Expr;
class Stmt;
class TemplateArgumentLoc;

/// What follows a splice-expression, or the splice naming the member of a
/// class member access: nothing of note, or an argument list that makes it
/// the callee of a call. Under -fsplice-ctor-dtor only a callee may designate
/// a constructor ('[: c :](args)', '[: c :]{args}') or a destructor
/// ('obj.[: d :]()'); the form is kept in the node so that a dependent splice
/// is checked the same way when it is resolved.
enum class SpliceCallForm : unsigned char {
  None,
  /// Followed by '('.
  Parens,
  /// Followed by '{' (list-initialization by a constructor).
  Braces,
};

/// A C++26 splice-specifier ('[: constant-expression :]'), possibly followed
/// by a template argument list (a splice-specialization-specifier).
///
/// The operand is a converted constant expression of type std::meta::info.
/// Splice-specifiers are allocated in the ASTContext and are immutable once
/// built; the parser carries one in a tok::annot_splice token, and the users
/// of a splice (expressions here, types, nested-name-specifiers and namespace
/// names in R2B) hold a pointer to it.
class alignas(void *) SpliceSpecifier {
  SourceLocation LSpliceLoc;
  SourceLocation RSpliceLoc;
  Stmt *Operand;
  /// Null unless this is a splice-specialization-specifier.
  const ASTTemplateArgumentListInfo *TemplateArgs;

  SpliceSpecifier(SourceLocation LSpliceLoc, Expr *Operand,
                  SourceLocation RSpliceLoc,
                  const ASTTemplateArgumentListInfo *TemplateArgs);

public:
  /// \p TemplateArgs is null for a plain splice-specifier.
  static SpliceSpecifier *Create(const ASTContext &C, SourceLocation LSpliceLoc,
                                 Expr *Operand, SourceLocation RSpliceLoc,
                                 const ASTTemplateArgumentListInfo *TemplateArgs);

  Expr *getOperand() const;
  /// The operand as a child slot of the expression that owns this splice.
  Stmt **getOperandSlot() { return &Operand; }

  SourceLocation getLSpliceLoc() const { return LSpliceLoc; }
  SourceLocation getRSpliceLoc() const { return RSpliceLoc; }

  bool isSpecialization() const { return TemplateArgs != nullptr; }
  const ASTTemplateArgumentListInfo *getTemplateArgs() const {
    return TemplateArgs;
  }
  ArrayRef<TemplateArgumentLoc> template_arguments() const;
  SourceLocation getLAngleLoc() const;
  SourceLocation getRAngleLoc() const;

  /// The dependence of the operand and the template arguments.
  ExprDependence getDependence() const;
  /// Whether what the splice designates depends on a template parameter: the
  /// operand is type- or value-dependent, or a template argument is
  /// dependent.
  bool isDependent() const;
  /// Whether the operand or a template argument contains an unexpanded
  /// parameter pack.
  bool containsUnexpandedParameterPack() const;
  /// Whether the operand or a template argument contains errors.
  bool containsErrors() const;

  SourceLocation getBeginLoc() const { return LSpliceLoc; }
  SourceLocation getEndLoc() const {
    return isSpecialization() ? getRAngleLoc() : RSpliceLoc;
  }
  SourceRange getSourceRange() const {
    return SourceRange(getBeginLoc(), getEndLoc());
  }
};

} // namespace clang

#endif // LLVM_CLANG_AST_SPLICESPECIFIER_H
