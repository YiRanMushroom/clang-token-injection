// Converted from gcc/testsuite/g++.dg/token-injection/immediate-class-scope.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension (milestones-r1.md M4) — std::meta::immediate_injection(ts) in a consteval block at class scope: the members exist before the call returns
// PROJECT DESIGN (milestones-r1.md M4, owner decision 2026-11-30):
// "immediate_injection(ts): the tokens are parsed at once at the place that
// triggered this evaluation, in effect before the call returns; later code
// in the same evaluation sees the injected declarations; usable in the same
// places as queue_injection(ts)".  Not in P4380R1, which only queues.
// DECISION NEEDED: "in effect before the call returns" is the coordinator's default reading of the name.

#include <cstddef>
#include <meta>
#include <string_view>
#include <type_traits>

consteval int count_data_members(std::meta::info cls) {
  return static_cast<int>(
      nonstatic_data_members_of(cls, std::meta::access_context::unchecked()).size());
}

struct Point {
  int x;
  consteval {
    // TODO(api): members_of on a class being defined (§2.4), as in
    // m3/inject-members-of-incomplete.C.
    if (count_data_members(^^Point) != 1) throw "unexpected start";
    std::meta::immediate_injection(^^{ int y = 2; });
    if (count_data_members(^^Point) != 2) throw "y is not there yet";
    std::meta::immediate_injection(^^{
      int z = 3;
      constexpr int sum() const { return x + y + z; }
    });
    if (count_data_members(^^Point) != 3) throw "z is not there yet";
  }
  int w = y + z;                // members injected above, used by a later member
};

static_assert(sizeof(Point) == 4 * sizeof(int));
static_assert(Point{1}.sum() == 6);
static_assert(Point{1}.w == 5);
// Declaration order is the order of the calls, at the block's position.
static_assert(offsetof(Point, x) < offsetof(Point, y) and offsetof(Point, y) < offsetof(Point, z)
              and offsetof(Point, z) < offsetof(Point, w));

// From a helper function: the place is that of the consteval block, as for
// queue_injection.
consteval void add_member(std::meta::info type, std::string_view name) {
  std::meta::immediate_injection(^^{ \(type) \(std::meta::id(name)) {}; });
}
struct Rec {
  consteval {
    add_member(^^int, "a");
    add_member(^^double, "b");
    if (count_data_members(^^Rec) != 2) throw "helper injections missing";
  }
};
static_assert(std::is_same_v<decltype(Rec::a), int> and std::is_same_v<decltype(Rec::b), double>);

// Access specifiers injected at once apply to what follows, including what a
// later call injects.
class Priv {
  consteval {
    std::meta::immediate_injection(^^{ public: });
    std::meta::immediate_injection(^^{ int visible = 1; });
  }
};
static_assert(Priv{}.visible == 1);

// The injected tokens are a complete-class context like written ones: a
// member function body may use members declared later.
struct Later {
  consteval { std::meta::immediate_injection(^^{ constexpr int get() const { return late; } }); }
  int late = 7;
};
static_assert(Later{}.get() == 7);
