//===--- native_eval_cxx17.cpp - C++17 library ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// After the GCC implementation's example (contrib/token-injection/example,
// project-written).
//
//===----------------------------------------------------------------------===//

// A native consteval function in plain C++17 (any compiler): TIN_WIRE and
// TIN_CONSTEVAL take the qualified name as parenthesized parts and give the
// same check values and the same entry as @wire and
// @native_consteval_implementation.  Called from native_eval.cpp.
#define TOKEN_INJECTION_RUNTIME
#include <gtl/native>
#include <cmath>
#include <string>
#include <vector>

namespace geo
{
  struct point
  {
    double x, y;
    TIN_WIRE ((geo, point), x, y)
  };
  struct shape
  {
    std::string name;
    std::vector<point> pts;
    TIN_WIRE ((geo, shape), name, pts)
  };

  double
  perimeter_impl (const shape &s)
  {
    double r = 0;
    for (std::size_t i = 0; i < s.pts.size (); ++i)
      {
	const point &p = s.pts[i], &q = s.pts[(i + 1) % s.pts.size ()];
	r += std::hypot (q.x - p.x, q.y - p.y);
      }
    return r;
  }
}

TIN_CONSTEVAL ((geo, perimeter), geo::perimeter_impl)
