// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s

// An exception that leaves a metafunction (a decorator, a macro
// implementation, a consteval block) is reported where it was thrown, with
// the consteval calls that led there, down to the decorated declaration or
// the macro call that started the evaluation.
#include <meta>
using namespace std::meta;

consteval int deep(int x) {
  if (x > 1)
    throw "too deep";            // expected-note 3 {{uncaught exception of type 'const char *'}}
  return x;
}
consteval int middle(int x) { return deep(x + 1); }   // expected-note {{in call to 'deep(6)'}} expected-note {{in call to 'deep(8)'}} expected-note {{in call to 'deep(10)'}}

consteval decorator_result dec(info) {
  middle(5);                                          // expected-note {{in call to 'middle(5)'}}
  return keep();
}
@dec int a;                      // expected-error {{the call of the decorator is not a constant expression}} expected-note {{in call to 'dec(^^a)'}}

consteval token_sequence mac(token_sequence, token_sequence) {
  middle(7);                                          // expected-note {{in call to 'middle(7)'}}
  return ^^{ 0 };
}
@std::meta::macro consteval token_sequence m2(token_sequence r, token_sequence a) { return mac(r, a); } // expected-note {{in call to 'mac(}}
int b = m2!();                   // expected-error {{expansion of macro 'm2!' is not a constant expression}} expected-note {{in call to 'm2(}}

consteval {                      // expected-error {{could not evaluate consteval block}}
  middle(9);                                          // expected-note {{in call to 'middle(9)'}}
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
