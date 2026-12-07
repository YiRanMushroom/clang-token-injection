// Converted from gcc/testsuite/g++.dg/decorators/set-initializer-neg2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::set_initializer on static data members, members of class
// template specializations and function parameters: errors.

// clang: the errors of the evaluation are notes of the error of the
// constant expression or of the call of the decorator (as in
// set-body-errors.cpp); Clang words "expected primary-expression" as
// "expected expression", "default argument missing for parameter N" as
// "missing default argument on parameter", "default argument given for
// parameter N" as "redefinition of default argument", and diagnoses the
// constexpr member left without initializer as not initialized by a constant
// expression (C++17: the in-class declaration is a definition).

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result keep_it(info) { return keep(); }

consteval decorator_result paren(info v) {
  set_initializer(v, ^^{ (1) });
  return keep();
}

consteval decorator_result drop(info v) {
  set_initializer(v, ^^{ });		// expected-note {{initializer set here}}
  return keep();
}

consteval decorator_result bad_expr(info v) {
  set_initializer(v, ^^{ = ) });
  // Errors in the given code are reported at the declaration it goes to.
  return keep();
}


// Static data members.
struct St {
  @paren static const int a = 1;	// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{the initializer given to 'set_initializer' must begin with '=' or '{'}}
  @drop static constexpr int b = 2;	// expected-error {{constexpr variable 'b' must be initialized by a constant expression}}
  @bad_expr static const int c = 3;	// expected-error {{expected expression}} expected-note {{initializer set here}}
  static const int d = 4;	// expected-note {{declared here}}
  consteval {	// expected-error {{could not evaluate consteval block}}
    set_initializer(^^d, ^^{ = 5 });	// expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
  }
};

// From an on_class_completing metafunction.
struct Late;
template <class C>
consteval void late(info) {
  set_initializer(^^C::n, ^^{ = 2 });
}
consteval decorator_result late_hook(info) {
  return on_class_completing(^^late<Late>);
}
// Not inline: the initializer belongs to the out-of-class definition.
consteval decorator_result five(info v) {
  set_initializer(v, ^^{ = 5 });
  return keep();
}
struct NI {
  @five static int d;	// expected-error {{the call of the decorator is not a constant expression}} expected-note {{declared here}} expected-note@*:* {{is not open: it is declared in its class without 'inline'}}
};

struct Late {
  @late_hook static const int n = 1;	// expected-error {{the call of the decorator is not a constant expression}} expected-note {{declared here}} expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
};

// Members of class template specializations, after completion.
template <class T>
struct Box {
  int m = 1;	// expected-note {{declared here}}
  static constexpr int s = 2;	// expected-note {{declared here}}
};
static_assert(Box<int>::s == 2);
consteval {	// expected-error {{could not evaluate consteval block}}
  set_initializer(^^Box<int>::m, ^^{ = 2 });	// expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
}
consteval {	// expected-error {{could not evaluate consteval block}}
  set_initializer(^^Box<int>::s, ^^{ = 3 });	// expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
}

// Default arguments.
consteval decorator_result paren_arg(info f) {
  set_initializer(parameters_of(f)[0], ^^{ (1) });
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
  set_initializer(parameters_of(f)[0], ^^{ = ] });
  // Errors in the given code are reported at the declaration it goes to.
  return keep();
}
consteval decorator_result spec_arg(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 1 });
  return keep();
}

@paren_arg void f1(int a);	// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{the default argument given to 'set_initializer' must begin with '='}}
@drop_last void f2(int a = 1, int b = 2);	// expected-error {{missing default argument on parameter 'b'}}
int f3(int a, int b = 2);
@set_second int f3(int a, int b);	// expected-error {{redefinition of default argument}}
int f4(int a = 1);
@keep_it int f4(int a = 1);	// expected-error {{redefinition of default argument}}
@bad_arg void f5(int a);	// expected-error {{expected expression}} expected-note {{initializer set here}}
void f6(int a);	// expected-note {{declared here}}
consteval {	// expected-error {{could not evaluate consteval block}}
  set_initializer(parameters_of(^^f6)[0], ^^{ = 1 });	// expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
}

struct M {
  @drop_last void m1(int a = 1, int b = 2);	// expected-error {{missing default argument on parameter 'b'}}
  void m2(int a);			// expected-note {{declared here}}
};
consteval {	// expected-error {{could not evaluate consteval block}}
  set_initializer(parameters_of(^^M::m2)[0], ^^{ = 1 });	// expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}
}

// Per-specialization default arguments: not supported.
template <class T> @spec_arg T g(T a) { return a; }	// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{on a parameter of the specialization}}
int gi = g(1);
template <class T>
struct C {
  @spec_arg void m(int a) { }	// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{on a parameter of the specialization}}
};
C<int> ci;

// is_open on parameters.
void h(int a);
static_assert(!is_open(parameters_of(^^h)[0]));

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
