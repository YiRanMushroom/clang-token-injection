//===--- gtl.cppm - the module gtl ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl; gives all of gtl.tokens, gtl.reflect, gtl.text, gtl.macros and
// gtl.syntax (recon/spec/behavior.md 17).
//
//===----------------------------------------------------------------------===//

export module gtl;

export import gtl.tokens;
export import gtl.reflect;
export import gtl.text;
export import gtl.raw;
export import gtl.string;
export import gtl.vector;
export import gtl.macros;
export import gtl.syntax;
