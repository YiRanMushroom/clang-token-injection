// Converted from gcc/testsuite/g++.dg/token-injection/template-enable-if.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.1 — enable_if whose injected tokens name the template parameter directly (example from P3294R2 §4.7)
// DECISION NEEDED: template parameters named by injected tokens.
// P4380R1 has no example in which injected tokens name an enclosing template
// parameter (types always travel as `\(info)` tokens, see
// enable-if-entity-token.C) and states no rule.  Assumed here: tokens injected
// while a specialization is instantiated are parsed in the scope of that
// specialization, so `T` is found and denotes the template argument.  If this
// cannot be made to work, mark the test xfail and keep the entity-token form
// as the supported one.

#include <meta>
#include <type_traits>

template <bool B, class T = void>
struct enable_if {
  consteval {
    if (B) {
      queue_injection(^^{ using type = T; });
    }
  }
};

template <class T> concept has_type = requires { typename T::type; };

static_assert(has_type<enable_if<true>>);
static_assert(has_type<enable_if<true, int>>);
static_assert(!has_type<enable_if<false>>);
static_assert(!has_type<enable_if<false, int>>);
static_assert(std::is_same_v<enable_if<true>::type, void>);
static_assert(std::is_same_v<enable_if<true, int&>::type, int&>);

// SFINAE use.
template <class T> constexpr typename enable_if<std::is_integral_v<T>, int>::type pick(T) { return 1; }
template <class T> constexpr typename enable_if<!std::is_integral_v<T>, int>::type pick(T) { return 2; }
static_assert(pick(1) == 1 && pick(1.0) == 2);
