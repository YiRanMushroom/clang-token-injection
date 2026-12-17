// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexpansion-depth=8 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 0.1: a consteval block in injected tokens that injects a block, nested
// deeper than the limit, is an error, at namespace scope, in a class and in a
// function (spec 0.3a: the injected tokens are located at the block that
// queued them, so the error is at the outermost block written in the source). A chain within the
// limit is accepted. Macros without '!' that expand to each other stop as in
// C: a macro is not a call in the rescan of its own expansion.

#include <meta>
using namespace std::meta;
using seq = std::meta::token_sequence;

consteval void rec(int n) {
  queue_injection(^^{ consteval { rec(\(reflect_constant(n + 1))); } }); // expected-error@18 {{exceeded maximum depth of 8}} expected-error@19 {{exceeded maximum depth of 8}} expected-error@20 {{exceeded maximum depth of 8}}
}
consteval { rec(0); }
struct S { consteval { rec(0); } };
void f() { consteval { rec(0); } }

consteval void upto(int n) {
  if (n < 6)
    queue_injection(^^{ consteval { upto(\(reflect_constant(n + 1))); } });
  else
    queue_injection(^^{ constexpr int reached = \(reflect_constant(n)); });
}
consteval { upto(0); }
static_assert(reached == 6);

consteval seq x_impl(seq, seq) { return ^^{ Y }; }
consteval seq y_impl(seq, seq) { return ^^{ X + 1 }; }
consteval Y(...) = y_impl;
consteval X(...) = x_impl;
int X_used = X; // expected-error {{'X' is a macro declared without '!', and not a call in an expansion of itself}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexpansion-depth=8 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
