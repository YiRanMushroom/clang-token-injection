// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/new-error1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: errors of new [:ctor:].

#include <meta>
using namespace std::meta;

struct S
{
  S ();
  S (int, int); // expected-note {{candidate constructor not viable: no known conversion from 'const char[2]' to 'int' for 1st argument}}
  template <typename U> S (U);
};
struct E { E (int = 1, int = 2); };

consteval info
ctor (info cls, std::size_t n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && !is_template (m) && parameters_of (m).size () == n)
      return m;
  return info ();
}
consteval info
ctor_template (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor_template (m))
      return m;
  return info ();
}

constexpr info c0 = ctor (^^S, 0);
constexpr info c = ctor (^^S, 2);
constexpr info e = ctor (^^E, 2);
constexpr info t = ctor_template (^^S);

void
f (int n)
{
  new [:c:][3]; // expected-error {{constructor splice in an array new-expression must name a constructor without parameters}}
  new [:e:][n]; // expected-error {{constructor splice in an array new-expression must name a constructor without parameters}}
  new [:c0:][n]{}; // expected-error {{constructor splice in an array new-expression cannot have an initializer}}
  new [:c0:][n](); // expected-error {{constructor splice in an array new-expression cannot have an initializer}}
  new [:c0:][n];	// OK
  new [:t:](1); // expected-error {{splice of constructor template 'S' in a new-expression needs template arguments}}
  new [:c:]; // expected-error {{splice of constructor 'S' must be followed by an argument list}}
  new [:c:]("x", 1); // expected-error {{no matching constructor for initialization of 'S'}}
  new [:t:]<int>(1);	// OK
}

template <info C> auto *arr () { return new [:C:][2]; } // expected-error {{constructor splice in an array new-expression must name a constructor without parameters}}
auto *a = arr<c> (); // expected-note {{in instantiation of function template specialization 'arr<^^S::S>' requested here}}
