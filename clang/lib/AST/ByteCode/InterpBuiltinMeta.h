//===--- InterpBuiltinMeta.h - Metafunction builtins in the VM --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_INTERPBUILTINMETA_H
#define LLVM_CLANG_AST_INTERP_INTERPBUILTINMETA_H

#include "Source.h"

namespace clang {
class CallExpr;

namespace interp {
class InterpState;

/// Interprets a call of the metafunction builtin \p BuiltinID: pops the
/// arguments, evaluates the call with the evaluator-independent core
/// (Meta/MetaEval.h) and pushes the result.
bool InterpretMetaBuiltin(InterpState &S, CodePtr OpPC, const CallExpr *Call,
                          unsigned BuiltinID);

} // namespace interp
} // namespace clang

#endif // LLVM_CLANG_AST_INTERP_INTERPBUILTINMETA_H
