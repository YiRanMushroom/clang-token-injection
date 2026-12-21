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
consteval seq raw_impl(seq, seq) { return ^^{ short }; }
consteval seq pick_any(seq, seq) { return ^^{ short }; }

consteval typ!(...) = typ_impl;                    // takes raw tokens; gives, say, std::vector<T>
template <class T> typ!(T) f(T);                   // OK: reads as  template <class T> std::vector<T> f(T);
template <class T> using A = typ!(T);              // OK

consteval pick!(int)  = pick_int;
consteval pick!(long) = pick_long;
template <class T> decltype(pick!(T{})) g(T);      // expected-error {{call to macro 'pick!' cannot be expanded where the choice of the macro depends on a template parameter}} (P3294 bb3efe0: a typed call does not wait)
template <class T> pick!(T{}) h(T);                // expected-error {{pick!}}

consteval raw!(...) = raw_impl;
template <class T> raw!(T{}) k(T);                 // OK: raw!(...) takes the tokens as written and runs here
consteval pick!(...) = pick_any;                   // with pick!(int) and pick!(long): a later call of pick! is ill-formed (3.4)
int later = pick!(1);                              // expected-error {{argument 1 of the call of macro 'pick!' is '...' in a declaration found for the call and has a written type in another}} (added)

static_assert(__is_same(decltype(f(1)), Wrap<int>) && __is_same(A<long>, Wrap<long>));
static_assert(__is_same(decltype(k(1)), short) && __is_same(decltype(k(1L)), short));

// Added (prose of 3.7): by position. Every dependent argument goes to the '...' of every candidate:
// expanded at the definition. A dependent argument at a typed parameter: a dependent expression.
consteval seq log_impl(seq, seq) { return ^^{ 5 }; }
consteval log!(int level, ...) = log_impl;
template <class T> constexpr int logged(T t) { return log!(1, t); }   // expanded here
consteval seq lvl_impl(seq, seq) { return ^^{ 6 }; }
consteval lvl!(int level, ...) = lvl_impl;
template <class T> constexpr int leveled(T t) { return lvl!(t, 1); }  // expected-error {{call to macro 'lvl!' cannot be expanded where the choice of the macro depends on a template parameter}}
static_assert(logged(1) == 5 && logged(2.5) == 5);

// Added (prose, 752f217 and 387f79e): the receiver is the argument in position 0 for a 'this' parameter; a
// parameter that accepts any type ('this auto&&') counts like '...'.
struct Sz { int n; };
consteval seq sz_typed(seq r, seq) { return ^^{ (\(r)).n }; }
consteval szt!(this const Sz&) = sz_typed;
template <class T> constexpr int szt_of(T t) { return t.szt!(); }   // expected-error {{call to macro 'szt!' cannot be expanded where the choice of the macro depends on a template parameter}}
consteval seq sz_raw(seq r, seq) { return ^^{ (\(r)).n * 2 }; }
consteval szr!(this auto&&, ...) = sz_raw;
template <class T> constexpr int szr_of(T t) { return t.szr!(); }   // expected-error {{call to macro 'szr!' cannot be expanded where the choice of the macro depends on a template parameter}} ('this auto&&' is a written type, P3294 bb3efe0)
