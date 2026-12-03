//===--- BuiltinsMetaSubstitute.td - Metafunction builtins: Substitute -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The substitute, extract and reflect_constant metafunction builtins (G6). Evaluated by
// clang/lib/AST/Meta/MetaSubstitute.cpp; calls checked by
// clang/lib/Sema/SemaMetaSubstitute.cpp.
//
//===----------------------------------------------------------------------===//

// [meta.reflection.substitute]: the template arguments are passed as
// (const info *, size_t). substitute fails (throws) where can_substitute is
// false.
def MetaCanSubstitute : CXXMetaBuiltin<"can_substitute",
    "bool(std::meta::info, std::meta::info const*, size_t)", [NoThrow]>;
def MetaSubstitute : CXXMetaBuiltin<"substitute",
    "std::meta::info(std::meta::info, std::meta::info const*, size_t)",
    [NoThrow]>;

// [meta.reflection.result]. reflect_constant takes a prvalue of the value's
// type (Sema materializes a copy of a class value); reflect_object and
// reflect_function take an lvalue designating the object or function.
def MetaReflectConstant : CXXMetaBuiltin<"reflect_constant",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;
def MetaReflectObject : CXXMetaBuiltin<"reflect_object",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;
def MetaReflectFunction : CXXMetaBuiltin<"reflect_function",
    "std::meta::info(...)", [NoThrow, CustomTypeChecking]>;

// [meta.reflection.extract] extract<T>(r): a dummy 'static_cast<T (*)()>(
// nullptr)' argument carries T, so that T may be a reference type. The call
// has type T; for a class type T it is an lvalue of type 'const T' (the
// object), which <meta> copies.
def MetaExtract : CXXMetaBuiltin<"extract", "void(...)",
    [NoThrow, CustomTypeChecking]>;

// [meta.reflection.queries] constant_of and object_of.
def MetaConstantOf : CXXMetaBuiltin<"constant_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
def MetaObjectOf : CXXMetaBuiltin<"object_of",
    "std::meta::info(std::meta::info)", [NoThrow]>;
