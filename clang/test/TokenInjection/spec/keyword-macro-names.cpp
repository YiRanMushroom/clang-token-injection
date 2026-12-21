// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -fexceptions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexceptions -fsyntax-only -verify %s

// Spec 3.1: a keyword names a macro when 'kw ! (' never begins standard code;
// not a keyword after which an operand may stand. Followed by '!' '(' such a
// keyword is the name of a call, whatever macros are declared.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq try_impl(seq, seq a) { return ^^{ (\(a)) + 100 }; }
consteval try!(...) = try_impl;
constexpr int parse(int s) { return s; }
static_assert(try!(parse(1)) == 101);

// O2: the same wherever the tokens come from and with any bracket (3.3):
// ![ and !{, a comment before !, a preprocessor macro that names the
// keyword, tokens of tokenize and a sequence joined from pieces.
static_assert(try![1] == 101);
static_assert(try!{1} == 101);
static_assert(try /*x*/ !(1) == 101);
#define TRY try
static_assert(TRY!(1) == 101);
consteval { std::meta::queue_injection(std::meta::tokenize("constexpr int tk = try!(1);")); }
static_assert(tk == 101);
consteval { std::meta::queue_injection(^^{ constexpr int jn = } + ^^{ try } + ^^{ !(1); }); }
static_assert(jn == 101);

consteval seq if_impl(seq, seq) { return ^^{ 7 }; }
consteval if!(...) = if_impl;
constexpr int f(bool b) {
  if !consteval { return 1; }   // not a call: no '(' after '!'
  if (b) return if!(x);
  return try!(2);
}
static_assert(f(true) == 7 && f(false) == 102);

#define T try!(3)
static_assert(T == 103);         // in a preprocessor macro's tokens
template <class U> constexpr int g(U u) { return try!(u); }
static_assert(g(4) == 104);
constexpr int h() { try { return 1; } catch (...) { return 2; } }
static_assert(h() == 1);

struct S {
  consteval class!(...) = if_impl;
  static constexpr int k = S::class!();
};
static_assert(S::k == 7);

constexpr int u = for!(1); // expected-error {{no macro named 'for!'}}

// O3: no operand can follow export, so export! may name a macro.
consteval export!(...) = try_impl;
static_assert(export!(1) == 101);

// 'new !(x)' is no new-expression, so new! may name a macro; new-expressions
// are unchanged.
consteval new!(...) = try_impl;
static_assert(new!(1) == 101);
constexpr int fresh() { int *p = new int(5); int v = *p; delete p; return v; }
static_assert(fresh() == 5);

consteval seq r_impl(seq, seq) { return {}; }
consteval return!(...) = r_impl; // expected-error {{a macro cannot be named 'return!'}} expected-note {{'return' may be followed by an operand}}
consteval sizeof!(...) = r_impl; // expected-error {{a macro cannot be named 'sizeof!'}} expected-note {{'sizeof' may be followed by an operand}}
consteval delete!(...) = r_impl; // expected-error {{a macro cannot be named 'delete!'}} expected-note {{'delete' may be followed by an operand}}
