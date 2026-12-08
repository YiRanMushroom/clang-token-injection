//===--- SemaStructuralInterface.h - structural_interface arguments --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_SEMASTRUCTURALINTERFACE_H
#define LLVM_CLANG_LIB_SEMA_SEMASTRUCTURALINTERFACE_H

#include "clang/Basic/SourceLocation.h"

namespace clang {
class APValue;
class Expr;
class QualType;
class Sema;

/// A template argument \p Arg (converted to \p T) of a type structural by
/// its std::meta::structural_interface (recon/spec/behavior.md chapter 16):
/// \p Arg initializes an object, whose value is v, and \p Value becomes the
/// formed argument. False after a diagnostic.
bool formStructuralTemplateArgumentFrom(Sema &S, QualType T, Expr *Arg,
                                        APValue &Value, SourceLocation Loc);
} // namespace clang

#endif
