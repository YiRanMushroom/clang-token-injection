//===--- native_eval.cpp - Compile-time calls -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// After the GCC implementation's example (contrib/token-injection/example,
// project-written).
//
//===----------------------------------------------------------------------===//

// Not part of the program: compiled by the tests native_eval (the compiler
// builds native_eval_native.cpp itself, -fnative-source=) and
// native_eval_prebuilt (the same code as the library native_eval_lib,
// -fnative-macro-lib=), both with example_macros (native_eval_cxx17.cpp,
// plain C++17 with TIN_WIRE and TIN_CONSTEVAL). The wire types are in
// geo.hpp, shared with native_eval_native.cpp. It compiles iff every check
// holds.
#include "geo.hpp"

namespace geo
{
  // The native implementations of the same qualified names.
  @native_consteval consteval double area (const shape &);
  @native_consteval consteval shape scale (const shape &, double);
  // Another qualified name than its own.
  @native_consteval (geo::impl::fast_area)
  consteval double area_fast (const shape &);
  // Implemented with TIN_CONSTEVAL in a library built as C++17.
  @native_consteval consteval double perimeter (const shape &);
}

namespace bank
{
  @native_consteval consteval money with_interest (const money &, double);
}

consteval geo::shape
tri ()
{ return { "tri", { { 0, 0 }, { 4, 0 }, { 0, 3 } } }; }

static_assert (geo::area (tri ()) == 6.0);
static_assert (geo::area_fast (tri ()) == 6.0);
static_assert (geo::perimeter (tri ()) == 12.0);

// A wire value there and back.
consteval bool
scaled ()
{
  geo::shape s = geo::scale (tri (), 2.0);
  return s.name == "tri scaled" && s.pts.size () == 3 && s.pts[1].x == 8.0
	 && geo::area (s) == 24.0;
}
static_assert (scaled ());

static_assert (bank::with_interest (bank::money (10000), 0.05).cents ()
	       == 10500);
