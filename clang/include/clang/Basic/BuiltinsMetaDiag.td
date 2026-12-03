//===--- BuiltinsMetaDiag.td - Metafunction builtins: Diag ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The compile-time diagnostics (__builtin_constexpr_diag) metafunction builtins (R12). Evaluated by
// clang/lib/AST/Meta/MetaDiag.cpp; calls checked by
// clang/lib/Sema/SemaMetaDiag.cpp.
//
//===----------------------------------------------------------------------===//

// R10C: an error of a precondition that a function of <meta> checks itself
// (symbol_of, the token functions, current_function, ...): fails the
// evaluation with the note "%0" (the text), and is thrown as
// std::meta::exception exactly like the errors of the builtins
// (InterpBuiltinMeta.cpp throwMetaFailure), so from(), where() and what() are
// found in one place. Called through std::meta::__library_error.
def MetaLibraryError : CXXMetaBuiltin<"library_error",
    "bool(char const*, size_t)", [NoThrow]>;
