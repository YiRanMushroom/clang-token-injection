// Native consteval function templates (NAT-EVAL), after the GCC fork's
// g++.dg/modules/native-eval-3.h, _a.C, _b.C (03aa5a40b49): lib.cpp is the
// native library, providing the specializations it explicitly instantiates;
// main.cpp calls them and checks the error for one it does not provide.
// (Clang: an uncaught std::meta::exception is the error of the constant
// expression, its message a note.)

// REQUIRES: system-linux, cxx-stdlib-run
// Template decorators see the ; and no body tokens: FIX-DEC-TMPL-TOKENS.
// XFAIL: *
// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections -shared -fPIC \
// RUN:   -o %t/libnev3.so %t/lib.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections \
// RUN:   -Xclang -fnative-macro-lib=%t/libnev3.so -fsyntax-only \
// RUN:   -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp

//--- native-eval-3.h
// The types of native-eval-3_a.C and _b.C, included by both sides.
#include <gtl/native_eval>
#include <tuple>

namespace geo
{
  template <class T> struct vec { T x, y; };
}

// Every geo::vec<T> is a wire type (the element types tell them apart).
template <class T>
struct gtl::wire<geo::vec<T>>
{
  static constexpr const char *wire_name = "geo::vec";
  static constexpr std::tuple<T, T>
  to_wire (const geo::vec<T> &v)
  { return std::tuple<T, T> (v.x, v.y); }
  static constexpr geo::vec<T>
  from_wire (T x, T y)
  { return geo::vec<T> { x, y }; }
};

//--- lib.cpp
// Native consteval function templates: this file is the native library
// (libtinnev3.so).  The template has @native_consteval_implementation and
// the library provides the specializations it explicitly instantiates;
// _b calls them and checks the error for one it does not provide.

#define TOKEN_INJECTION_RUNTIME
#include "native-eval-3.h"

namespace geo
{
  @native_consteval_implementation template <class T>
  T norm2 (const vec<T> &v)
  { return v.x * v.x + v.y * v.y; }

  template double norm2<double> (const vec<double> &);
  template int norm2<int> (const vec<int> &);

  // A non-type template argument, which no parameter shows.
  @native_consteval_implementation template <int N>
  int scaled (int x)
  { return N * x; }

  template int scaled<3> (int);
}

//--- main.cpp
// Native consteval function templates: each specialization calls the
// native specialization with its template arguments (libtinnev3.so, _a).
// A specialization the library does not instantiate is an error that lists
// the ones it has.

#include "native-eval-3.h"

namespace geo
{
  @native_consteval template <class T>
  consteval T norm2 (const vec<T> &v);

  @native_consteval template <int N>
  consteval int scaled (int x);
}

static_assert (geo::norm2 (geo::vec<double> { 3, 4 }) == 25.0);
static_assert (geo::norm2 (geo::vec<int> { 1, 2 }) == 5);
static_assert (geo::scaled<3> (14) == 42);

constexpr float f = geo::norm2 (geo::vec<float> { 1, 2 });
// expected-error@-1 {{must be initialized by a constant expression}}
// expected-note@*:* {{geo::norm2: the native library has no implementation with the signature float geo::norm2<float>(geo::vec); it has double geo::norm2<double>(geo::vec), int geo::norm2<int>(geo::vec)}}
constexpr int s = geo::scaled<4> (1);
// expected-error@-1 {{must be initialized by a constant expression}}
// expected-note@*:* {{it has int geo::scaled<3>(int)}}
