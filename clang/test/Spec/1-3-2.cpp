// recon/spec/behavior.md 1.3, example 2: a reflection becomes one token that means what [: r :] means there.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -DERRORS -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

namespace ns { int v = 3; int fn(int x) { return x; } template <class T> struct Box { T t; }; }
struct S { int m; };
consteval { queue_injection(^^{
  \(^^int) a1 = 1;              // OK: typename [: ^^int :] a1 = 1;
  int a2 = \(^^ns::v);          // OK: 3
  int a3 = \(^^ns::fn)(2);      // OK: 2
  \(^^ns::Box)<int> a4{4};      // OK
  int a5 = \(^^ns)::v;          // OK
  int a6 = S{6}.\(^^S::m);      // OK
}); }
#ifdef ERRORS
// The last line of the example's block, in a block of its own.
consteval { queue_injection(^^{
  int \(^^ns::v) = 0;           // expected-error@-1 {{expected unqualified-id}}
}); }
#endif

static_assert(__is_same(decltype(a1), int) && __is_same(decltype(a4), ns::Box<int>));
int main() {
  return a1 == 1 && a2 == 3 && a3 == 2 && a4.t == 4 && a5 == 3 && a6 == 6 ? 0 : 1;
}
