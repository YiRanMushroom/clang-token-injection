//===--- gtl.tokens.cppm - the module gtl.tokens ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.tokens; gives what #include <gtl/tokens> gives
// (recon/spec/behavior.md 17): its declarations, exported, and the modules
// of the gtl headers it includes. The global module fragment includes what
// the header includes, in its order (test/Headers/gtl-module-includes.cpp
// checks that the lists match); the header itself, included with quotes, is
// the purview's one include, so -Winclude-angled-in-module-purview stays
// on. extern "C++" keeps the declarations in the global module, so that gtl
// modules that export the same ones agree.
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
#include <gtl/detail/arith>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

export module gtl.tokens;

export extern "C++" {
#include "gtl/tokens"
}
