//===--- DiagnosticMeta.h - Diagnostics for reflection metafunctions ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Diagnostics of the C++26 reflection metafunctions (std::meta), emitted by
// the evaluator-independent metafunction core in lib/AST/Meta and by the
// metafunction parts of Sema. They form their own component, so that adding
// one rebuilds only the files that include this header.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_DIAGNOSTICMETA_H
#define LLVM_CLANG_BASIC_DIAGNOSTICMETA_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticMetaInterface.inc"

#endif // LLVM_CLANG_BASIC_DIAGNOSTICMETA_H
