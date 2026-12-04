// Native consteval functions (<gtl/native_eval>, NAT-EVAL), after the GCC
// fork's g++.dg/modules/native-eval-1_a.C / _b.C: lib.cpp is the native
// library, built by this compiler with the native-side decorators; main.cpp
// calls it at compile time and checks the three mismatch errors. (Clang: an
// uncaught std::meta::exception is the error of the constant expression, its
// message a note.)

// REQUIRES: system-linux, cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections -shared -fPIC \
// RUN:   -o %t/libnev1.so %t/lib.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fmetaclass -Xclang -ftoken-reflections \
// RUN:   -Xclang -fnative-macro-lib=%t/libnev1.so -fsyntax-only \
// RUN:   -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp

//--- lib.cpp
// Native consteval functions (<gtl/native_eval>): this file is the native
// library (libtinnev1.so), built by this compiler with the native-side
// decorators; _b calls it at compile time and checks the mismatch errors.

#define TOKEN_INJECTION_RUNTIME
#include <gtl/native_eval>

namespace geo
{
  @wire struct point { double x, y; };

  // Two overloads of one qualified name: one entry, dispatched by
  // signature.
  @native_consteval_implementation double
  norm2 (const point &p)
  { return p.x * p.x + p.y * p.y; }
  @native_consteval_implementation double
  norm2 (double a)
  { return a * a; }

  @native_consteval_implementation point
  mirror (const point &p)
  { return { p.y, p.x }; }

  namespace impl
  {
    @native_consteval_implementation int
    twice (int x)
    { return 2 * x; }
  }
}

//--- main.cpp
// Native consteval functions: calls into libtinnev1.so (_a), and the three
// mismatch errors: a wire type of another qualified name (the signature
// check value includes the qualified names of wire types, so it is a
// signature the library does not have), a signature the library does not
// have (the error lists the ones it has), and a missing implementation (the
// error names the library and the qualified name).

#include <gtl/native_eval>

namespace geo
{
  @wire struct point { double x, y; };
  @native_consteval consteval double norm2 (const point &);
  @native_consteval consteval double norm2 (double);
  @native_consteval consteval point mirror (const point &);
  @native_consteval (geo::impl::twice) consteval int doubled (int);
}

static_assert (geo::norm2 (geo::point { 3, 4 }) == 25.0);
static_assert (geo::norm2 (3.0) == 9.0);
static_assert (geo::mirror (geo::point { 1, 2 }).x == 2.0);
static_assert (geo::doubled (21) == 42);

// The same members in another namespace: another entity.
namespace other
{
  @wire struct point { double x, y; };
  @native_consteval (geo::mirror) consteval point mirror (const point &);
}
constexpr double m = other::mirror (other::point { 1, 2 }).x;
// expected-error@-1 {{must be initialized by a constant expression}}
// expected-note@*:* {{geo::mirror: the native library has no implementation with the signature other::point geo::mirror(other::point); it has geo::point geo::mirror(geo::point)}}

// A signature the library does not have.
namespace geo
{
  @native_consteval consteval double norm2 (int);
}
constexpr double n = geo::norm2 (3);
// expected-error@-1 {{must be initialized by a constant expression}}
// expected-note@*:* {{geo::norm2: the native library has no implementation with the signature double geo::norm2(int); it has double geo::norm2(geo::point), double geo::norm2(double)}}

// No implementation at all.
namespace geo
{
  @native_consteval consteval double volume (const point &);
}
constexpr double v = geo::volume (geo::point { 1, 1 });
// expected-error@-1 {{must be initialized by a constant expression}}
// expected-note-re@*:* {{geo::volume: no native implementation: its entry gtl_consteval__geo__volume is not defined in the libraries given with -fnative-macro-lib= ({{.*}}libnev1.so); define it with @native_consteval_implementation or TIN_CONSTEVAL}}
