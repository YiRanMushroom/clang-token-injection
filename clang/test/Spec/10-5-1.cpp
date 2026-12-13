// recon/spec/behavior.md 10.5, example 1: set_initializer gives a variable its initializer or a
// parameter its default argument; a written one is replaced.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -verify %s -o %t
// RUN: %t

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result si(info v) {
  set_initializer(v, ^^{ = 42 });
  return keep();
}

@si int g1 = 1;                  // 42
@si int g2;                      // 42
struct T {
  @si static inline int s;       // 42
  @si int nsdm = 0;              // the default member initializer is 42
};
static_assert(T{}.nsdm == 42);

consteval decorator_result da(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 5 });
  return keep();
}
@da int h(int x);                // h() is h(5)

// The example only declares h.
int h(int x) { return x; }

int main() { return g1 == 42 && g2 == 42 && T::s == 42 && T{}.nsdm == 42 && h() == 5 ? 0 : 1; }
