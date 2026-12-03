// Converted from gcc/testsuite/g++.dg/token-injection/immediate-vs-queue-order.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension (milestones-r1.md M4) — immediate_injection against queue_injection in one consteval block: immediate tokens land at the call, queued ones when the block finishes
// PROJECT DESIGN (milestones-r1.md M4).  The queue timing is the assumption
// used throughout m3 (m3/queue-end-of-block.C).

#include <cstddef>
#include <meta>

consteval int count_data_members(std::meta::info cls) {
  return static_cast<int>(
      nonstatic_data_members_of(cls, std::meta::access_context::unchecked()).size());
}

// Written order: queue q1, immediate i1, queue q2, immediate i2.
// Declaration order: i1, i2, then q1, q2.
struct Order {
  consteval {
    queue_injection(^^{ int q1; });
    std::meta::immediate_injection(^^{ int i1; });
    if (count_data_members(^^Order) != 1) throw "only i1 should exist";
    queue_injection(^^{ int q2; });
    std::meta::immediate_injection(^^{ int i2; });
    if (count_data_members(^^Order) != 2) throw "only i1 and i2 should exist";
  }
};
static_assert(offsetof(Order, i1) < offsetof(Order, i2));
static_assert(offsetof(Order, i2) < offsetof(Order, q1));
static_assert(offsetof(Order, q1) < offsetof(Order, q2));

// Queued tokens may use what an immediate call declared, even one made
// after the queue_injection call: the queue is flushed last.
namespace A {
  consteval {
    queue_injection(^^{ constexpr int from_queue = from_immediate + 1; });
    std::meta::immediate_injection(^^{ constexpr int from_immediate = 1; });
  }
  static_assert(from_queue == 2);
}

// The reverse does not work: immediate tokens cannot use what is still in
// the queue.
namespace B {
  consteval {
    queue_injection(^^{ constexpr int queued = 1; });
    std::meta::immediate_injection(^^{ constexpr int too_early = queued; });
  }
}

// Queued into another namespace: also after the immediate ones.
namespace Target {}
namespace C {
  consteval {
    queue_injection(^^Target, ^^{ constexpr int seen = ::C::now; });
    std::meta::immediate_injection(^^{ constexpr int now = 5; });
  }
}
static_assert(Target::seen == 5);

// DECISION NEEDED: immediate injection of tokens that themselves contain a consteval block that queues.
// Assumed: the inner block is a complete evaluation of its own, so its queue
// is flushed when it finishes, which is still inside the outer
// immediate_injection call.
namespace D {
  consteval {
    std::meta::immediate_injection(^^{
      consteval { queue_injection(^^{ constexpr int inner = 1; }); }
    });
    std::meta::immediate_injection(^^{ constexpr int outer = inner + 1; });
  }
  static_assert(outer == 2);
}

// DECISION NEEDED: immediate_injection from an annotation hook (inject_members and friends).
// "Usable where queue_injection(ts) is."  Assumed: allowed, lands where the
// hook's queued tokens would, before them.  No test until M9.

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// clang: Clang's wording.
// expected-note@47 {{in token sequence injected here}}
// expected-error@47 {{use of undeclared identifier 'queued'}}
