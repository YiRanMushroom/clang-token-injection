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

// A decorator that takes the tokens, and a macro, rewrite the parameter
// (decorator-parameter-tokens.cpp).
consteval decorator_result on_tokens(seq) { return keep(); }
void u1(@on_tokens int x);
consteval seq mac_impl(seq, seq) { return ^^{}; }
consteval mac!(...) = mac_impl;
void u2(@mac! int x);

// Not supported: a parameter of a function type, which has no function
// whose parameter the decorator could receive.
void (*fp)(@same int x); // expected-error {{cannot decorate a parameter of a function type}} \
                         // expected-note {{the decorator receives the reflection of a function's parameter}}

// In template code, the parameters' decorators run on each instantiation:
// a function template's and a generic lambda's when a specialization is
// used, a member function's with its class, a lambda's with the template
// code around it.
struct TLog {};
consteval decorator_result count(info p) {
  annotate(^^TLog, reflect_constant(p));
  return keep();
}
consteval std::size_t counted() { return annotations_of(^^TLog).size(); }
template <class T> constexpr T ft(@count T x) { return x; }
static_assert(ft<int>(1) + ft<long>(2) + ft<int>(3) == 6);
static_assert(counted() == 2);
template <class T> struct CT {
  constexpr T m(@count T x, @count int y) const { return x + y; }
};
static_assert(CT<char>().m(1, 2) == 3);
static_assert(counted() == 4);
constexpr auto glam = [](@count auto x) { return x; };
static_assert(glam(1) + glam(2.0) == 3);
static_assert(counted() == 6);
template <class T> constexpr int body(T t) {
  auto l = [](@count T x) { return x; };
  return l(t);
}
static_assert(body(1) + body(2u) == 3);
static_assert(counted() == 8);
template <class... Ts> constexpr int pack(@count Ts... xs) {
  return (0 + ... + xs);
}
static_assert(pack(1, 2L, 3u) == 6);
static_assert(counted() == 11);
// A block-scope function declaration's, with the template code around it.
template <class T> constexpr int local_decl() {
  int local(@count T x);
  return 0;
}
static_assert(local_decl<int>() + local_decl<long>() + local_decl<int>() == 0);
static_assert(counted() == 13);
// A specialization's default arguments are those of its template.
consteval decorator_result late_dflt(info p) {
  set_initializer(p, ^^{ = 5 }); // expected-note {{in call to}}
  return keep();
}
template <class T> constexpr T fd(@late_dflt T x) { return x; } // expected-error {{the call of the decorator is not a constant expression}} \
  // expected-note {{in call to 'late_dflt(^^x)'}} expected-note {{declared here}}
// expected-note@*:* {{the default arguments of the specialization 'fd<int>' are those of its template}}
static_assert(fd<int>(1) == 1);
