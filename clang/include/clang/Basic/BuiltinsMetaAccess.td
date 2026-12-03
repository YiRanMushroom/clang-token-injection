//===--- BuiltinsMetaAccess.td - Metafunction builtins: Access --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The access contexts metafunction builtins (G4). Evaluated by
// clang/lib/AST/Meta/MetaAccess.cpp; calls checked by
// clang/lib/Sema/SemaMetaAccess.cpp.
//
//===----------------------------------------------------------------------===//

// The scope of access_context::current(): the function, class or namespace
// whose scope encloses the call of the function that calls this builtin.
def MetaAccessContext : CXXMetaBuiltin<"access_context",
    "std::meta::info()", [NoThrow]>;
// is_accessible(r, ctx), with ctx decomposed into its scope and designating
// class.
def MetaIsAccessible : CXXMetaBuiltin<"is_accessible",
    "bool(std::meta::info, std::meta::info, std::meta::info)", [NoThrow]>;
// The precondition of access_context::via: returns its argument if it is the
// null reflection or a reflection of a complete class type.
def MetaCheckDesignatingClass : CXXMetaBuiltin<"check_designating_class",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaIsPublic : CXXMetaBuiltin<"is_public",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsProtected : CXXMetaBuiltin<"is_protected",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsPrivate : CXXMetaBuiltin<"is_private",
    "bool(std::meta::info)", [NoThrow]>;
