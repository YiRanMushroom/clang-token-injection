// Converted from gcc/testsuite/g++.dg/decorators/set-initializer-neg2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::set_initializer on static data members, members of class
// template specializations and function parameters: errors.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result keep_it(info) { return keep(); }

consteval decorator_result paren(info v) {
  set_initializer(v, ^^{ (1) });	// expected-error {{must begin with '=' or '{'}}
  return keep();
}

consteval decorator_result drop(info v) {
  set_initializer(v, ^^{ });		// expected-note {{initializer set here}}
  return keep();
}

consteval decorator_result bad_expr(info v) {
  set_initializer(v, ^^{ = ) });	// expected-error {{expected primary-expression}}
  // expected-note@-1 {{initializer set here}}
  // expected-error@-2 {{unexpected token in injected token sequence}}
  return keep();
}


// Static data members.
struct St {
  @paren static const int a = 1;
  @drop static constexpr int b = 2;	// expected-error {{'constexpr' static data member 'St::b' must have an initializer}}
  @bad_expr static const int c = 3;
  static const int d = 4;		// expected-note {{'St::d' declared here}}
  consteval {
    set_initializer(^^d, ^^{ = 5 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
  }
};

// From an on_class_completing metafunction.
struct Late;
template <class C>
consteval void late(info) {
  set_initializer(^^C::n, ^^{ = 2 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
}
consteval decorator_result late_hook(info) {
  return on_class_completing(^^late<Late>);
}
// Not inline: the initializer belongs to the out-of-class definition.
consteval decorator_result five(info v) {
  set_initializer(v, ^^{ = 5 });	// expected-error {{'NI::d' is not open: it is declared in its class without 'inline'}}
  return keep();
}
struct NI {
  @five static int d;			// expected-note {{'NI::d' declared here}}
};

struct Late {
  @late_hook static const int n = 1;	// expected-note {{'Late::n' declared here}}
};

// Members of class template specializations, after completion.
template <class T>
struct Box {
  int m = 1;				// expected-note {{'Box<int>::m' declared here}}
  static constexpr int s = 2;		// expected-note {{'Box<int>::s' declared here}}
};
static_assert(Box<int>::s == 2);
consteval {
  set_initializer(^^Box<int>::m, ^^{ = 2 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
}
consteval {
  set_initializer(^^Box<int>::s, ^^{ = 3 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
}

// Default arguments.
consteval decorator_result paren_arg(info f) {
  set_initializer(parameters_of(f)[0], ^^{ (1) });	// expected-error {{the default argument given to 'set_initializer' must begin with '='}}
  return keep();
}
consteval decorator_result drop_last(info f) {
  set_initializer(parameters_of(f)[1], ^^{ });	// expected-note {{initializer set here}}
  return keep();
}
consteval decorator_result set_second(info f) {
  set_initializer(parameters_of(f)[1], ^^{ = 4 });	// expected-note {{initializer set here}}
  return keep();
}
consteval decorator_result bad_arg(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = ] });	// expected-error {{expected primary-expression}}
  // expected-note@-1 {{initializer set here}}
  return keep();
}
consteval decorator_result spec_arg(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 1 });	// expected-error {{on a parameter of the specialization}}
  return keep();
}

@paren_arg void f1(int a);
@drop_last void f2(int a = 1, int b = 2);	// expected-error {{default argument missing for parameter 2}}
int f3(int a, int b = 2);
@set_second int f3(int a, int b);		// expected-error {{default argument given for parameter 2}}
int f4(int a = 1);
@keep_it int f4(int a = 1);			// expected-error {{default argument given for parameter 1}}
@bad_arg void f5(int a);
void f6(int a);					// expected-note {{'void f6(int)' declared here}}
consteval {
  set_initializer(parameters_of(^^f6)[0], ^^{ = 1 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
}

struct M {
  @drop_last void m1(int a = 1, int b = 2);	// expected-error {{default argument missing for parameter 2}}
  void m2(int a);			// expected-note {{declared here}}
};
consteval {
  set_initializer(parameters_of(^^M::m2)[0], ^^{ = 1 });	// expected-error {{'set_initializer' can change only the declaration being decorated}}
}

// Per-specialization default arguments: not supported.
template <class T> @spec_arg T g(T a) { return a; }	// expected-note {{declared here}}
int gi = g(1);
template <class T>
struct C {
  @spec_arg void m(int a) { }		// expected-note {{declared here}}
};
C<int> ci;

// is_open on parameters.
void h(int a);
static_assert(!is_open(parameters_of(^^h)[0]));

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
