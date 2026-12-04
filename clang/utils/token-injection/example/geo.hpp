//===--- geo.hpp - Wire types ---------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// After the GCC implementation's example (contrib/token-injection/example,
// project-written).
//
//===----------------------------------------------------------------------===//

// The wire types of native_eval.cpp, shared by both sides: native_eval.cpp
// (compile time) and native_eval_native.cpp (native code) include this
// header, and @wire generates both directions on either side.
#ifndef GEO_HPP
#define GEO_HPP

#include <gtl/native_eval>
#include <string>
#include <tuple>
#include <vector>

namespace geo
{
  @wire struct point { double x, y; };
  @wire struct shape { std::string name; std::vector<point> pts; };
}

namespace bank
{
  // Its own to_wire / from_wire: @wire adds only wire_name and wire_check.
  @wire class money
  {
    long long cents_;

  public:
    constexpr explicit money (long long c) : cents_ (c) { }
    constexpr long long cents () const { return cents_; }
    constexpr std::tuple<long long> to_wire () const { return { cents_ }; }
    static constexpr money from_wire (long long c) { return money (c); }
  };
}

#endif
