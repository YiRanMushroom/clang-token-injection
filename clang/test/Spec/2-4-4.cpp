// recon/spec/behavior.md 2.4, example 4: what follows a plain consteval block in a template does not wait;
// a name the block will inject is not known at the definition.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -DERRORS -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class T>
struct S {
  consteval { queue_injection(^^{ T k = 1; }); }
#ifdef ERRORS
  int f() { return k; }          // expected-error {{use of undeclared identifier}}
#endif
  int g() { return this->k; }    // OK: looked up at the instantiation, as with a dependent base
  int h();                       // known at the definition, so it can be defined outside the class
};
template <class T> int S<T>::h() { return this->k; }

int main() {
  S<int> s;
  return s.g() == 1 && s.h() == 1 ? 0 : 1;
}
