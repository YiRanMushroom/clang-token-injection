//===--- gtl.text.cppm - the module gtl.text --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.text; gives what #include <gtl/text> gives: the declarations of
// the header, macros included, exported. Its standard headers are included
// first, in the global module fragment, so that the include in the purview adds
// only the gtl declarations; extern "C++" keeps them in the global module, so
// that other gtl modules exporting the same declarations agree
// (recon/spec/behavior.md 17).
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
#include <bit>
#include <concepts>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

export module gtl.text;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/text>
}
#pragma clang diagnostic pop
