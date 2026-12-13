// recon/spec/behavior.md 0.1, 3.1 (SPEC-FE-REVIEW-1213b): a macro call or block runs once each time it
// is read, also where the parser tries a parse and backtracks (declaration or expression statements,
// function-style casts, conditions, template arguments).
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 0.1, 3.1: a macro call or block runs once per read, also where the parser tries and backtracks.
// Each run declares a variable; a second run is a redefinition.
template <class T> struct Tag { };
struct T { T(int) { } };
int g(int) { return 0; }
// A counter that a second run would bump: each run declares hit_<n> for the next free n.
consteval int free_hit() {
  int n = 0;
  while (true) {
    bool found = false;
    for (info m : members_of(^^::, access_context::unchecked()))
      if (has_identifier(m) && identifier_of(m) == std::string("hit_") + char('0' + n)) found = true;
    if (!found) return n;
    ++n;
  }
}
consteval token_sequence hit_impl(token_sequence, token_sequence) {
  int n = free_hit();
  queue_injection(^^::, ^^{ int \(id("hit_", n)); });
  return ^^{ 1 };
}
consteval hit!(...) = hit_impl;
void f() {
  T(hit!());              // declaration or expression? the parser tries a declaration first
  int y = g(hit!());      // a function-style cast or call
  T z(hit!());            // a variable or a function declaration
  if (int v = hit!()) { } // a condition: a declaration
  Tag<decltype(hit!())> t;   // a template argument: a type or an expression
  int w = 0;
  T(w), (consteval { queue_injection(^^::, ^^{ int \(id("hit_", free_hit())); }); queue_injection(^^{ 0 }); });   // T w, ... or an expression
}
consteval int hits() { return free_hit(); }
// Five calls and one block: hit_0 .. hit_5.
static_assert(hits() == 6, "one run per call or block");
