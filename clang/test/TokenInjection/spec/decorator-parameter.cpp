// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// A function parameter may be decorated, a lambda's and a constructor's too.
// The decorator receives the reflection parameters_of gives for the
// parameter. It runs once the function is declared: before the parameter's
// default argument is read, and before the decorators of the function.
#include <meta>
using namespace std::meta;
using seq = std::meta::token_sequence;

consteval decorator_result dflt(info p) {
  set_initializer(p, ^^{ = 5 });
  return keep();
}
constexpr int h(@dflt int x) { return x; }
static_assert(h() == 5);

// A written default argument that is replaced is not read.
constexpr int k(@dflt int x = not_declared) { return x; }
static_assert(k() == 5);
// One that is kept is read after the decorators.
consteval decorator_result same(info) { return keep(); }
constexpr int w(@same int x = 3, int y = 4) { return x + y; }
static_assert(w() == 7);

// The reflection is the one parameters_of gives, on a later declaration too.
int g(int x, int y);
consteval decorator_result second_of_g(info p) {
  annotate(p, reflect_constant(is_function_parameter(p) &&
                               p == parameters_of(^^g)[1]));
  return keep();
}
int g(int x, @second_of_g int y);
static_assert(extract<bool>(annotations_of(parameters_of(^^g)[1])[0]));

// The parameters in order, then the function.
struct Log {};
consteval auto mark(int n) {
  return [n](info) {
    annotate(^^Log, reflect_constant(n));
    return keep();
  };
}
@mark(3) void order(@mark(1) int a, @mark(2) int b);
consteval int logged(int i) { return extract<int>(annotations_of(^^Log)[i]); }
static_assert(logged(0) == 1 && logged(1) == 2 && logged(2) == 3);

// A member function, a constructor and a lambda.
struct M {
  constexpr M(@dflt int x) : v(x) {}
  constexpr int f(@dflt int x) const { return x + v; }
  int v;
};
static_assert(M().v == 5 && M(1).f() == 6);
constexpr auto lam = [](@dflt int x) { return x; };
static_assert(lam() == 5);

// Decorators and attributes in either order.
constexpr int at(@dflt [[maybe_unused]] int x, [[maybe_unused]] @dflt int y) {
  return x + y;
}
static_assert(at() == 10);

// 'replace' and 'discard' would change the type of the function.
consteval decorator_result rep(info) { return replace(^^{ int y }); }
void r1(@rep int x); // expected-error {{'replace' cannot replace a function parameter}}
consteval decorator_result dis(info) { return discard(); }
void r2(@dis int x); // expected-error {{'discard' cannot take away a function parameter}}

// A decorator that takes the tokens, and a macro.
consteval decorator_result on_tokens(seq) { return keep(); }
void u1(@on_tokens int x); // expected-error {{a decorator that takes the tokens of the declaration is not supported on a parameter}}
consteval seq mac_impl(seq, seq) { return ^^{}; }
consteval mac!(...) = mac_impl;
void u2(@mac! int x); // expected-error {{a decorator macro is not supported on a parameter}}

// A parameter of a function type is not a function's.
void (*fp)(@same int x); // expected-error {{a decorator applies to a parameter of a function or of a lambda, not of a function type}}
