//===--- BuiltinsMetaDefine.td - Metafunction builtins: Define --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The define_aggregate and define_static_* metafunction builtins (R5). Evaluated by
// clang/lib/AST/Meta/MetaDefine.cpp; calls checked by
// clang/lib/Sema/SemaMetaDefine.cpp.
//
//===----------------------------------------------------------------------===//

// [meta.reflection.define.aggregate] data_member_spec(type, options), with
// data_member_options decomposed by <meta>:
//   (info type, const CharT *name, size_t name_len, bool has_name,
//    bool has_alignment, int alignment, bool has_width, int width,
//    bool no_unique_address)
// The name is a char or char8_t string (hence CustomTypeChecking).
def MetaDataMemberSpec : CXXMetaBuiltin<"data_member_spec",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;
// define_aggregate(class_type, members): the members as (const info *, size_t).
// Only from a consteval block (P2996R13 [expr.const]).
def MetaDefineAggregate : CXXMetaBuiltin<"define_aggregate",
    "std::meta::info(std::meta::info, std::meta::info const*, size_t)",
    [NoThrow]>;
