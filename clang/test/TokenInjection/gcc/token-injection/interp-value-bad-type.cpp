// Converted from gcc/testsuite/g++.dg/token-injection/interp-value-bad-type.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// \( ) takes a token sequence, a token or a reflection; anything else is an
// error (user decision 2026-12-04, IMPLEMENTATION_NOTES "Interpolation takes
// no plain values"), at the operand, in templates where they are
// instantiated.

#include <meta>
#include <string_view>

struct P { int a, b; };
constexpr int k = 3;

constexpr auto t1 = ^^{ \(P{1, 2}) };   // expected-error {{takes a token sequence, a token or a reflection, not a value of type 'P'}}
constexpr auto t2 = ^^{ \(1.5) };       // expected-error {{not a value of type 'double'}}
constexpr auto t3 = ^^{ \(nullptr) };   // expected-error {{not a value of type 'std::nullptr_t'}}
constexpr auto t4 = ^^{ \(k) };         // expected-error {{not a value of type 'const int'}}
constexpr auto t5 = ^^{ $k };           // expected-error {{not a value of type 'const int'}}
constexpr auto t6 = ^^{ ${k + 1} };     // expected-error {{not a value of type 'int'}}
constexpr auto t7 = ^^{ \(std::string_view("x")) };  // expected-error {{not a value of type}}
// clang: one note per error, and the instantiation notes (ignored).
// expected-note-re@*:* {{a value is inserted as '{{.}}(std::meta::reflect_constant(v))'}}

template <class T>
consteval std::meta::token_sequence f(T v) { return ^^{ \(v) }; }  // expected-error {{not a value of type 'int'}}
// clang: the call of the specialization whose instantiation failed is not a
// constant expression either.
constexpr auto t8 = f(1);     // expected-error {{must be initialized by a constant expression}}
constexpr auto t9 = f(^^int);   // a reflection: fine

// clang: 'long' (GCC: 'long int').
template <class... Ts>
consteval std::meta::token_sequence g(Ts... vs) { return ^^{ \(vs...) }; }  // expected-error {{not a value of type 'long'}}
constexpr auto t10 = g(^^int, 2l);  // expected-error {{must be initialized by a constant expression}}

// Accepted.
struct R { consteval operator std::meta::info() const { return ^^int; } };
constexpr auto ok1 = ^^{ \(std::meta::reflect_constant(k)) \(^^k) \(R{}) \(std::meta::id("a"))
			 \(std::meta::operators::op_plus) \(std::meta::punctuator::comma) \(^^{ x }) };
