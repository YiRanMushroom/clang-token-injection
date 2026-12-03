// Converted from gcc/testsuite/g++.dg/token-injection/clone-naming.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.7 — clone_naming: replacement name, template parameter prefix and parameter prefix of a cloned declaration
// §4.1: struct clone_naming { token_sequence name = ^^{ }; string_view
// template_parameter_prefix = "T"; string_view parameter_prefix = "p"; };
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
#include <type_traits>

struct S {
  constexpr int scale(int value, int factor = 3) const { return value * factor; }
  template <class A, class B> constexpr auto mix(A a, B b) const { return a + b; }
};

struct Renamed {
  consteval {
    using std::meta::declaration_of;

    // default: source name, parameters p0, p1
    auto d0 = declaration_of(^^S::scale);
    queue_injection(^^{ \(d0) { return p0 * p1; } });

    // .name: a token sequence holding the new name
    auto d1 = declaration_of(^^S::scale, {.name = ^^{ scale_plus_one }});
    queue_injection(^^{ \(d1) { return p0 * p1 + 1; } });

    // .name built with id()
    auto d2 = declaration_of(^^S::scale,
                             {.name = std::meta::token_sequence{std::meta::id("scale_", 2)}});
    queue_injection(^^{ \(d2) { return p0 * p1 + 2; } });

    // .parameter_prefix
    auto d3 = declaration_of(^^S::scale, {.name = ^^{ scale3 }, .parameter_prefix = "arg"});
    queue_injection(^^{ \(d3) { return arg0 * arg1 + 3; } });

    // .template_parameter_prefix: T0, T1 by default, U0, U1 here
    auto d4 = declaration_of(^^S::mix);
    queue_injection(^^{ \(d4) { return T0(p0) + T1(p1); } });
    auto d5 = declaration_of(^^S::mix, {.name = ^^{ mix2 }, .template_parameter_prefix = "U"});
    queue_injection(^^{ \(d5) { return U0(p0) + U1(p1) + 1; } });
  }
};

static_assert(Renamed().scale(2) == 6);
static_assert(Renamed().scale_plus_one(2) == 7);
static_assert(Renamed().scale_2(2) == 8);
static_assert(Renamed().scale3(2, 2) == 7);
static_assert(Renamed().mix(1, 2L) == 3);
static_assert(Renamed().mix2(1, 2L) == 4);

// The source's own parameter names are not visible in the clone's body.
struct NoSourceNames {
  consteval {
    auto d = std::meta::declaration_of(^^S::scale, {.name = ^^{ broken }});
    queue_injection(^^{ \(d) { return value; } });   // expected-error {{}}
  }
};

// The prefixes also drive the fragment functions (§4.1).
consteval bool fragments_follow_prefix() {
  auto d = std::meta::declaration_of(^^S::mix, {.template_parameter_prefix = "X",
                                                .parameter_prefix = "q"});
  // TODO(api): exact spacing of display_string_of is unspecified; compare as tokens.
  return std::meta::template_argument_list_for(d) == ^^{ X0, X1 }
      && std::meta::argument_list_for(d, {.forward = false}) == ^^{ q0, q1 };
}
static_assert(fragments_follow_prefix());

// DECIDED: a clone_naming::name that is not exactly one identifier.
// The field is a token sequence, so nothing stops `operator+`, a qualified
// name, or several tokens.  The paper only uses the default.  An
// operator-function-id works.
struct OpName {
  int v;
  consteval {
    auto d = std::meta::declaration_of(^^S::scale, {.name = ^^{ operator() }});
    queue_injection(^^{ \(d) { return p0 * p1; } });
  }
};
static_assert(OpName{}(2, 5) == 10);

// DECIDED: the name is not checked when declaration_of is evaluated; its
// tokens are written where the declarator-id goes, and what is not a
// declarator-id is a syntax error where the clone is injected.
struct BadName {
  consteval {
    queue_injection(^^{ \(std::meta::declaration_of(^^S::scale, {.name = ^^{ two tokens }})) { return 0; } });   // expected-error {{}}
  }
};

// DECISION NEEDED: a prefix that collides with a name the declaration uses.
// "renamed in a way that doesn't collide" (§2.7) is the stated goal but the
// user picks the prefix.  Not tested; noted for INDEX.md.
