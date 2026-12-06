// Converted from gcc/testsuite/g++.dg/token-injection/macro-decl-position.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.6, project form (raw-token macro) — macro invocations in declaration position: namespace scope and class scope
// The paper notes this is new: only macro invocations, not arbitrary
// expressions, may appear at class or namespace scope.  PROJECT DESIGN
// (milestones-r1.md, M4): the macros are ordinary consteval functions.  As in the paper's
// examples (§3.6, §3.12) each invocation is followed by `;` even though the
// expansion already ends with one; see macro-stmt-position.C for what that
// `;` is taken to be.

#include <meta>
#include <type_traits>

// constant!(T name = init) -> constexpr T name = init;
consteval auto constant(std::meta::token_sequence, std::meta::token_sequence decl) -> std::meta::token_sequence {
  return ^^{ constexpr \(decl); };
} consteval constant!(...) = constant;

constant!(int k = 3);
static_assert(k == 3);               // visible to everything parsed afterwards

namespace N {
  constant!(long k = 4);

  consteval auto twice_fn(std::meta::token_sequence, std::meta::token_sequence name) -> std::meta::token_sequence {
    return ^^{ constexpr int \(name)(int v) { return 2 * v; } };
  } consteval twice_fn!(...) = twice_fn;
  twice_fn!(twice);
}
static_assert(N::k == 4 && std::is_same_v<decltype(N::k), const long>);
static_assert(N::twice(N::k) == 8);

// Class scope: member declarations.
consteval auto member(std::meta::token_sequence, std::meta::token_sequence decl) -> std::meta::token_sequence {
  return ^^{ \(decl); };
} consteval member!(...) = member;
consteval auto getter(std::meta::token_sequence, std::meta::token_sequence name) -> std::meta::token_sequence {
  return ^^{ constexpr int get() const { return \(name); } };
} consteval getter!(...) = getter;

struct S {
  int before;
  member!(int injected);
  getter!(injected);
  constant!(static int limit = 10);
  int after;
};
constexpr S s{1, 2, 3};
static_assert(s.get() == 2);
static_assert(S::limit == 10);
static_assert(std::is_aggregate_v<S> && sizeof(S) == 3 * sizeof(int));

// An expansion may be a whole class definition, and several declarations.
consteval auto make_struct(std::meta::token_sequence, std::meta::token_sequence name) -> std::meta::token_sequence {
  return ^^{
    struct \(name) { int x; };
    constexpr \(name) default_made{7};
  };
} consteval make_struct!(...) = make_struct;
make_struct!(Made);
static_assert(sizeof(Made) == sizeof(int) && default_made.x == 7);
