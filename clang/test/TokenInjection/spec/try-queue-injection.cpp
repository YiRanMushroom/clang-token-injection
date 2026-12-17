// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// Spec 2.8: try_queue_injection(items) queues the items that are well-formed,
// each checked as is_well_formed checks it, after the items accepted before.

#include <meta>

using std::meta::try_queue_injection;
using std::meta::tokenize;

consteval std::meta::token_sequence tf(bool v) { return v ? ^^{ true } : ^^{ false }; }
consteval std::meta::token_sequence bits(const std::vector<bool> &r) {
  std::meta::token_sequence s = ^^{ 0 };
  for (std::size_t i = 0; i != r.size(); ++i)
    if (r[i])
      s = s + ^^{ + (1 << \(std::meta::reflect_constant(int(i)))) };
  return s;
}

// An item sees the accepted items before it; a failing one is dropped alone.
consteval {
  auto r = try_queue_injection({^^{ int a1 = 1; }, ^^{ int b1 = nope; }, ^^{ int c1 = a1 + 1; },
                                ^^{ int a1 = 2; }, ^^{ int d1 = c1; }});
  queue_injection(^^{ constexpr int r1 = \(bits(r)); });
}
static_assert(r1 == (1 | 4 | 16));
int use1() { return a1 + c1 + d1; }

// An item that needs a dropped one is dropped too; a second call retries.
consteval {
  auto r = try_queue_injection({^^{ int e2 = f2; }, ^^{ int f2 = g2; }, ^^{ int g2 = 1; }});
  auto again = try_queue_injection({^^{ int f2 = g2; }, ^^{ int e2 = f2; }});
  queue_injection(^^{ constexpr int r2 = \(bits(r)); constexpr int again2 = \(bits(again)); });
}
static_assert(r2 == 4 && again2 == 3);
int use2() { return e2 + f2 + g2; }

// After what the block queued before; an item may continue an accepted
// prefix (a class left open), as is_well_formed with queue_injection does.
consteval {
  queue_injection(^^{ int q3 = 3; });
  auto r = try_queue_injection({^^{ int u3 = q3; }, tokenize("struct P3 {"), ^^{ int v; }, tokenize("};"),
                                ^^{ int w3 = sizeof(P3); }});
  queue_injection(^^{ constexpr int r3 = \(bits(r)); });
}
static_assert(r3 == 31);
static_assert(sizeof(P3) == sizeof(int));

// In a class: members.
struct C4 {
  int m;
  consteval {
    auto r = try_queue_injection({^^{ int m; }, ^^{ int n = 1; }, ^^{ int get() const { return n; } }});
    queue_injection(^^{ static constexpr int r4 = \(bits(r)); });
  }
};
static_assert(C4::r4 == 6 && sizeof(C4) == 2 * sizeof(int));

// Nothing enters before the block has finished.
consteval {
  auto r = try_queue_injection({^^{ constexpr int h5 = 5; }});
  if (!std::meta::is_well_formed(^^{ constexpr int h5 = 6; })) // checked after h5: a redefinition
    queue_injection(^^{ constexpr bool redefinition5 = true; });
  queue_injection(^^{ constexpr bool r5 = \(tf(r[0])); });
}
static_assert(r5 && redefinition5 && h5 == 5);

// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
