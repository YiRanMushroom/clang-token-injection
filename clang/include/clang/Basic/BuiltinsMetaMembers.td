//===--- BuiltinsMetaMembers.td - Metafunction builtins: Members -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The members, scopes and templates metafunction builtins (G3). Evaluated by
// clang/lib/AST/Meta/MetaMembers.cpp; calls checked by
// clang/lib/Sema/SemaMetaMembers.cpp.
//
//===----------------------------------------------------------------------===//

def MetaTypeOf : CXXMetaBuiltin<"type_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaDeclaredTypeOf : CXXMetaBuiltin<"declared_type_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaParentOf : CXXMetaBuiltin<"parent_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaHasParent : CXXMetaBuiltin<"has_parent",
    "bool(std::meta::info)", [NoThrow]>;
def MetaDealias : CXXMetaBuiltin<"dealias",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaTemplateOf : CXXMetaBuiltin<"template_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
// has_template_arguments is a predicate (G2, BuiltinsMetaPredicates.td).

// The vector<info> queries, gathered natively (c++26-milestone.md section
// 5.2): members_gather(dst, capacity, r, query, scope, designating_class)
// gives the number of reflections the query (meta::MemberQuery) yields for r
// in the access context (scope, designating_class); with a non-null dst, it
// also writes them to dst[0 .. capacity), and capacity must be that number.
def MetaMembersGather : CXXMetaBuiltin<"members_gather",
    "size_t(std::meta::info*, size_t, std::meta::info, unsigned int, "
    "std::meta::info, std::meta::info)", [NoThrow]>;
