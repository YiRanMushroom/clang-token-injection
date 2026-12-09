//===--- BuiltinsMetaTypes.td - Metafunction builtins: Types ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The types, traits and layout metafunction builtins (G5). Evaluated by
// clang/lib/AST/Meta/MetaTypes.cpp; calls checked by
// clang/lib/Sema/SemaMetaTypes.cpp.
//
//===----------------------------------------------------------------------===//

// Type traits ([meta.reflection.traits]). The first argument is a kind: an
// index into the trait or transformation table of MetaTypes.cpp, mirrored by
// the enumerations __type_trait and __type_transform of __meta/types.h.

// bool __builtin_meta_type_trait(kind, types, count): the boolean trait kind
// on the count types (reflections of types) types points to.
def MetaTypeTrait : CXXMetaBuiltin<"type_trait",
    "bool(unsigned int, std::meta::info const *, size_t)", [NoThrow]>;
// info __builtin_meta_type_transform(kind, type): the transformation kind of
// the type, without its top-level alias.
def MetaTypeTransform : CXXMetaBuiltin<"type_transform",
    "std::meta::info(unsigned int, std::meta::info)", [NoThrow]>;
def MetaRank : CXXMetaBuiltin<"rank", "size_t(std::meta::info)", [NoThrow]>;
def MetaExtent : CXXMetaBuiltin<"extent",
    "size_t(std::meta::info, unsigned int)", [NoThrow]>;
// int __builtin_meta_type_order(t1, t2): -1, 0 or 1 (std::meta::type_order).
def MetaTypeOrder : CXXMetaBuiltin<"type_order",
    "int(std::meta::info, std::meta::info)", [NoThrow]>;

// Type queries ([meta.reflection.queries]).
def MetaIsCompleteType : CXXMetaBuiltin<"is_complete_type",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsEnumerableType : CXXMetaBuiltin<"is_enumerable_type",
    "bool(std::meta::info)", [NoThrow]>;
// Placeholder types (recon/spec/behavior.md 3.3a).
def MetaIsPlaceholder : CXXMetaBuiltin<"is_placeholder",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsDecltypeAuto : CXXMetaBuiltin<"is_decltype_auto",
    "bool(std::meta::info)", [NoThrow]>;

// Layout ([meta.reflection.layout]). offset_of is the pair
// {__builtin_meta_offset_of(r), __builtin_meta_bit_offset_of(r)}: the offset
// in bytes and the remaining bits.
def MetaOffsetOf : CXXMetaBuiltin<"offset_of",
    "ptrdiff_t(std::meta::info)", [NoThrow]>;
def MetaBitOffsetOf : CXXMetaBuiltin<"bit_offset_of",
    "ptrdiff_t(std::meta::info)", [NoThrow]>;
def MetaSizeOf : CXXMetaBuiltin<"size_of", "size_t(std::meta::info)",
    [NoThrow]>;
def MetaAlignmentOf : CXXMetaBuiltin<"alignment_of",
    "size_t(std::meta::info)", [NoThrow]>;
def MetaBitSizeOf : CXXMetaBuiltin<"bit_size_of", "size_t(std::meta::info)",
    [NoThrow]>;
