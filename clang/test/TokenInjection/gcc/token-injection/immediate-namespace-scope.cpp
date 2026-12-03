// Converted from gcc/testsuite/g++.dg/token-injection/immediate-namespace-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension (milestones-r1.md M4) — std::meta::immediate_injection(ts) in a consteval block at namespace scope
// PROJECT DESIGN (milestones-r1.md M4): parsed at once at the place that
// triggered the evaluation; usable where queue_injection(ts) is.

#include <meta>

consteval int count_variables(std::meta::info ns) {
  int n = 0;
  for (auto m : members_of(ns, std::meta::access_context::unchecked()))
    if (is_variable(m)) ++n;
  return n;
}

namespace N {
  constexpr int before = 1;
  consteval {
    std::meta::immediate_injection(^^{ constexpr int injected = before + 1; });
    if (count_variables(^^N) != 2) throw "not injected at the call";
    std::meta::immediate_injection(^^{
      constexpr int twice = injected * 2;
      struct Tag { int v = twice; };
      constexpr int f() { return Tag{}.v; }
    });
  }
  constexpr int after = injected + twice;
}
static_assert(N::injected == 2 and N::after == 6 and N::f() == 4);

// Global namespace, several kinds of declaration, a loop.
consteval {
  for (int i = 0; i < 3; ++i)
    std::meta::immediate_injection(^^{ constexpr int \(std::meta::id("g", i)) = \(i * 10); });
  std::meta::immediate_injection(^^{
    namespace made { constexpr int inner = g2; }
    template <class T> constexpr T tripled(T t) { return t * 3; }
    using alias_t = long;
  });
}
static_assert(g0 == 0 and g1 == 10 and made::inner == 20 and tripled(alias_t{2}) == 6);

// Lookup in the injected tokens is from the block's position: names declared
// after the block are not visible, exactly as for written code.
namespace M {
  consteval { std::meta::immediate_injection(^^{ constexpr int early = late; }); }
  constexpr int late = 1;
}

// DECISION NEEDED: is there an immediate form of queue_injection(ns, ts) (injection into another namespace)?
// The milestone names only the one-argument function.  Assumed: no.
namespace Other {}
consteval { std::meta::immediate_injection(^^Other, ^^{ int v; }); }

// Outside a consteval block or hook there is no place to inject into, as for
// queue_injection (m3/queue-outside-consteval-block.C).
consteval int stray() { std::meta::immediate_injection(^^{ int never; }); return 0; }
constexpr int e1 = stray();

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// expected-note@-15 {{in token sequence injected here}}
// expected-error@-16 {{'late' was not declared in this scope}}
// expected-error-re@-10 {{could not convert '{{..}}Other' from 'std::meta::info' to 'std::meta::toke}}
// expected-error@-7 {{'immediate_injection' not evaluated from 'consteval' block}}
