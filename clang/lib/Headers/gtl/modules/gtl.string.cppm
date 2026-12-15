//===--- gtl.string.cppm - the module gtl.string ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.string; gives what #include <gtl/string> gives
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
#include <compare>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <meta>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <gtl/detail/raw>
#include <gtl/text>

export module gtl.string;

export import gtl.text;

export extern "C++" {
#include "gtl/string"
}
