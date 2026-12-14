//===--- gtl.macros.cppm - the module gtl.macros ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.macros; gives what #include <gtl/macros> gives: the declarations
// of the header and the gtl headers it includes, macros included, exported,
// and std::meta::macro_definitions_of and current_preprocessor_context. Its
// standard headers are included first, in the global module fragment, so that
// the include in the purview adds only the gtl declarations; extern "C++" keeps
// them in the global module, so that other gtl modules exporting the same
// declarations agree (recon/spec/behavior.md 17).
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
#include <bit>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

export module gtl.macros;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/tokens>
#include <gtl/preprocessor>
#include <gtl/macros>
}
#pragma clang diagnostic pop

// The queries import_c_macros takes its definitions from (3.9), so that
// import std; import gtl.macros; is enough (recon/spec/behavior.md 17.4).
export namespace std::meta {
using std::meta::current_preprocessor_context;
using std::meta::macro_definitions_of;
}
