//===--- DiagnosticTokenInjection.h - Token injection diagnostics -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Diagnostics of the token injection extension (token sequences, raw-token
// macros, decorators, open-entity edits, token reflections, native macros).
// They form their own component, so that adding one rebuilds only the files
// that include this header.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_DIAGNOSTICTOKENINJECTION_H
#define LLVM_CLANG_BASIC_DIAGNOSTICTOKENINJECTION_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticTokenInjectionInterface.inc"

#endif // LLVM_CLANG_BASIC_DIAGNOSTICTOKENINJECTION_H
