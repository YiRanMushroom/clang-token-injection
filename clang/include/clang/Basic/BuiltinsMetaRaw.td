//===--- BuiltinsMetaRaw.td - std::meta::raw: unchecked memory --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The primitives of std::meta::raw (recon/spec/behavior.md 17.6): memory
// outside the evaluator's object model. An address is a real address of the
// compiler's process, 64 bits on every target; nothing is checked and nothing
// is tracked. Memory from raw_alloc must be freed before the evaluation that
// allocated it ends: an evaluation that succeeds with memory still allocated is
// not a constant expression (the memory is released either way).
// Evaluated by the bytecode interpreter only
// (clang/lib/AST/ByteCode/InterpBuiltinRaw.cpp); std::meta::raw
// (<__meta/raw.h>) wraps them.
//
//===----------------------------------------------------------------------===//

// raw_alloc(bytes): new memory, contents unspecified. raw_free(a).
def MetaRawAlloc : CXXMetaBuiltin<"raw_alloc",
    "unsigned long long int(size_t)", [NoThrow]>;
def MetaRawFree : CXXMetaBuiltin<"raw_free",
    "void(unsigned long long int)", [NoThrow]>;

// Loads and stores of 1, 2, 4 and 8 bytes and of a reflection (8 bytes: a
// handle into a table of the evaluation).
def MetaRawLoad8 : CXXMetaBuiltin<"raw_load8",
    "unsigned char(unsigned long long int)", [NoThrow]>;
def MetaRawLoad16 : CXXMetaBuiltin<"raw_load16",
    "unsigned short(unsigned long long int)", [NoThrow]>;
def MetaRawLoad32 : CXXMetaBuiltin<"raw_load32",
    "unsigned int(unsigned long long int)", [NoThrow]>;
def MetaRawLoad64 : CXXMetaBuiltin<"raw_load64",
    "unsigned long long int(unsigned long long int)", [NoThrow]>;
def MetaRawLoadInfo : CXXMetaBuiltin<"raw_load_info",
    "std::meta::info(unsigned long long int)", [NoThrow]>;
def MetaRawStore8 : CXXMetaBuiltin<"raw_store8",
    "void(unsigned long long int, unsigned char)", [NoThrow]>;
def MetaRawStore16 : CXXMetaBuiltin<"raw_store16",
    "void(unsigned long long int, unsigned short)", [NoThrow]>;
def MetaRawStore32 : CXXMetaBuiltin<"raw_store32",
    "void(unsigned long long int, unsigned int)", [NoThrow]>;
def MetaRawStore64 : CXXMetaBuiltin<"raw_store64",
    "void(unsigned long long int, unsigned long long int)", [NoThrow]>;
def MetaRawStoreInfo : CXXMetaBuiltin<"raw_store_info",
    "void(unsigned long long int, std::meta::info)", [NoThrow]>;

// raw_load_object(a, obj) / raw_store_object(a, obj): a class or array object
// of the evaluator from / to raw memory, in the target's layout.
def MetaRawLoadObject : CXXMetaBuiltin<"raw_load_object",
    "void(unsigned long long int, void*)", [NoThrow]>;
def MetaRawStoreObject : CXXMetaBuiltin<"raw_store_object",
    "void(unsigned long long int, void const*)", [NoThrow]>;

// raw_store_range(a, first, n) / raw_load_range(first, a, n): the n
// elements of an array of the evaluator from first, as raw_store_object /
// raw_load_object do one after another.
def MetaRawStoreRange : CXXMetaBuiltin<"raw_store_range",
    "void(unsigned long long int, void const*, size_t)", [NoThrow]>;
def MetaRawLoadRange : CXXMetaBuiltin<"raw_load_range",
    "void(void*, unsigned long long int, size_t)", [NoThrow]>;

// raw_relocate(dst, src, n): n objects of the evaluator move from src to dst
// bit for bit, and every pointer into them follows (spec 17.6).
def MetaRawRelocate : CXXMetaBuiltin<"raw_relocate",
    "void(void*, void*, size_t)", [NoThrow]>;

// raw_copy(dst, src, bytes) (may overlap); raw_set(dst, value, bytes);
// raw_compare(a, b, bytes) (memcmp); raw_find(a, bytes, value) (the offset of
// the first byte equal to value, bytes if none); raw_rfind(a, bytes, value)
// (the offset of the last one, bytes if none); raw_search(a, an, b, bn, pos)
// (the offset of the first occurrence of b[0, bn) in a[pos, an), size_t(-1) if
// none).
def MetaRawCopy : CXXMetaBuiltin<"raw_copy",
    "void(unsigned long long int, unsigned long long int, size_t)", [NoThrow]>;
def MetaRawSet : CXXMetaBuiltin<"raw_set",
    "void(unsigned long long int, unsigned char, size_t)", [NoThrow]>;
def MetaRawCompare : CXXMetaBuiltin<"raw_compare",
    "int(unsigned long long int, unsigned long long int, size_t)", [NoThrow]>;
def MetaRawFind : CXXMetaBuiltin<"raw_find",
    "size_t(unsigned long long int, size_t, unsigned char)", [NoThrow]>;
def MetaRawRfind : CXXMetaBuiltin<"raw_rfind",
    "size_t(unsigned long long int, size_t, unsigned char)", [NoThrow]>;
def MetaRawSearch : CXXMetaBuiltin<"raw_search",
    "size_t(unsigned long long int, size_t, unsigned long long int, size_t, "
    "size_t)", [NoThrow]>;

// The bridges to the evaluator's characters: raw_copy_from(dst, text, n)
// copies text[0, n) into raw memory; raw_compare_text(a, text, n) compares
// a[0, n) with text[0, n) (memcmp); raw_view(a, n) is a new string literal
// with the bytes a[0, n).
def MetaRawCopyFrom : CXXMetaBuiltin<"raw_copy_from",
    "void(unsigned long long int, char const*, size_t)", [NoThrow]>;
def MetaRawCompareText : CXXMetaBuiltin<"raw_compare_text",
    "int(unsigned long long int, char const*, size_t)", [NoThrow]>;
def MetaRawView : CXXMetaBuiltin<"raw_view",
    "char const*(unsigned long long int, size_t)", [NoThrow]>;

// raw_gather(dst, capacity, r, query, scope, designating_class): what
// members_gather (BuiltinsMetaMembers.td) gives for the same last four
// arguments, written to dst as reflections when capacity is enough; returns
// the count.
def MetaRawGather : CXXMetaBuiltin<"raw_gather",
    "size_t(unsigned long long int, size_t, std::meta::info, unsigned int, "
    "std::meta::info, std::meta::info)">;
