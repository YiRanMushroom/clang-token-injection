//===--- BuiltinsMetaParams.td - Metafunction builtins: Params --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The function parameters (P3096) metafunction builtins (R8). Evaluated by
// clang/lib/AST/Meta/MetaParams.cpp; calls checked by
// clang/lib/Sema/SemaMetaParams.cpp.
//
//===----------------------------------------------------------------------===//

// [meta.reflection.queries]: the parameter queries. parameters_of is a query
// of the native gather (meta::MemberQuery::Parameters, BuiltinsMetaMembers.td
// members_gather); has_ellipsis_parameter is is_vararg_function (G2) in C++26.
def MetaHasDefaultArgument : CXXMetaBuiltin<"has_default_argument",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsExplicitObjectParameter
    : CXXMetaBuiltin<"is_explicit_object_parameter", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsFunctionParameter : CXXMetaBuiltin<"is_function_parameter",
    "bool(std::meta::info)", [NoThrow]>;
def MetaReturnTypeOf : CXXMetaBuiltin<"return_type_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaDeclaredReturnTypeOf : CXXMetaBuiltin<"declared_return_type_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaVariableOf : CXXMetaBuiltin<"variable_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
