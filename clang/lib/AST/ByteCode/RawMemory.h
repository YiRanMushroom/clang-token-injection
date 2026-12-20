//===--- RawMemory.h - std::meta::raw memory of an evaluation ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the std::meta::raw primitives (InterpBuiltinRaw.cpp) keep for one
// evaluation: its live allocations and the reflections stored in raw memory.
// An InterpState makes one at the first raw_alloc.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_RAWMEMORY_H
#define LLVM_CLANG_AST_INTERP_RAWMEMORY_H

#include "clang/AST/Reflection.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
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
  /// handle, an index + 1 into Reflections; 0 is the null reflection. A
  /// stored reflection loads back as the same value: a type with the
  /// spelling it was reflected with (size_t * and unsigned long * are equal
  /// reflections with different handles), so loaded values compare as
  /// reflections, raw bytes need not. A handle means nothing after its
  /// evaluation, like an address.
  llvm::SmallVector<ReflectionValue, 0> Reflections;
  /// The handle of each value (kind, operand) already stored.
  llvm::DenseMap<std::pair<unsigned, const void *>, uint64_t> ByOperand;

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
    if (New) {
      Reflections.push_back(V);
      It->second = Reflections.size();
    }
    return It->second;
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
