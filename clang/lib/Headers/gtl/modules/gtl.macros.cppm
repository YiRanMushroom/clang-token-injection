//===--- gtl.macros.cppm - the module gtl.macros ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.macros; gives what #include <gtl/macros> gives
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
#include <gtl/hash_map>
#include <gtl/preprocessor>
#include <gtl/text>
#include <gtl/tokens>
#include <meta>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module gtl.macros;

export import gtl.hash_map;
export import gtl.preprocessor;
export import gtl.text;
export import gtl.tokens;

export extern "C++" {
#include "gtl/macros"
}

// The queries import_c_macros takes its definitions from (3.9), so that
// import std; import gtl.macros; is enough (recon/spec/behavior.md 17.4).
export namespace std::meta {
using std::meta::current_preprocessor_context;
using std::meta::macro_definitions_of;
}
