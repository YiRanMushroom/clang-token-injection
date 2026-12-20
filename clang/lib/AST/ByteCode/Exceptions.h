//===----------------------- Exceptions.h  ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_INTERP_EXCEPTIONS_H
#define LLVM_CLANG_AST_INTERP_EXCEPTIONS_H

#include "PrimType.h"
#include "clang/Basic/PartialDiagnostic.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/SmallVector.h"
#include <memory>

namespace clang {
class Type;
class ASTContext;
class FunctionDecl;

namespace interp {
class Block;
class InterpFrame;

struct ExceptionTableEntry final {
  unsigned CodeStart;
  unsigned CodeEnd;
  unsigned Target;
  /// If CatchType is nullptr, this is a catch-all handler.
  const Type *CatchType;

  /// Check if this exception table entry can catch an exception thrown of the
  /// given type.
  bool canCatch(const Type *ThrowType, const ASTContext &ASTCtx) const;
};

/// A thrown value.
struct ThrowValue final {
  const Type *Ty;
  Block *B;
  SourceLocation Loc;
  OptPrimType T;
  unsigned CastOffset = 0;
  bool Caught = false;
  bool Active = false;
  /// The frame the exception is propagating through. Only an exception in the
  /// current frame is seen by the check after a call (JmpNoException): the
  /// destructors run while a frame unwinds are calls into frames of their own.
  const InterpFrame *Frame = nullptr;
  /// The function the throw is in.
  const FunctionDecl *Thrower = nullptr;
  /// The exception whose unwinding called the code that threw this one. It
  /// becomes the thrown value again when this one has been handled.
  std::unique_ptr<ThrowValue> Unwinding;
  /// The catch handlers that hold this exception: one from the catch until
  /// the handler is left. `throw;` passes the exception on still held by the
  /// handler it is rethrown from, until it leaves that handler.
  unsigned Holders = 0;
  /// The exceptions being handled when this one was thrown, innermost first
  /// ([except.handle]: the currently handled exceptions). Each is destroyed
  /// when the last handler holding it is left, normally (DestroyException) or
  /// by this exception (LeaveHandler).
  std::unique_ptr<ThrowValue> Handled;
  /// The calls through which it was thrown ("in call to ..." notes), for the
  /// report of an exception that is not caught.
  llvm::SmallVector<PartialDiagnosticAt, 0> CallStack;

  explicit ThrowValue(const Type *Ty, SourceLocation Loc, Block *B,
                      OptPrimType T)
      : Ty(Ty), B(B), Loc(Loc), T(T) {}
};

} // namespace interp
} // namespace clang
#endif
