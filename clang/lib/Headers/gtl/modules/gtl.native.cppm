//===--- gtl.native.cppm - the module gtl.native ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// import gtl.native; gives what #include <gtl/native> gives: native_eval,
// native_only and target_only (recon/spec/behavior.md 4.5), exported, and
// gtl.tokens, which the header includes. The headers it includes come first,
// in the global module fragment, so that the include in the purview adds only
// its own declarations; extern "C++" keeps them in the global module, so that
// other gtl modules exporting the same declarations agree
// (recon/spec/behavior.md 17).
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
#include <charconv>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>
#include <gtl/tokens>

export module gtl.native;

export import gtl.tokens;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/native>
}
#pragma clang diagnostic pop
