// Converted from gcc/testsuite/g++.dg/token-injection/template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Token sequence literals in templates: the tokens are never substituted
// into, the operands of interpolators are.

#include <meta>
#include <string_view>
using namespace std::meta;

template <int N, typename T>
consteval token_sequence decl (std::string_view s)
{
  return ^^{ \(^^T) \(id ("v", N)) = \(N + 1) \(s) T N ; };
}
static_assert (decl<3, long> ("hi") == ^^{ \(^^long) v3 = \(4) "hi" T N ; });
static_assert (decl<3, long> ("hi") != decl<4, long> ("hi"));
static_assert (decl<3, long> ("hi") != decl<3, int> ("hi"));

template <typename T>
struct A {
  static constexpr token_sequence plain = ^^{ T::nonexistent<<<>>> typename };
  static consteval token_sequence sized () { return ^^{ char buf [ \(sizeof (T)) ] ; }; }
  template <auto V>
  static consteval token_sequence val (token_sequence x) { return ^^{ \(V) \(x) \tokens(x) \id("n", V) }; }
};
static_assert (A<int>::plain == ^^{ T::nonexistent<<<>>> typename });
static_assert (A<int>::plain == A<char>::plain);
static_assert (A<char[7]>::sized () == ^^{ char buf [ \(sizeof (char[7])) ] ; });
static_assert (A<int>::val<5> (^^{ z }) == ^^{ \(5) z z n5 });

template <typename T>
constexpr bool same = ^^{ \(^^T) } == ^^{ \(^^int) };
static_assert (same<int>);
static_assert (!same<long>);

template <typename T>
consteval token_sequence bad () { return ^^{ \(T ()) }; }	// expected-error {{cannot become a token}}
constexpr auto b = bad<decltype (nullptr)> ();
