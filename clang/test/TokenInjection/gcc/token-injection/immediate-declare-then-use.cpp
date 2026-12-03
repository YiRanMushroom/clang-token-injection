// Converted from gcc/testsuite/g++.dg/token-injection/immediate-declare-then-use.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension (milestones-r1.md M4) — a declaration injected with immediate_injection is usable later in the same consteval block: reflected, queried, and named by later injections
// PROJECT DESIGN (milestones-r1.md M4): "later code in the same evaluation
// sees the injected declarations".  With queue_injection this needs two
// consteval blocks (m3/queue-not-visible-in-block.C).

#include <meta>
#include <string_view>
#include <type_traits>

// There is still no lookup-by-name metafunction: find the new declaration by
// scanning.
consteval std::meta::info find(std::meta::info scope, std::string_view name) {
  for (auto m : members_of(scope, std::meta::access_context::unchecked()))
    if (has_identifier(m) and identifier_of(m) == name) return m;
  throw "not found";
}

namespace N {
  consteval {
    std::meta::immediate_injection(^^{ struct Made { int a; double b; }; });

    // Reflect what was just declared and ask about it.
    auto made = find(^^N, "Made");
    if (not is_class_type(made) or not is_complete_type(made)) throw "Made is not complete";
    auto members = nonstatic_data_members_of(made, std::meta::access_context::unchecked());
    if (members.size() != 2) throw "members missing";

    // Use the reflection in the next injection.
    std::meta::immediate_injection(^^{
      constexpr \(made) origin{};
      constexpr auto size_of_made = sizeof(\(made));
    });

    // Derive further declarations from the members.
    for (auto m : members)
      std::meta::immediate_injection(^^{
        constexpr \(type_of(m)) \(std::meta::id("get_", identifier_of(m)))(const \(made)& v) {
          return v.\(std::meta::id(identifier_of(m)));
        }
      });

    // Constant evaluation of an injected function, in the same block.
    auto getter = find(^^N, "get_a");
    if (not is_function(getter)) throw "getter missing";
  }
  static_assert(get_a(Made{3, 0.5}) == 3 and get_b(Made{3, 0.5}) == 0.5);
  static_assert(size_of_made == sizeof(Made));
}

// The same inside a class: build a member, then a member that depends on its
// reflected type.
struct Holder {
  consteval {
    std::meta::immediate_injection(^^{ long value = 4; });
    auto v = find(^^Holder, "value");
    std::meta::immediate_injection(^^{ \(type_of(v)) copy = value; });
  }
};
static_assert(std::is_same_v<decltype(Holder::copy), long> and Holder{}.copy == 4);

// A value computed from injected code, used to steer the rest of the block.
// DECIDED (M4): the block's own code cannot call a function it injected a
// moment ago through a splice: the operand of a splice is evaluated when the
// block is parsed, before the block runs.  It can ask about it.
namespace Steer {
  consteval {
    std::meta::immediate_injection(^^{ constexpr int width() { return 3; } });
    int n = parameters_of(find(^^Steer, "width")).empty() ? 3 : 0;
    for (int i = 0; i < n; ++i)
      std::meta::immediate_injection(^^{ constexpr int \(std::meta::id("slot", i)) = \(i); });
  }
  static_assert(slot0 + slot1 + slot2 == 3);
}
