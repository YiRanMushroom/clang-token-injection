// recon/spec/behavior.md 2.4, example 3: injected tokens find members of a base that depends on a template parameter.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class T> struct B { int base_v = 1; };
template <class T>
struct D : B<T> {
  consteval { queue_injection(^^{ int get() { return base_v; } }); }   // base_v: found in B<T>
};
int x = D<int>{}.get();        // OK: 1; written by hand in D, it would need this->base_v

int main() { return x == 1 ? 0 : 1; }
