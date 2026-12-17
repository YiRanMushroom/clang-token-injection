// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec chapter 1: token sequences.
#include <array>
#include <meta>
#include <gtl/tokens>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 1.1
constexpr seq a = ^^{ int x = 1; };
constexpr seq b = ^^{ ) ] not C++ at all };
constexpr seq c = ^^{ { } };
constexpr seq e = ^^ { a };
#define TWO 2
constexpr seq f = ^^{ TWO };
static_assert(f == ^^{ 2 });
constexpr seq h = ^^{ ^^{ x } };
static_assert(^^{ a + b }.size() == 3);
constexpr seq g = ^^{ # };                 // expected-error {{}}
constexpr seq d = ^^{ } };                 // expected-error {{expected ';'}} expected-error {{extraneous closing brace}}

// 1.2
consteval seq g1() { return ^^{ a }; }
consteval seq g2(seq p) { return p + ^^{ z }; }
static_assert(g2(^^{ y }) == ^^{ y z });
struct H { static constexpr seq m = ^^{ q }; };
static_assert(^^{ a  +  b } == ^^{ a + /*c*/ b });
static_assert(^^{ a + b } != ^^{ a + c });
static_assert(seq{}.empty() && ^^{ }.size() == 0);
static_assert(^^{ a b c }.subseq(1, 1) == ^^{ b });
constexpr auto t5 = ^^{ a }[5];            // expected-error {{}}
int use_at_runtime() { auto t = ^^{ a }; return 0; } // expected-error {{}}
constexpr seq fnot() { return ^^{ a }; }   // OK (6a): fnot is consteval

// 1.3
consteval seq wrap(seq body) { return ^^{ { \(body) } }; }
static_assert(wrap(^^{ f(); }) == ^^{ { f(); } });
constexpr int n = 42;
constexpr seq v1 = ^^{ \(n) };                               // expected-error {{}}
constexpr seq v2 = ^^{ \(reflect_constant(n)) };
constexpr seq v3 = ^^{ \("text") };                          // expected-error {{}}
constexpr seq v4 = ^^{ \(str_lit("text")) };
static_assert(v4 == ^^{ "text" });
constexpr seq v5 = ^^{ \(str_lit(L"wide")) };
static_assert(v5 == ^^{ L"wide" });
static_assert(^^{ \(str_lit(u"w")) } == ^^{ u"w" });
static_assert(^^{ \(str_lit(U"w")) } == ^^{ U"w" });
constexpr seq v6 = ^^{ \(id("get_", "x", 1)) };
static_assert(v6 == ^^{ get_x1 });
constexpr seq v7 = ^^{ \(id("1x")) };                        // expected-error {{}}
constexpr seq v8 = ^^{ \(tokenize("a + ", 3, "ull")) };
static_assert(v8 == ^^{ a + 3ull });
constexpr seq v9 = ^^{ \(a, b) };                            // expected-error {{}}

namespace ns { int v = 3; int fn(int x) { return x; } template <class T> struct Box { T t; }; }
struct S { int m; };
consteval { queue_injection(^^{
  \(^^int) a1 = 1;
  int a2 = \(^^ns::v);
  int a3 = \(^^ns::fn)(2);
  \(^^ns::Box)<int> a4{4};
  int a5 = \(^^ns)::v;
  int a6 = S{6}.\(^^S::m);
}); }
consteval { queue_injection(^^{ int \(^^ns::v) = 0; }); }   // expected-error {{}}

template <class... T> constexpr std::array<info, sizeof...(T)> types = { ^^T... };
static_assert(types<int, long>[0] == (^^int) && types<int, long>[1] == ^^long);
template <class... T> constexpr info r = ^^T;        // expected-error {{}}

template <class... T> consteval seq list() { return ^^{ f(\(^^T...)) }; }
static_assert(list<int, long>() == ^^{ f(\(^^int), \(^^long)) });
template <class... T> consteval seq plus() { return ^^{ \(^^T...; ^^{ + }) }; }
static_assert(plus<int, long>() == ^^{ \(^^int) + \(^^long) });
static_assert(list<>() == ^^{ f() });

consteval seq mk(int i) { return ^^{ x \(id("_", i)) }; }
static_assert(mk(3) == ^^{ x _3 });
static_assert(mk(4) == ^^{ x _4 });
consteval seq mk2(int i) { return ^^{ \(id("x_", i)) }; }
static_assert(mk2(3) == ^^{ x_3 });
template <class T> consteval seq tt() { return ^^{ T \(^^T) }; }
static_assert(tt<int>() == ^^{ T \(^^int) });

// 1.3a
consteval seq make_maker(seq field) {
  return ^^{
    consteval seq getter(seq name) {
      return ^^{ int \(name)() { return \^(field); } };
    }
  };
}
static_assert(make_maker(^^{ m_x }) ==
  ^^{ consteval seq getter(seq name) { return ^^{ int \(name)() { return m_x; } }; } });
consteval seq three(seq v) { return ^^{ ^^{ ^^{ \(a) \^(b) \^^(v) } } }; }
static_assert(three(^^{ V }) == ^^{ ^^{ ^^{ \(a) \^(b) V } } });
constexpr seq bad = ^^{ \^(x) };          // expected-error {{}}

// 1.4
int x = 1;
constexpr seq use_x = ^^{ x };
namespace other {
  int x = 2;
  int y = (consteval { queue_injection(use_x); });
}
constexpr seq use_gx = ^^{ \(^^::x) };
namespace other {
  int z = (consteval { queue_injection(use_gx); });
}

// 1.5
static_assert(gtl::split_commas(^^{ a, f(b, c), {d, e} }).size() == 3);
static_assert(gtl::split_commas(^^{ A<b, c> }).size() == 2);
static_assert(gtl::split_commas(^^{ A<b, c> }, {.angle_brackets = true}).size() == 1);
static_assert(gtl::split_commas(^^{ }).size() == 0 && gtl::split_commas(^^{ a,,b }).size() == 3);
static_assert(source_text_of(^^{ a  +  b }) == "a  +  b");
constexpr auto bad_text = source_text_of(^^{ a } + ^^{ b });       // expected-error {{}}
static_assert(display_string_of(^^{ a + b }).size() > 0);

// 1.2: a token sequence in a function that is not an immediate function.
void use_seq() { auto t = ^^{ a }; }         // expected-error {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
