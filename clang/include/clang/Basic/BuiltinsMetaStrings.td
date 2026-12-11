//===--- BuiltinsMetaStrings.td - Metafunction builtins: Strings -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The operations of gtl::string (recon/spec/behavior.md 17.6), a string the
// compiler keeps: each is one step, not interpreted container code. A string
// is a pointer to the first character of a NUL-terminated array the compiler
// made (it is never changed) and a length. Evaluated by
// clang/lib/AST/Meta/MetaStrings.cpp; calls checked by
// clang/lib/Sema/SemaMetaStrings.cpp.
//
//===----------------------------------------------------------------------===//

// string_op(op, a, an, b, bn, pos, n): a new string (its length is known to
// the caller).
//   op 0 (splice): a[0, pos) + b[0, bn) + a[pos + n, an)
//   op 1 (substr): a[pos, pos + n)
//   op 2 (fill):   n copies of the character pos
def MetaStringOp : CXXMetaBuiltin<"string_op",
    "char const*(unsigned int, char const*, size_t, char const*, size_t, size_t, size_t)",
    [NoThrow]>;

// string_find(op, a, an, b, bn, pos): op 0 a.find(b, pos), op 1
// a.rfind(b, pos), as std::string_view does (size_t(-1) if none).
def MetaStringFind : CXXMetaBuiltin<"string_find",
    "size_t(unsigned int, char const*, size_t, char const*, size_t, size_t)",
    [NoThrow]>;

// string_compare(a, an, b, bn): negative, zero or positive, as
// std::string_view::compare.
def MetaStringCompare : CXXMetaBuiltin<"string_compare",
    "int(char const*, size_t, char const*, size_t)", [NoThrow]>;
