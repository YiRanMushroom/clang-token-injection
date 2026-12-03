// Converted from gcc/testsuite/g++.dg/token-reflections/default-argument.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// clang: -Wunused-value warns below (GCC: no diagnostics).
// project extension X1 — default_argument_of(p): the tokens after the `=', without the `='

#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>

#define FORTY 40
constexpr int two = 2;

void f(int plain,
       int sum = 1 + two,
       const char* s = "ab" "cd",
       int m = FORTY + 2,
       std::pair<int, int> braced = {1, 2},
       // clang: -Wunused-value is on by default.
       int call = (two, 3),   // expected-warning {{left operand of comma operator has no effect}}
       std::pair<int, int> tmpl = std::pair<int, int>(1, 2),
       int (*fp)(int) = [](int v) { return v + 1; });

consteval std::meta::info parm(std::meta::info fn, int i) { return parameters_of(fn)[i]; }

static_assert(!has_default_argument(parm(^^f, 0)));
static_assert(has_default_argument(parm(^^f, 1)));
static_assert(default_argument_of(parm(^^f, 1)) == ^^{ 1 + two });
static_assert(default_argument_of(parm(^^f, 1)) != ^^{ = 1 + two });       // `=' is not included
static_assert(default_argument_of(parm(^^f, 1)) != ^^{ 3 });               // tokens, not the value
// Adjacent string literals are separate tokens in GCC (see the M1 notes).
static_assert(default_argument_of(parm(^^f, 2)) == ^^{ "ab" "cd" });
static_assert(default_argument_of(parm(^^f, 2)).size() == 2);
static_assert(default_argument_of(parm(^^f, 3)) == ^^{ 40 + 2 });          // macros already expanded
static_assert(default_argument_of(parm(^^f, 4)) == ^^{ {1, 2} });          // braces are part of it
static_assert(default_argument_of(parm(^^f, 5)) == ^^{ (two, 3) });        // stops at the right comma
// The parser turns `std::pair<int, int>' into one internal token; the
// reflection has the tokens as written.
static_assert(default_argument_of(parm(^^f, 6)) == ^^{ std::pair<int, int>(1, 2) });
static_assert(default_argument_of(parm(^^f, 6)).size() == 13);
static_assert(default_argument_of(parm(^^f, 7)) == ^^{ [](int v) { return v + 1; } });   // last one stops at `)'

// The result is an ordinary token sequence.
static_assert(std::is_same_v<decltype(default_argument_of(parm(^^f, 1))), std::meta::token_sequence>);
static_assert(default_argument_of(parm(^^f, 1)).size() == 3);
static_assert(default_argument_of(parm(^^f, 1))[1] == ^^{ + });
static_assert(^^{ x = \(default_argument_of(parm(^^f, 1))); } == ^^{ x = 1 + two; });
static_assert(^^{ x = } + default_argument_of(parm(^^f, 1)) + ^^{ ; } == ^^{ x = 1 + two; });
static_assert(std::string_view(display_string_of(default_argument_of(parm(^^f, 6)))) == "std::pair<int, int>(1, 2)");

// Member functions: default arguments are parsed late (complete-class context),
// their tokens are still recorded.
struct S {
  int g(int a = later + 1, std::pair<int, int> p = std::pair<int, int>{}) const;
  static constexpr int later = 5;
  S(int x = sizeof(S)) {}
};
static_assert(default_argument_of(parm(^^S::g, 0)) == ^^{ later + 1 });
static_assert(default_argument_of(parm(^^S::g, 1)) == ^^{ std::pair<int, int>{} });
// Still there after the out-of-class definition.
int S::g(int a, std::pair<int, int>) const { return a; }
static_assert(default_argument_of(parm(^^S::g, 0)) == ^^{ later + 1 });

consteval std::meta::info ctor(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor(m) && is_user_provided(m)) return m;
  throw "no constructor";
}
static_assert(default_argument_of(parm(ctor(^^S), 0)) == ^^{ sizeof(S) });
