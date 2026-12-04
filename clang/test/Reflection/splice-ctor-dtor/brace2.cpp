// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/brace2.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: [:ctor:]{args} follows the rules of list-initialization.

#include <meta>
#include <initializer_list>
using namespace std::meta;

struct S
{
  int a;
  S (int a, int b = 0); // expected-note {{candidate constructor not viable: requires at most 2 arguments, but 3 were provided}} // expected-note {{candidate constructor not viable: requires at least argument 'a', but no arguments were provided}} // expected-note {{candidate constructor not viable: cannot convert argument of incomplete type 'void' to 'int' for 1st argument}}
};
struct L
{
  L (std::initializer_list<int>);
};
struct T
{
  template <typename U> T (U, int);
};

consteval info
ctor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if ((is_constructor (m) && is_user_provided (m))
	|| is_constructor_template (m))
      return m;
  return info ();
}

void
f (double d, long l)
{
  S a = [:ctor (^^S):]{2.5}; // expected-error {{type 'double' cannot be narrowed to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}} // expected-warning {{implicit conversion from 'double' to 'int' changes value from 2.5 to 2}}
  S b = [:ctor (^^S):]{1, d}; // expected-error {{type 'double' cannot be narrowed to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}}
  S c = [:ctor (^^S):]{l}; // expected-error {{non-constant-expression cannot be narrowed from type 'long' to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}}
  S d1 = [:ctor (^^S):](2.5);		// OK, parentheses. // expected-warning {{implicit conversion from 'double' to 'int' changes value from 2.5 to 2}}
  S d2 = [:ctor (^^S):]{2};
  S d3 = [:ctor (^^S):]{2L};		// OK, a constant that fits.
  L e = [:ctor (^^L):]{1, 2.5}; // expected-error {{type 'double' cannot be narrowed to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}} // expected-warning {{implicit conversion from 'double' to 'int' changes value from 2.5 to 2}}
  L g = [:ctor (^^L):]{1, 2, 3};
  T h = [:ctor (^^T):]{'a', 2.5}; // expected-error {{type 'double' cannot be narrowed to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}} // expected-warning {{implicit conversion from 'double' to 'int' changes value from 2.5 to 2}}
  T i = template [:ctor (^^T):]<char>{'a', 2};
  S j = [:ctor (^^S):]{1, 2, 3}; // expected-error {{no matching constructor for initialization of 'S'}}
  S k = [:ctor (^^S):]{}; // expected-error {{no matching constructor for initialization of 'S'}}
  S m = [:ctor (^^S):]{.a = 1}; // expected-error {{no matching constructor for initialization of 'S'}}
}

template <info R, typename U>
void
t (U u)
{
  // Not a constant: narrowing is a warning, as for S{u}.
  auto x = [:ctor (^^S):]{u}; // expected-error {{type 'double' cannot be narrowed to 'int' in initializer list}} // expected-note {{insert an explicit cast to silence this issue}}
}

void
inst ()
{
  t<^^int> (1);
  t<^^int> (1.5); // expected-note {{in instantiation of function template specialization 't<^^int, double>' requested here}}
}
