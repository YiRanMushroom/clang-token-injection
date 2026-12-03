//===--- BuiltinsMetaAnnotations.td - Metafunction builtins: Annotations -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The annotations (P3394) metafunction builtins (R7). Evaluated by
// clang/lib/AST/Meta/MetaAnnotations.cpp; calls checked by
// clang/lib/Sema/SemaMetaAnnotations.cpp.
//
//===----------------------------------------------------------------------===//

// [meta.reflection.annotation]: is_annotation. annotations_of and
// annotations_of_with_type are query 8 of the native gather
// (meta::MemberQuery::Annotations, BuiltinsMetaMembers.td members_gather).
def MetaIsAnnotation : CXXMetaBuiltin<"is_annotation",
    "bool(std::meta::info)", [NoThrow]>;
