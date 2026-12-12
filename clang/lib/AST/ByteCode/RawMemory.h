//===--- RawMemory.h - The <gtl/raw> memory of an evaluation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the <gtl/raw> primitives (InterpBuiltinRaw.cpp) keep for one
// evaluation: its live allocations and the reflections stored in raw memory.
// An InterpState makes one at the first raw_alloc.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_RAWMEMORY_H
#define LLVM_CLANG_AST_INTERP_RAWMEMORY_H

#include "clang/AST/Reflection.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/SmallVector.h"
#include <cstdint>
#include <cstdlib>

namespace clang {
namespace interp {
class InterpState;

struct RawMemory {
  /// Each allocation not yet freed, with where it is reported if it is still
  /// allocated at the end.
  llvm::DenseMap<void *, SourceLocation> Allocations;
  /// A reflection is 8 bytes in raw memory (sizeof(std::meta::info)): its
  /// handle, an index + 1 into Reflections; 0 is the null reflection. Equal
  /// reflections get the same handle, so raw bytes compare and hash as the
  /// reflections do; token sequences, whose tokens have origins of their own,
  /// get one per sequence. A handle means nothing after its evaluation, like
  /// an address.
  llvm::SmallVector<ReflectionValue, 0> Reflections;
  /// The handle of each (kind, operand) already stored: the common case
  /// without computing an identity.
  llvm::DenseMap<std::pair<unsigned, const void *>, uint64_t> ByOperand;
  /// The handles by the hash of the reflection's identity (Profile).
  llvm::DenseMap<unsigned,
                 llvm::SmallVector<std::pair<llvm::FoldingSetNodeID, uint64_t>,
                                   1>>
      ByHash;

  RawMemory() = default;
  RawMemory(const RawMemory &) = delete;
  RawMemory &operator=(const RawMemory &) = delete;
  ~RawMemory() {
    for (const auto &A : Allocations)
      std::free(A.first);
  }

  uint64_t handle(ReflectionValue V) {
    if (V.isNull())
      return 0;
    auto [It, New] = ByOperand.try_emplace(
        std::make_pair(unsigned(V.getKind()), V.getOpaqueOperand()), 0);
    if (!New)
      return It->second;
    uint64_t &Handle = It->second;
    if (!V.isTokenSequence()) {
      llvm::FoldingSetNodeID ID;
      V.Profile(ID);
      auto &Same = ByHash[ID.computeHash()];
      for (const auto &[Key, H] : Same)
        if (Key == ID)
          return Handle = H;
      Same.emplace_back(std::move(ID), Reflections.size() + 1);
    }
    Reflections.push_back(V);
    return Handle = Reflections.size();
  }
  ReflectionValue reflection(uint64_t Handle) const {
    if (Handle == 0 || Handle > Reflections.size())
      return ReflectionValue();
    return Reflections[Handle - 1];
  }
};

/// Notes the allocations still live at the end of a successful evaluation
/// (the first few sites) and releases them. False if there were any.
bool checkRawLeaks(InterpState &S);

} // namespace interp
} // namespace clang

#endif
