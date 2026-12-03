//===--- MetaCommon.cpp - Shared helpers of the metafunctions -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Helpers shared by the metafunction groups, declared in MetaEval.h. The R0
// section will hold the shared helpers adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp lines 1011-1960 (type desugaring,
// template argument extraction, reflectable declarations, parents,
// descriptions for diagnostics), rewritten onto the ReflectionValue API
// (ticket R0-HELPERS); each ported helper names its origin.
//
// Append-only: each group appends its helpers in its own marked section. A
// helper that exists in another group's file is moved here by whoever needs
// it second.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// R0: shared helpers
//===----------------------------------------------------------------------===//
