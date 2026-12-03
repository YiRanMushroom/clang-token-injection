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
class SourceLocation;

namespace interp {
class InterpState;

/// Whether an evaluation reports a diagnostic of the program made while it
/// runs: a P2758 message, or an error that the GCC implementation reports
/// where it finds it and recovers from (a stray token in the text of
/// std::meta::tokenize).
enum class ReportMode {
  /// Report it at the location given.
  Report,
  /// Go on without reporting: the potential-constant check of a constexpr
  /// function (a call that reports an error can still be part of a constant
  /// expression).
  Silent,
  /// An evaluation that does not report (not in a constant context, or not
  /// gathering notes: a probe or a speculation). An error ends it, so that
  /// the evaluation the language requires reports it.
  NotReporting,
};

/// The report mode of the evaluation \p S at \p OpPC, and in \p Loc where it
/// reports: the call being evaluated (with \p AtCaller, the call of its
/// caller), then out of system headers, where warnings would be suppressed
/// (the facade of a library).
ReportMode getReportMode(InterpState &S, CodePtr OpPC, bool AtCaller,
                         SourceLocation &Loc);

/// Interprets __builtin_constexpr_diag (P2758, R12): pops the arguments and,
/// in a manifestly constant evaluation, emits the message. An error ends the
/// evaluation.
bool interp__builtin_constexpr_diag(InterpState &S, CodePtr OpPC,
                                    const CallExpr *Call);

} // namespace interp
} // namespace clang

#endif // LLVM_CLANG_AST_INTERP_INTERPBUILTINDIAG_H
