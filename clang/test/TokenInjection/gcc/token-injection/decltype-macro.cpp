// Converted from gcc/testsuite/g++.dg/token-injection/decltype-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// The operand of decltype with a macro call in it is what the spliced
// tokens are: an id-expression or a class member access gives the
// declared type (combination test, 2026-12-02; KNOWN_ISSUES 49).  In a
// template, where the call waits for the instantiation, the same.
#include <meta>
#include <type_traits>
using seq = std::meta::token_sequence;
struct A { int v = 3; };
A a;
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this auto&&, ...) = getv;
consteval seq name_a(seq, seq) { return ^^{ a }; } consteval name_a!(...) = name_a;
consteval seq sum(seq, seq) { return ^^{ a.v + 1 }; } consteval sum!(...) = sum;
consteval seq acc_impl(seq, seq) { return ^^{ a.v }; } consteval acc!(...) = acc_impl;

static_assert(std::is_same_v<decltype((a).v), int>);
static_assert(std::is_same_v<decltype(a.getv!()), int>);
static_assert(std::is_same_v<decltype(acc!), int>);
static_assert(std::is_same_v<decltype(name_a!()), A>);
static_assert(std::is_same_v<decltype(A{}.getv!()), int>);
// Parentheses in the source are parentheses.
static_assert(std::is_same_v<decltype((a.getv!())), int&>);
static_assert(std::is_same_v<decltype((name_a!())), A&>);
static_assert(std::is_same_v<decltype(sum!()), int>);
static_assert(std::is_same_v<decltype(name_a!().v), int>);

// In a function template (the statement waits for the instantiation).
template <class T> constexpr bool in_body() { using R = decltype(T{}.getv!()); return std::is_same_v<R, int>; }
static_assert(in_body<A>());
// Outside of a block: one expression at the instantiation, parsed as
// the operand of decltype.
template <class T> auto tr() -> decltype(T{}.getv!());
static_assert(std::is_same_v<decltype(tr<A>()), int>);
template <class T> struct M { decltype(T{}.getv!()) m; };
static_assert(std::is_same_v<decltype(M<A>::m), int>);
template <class T> using AL = decltype(T{}.getv!());
static_assert(std::is_same_v<AL<A>, int>);
template <class T> using PL = decltype((T{}.getv!()));
static_assert(std::is_same_v<PL<A>, int&&>);

// A trailing return type sees the function parameters.
template <class T> constexpr auto f(T t) -> decltype(t.getv!()) { return t.v; }
static_assert(f(A{}) == 3);
static_assert(std::is_same_v<decltype(f(A{})), int>);
template <class T, class U> constexpr auto g(T t, U u) -> decltype(u.getv!()) { return u.v + t; }
static_assert(g(1, A{}) == 4);
template <class T> auto n(T t) noexcept(noexcept(t.getv!())) -> int;
static_assert(noexcept(n(A{})));
