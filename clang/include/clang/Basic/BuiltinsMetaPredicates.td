//===--- BuiltinsMetaPredicates.td - Metafunction builtins: Predicates -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The predicates on reflections metafunction builtins (G2). Evaluated by
// clang/lib/AST/Meta/MetaPredicates.cpp; calls checked by
// clang/lib/Sema/SemaMetaPredicates.cpp.
//
//===----------------------------------------------------------------------===//

def MetaIsType : CXXMetaBuiltin<"is_type", "bool(std::meta::info)", [NoThrow]>;
