// Spec 16d: 'return;' ends a static block, as in a function returning void;
// 'return' with a value is an error. In a class, at namespace scope, in a
// function, and in a class template's block.
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Wall -Wextra -Werror %s -o %t
// RUN: %t | sort | FileCheck %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -DERRORS %s

#include <cstdio>

#ifdef ERRORS
struct V { static { return 1; } };          // expected-error {{a static block cannot return a value}}
template <class T> struct W {
  static { return T(); }                    // expected-error {{a static block cannot return a value}} expected-note {{in instantiation of a static block of 'W<int>' requested here}}
};
W<int> w;                                   // expected-note {{in instantiation of}}
static { return std::puts(""); }            // expected-error {{a static block cannot return a value}}
#else
static bool enabled() { return false; }
template <class T> void register_type() { std::puts("registered"); }

struct R {
  static { if (!enabled()) return; register_type<R>(); }     // OK
};
template <class T> struct S {
  static { std::puts("S before"); if (sizeof(T) > 1) return; std::puts("S after"); }
};
S<int> s;
static { std::puts("namespace"); return; std::puts("not reached"); }
static void none() {}
void f() {
  static { std::puts("function"); return none(); }
}
int main() { f(); f(); }
#endif

// The order of a template's block among the others is not specified: sorted.
// CHECK:      S before
// CHECK-NEXT: function
// CHECK-NEXT: namespace
// CHECK-NOT:  {{.}}
