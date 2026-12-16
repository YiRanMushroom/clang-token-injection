//===--- BuiltinsMetaNames.td - Metafunction builtins: Names ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The names and source locations metafunction builtins (G1). Evaluated by
// clang/lib/AST/Meta/MetaNames.cpp; calls checked by
// clang/lib/Sema/SemaMetaNames.cpp.
//
//===----------------------------------------------------------------------===//

// Strings are returned as pointers to static NUL-terminated string objects;
// <meta> makes the string_view. The u8 variants are declared with char and
// retyped to const char8_t * by Sema (prototypes have no char8_t), as is
// source_location_of to the type of __builtin_source_location().
def MetaIdentifierOf : CXXMetaBuiltin<"identifier_of",
    "char const*(std::meta::info)", [NoThrow]>;
def MetaU8IdentifierOf : CXXMetaBuiltin<"u8identifier_of",
    "char const*(std::meta::info)", [NoThrow]>;
def MetaHasIdentifier : CXXMetaBuiltin<"has_identifier",
    "bool(std::meta::info)", [NoThrow]>;
def MetaDisplayStringOf : CXXMetaBuiltin<"display_string_of",
    "char const*(std::meta::info)", [NoThrow]>;
def MetaU8DisplayStringOf : CXXMetaBuiltin<"u8display_string_of",
    "char const*(std::meta::info)", [NoThrow]>;
// The enumerator of std::meta::operators, as its value.
def MetaOperatorOf : CXXMetaBuiltin<"operator_of",
    "size_t(std::meta::info)", [NoThrow]>;
def MetaSourceLocationOf : CXXMetaBuiltin<"source_location_of",
    "void const*(std::meta::info)", [NoThrow]>;
// A 64-bit hash of a reflection: FNV-1a over its Itanium mangling as a
// template argument, from "Dm" on (an extension; spec shared with GCC).
def MetaHash : CXXMetaBuiltin<"hash",
    "size_t(std::meta::info)", [NoThrow]>;
// Spec 16e: the name for the linker under the target's ABI.
def MetaLinkageNameOf : CXXMetaBuiltin<"linkage_name_of",
    "char const*(std::meta::info)", [NoThrow]>;
def MetaHasLinkageName : CXXMetaBuiltin<"has_linkage_name",
    "bool(std::meta::info)", [NoThrow]>;
