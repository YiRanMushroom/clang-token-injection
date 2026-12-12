//===--- gtl.raw.cppm - the module gtl.raw ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.raw; gives what #include <gtl/raw> gives (recon/spec/behavior.md
// 17.6), as gtl.text does for <gtl/text>.
//
//===----------------------------------------------------------------------===//

module;
#include <bit>
#include <cstddef>
#include <cstdint>
#include <meta>
#include <string_view>
#include <type_traits>

export module gtl.raw;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/raw>
}
#pragma clang diagnostic pop
