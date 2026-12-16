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
//    bool no_unique_address, const info *annotations, size_t n_annotations)
// The name is a char or char8_t string (hence CustomTypeChecking).
def MetaDataMemberSpec : CXXMetaBuiltin<"data_member_spec",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;
// define_aggregate(class_type, members): the members as (const info *, size_t).
// Only from a consteval block (P2996R13 [expr.const]).
def MetaDefineAggregate : CXXMetaBuiltin<"define_aggregate",
    "std::meta::info(std::meta::info, std::meta::info const*, size_t)",
    [NoThrow]>;

// [meta.define.static] (P3491) reflect_constant_array(r), reflect_constant_string(r)
// and define_static_*: (info T, const info *elems, size_t n) with n > 0 and
// each elems[i] a reflection of a value or object of type T (reflect_constant
// results): the template parameter object of type const T[n] holding them.
def MetaReflectConstantArray : CXXMetaBuiltin<"reflect_constant_array",
    "std::meta::info(std::meta::info, std::meta::info const*, size_t)",
    [NoThrow]>;
// reflect_constant_array_of(info T, const T *p, size_t n, bool zero_terminated),
// T an arithmetic or enumeration type: reflect_constant_array of the n values
// p[0], ..., p[n - 1], and of T() after them when zero_terminated, read in one
// go (<meta> reflect_constant_array and reflect_constant_string of a
// contiguous range, so define_static_array and define_static_string).
def MetaReflectConstantArrayOf : CXXMetaBuiltin<"reflect_constant_array_of",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;
// [meta.string.literal] is_string_literal(p) for a pointer to a character type.
def MetaIsStringLiteral : CXXMetaBuiltin<"is_string_literal",
    "bool(...)", [NoThrow, CustomTypeChecking]>;
