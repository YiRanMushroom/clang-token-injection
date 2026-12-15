//===------------------ InterpBuiltinBitCast.h ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_BUILTIN_BIT_CAST_H
#define LLVM_CLANG_AST_INTERP_BUILTIN_BIT_CAST_H

#include "BitcastBuffer.h"
#include <cstddef>

namespace clang {
namespace interp {
class Pointer;
class InterpState;
class CodePtr;
class Context;

inline static void swapBytes(std::byte *M, size_t N) {
  for (size_t I = 0; I != (N / 2); ++I)
    std::swap(M[I], M[N - 1 - I]);
}

bool DoBitCast(InterpState &S, CodePtr OpPC, const Pointer &Ptr,
               std::byte *Buff, Bits BitWidth, Bits FullBitWidth,
               bool &HasIndeterminateBits);
bool DoBitCastPtr(InterpState &S, CodePtr OpPC, const Pointer &FromPtr,
                  Pointer &ToPtr);
bool DoBitCastPtr(InterpState &S, CodePtr OpPC, const Pointer &FromPtr,
                  Pointer &ToPtr, size_t Size);
bool readPointerToBuffer(const Context &Ctx, const Pointer &FromPtr,
                         BitcastBuffer &Buffer, bool ReturnOnUninit);

bool DoMemcpy(InterpState &S, CodePtr OpPC, const Pointer &SrcPtr,
              const Pointer &DestPtr, Bits Size);

/// std::meta::raw (InterpBuiltinRaw.cpp): writes the object \p Src points to
/// into the host memory \p Dst in the target's layout, a reflection as its
/// handle (RawMemory.h); padding and uninitialized members are left as they
/// are.
/// False for a member raw memory cannot hold (a pointer, a bit-field).
bool writeObjectToRaw(InterpState &S, const Pointer &Src, std::byte *Dst);
/// The reverse: initializes the object \p Dst points to from \p Src, and
/// makes it the active member if it is a union member.
bool readObjectFromRaw(InterpState &S, const std::byte *Src,
                       const Pointer &Dst);
/// writeObjectToRaw for the \p N elements of one array from \p First, one
/// after another; false if they are not elements of one array (or, for
/// N == 1, one object).
bool writeRangeToRaw(InterpState &S, const Pointer &First, uint64_t N,
                     std::byte *Dst);
/// readObjectFromRaw for the \p N elements of one array from \p First.
bool readRangeFromRaw(InterpState &S, const std::byte *Src,
                      const Pointer &First, uint64_t N);

} // namespace interp
} // namespace clang

#endif
