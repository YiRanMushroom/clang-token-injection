// Converted from gcc/testsuite/g++.dg/token-injection/template-enable-if-entity-token.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — enable_if with the type carried into the tokens as an interpolated reflection (example from P3294R2 §4.7)
// `\(^^T)` is one token that IS the type, so nothing depends on template
// parameters being in scope when the tokens are parsed.  This is the idiom
// every P4380R1 example uses (§2.1 `\(r)`, §2.2 `formatter<\(ty)>`).

#include <meta>
#include <type_traits>

template <bool B, class T = void>
struct enable_if {
  consteval {
    if (B) {
      queue_injection(^^{ using type = \(^^T); });
    }
  }
};

template <class T> concept has_type = requires { typename T::type; };

static_assert(has_type<enable_if<true>>);
static_assert(!has_type<enable_if<false, int>>);
static_assert(std::is_same_v<enable_if<true>::type, void>);
static_assert(std::is_same_v<enable_if<true, const int*>::type, const int*>);
static_assert(std::is_same_v<enable_if<true, int&>::type, int&>);

// SFINAE use.
template <class T> constexpr typename enable_if<std::is_integral_v<T>, int>::type pick(T) { return 1; }
template <class T> constexpr typename enable_if<!std::is_integral_v<T>, int>::type pick(T) { return 2; }
static_assert(pick(1) == 1 && pick(1.0) == 2);
