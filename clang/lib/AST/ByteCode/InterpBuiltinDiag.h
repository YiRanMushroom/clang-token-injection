//===--- InterpBuiltinDiag.h - __builtin_constexpr_diag in the VM -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_INTERPBUILTINDIAG_H
#define LLVM_CLANG_AST_INTERP_INTERPBUILTINDIAG_H

#include "Source.h"

namespace clang {
class CallExpr;

namespace interp {
class InterpState;

/// Interprets __builtin_constexpr_diag (P2758, R12): pops the arguments and,
/// in a manifestly constant evaluation, emits the message. An error ends the
/// evaluation.
bool interp__builtin_constexpr_diag(InterpState &S, CodePtr OpPC,
                                    const CallExpr *Call);

} // namespace interp
} // namespace clang

#endif // LLVM_CLANG_AST_INTERP_INTERPBUILTINDIAG_H
