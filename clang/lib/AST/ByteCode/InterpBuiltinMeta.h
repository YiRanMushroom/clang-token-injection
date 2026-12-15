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
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"

namespace clang {
class APValue;
class CallExpr;
class TokenInjectionSema;

namespace interp {
class InterpState;

/// Interprets a call of the metafunction builtin \p BuiltinID: pops the
/// arguments, evaluates the call with the evaluator-independent core
/// (Meta/MetaEval.h) and pushes the result.
bool InterpretMetaBuiltin(InterpState &S, CodePtr OpPC, const CallExpr *Call,
                          unsigned BuiltinID);

/// The services through which the evaluation \p S may request token
/// injection effects, or null if effects are refused in it
/// (clang/AST/TokenInjectionSema.h): it is not language-mandated (no
/// SemaProxy), it checks for a potential constant expression or for undefined
/// behavior, or it is speculative. Refusal comes without a note, so that a
/// function containing the effect is not "never a constant expression".
TokenInjectionSema *getEffectsHost(const InterpState &S);

/// Evaluates \p E, a constant expression on its own, as an evaluation nested
/// in the running evaluation \p Parent (G6-NESTED): a separate state on the
/// same Context, with the parent's Sema proxy if the parent may have effects.
/// Its failure notes become the parent's. Only values that are constant
/// expression results cross: \p E cannot refer to objects of the parent.
bool evaluateNested(InterpState &Parent, const Expr *E, ConstantExprKind Kind,
                    APValue &Result);

/// Whether \p BuiltinID is a std::meta::raw primitive
/// (clang/include/clang/Basic/BuiltinsMetaRaw.td).
/// The IDs are in name order: raw_alloc is the first, raw_view the last.
inline bool isRawBuiltin(unsigned BuiltinID) {
  return BuiltinID >= Builtin::BI__builtin_meta_raw_alloc &&
         BuiltinID <= Builtin::BI__builtin_meta_raw_view;
}

/// New raw memory of \p Bytes bytes, as std::meta::raw::alloc at \p Call
/// gives it (InterpBuiltinRaw.cpp); null if there is none.
void *allocateRaw(InterpState &S, const CallExpr *Call, uint64_t Bytes);

/// Interprets a call of the std::meta::raw primitive \p BuiltinID
/// (InterpBuiltinRaw.cpp).
bool InterpretRawBuiltin(InterpState &S, CodePtr OpPC, const CallExpr *Call,
                         unsigned BuiltinID);

/// Interprets __builtin_meta_raw_gather(dst, capacity, r, query, scope,
/// designating_class): the reflections members_gather gives for the last
/// four arguments, written to raw memory at dst if they are at most capacity;
/// pushes their number.
bool InterpretRawGather(InterpState &S, CodePtr OpPC, const CallExpr *Call);

/// Interprets __builtin_ti_test_generic2(^^v), the test hook of
/// evaluateNested.
bool interpretNestedEvaluationTestHook(InterpState &S, CodePtr OpPC,
                                       const CallExpr *Call);

} // namespace interp
} // namespace clang

#endif // LLVM_CLANG_AST_INTERP_INTERPBUILTINMETA_H
