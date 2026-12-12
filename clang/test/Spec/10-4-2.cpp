// recon/spec/behavior.md 10.4, example 2: the body given by set_body refers to a parameter by its
// reflection, which works for a parameter that has no name.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -verify %s -o %t
// RUN: %t

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result fwd(info f) {
  info p = parameters_of(f)[0];
  set_body(f, ^^{ { return \(p) + 1; } });
  return keep();
}
@fwd int inc(int);               // inc(2) == 3: the body uses the unnamed parameter

int main() { return inc(2) == 3 ? 0 : 1; }
