// Converted from gcc/testsuite/g++.dg/token-injection/seq-access.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — token_sequence element access: size, empty, operator[], front, back

#include <meta>
#include <type_traits>

using std::meta::token;
using std::meta::token_sequence;

constexpr auto s = ^^{ a + b };

static_assert(s.size() == 3);
static_assert(!s.empty());
static_assert((^^{ }).empty());
static_assert((^^{ }).size() == 0);

static_assert(s[0] == ^^{ a });
static_assert(s[1] == ^^{ + });
static_assert(s[2] == ^^{ b });
static_assert(s.front() == ^^{ a });
static_assert(s.back() == ^^{ b });

// Result types.  §4.1 has `token const&` for the element accessors and a
// `data()` returning `token const*`; here the elements are returned by value
// and there is no data() (see IMPLEMENTATION_NOTES.md).
static_assert(std::is_same_v<decltype(s[0]), token>);
static_assert(std::is_same_v<decltype(s.front()), token>);
static_assert(std::is_same_v<decltype(s.back()), token>);
static_assert(std::is_same_v<decltype(s.size()), std::size_t>);
static_assert(std::is_same_v<decltype(s.empty()), bool>);

// size() counts phase-7 tokens.
static_assert((^^{ a >> b }).size() == 3);       // `>>` is one token
static_assert((^^{ a > > b }).size() == 4);
static_assert((^^{ x->*y }).size() == 3);
static_assert((^^{ "a" "b" }).size() == 2);      // GCC concatenates strings in the parser, not before capture
static_assert((^^{ 1000 0x1p3 u8"s" 2.5f }).size() == 4);
static_assert((^^{ { } }).size() == 2);          // inner braces are tokens
static_assert((^^{ f(a, b) }).size() == 6);
static_assert((^^{ Ts... }).size() == 2);        // `...` is always a token here

// One interpolation of a non-sequence is exactly one token (§2).
static_assert((^^{ \(std::meta::reflect_constant(42)) }).size() == 1);
static_assert((^^{ \(std::meta::reflect_constant(-42)) }).size() == 1);                 // a value, not `-` `42`
static_assert((^^{ \(^^int) }).size() == 1);
static_assert((^^{ \(^^std::meta::token_sequence) }).size() == 1);   // not 5 tokens
static_assert((^^{ \(std::meta::id("p", 0)) }).size() == 1);
// A sequence contributes all its tokens, an empty one contributes none.
static_assert((^^{ [ \(s) ] }).size() == 5);
static_assert((^^{ [ \(^^{ }) ] }).size() == 2);

// Out-of-range element access — §4.1 lists `operator[]`, `front()` and
// `back()` with no precondition.  Here they throw std::meta::exception.
template <auto F>
constexpr bool is_constant = requires { typename std::integral_constant<int, (F(), 0)>; };
static_assert(is_constant<[] { return (^^{ a })[0] == ^^{ a }; }>);
static_assert(!is_constant<[] { return (^^{ a })[1] == ^^{ a }; }>);
static_assert(!is_constant<[] { return (^^{ }).front() == ^^{ a }; }>);
static_assert(!is_constant<[] { return (^^{ }).back() == ^^{ a }; }>);
