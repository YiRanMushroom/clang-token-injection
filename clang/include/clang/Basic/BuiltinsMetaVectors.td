//===--- BuiltinsMetaVectors.td - Metafunction builtins: Vectors -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The operations of gtl::vector<std::meta::info> (recon/spec/behavior.md
// 17.6), a vector of reflections the compiler keeps: each is one step, not
// interpreted container code. A vector is a pointer to the first element of
// an array the compiler made (a template parameter object of type
// const info[n], never changed; null when empty) and a length. Evaluated by
// clang/lib/AST/Meta/MetaVectors.cpp; calls checked by
// clang/lib/Sema/SemaMetaVectors.cpp.
//
//===----------------------------------------------------------------------===//

// vector_op(op, a, an, b, bn, pos, n): a new vector (its length is known to
// the caller).
//   op 0 (splice): a[0, pos) + b[0, bn) + a[pos + n, an)
//   op 1 (slice):  a[pos, pos + n)
//   op 2 (fill):   n copies of b[0]
def MetaVectorOp : CXXMetaBuiltin<"vector_op",
    "std::meta::info const*(unsigned int, std::meta::info const*, size_t, "
    "std::meta::info const*, size_t, size_t, size_t)", [NoThrow]>;

// vector_gather(r, query, scope, designating_class): what members_gather
// gives for the query (meta::MemberQuery), as a new vector.
def MetaVectorGather : CXXMetaBuiltin<"vector_gather",
    "std::meta::info const*(std::meta::info, unsigned int, std::meta::info, "
    "std::meta::info)", [NoThrow]>;

// vector_size(p): the length of the vector whose elements start at p (0 for
// null).
def MetaVectorSize : CXXMetaBuiltin<"vector_size",
    "size_t(std::meta::info const*)", [NoThrow]>;
