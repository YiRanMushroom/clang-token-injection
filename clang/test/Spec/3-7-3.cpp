// recon/spec/behavior.md 3.7, example 3: arguments that depend on a template parameter: raw tokens, a dependent expression, or plain tokens in a declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Added: the implementations. typ! gives Wrap<T> (the spec says std::vector<T>, say).
template <class T> struct Wrap { };
consteval seq typ_impl(seq, seq a) { return ^^{ Wrap<\(a)> }; }
consteval seq pick_int(seq, seq) { return ^^{ 'a' }; }      // a char
consteval seq pick_long(seq, seq) { return ^^{ 2.5 }; }     // a double
consteval seq pick_any(seq, seq) { return ^^{ short }; }

consteval typ!(...) = typ_impl;                    // takes raw tokens; gives, say, std::vector<T>
template <class T> typ!(T) f(T);                   // OK: reads as  template <class T> std::vector<T> f(T);
template <class T> using A = typ!(T);              // OK

consteval pick!(int)  = pick_int;
consteval pick!(long) = pick_long;
template <class T> decltype(pick!(T{})) g(T);      // OK: an expression; pick is chosen when T is known
template <class T> pick!(T{}) h(T);                // expected-error {{pick!}} expected-error {{expected unqualified-id}}

consteval pick!(...) = pick_any;
template <class T> pick!(T{}) k(T);                // OK: pick_any, chosen here; never pick_int or pick_long

static_assert(__is_same(decltype(f(1)), Wrap<int>) && __is_same(A<long>, Wrap<long>));
static_assert(__is_same(decltype(g(1)), char) && __is_same(decltype(g(1L)), double));
static_assert(__is_same(decltype(k(1)), short) && __is_same(decltype(k(1L)), short));
