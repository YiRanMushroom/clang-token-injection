// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-position.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3, project form (raw-token macro) — macro invocations in assorted expression positions
// PROJECT DESIGN (milestones-r1.md, M4).  The expansions here are used
// where no neighbouring operator binds tighter than `+`; the general pitfall
// is precedence-pitfall.C.

#include <meta>

consteval auto three(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 1 + 2 }; } consteval three!(...) = three;
consteval auto pass(std::meta::token_sequence, std::meta::token_sequence e) -> std::meta::token_sequence { return e; } consteval pass!(...) = pass;

constexpr int a = three!();
static_assert(a == 3);

constexpr int f(int v = three!()) { return v; }               // default argument
static_assert(f() == 3);

template <int N> struct Box { static constexpr int value = N; };
static_assert(Box<three!()>::value == 3);                      // template argument

int arr[three!()];                                             // array bound
static_assert(sizeof(arr) == 3 * sizeof(int));

constexpr int g() {
  if (pass!(true)) {                                           // condition
    return f(pass!(40) + 2);                                   // call argument
  }
  return 0;
}
static_assert(g() == 42);

static_assert(pass!(sizeof(int) == sizeof(a)));

struct P { int x = pass!(5); };                                // default member initializer
static_assert(P{}.x == 5);

constexpr int h(int v) { return v; }
constexpr int (*fp)(int) = pass!(&h);                          // initializer of a non-int type
static_assert(fp(1) == 1);
