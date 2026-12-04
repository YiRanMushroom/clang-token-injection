// Wire types that cannot be changed (gtl::wire<T>, gtl::implement_wire<T>!(),
// std::pair / std::optional), NAT-EVAL, after the GCC fork's
// g++.dg/modules/native-eval-2.h, _a.C, _b.C: lib.cpp is the native library,
// main.cpp calls it at compile time; the types are in native-eval-2.h.

// REQUIRES: system-linux, cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections -fproc-macro -shared -fPIC \
// RUN:   -o %t/libnev2.so %t/lib.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections -fproc-macro \
// RUN:   -Xclang -fnative-macro-lib=%t/libnev2.so -fsyntax-only \
// RUN:   -Xclang -verify %t/main.cpp

//--- native-eval-2.h
// The types of native-eval-2_a.C and _b.C, included by both sides: a
// third-party-like aggregate wired with gtl::implement_wire<T>!(), and a
// class with private members wired by a hand-written gtl::wire<T>.
#include <gtl/native_eval>
#include <optional>
#include <tuple>
#include <utility>

namespace third
{
  struct rect { int w, h; };

  class temp
  {
    double k_;

  public:
    constexpr explicit temp (double k) : k_ (k) { }
    constexpr double kelvin () const { return k_; }
  };
}

gtl::implement_wire<third::rect>!();

template <>
struct gtl::wire<third::temp>
{
  static constexpr const char *wire_name = "third::temp";
  static constexpr std::tuple<double>
  to_wire (const third::temp &t)
  { return std::tuple<double> (t.kelvin ()); }
  static constexpr third::temp
  from_wire (double k)
  { return third::temp (k); }
};

//--- lib.cpp
// Wire types that cannot be changed (gtl::wire<T>): this file is the native
// library (libtinnev2.so); _b calls it at compile time.  The types are in
// native-eval-2.h, shared by both sides.

#define TOKEN_INJECTION_RUNTIME
#include "native-eval-2.h"

namespace geo
{
  @native_consteval_implementation int
  area (const third::rect &r)
  { return r.w * r.h; }

  @native_consteval_implementation third::rect
  grow (const third::rect &r, int d)
  { return third::rect { r.w + d, r.h + d }; }

  @native_consteval_implementation third::temp
  warmer (const third::temp &t)
  { return third::temp (t.kelvin () + 1); }

  @native_consteval_implementation std::pair<int, double>
  swap_pair (const std::pair<double, int> &p)
  { return std::pair<int, double> (p.second, p.first); }

  @native_consteval_implementation std::optional<int>
  half (int x)
  {
    if (x % 2)
      return std::nullopt;
    return x / 2;
  }

  @native_consteval_implementation int
  or_zero (const std::optional<int> &o)
  { return o.value_or (0); }
}

//--- main.cpp
// expected-no-diagnostics
// Wire types that cannot be changed: calls into libtinnev2.so (_a) with a
// type wired by gtl::implement_wire<T>!(), one with a hand-written
// gtl::wire<T>, and std::pair / std::optional both ways.

#include "native-eval-2.h"

namespace geo
{
  @native_consteval consteval int area (const third::rect &);
  @native_consteval consteval third::rect grow (const third::rect &, int);
  @native_consteval consteval third::temp warmer (const third::temp &);
  @native_consteval consteval std::pair<int, double>
  swap_pair (const std::pair<double, int> &);
  @native_consteval consteval std::optional<int> half (int);
  @native_consteval consteval int or_zero (const std::optional<int> &);
}

static_assert (geo::area (third::rect { 3, 4 }) == 12);
static_assert (geo::grow (third::rect { 1, 2 }, 1).h == 3);
static_assert (geo::warmer (third::temp (300)).kelvin () == 301);
static_assert (geo::swap_pair (std::pair<double, int> (1.5, 2))
               == std::pair<int, double> (2, 1.5));
static_assert (geo::half (4) == 2);
static_assert (!geo::half (3).has_value ());
static_assert (geo::or_zero (std::optional<int> (7)) == 7);
static_assert (geo::or_zero (std::nullopt) == 0);

// The check values are those of the qualified names and element types, as
// @wire computes them.
static_assert (gtl::native::wire::access<third::rect>::check ()
               == gtl::native::wire::check<std::tuple<int, int>> ("third::rect"));
