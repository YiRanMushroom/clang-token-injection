// Converted from gcc/testsuite/g++.dg/token-injection/clone-declaration-of-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.7 — declaration_of(fn) returns a reflection of a cloned declaration, interpolated as one token in declarator position: \(d) { body }
// §4.1: `consteval auto declaration_of(info fn, clone_naming = {}) -> info;`
// with default names p0, p1, ... for the parameters.

#include <concepts>
#include <meta>
#include <type_traits>

// --- a free function cloned into another namespace
int add(int a, int b = 10) { return a + b; }

namespace clones {
  consteval {
    auto d = std::meta::declaration_of(^^::add);
    // The clone keeps the source's name and return type; the parameters are
    // named p0, p1 whatever the source called them.
    queue_injection(^^{
      constexpr \(d) { return (p0 + p1) * 2; }
    });
  }
}
static_assert(clones::add(1, 2) == 6);
static_assert(clones::add(1) == 22);                       // the default argument survived (§2.8)
static_assert(std::is_same_v<decltype(clones::add), int(int, int)>);
// TODO(api): whether decl-specifiers (`constexpr`) may be written in front of
// an interpolated declaration is not shown by the paper (it writes only
// `\(d) { ... }`).  If not, drop the `constexpr` and make this a run test.

// --- member functions: cv- and ref-qualifiers are part of the clone
struct Source {
  int value() const { return 1; }
  int& ref() & { static int i; return i; }
  static int stat(int x) { return x; }
  template <class T, class U> auto pair_sum(T const& t, U&& u) const -> decltype(t + u) { return t + u; }
};

struct Target {
  consteval {
    for (auto m : members_of(^^Source, std::meta::access_context::unchecked())) {
      if (!has_identifier(m) || !(is_function(m) || is_function_template(m))) continue;
      if (is_static_member(m)) continue;
      auto d = std::meta::declaration_of(m);
      auto call = std::meta::forwarding_call_for(d, ^^{ src });
      queue_injection(^^{ \(d) { return \(call); } });
    }
  }
  Source src;
};

static_assert(std::is_same_v<decltype(&Target::value), int (Target::*)() const>);
static_assert(std::is_same_v<decltype(&Target::ref), int& (Target::*)() &>);
static_assert(requires (Target const& t) { { t.pair_sum(1, 2L) } -> std::same_as<long>; });
template <class T> concept has_stat = requires { T::stat(1); };
static_assert(!has_stat<Target>);

// --- the clone is a new reflection, not the function it was cloned from,
// --- and each call makes a distinct description.
static_assert(std::meta::declaration_of(^^add) != ^^add);
static_assert(std::meta::is_declaration_spec(std::meta::declaration_of(^^add)));

// --- a clone can be injected more than once, with different bodies, in
// --- different scopes.
namespace again1 { consteval { auto d = std::meta::declaration_of(^^::add); queue_injection(^^{ \(d) { return 1; } }); } }
namespace again2 { consteval { auto d = std::meta::declaration_of(^^::add); queue_injection(^^{ \(d); }); } }
static_assert(std::is_same_v<decltype(again2::add), int(int, int)>);   // declaration only

// DECISION NEEDED: default arguments when the clone lands in a scope where the default's names mean something else.
// The paper says default arguments "could do anything" and that the compiler
// clones them; it does not say whether names in a cloned default argument
// keep their original binding.  Assumed: they do (the clone is semantic, not
// a token copy), so `limit` below is ::limit, not other::limit.
constexpr int limit = 5;
constexpr int clamp(int x, int hi = limit) { return x < hi ? x : hi; }
namespace other {
  constexpr int limit = 100;
  consteval {
    auto d = std::meta::declaration_of(^^::clamp);
    // clamp is constexpr and so is its clone: writing constexpr again would
    // be a duplicate decl-specifier.
    queue_injection(^^{ \(d) { return p0 < p1 ? p0 : p1; } });
  }
}
static_assert(other::clamp(50) == 5);
