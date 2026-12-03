//===--- BuiltinsMetaTest.td - Metafunction builtins: Test ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Builtins that test the metafunction infrastructure (R0): one per argument
// and result shape of the calling convention, for both evaluators' adapters
// (clang/test/Reflection/builtins/). Evaluated by
// clang/lib/AST/Meta/MetaTest.cpp; calls checked by
// clang/lib/Sema/SemaMetaTest.cpp.
//
//===----------------------------------------------------------------------===//

// info argument and result: returns its argument.
def MetaTestInfo : CXXMetaBuiltin<"test_info",
    "std::meta::info(std::meta::info)", [NoThrow]>;
// Integer argument and result: returns its argument plus one.
def MetaTestInt : CXXMetaBuiltin<"test_int",
    "long long int(long long int)", [NoThrow]>;
// Pointer plus size: returns the sum of the elements.
def MetaTestSum : CXXMetaBuiltin<"test_sum",
    "long long int(long long int const*, size_t)", [NoThrow]>;
// String argument (pointer plus size): returns the number of 'a' characters.
def MetaTestCountA : CXXMetaBuiltin<"test_count_a",
    "size_t(char const*, size_t)", [NoThrow]>;
// Dummy 'T *' argument carrying a type: returns sizeof(T).
def MetaTestSizeof : CXXMetaBuiltin<"test_sizeof", "size_t(...)",
    [NoThrow, CustomTypeChecking]>;
// lvalue argument: returns whether it designates a variable.
def MetaTestIsVariable : CXXMetaBuiltin<"test_is_variable", "bool(...)",
    [NoThrow, CustomTypeChecking]>;
// String result: the decimal representation of its argument.
def MetaTestString : CXXMetaBuiltin<"test_string",
    "char const*(long long int)", [NoThrow]>;
// A builtin no group implements: fails with a note.
def MetaTestUnimplemented : CXXMetaBuiltin<"test_unimplemented",
    "bool(std::meta::info)", [NoThrow]>;
// A builtin that needs Sema: fails when the evaluation has no Sema proxy.
def MetaTestRequiresSema : CXXMetaBuiltin<"test_requires_sema", "bool()",
    [NoThrow]>;
