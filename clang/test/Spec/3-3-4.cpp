// recon/spec/behavior.md 3.3, example 4: a requires-clause: an unsatisfied declaration is no candidate, the more constrained one wins.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <concepts>
#include <meta>
#include <type_traits>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations; the type of the result names the
// implementation and its T.
template <class T> struct Int { };
template <class T> struct Any { };
template <class T> consteval seq half_int(seq, seq) { return ^^{ Int<\(^^T)>{} }; }
template <class T> consteval seq half_any(seq, seq) { return ^^{ Any<\(^^T)>{} }; }

template <class T> requires std::integral<T>
consteval half!(T) = half_int<T>;
template <class T>
consteval half!(T) = half_any<T>;

auto h1 = half!(8);                  // half_int<int>: both accept, the constrained one wins
auto h2 = half!(1.5);                // half_any<double>: the constraint of the first is not satisfied
static_assert(std::is_same_v<decltype(h1), Int<int>>);
static_assert(std::is_same_v<decltype(h2), Any<double>>);
