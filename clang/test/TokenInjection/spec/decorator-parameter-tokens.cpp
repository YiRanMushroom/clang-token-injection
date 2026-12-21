// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// A decorator that takes tokens, or a macro, on a parameter rewrites that
// parameter-declaration, up to the ',' or ')' that ends it, default argument
// included, before it is parsed. The result is no parameter, one or several.
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = std::meta::token_sequence;

struct tag_t {};
consteval decorator_result with_tag(seq p) {
  return replace(^^{ \(p), tag_t = {} });
}
consteval decorator_result drop(seq) { return discard(); }
consteval decorator_result same(seq) { return keep(); }

// The spec's examples (the tag last: a parameter after one with a default
// argument needs one too).
int f(double d, @with_tag int x);
static_assert(std::is_same_v<decltype(f), int(double, int, tag_t)>);
int g(int a, @drop int unused);
static_assert(std::is_same_v<decltype(g), int(int)>);

// Discard on the first, the last and the only parameter.
void d1(@drop int a, int b);
static_assert(std::is_same_v<decltype(d1), void(int)>);
void d2(int a, @drop int b, int c);
static_assert(std::is_same_v<decltype(d2), void(int, int)>);
void d3(@drop int a);
static_assert(std::is_same_v<decltype(d3), void()>);
void d4(@same int a, @drop int b);
static_assert(std::is_same_v<decltype(d4), void(int)>);
// An empty replacement is no parameter either.
consteval decorator_result nothing(seq) { return replace(^^{}); }
void d5(int a, @nothing int b);
static_assert(std::is_same_v<decltype(d5), void(int)>);

// The default argument is part of the tokens, also with a comma in
// parentheses or in a template argument list.
template <int N> consteval decorator_result size_is(seq p) { // expected-note {{the exception is about 'size_is<1>', declared here}}
  if (p.size() != N)
    throw exception(u8"unexpected tokens", ^^size_is<N>); // expected-error {{unexpected tokens}}
  return keep();
}
constexpr int two(int a, int b) { return a + b; }
template <class A, class B> struct pair { A a; B b; };
constexpr int s1(@size_is<4> int x = 3) { return x; }
static_assert(s1() == 3);
constexpr int s2(@size_is<9> int x = two(1, 2)) { return x; }
static_assert(s2() == 3);
constexpr int s3(@size_is<13> pair<int, int> p = {1, 2}, int y = 0) { return p.b + y; }
static_assert(s3() == 2);
void s4(@size_is<1> int x); // expected-note {{in call to 'size_is<1>(}}

// A lambda's parameter and a constructor's.
auto l = [](@with_tag int x) { return x; };
static_assert(std::is_same_v<decltype(&decltype(l)::operator()),
                             int (decltype(l)::*)(int, tag_t) const>);
struct C {
  C(@with_tag int x) : v(x) {}
  int v;
};
C c(1);

// Decorators that take a reflection on the parameters a rewrite produced.
consteval decorator_result dflt(info p) {
  set_initializer(p, ^^{ = 5 });
  return keep();
}
consteval decorator_result both(seq) { return replace(^^{ @dflt int a, @dflt int b }); }
constexpr int sum(@both int unused) { return a + b; }
static_assert(sum() == 10);

// then() brings in one that takes tokens, or one that takes a reflection.
consteval decorator_result then_drop(seq) { return then(^^drop); }
void t1(int a, @then_drop int b);
static_assert(std::is_same_v<decltype(t1), void(int)>);
consteval decorator_result then_dflt(seq) { return then(^^dflt); }
constexpr int t2(@then_dflt int x) { return x; }
static_assert(t2() == 5);

// A macro: its result stands in front of the parameter-declaration.
consteval seq first_impl(seq, seq) { return ^^{ int first, }; }
consteval first!(...) = first_impl;
void m1(@first! int x);
static_assert(std::is_same_v<decltype(m1), void(int, int)>);

// Not on a parameter of a function template, a member template or a
// generic lambda: deduction uses the template's parameters.
template <class T> void h(@with_tag T v); // expected-error {{cannot apply a token decorator to a parameter of function template 'h'}} expected-note {{template argument deduction uses the parameters of the template}}
template <class T> void hm(@first! T v); // expected-error {{cannot apply a macro to a parameter of function template 'hm'}} expected-note {{template argument deduction uses the parameters of the template}}
void ab(@same int x, auto y); // expected-error {{cannot apply a token decorator to a parameter of function template 'ab'}} expected-note {{template argument deduction uses the parameters of the template}}
auto gl = [](@with_tag auto v) {}; // expected-error {{cannot apply a token decorator to a parameter of a generic lambda}} expected-note {{template argument deduction uses the parameters of the template}}
auto gt = []<class T>(@with_tag T v) {}; // expected-error {{cannot apply a token decorator to a parameter of a generic lambda}} expected-note {{template argument deduction uses the parameters of the template}}
struct M {
  template <class U> void m(@with_tag U u); // expected-error {{cannot apply a token decorator to a parameter of function template 'm'}} expected-note {{template argument deduction uses the parameters of the template}}
};
// An explicit specialization is not a template.
template <class T> void sp(T);
template <> void sp<int>(@same int x);

// A definition outside the class writes the rewritten parameters with the
// tokens of the declaration, the decorator included, and is rewritten in the
// same way; anything else is an error.
consteval decorator_result with_n(seq p) { return replace(^^{ \(p), int n }); }
struct OC { // expected-note {{defined here}}
  int f(@with_n int v);
  int g(@with_n int v); // expected-note {{the declaration rewrites these parameters}}
  int k(@with_n int v);
  int m(@with_n int v); // expected-note {{the declaration rewrites these parameters}}
  int h(int v);         // expected-note {{the declaration rewrites no parameter}}
};
int OC::f(@with_n int v) { return v + n; }
int OC::g(int v, int n) { return n; } // expected-error {{the definition of 'g' outside its class does not write the rewritten parameters with the tokens of its declaration}}
int OC::k(int v) { return v; } // expected-error {{out-of-line definition of 'k' does not match any declaration in 'OC'}}
int OC::m(@with_n int w) { return w; } // expected-error {{the definition of 'm' outside its class does not write the rewritten parameters with the tokens of its declaration}}
int OC::h(@same int v) { return v; } // expected-error {{the definition of 'h' outside its class does not write the rewritten parameters with the tokens of its declaration}}

// A default argument the rewriting writes is the declaration's: the
// definition's rewritten parameters take none of their own. One written
// outside the decorated parameter is still a second one.
struct DA {
  int g(@with_tag int v);
  int h(@with_tag int v = 2);
  int k(@with_tag int v, int w = 3); // expected-note {{previous definition is here}}
};
int DA::g(@with_tag int v) { return v; }
int DA::h(@with_tag int v = 2) { return v; }
int DA::k(@with_tag int v, int w = 3) { return w; } // expected-error {{redefinition of default argument}}
static_assert(std::is_same_v<decltype(&DA::g), int (DA::*)(int, tag_t)>);
int da = DA().g(1) + DA().h();
