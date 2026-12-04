// Converted from gcc/testsuite/g++.dg/token-injection/inject-members-of-incomplete.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.4 — members_of on a class that is still being defined observes the members declared so far
// This is the one extension to existing reflection that §2.4 needs.  Only
// observation is required.  Friend declarations are not observable (§2.4).
// TODO(api): C++26 members_of requires a complete class; which other queries
// (nonstatic_data_members_of, bases_of) are also relaxed is not stated.  Only
// members_of is used here.

#include <meta>
#include <string_view>

consteval int count_named(std::meta::info cls) {
  int n = 0;
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (has_identifier(m)) ++n;
  return n;
}

consteval bool declares(std::meta::info cls, std::string_view name) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}

struct S {
  int a;
  void f();
  consteval {
    // a and f are visible; `later` is not; S is incomplete here.
    queue_injection(^^{ static constexpr int seen_first = \(std::meta::reflect_constant(count_named(^^S))); });
    queue_injection(^^{ static constexpr bool saw_later_first = \(std::meta::reflect_constant(declares(^^S, "later"))); });
  }
  int later;
  friend void hidden(S);
  consteval {
    // Members injected by the previous block count as declared.
    queue_injection(^^{ static constexpr int seen_second = \(std::meta::reflect_constant(count_named(^^S))); });
    queue_injection(^^{ static constexpr bool saw_later_second = \(std::meta::reflect_constant(declares(^^S, "later"))); });
    queue_injection(^^{ static constexpr bool saw_friend = \(std::meta::reflect_constant(declares(^^S, "hidden"))); });
  }
};

static_assert(S::seen_first == 2);                 // a, f
static_assert(!S::saw_later_first);
static_assert(S::seen_second == 5);                // a, f, seen_first, saw_later_first, later
static_assert(S::saw_later_second);
static_assert(!S::saw_friend);

// Generation that depends on what the user wrote: add size() only if absent.
consteval void default_size(std::meta::info cls) {
  if (!declares(cls, "size"))
    queue_injection(^^{ constexpr int size() const { return 0; } });
}
struct HasSize { constexpr int size() const { return 3; } consteval { default_size(^^HasSize); } };
struct NoSize  { consteval { default_size(^^NoSize); } };
static_assert(HasSize{}.size() == 3 && NoSize{}.size() == 0);
