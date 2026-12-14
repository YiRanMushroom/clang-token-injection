//===--- gtl.map.cppm - the module gtl.map ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.map; gives what #include <gtl/map> gives: the declarations of
// the header, macros included, exported. Its standard headers are included
// first, in the global module fragment, so that the include in the purview adds
// only the gtl declarations; extern "C++" keeps them in the global module, so
// that other gtl modules exporting the same declarations agree
// (recon/spec/behavior.md 17).
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

export module gtl.map;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/map>
}
#pragma clang diagnostic pop
