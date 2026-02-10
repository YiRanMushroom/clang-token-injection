//===--- Reflect.h - Reflection type for the constexpr VM -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_REFLECT_H
#define LLVM_CLANG_AST_INTERP_REFLECT_H

#include "clang/AST/APValue.h"
#include "clang/AST/ComparisonCategories.h"
#include "clang/AST/Reflection.h"
#include "llvm/Support/raw_ostream.h"

namespace clang {
namespace interp {

/// A value of type std::meta::info on the interpreter's stack: the same
/// ReflectionValue the classic evaluator keeps in an APValue.
class Reflect final {
private:
  ReflectionValue Value;

public:
  Reflect() = default;
  explicit Reflect(ReflectionValue Value) : Value(Value) {}
  /// Used by the ReflectValue opcode, which encodes kind and operand.
  Reflect(ReflectionKind Kind, const void *Operand)
      : Value(ReflectionValue::CreateUnsafe(Kind, Operand)) {}

  ReflectionValue getValue() const { return Value; }
  ReflectionKind getKind() const { return Value.getKind(); }

  ComparisonCategoryResult compare(const Reflect &RHS) const {
    if (Value == RHS.Value)
      return ComparisonCategoryResult::Equal;
    return ComparisonCategoryResult::Unordered;
  }

  void print(llvm::raw_ostream &OS) const {
    OS << "Reflect(" << Value.getKind() << ", " << Value.getOpaqueOperand()
       << ")";
  }
  APValue toAPValue(const ASTContext &Ctx) const { return APValue(Value); }

  std::string toDiagnosticString(const ASTContext &) const {
    // FIXME: Properly implement.
    std::string Str;
    llvm::raw_string_ostream OS(Str);
    print(OS);
    return Str;
  }
};

inline llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, const Reflect &R) {
  R.print(OS);
  return OS;
}

} // namespace interp
} // namespace clang

#endif
