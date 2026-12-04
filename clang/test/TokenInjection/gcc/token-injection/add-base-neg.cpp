// Converted from gcc/testsuite/g++.dg/token-injection/add-base-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// add_base / define_base: errors.  The class must be being defined (not complete, not only declared, not a union); the base must be a complete class type that is not final, not the class itself and not already a direct base; add_base is evaluated where queue_injection may be; the initializer starts with ( or {; define_base takes a class type

// clang: the reasons are notes of the evaluation error.
#include <meta>
using namespace std::meta;

struct B { };
struct B2 { };
struct Fin final { };
struct Incomplete;
union U { int i; };
template <class T> struct Tmpl { T t; };

struct Done { };	// expected-note {{'Done' is complete since its definition}}
struct Declared;

struct S1 {
  consteval { add_base(^^Done, ^^B); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{cannot add a base to 'Done': class is already complete}}
  consteval { add_base(^^Declared, ^^B); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{cannot add a base to 'Declared': class is not being defined}}
  consteval { add_base(^^int, ^^B); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{first argument of 'add_base' does not represent a class}}
  consteval { add_base(^^S1, ^^int); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{base type 'int' fails to be a struct or class type}}
  consteval { add_base(^^S1, ^^U); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{base type 'U' fails to be a struct or class type}}
  consteval { add_base(^^S1, ^^Incomplete); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{invalid use of incomplete type}}
  consteval { add_base(^^S1, ^^Fin); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{cannot derive from 'final' base 'Fin' in derived type 'S1'}}
  consteval { add_base(^^S1, ^^S1); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{class 'S1' cannot be a base of itself}}
  consteval { add_base(^^S1, reflect_constant(1)); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{second argument of 'add_base' is neither a type nor a base description}}
  consteval { add_base(^^S1, ^^B, ^^{ = 1 }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{the initializer of a base added by 'add_base' must start with}}
};

struct S2 : B {
  consteval { add_base(^^S2, ^^B); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{duplicate base type 'B' invalid}}
  consteval { add_base(^^S2, ^^B2); }
  consteval { add_base(^^S2, define_base(^^B2, {.is_virtual = true})); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{duplicate base type 'B2' invalid}}
};

// A class template specialization is completed (instantiated) on demand.
struct S3 {
  consteval { add_base(^^S3, ^^Tmpl<int>); }
  int f() { return t; }
};

union U2 {
  consteval { add_base(^^U2, ^^B); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{cannot add a base to the union 'U2'}}
  int i;
};

// Not from a consteval block: a constant expression elsewhere.
struct S4 {
  static constexpr info r = add_base(^^S4, ^^B);	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'add_base' not evaluated from 'consteval' block}}
};
consteval info later() { return add_base(^^S4, ^^B2); }
static_assert(later() != info{});	// expected-error {{not an integral constant expression}} expected-note@*:* {{'add_base' not evaluated from 'consteval' block}}

// From a member function body: the class is complete there.
struct S5 {
  void f() {
    consteval { add_base(^^S5, ^^B); }		// expected-error {{could not evaluate consteval block}} expected-note@*:* {{class is already complete}}
  }
};

constexpr info d1 = define_base(^^int);		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{base type 'int' fails to be a struct or class type}}
constexpr info d2 = define_base(reflect_constant(1));	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{first argument of 'define_base' does not represent a type}}
constexpr info d3 = define_base(^^B, {.access = access_kind(7)});	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{invalid access in 'base_options'}}

// dg2lit: was { dg-prune-output "non-constant condition for static assertion" }
