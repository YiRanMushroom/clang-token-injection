//===--- ConstexprErroneous.h - Constexpr-erroneous evaluations -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Copyright 2026 Jump Trading LLC
//
//===----------------------------------------------------------------------===//
//
// Recognizes a constexpr-erroneous evaluation (P2758): one that ended at a
// kind-2 __builtin_constexpr_diag (std::consteval_error_str), which already
// reported the error.
//
// Adapted from brevzin/llvm-project, branch compiler-explorer/barry, commit
// b451ec14 (Expr::isConstexprErroneous in clang/include/clang/AST/Expr.h and
// clang/lib/AST/ExprConstant.cpp), moved into this header so that Expr.h
// stays unchanged.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_CONSTEXPRERRONEOUS_H
#define LLVM_CLANG_SEMA_CONSTEXPRERRONEOUS_H

#include "clang/Basic/DiagnosticAST.h"
#include "clang/Basic/PartialDiagnostic.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"

namespace clang {

/// Whether the notes from a failed evaluation say that it is
/// constexpr-erroneous: it ended at an error message, which already made the
/// program ill-formed, so the caller should not diagnose the expression as
/// non-constant on top of it, but treat it as invalid.
inline bool isConstexprErroneous(ArrayRef<PartialDiagnosticAt> Notes) {
  return llvm::any_of(Notes, [](const PartialDiagnosticAt &Note) {
    return Note.second.getDiagID() == diag::note_constexpr_erroneous;
  });
}

} // namespace clang

#endif // LLVM_CLANG_SEMA_CONSTEXPRERRONEOUS_H
