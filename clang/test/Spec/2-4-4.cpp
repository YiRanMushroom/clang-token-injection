// A plain consteval block in a template runs at the definition: the code after it sees what it injected
// (restrictive spec 3a.3).

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class T>
struct S {
  consteval { queue_injection(^^{ T k = 1; }); }
  int f() { return k; }          // OK: k is declared above
  int g() { return this->k; }    // OK: looked up at the instantiation, as with a dependent base
  int h();                       // known at the definition, so it can be defined outside the class
};
template <class T> int S<T>::h() { return this->k; }

int main() {
  S<int> s;
  return s.f() == 1 && s.g() == 1 && s.h() == 1 ? 0 : 1;
}
