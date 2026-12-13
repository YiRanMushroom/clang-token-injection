// recon/spec/behavior.md 11.2 (SPEC-FE-REVIEW-1213b): after a class is replaced, what its consteval
// blocks declared in a namespace stays; a member's define_outside is dropped with the member.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 11: after a replacement, what the old class's blocks declared in a namespace stays; a member's define_outside is dropped.
consteval decorator_result empty(info) { return replace(^^{ struct N { }; }); }
consteval decorator_result fac(info) { return define_outside(^^{ int from_m = 2; }); }
@empty struct N {
  consteval { queue_injection(^^::, ^^{ int from_n = 1; }); }
  @fac int m;
};
int a1 = from_n;
int a2 = from_m;   // expected-error {{use of undeclared identifier 'from_m'}}
static_assert(sizeof(N) == 1);
