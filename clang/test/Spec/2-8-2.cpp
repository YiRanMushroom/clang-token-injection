// recon/spec/behavior.md 2.8, example 2: try_queue_injection({a, b}) means is_well_formed + queue_injection for each item in order.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <vector>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

constexpr seq a = ^^{ int item_a = 1; };
constexpr seq b = ^^{ int item_b = "no"; };
constexpr seq c = ^^{ int item_c = item_a; };     // needs a, which is accepted before it
constexpr seq d = ^^{ int item_d = item_b; };     // needs b, which was dropped: dropped too
namespace batch {
consteval {
  std::vector<bool> r = try_queue_injection({a, b, c, d});
  if (r != std::vector<bool>{true, false, true, false}) throw 1;
  if (!is_well_formed(^^{ int *p = &item_a; })) throw 2;  // checked after what is queued so far (2.7)
}
int *pa = &item_a, *pc = &item_c;
int item_b, item_d;                                // free: they were dropped
}
namespace one_by_one {
consteval {
  bool ra = is_well_formed(a); if (ra) queue_injection(a);
  bool rb = is_well_formed(b); if (rb) queue_injection(b);
  if (!ra || rb) throw 1;
}
int *pa = &item_a;
int item_b;
}
