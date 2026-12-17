// std::meta::token_sequence is a built-in type, like std::meta::info, defined
// as decltype(^^{}) (spec 1.2): a literal, an interpolation, a macro call and
// the type with its own operations need no #include <meta>. With <meta> it is
// the same type.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %t/no-include.cpp
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %t/implicit.cpp
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %t/errors.cpp
// No include path is needed (the compiler loads the header from its resource directory).
// RUN: %clang -nostdinc -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %t/implicit.cpp
// Preprocessed output has the type's declarations already.
// RUN: %clang -std=c++26 -freflection -ftoken-injection -E %t/no-include.cpp -o %t/no-include.ii
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fsyntax-only %t/no-include.ii
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %t/with-meta.cpp

//--- no-include.cpp
// expected-no-diagnostics
// no #include, no import
consteval auto make() { return ^^{ int x = 1; }; }          // OK
using seq2 = decltype(^^{});                                 // OK: the same type as std::meta::token_sequence
static_assert(make().size() == 5);                           // OK: a member of the built-in type
static_assert(__is_same(seq2, std::meta::token_sequence));

using seq = std::meta::token_sequence;
consteval seq g1() { return ^^{ a }; }             // OK
consteval seq g2(seq p) { return p + ^^{ z }; }    // OK: + concatenates
struct H { static constexpr seq m = ^^{ q }; };    // OK
static_assert(g2(g1()) == ^^{ a z } && H::m == ^^{ q });

static_assert(^^{ a  +  b } == ^^{ a + /*c*/ b }); // OK: equality ignores whitespace, comments, locations
static_assert(^^{ a + b } != ^^{ a + c });         // OK
static_assert(seq{}.empty() && ^^{ }.size() == 0); // OK
static_assert(^^{ a b c }.subseq(1, 1) == ^^{ b });// OK

// The element type std::meta::token.
constexpr std::meta::token tk = ^^{ x y }[1];
static_assert(seq{tk} == ^^{ y } && ^^{ y } == tk);
consteval int count(seq s) {
  int n = 0;
  for (std::meta::token t : s)
    n += t == tk;
  return n;
}
static_assert(count(^^{ y x y }) == 2);

// Interpolation: a sequence, a token.
consteval seq twice(seq e) { return ^^{ (\(e)) * 2 }; }
static_assert(twice(^^{ 3 }) == ^^{ (3) * 2 });
consteval seq parts() { return ^^{ \(tk) + }; }
static_assert(parts() == ^^{ y + });

// Macro calls.
consteval seq dbl(seq, seq a) { return ^^{ ((\(a)) * 2) }; }
consteval dbl!(...) = dbl;
static_assert(dbl!(21) == 42);
int x = dbl!(4);

consteval seq member(seq, seq n) { return ^^{ int \(n) = 1; }; }
consteval member!(...) = member;
template <class T> struct S { member!(v); };
static_assert(S<int>{}.v == 1);

//--- implicit.cpp
// expected-no-diagnostics
// queue_injection (both overloads) and std::meta::macro are implicitly
// declared, like the global operator new (spec 1.2).
// no #include, no import
consteval { std::meta::queue_injection(^^{ int a = 1; }); }       // OK
@std::meta::macro
consteval std::meta::token_sequence twice(std::meta::token_sequence, std::meta::token_sequence args) {
  return ^^{ (\(args)) * 2 };
}
int b = twice!(a);                                                // OK: 2

namespace N {}
consteval { std::meta::queue_injection(^^N, ^^{ constexpr int c = 3; }); }
static_assert(N::c == 3);
using std::meta::queue_injection;
consteval { queue_injection(^^{ constexpr int d = 4; }); }
static_assert(d == 4);

//--- errors.cpp
using seq = std::meta::token_sequence;
int main() { auto t = ^^{ a }; }                   // expected-error {{'t' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a reflection is a consteval-only value}}
// Nothing else is declared: these come from their headers.
std::initializer_list<int> il;                     // expected-error {{no template named 'initializer_list' in namespace 'std'}}
std::meta::info i;                                 // expected-error {{no type named 'info' in namespace 'std::meta'}}
std::meta::punctuator p;                           // expected-error {{no type named 'punctuator' in namespace 'std::meta'}} expected-note@*:* {{declared here}}
std::meta::decorator_result r;                     // expected-error {{no type named 'decorator_result' in namespace 'std::meta'}} expected-note@*:* {{declared here}}
constexpr auto t = ^^{ a }[5];                     // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{token_sequence index out of range}} expected-note@*:* 2 {{in call to}}

//--- with-meta.cpp
#include <meta>
#include <iterator>
#include <ranges>
static_assert(__is_same(decltype(^^{}), std::meta::token_sequence));
static_assert(std::random_access_iterator<std::meta::token_sequence::iterator>);
static_assert(std::ranges::random_access_range<std::meta::token_sequence>);
consteval auto n() {
  auto s = ^^{ a b c };
  return std::distance(s.begin(), s.end());
}
static_assert(n() == 3);
static_assert(std::meta::tokenize("a + b") == ^^{ a + b });
consteval std::meta::token_sequence ops() {
  return ^^{ \(std::meta::punctuator::plus) \(std::meta::operators::op_minus) };
}
static_assert(ops() == ^^{ + - });
static_assert(__is_same(std::meta::decorator_result, decltype(std::meta::keep())));
constexpr std::meta::token_sequence il = {^^{ a }[0], ^^{ b }[0]};   // OK: tokens in braces
static_assert(il == ^^{ a b });
constexpr auto t = ^^{ a }[5]; // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'token_sequence index out of range'}} expected-note@*:* 3 {{in call to}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %t/no-include.cpp
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %t/implicit.cpp
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %t/errors.cpp
// RUN: %clang -nostdinc -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %t/implicit.cpp
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -E %t/no-include.cpp -o %t/no-include.ii
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only %t/no-include.ii
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %t/with-meta.cpp
