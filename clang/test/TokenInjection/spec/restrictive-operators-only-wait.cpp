// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Restrictive version, default mode (recon/spec/archive/behavior-restrictive.md
// 3.4a, 3a.5 "By default", P3294 bb3efe0): in a template only an operator
// expression waits for the instantiation, and its macro gives one
// expression. Every other macro call is looked up and expanded where the
// template is defined; a written type may not meet an argument or receiver
// whose type depends on a template parameter, and a macro template with
// dependent template arguments is ill-formed.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// 3.4a: a typed call is read in place; an operator macro is one operand.
consteval seq inc_impl(seq, seq a) { return ^^{ \(a) + 1 }; }
consteval inc!(int) = inc_impl;
static_assert(inc!(2) * 3 == 5);

struct W { int v; };
consteval seq add_w(seq l, seq r) { return ^^{ W{ (\(l)).v + (\(r)).v } }; }
consteval operator+(W, W) = add_w;
static_assert((W{1} + W{2}).v * 3 == 9);

consteval seq half_impl(seq l, seq) { return ^^{ (\(l)).v + }; }
consteval operator-(W, W) = half_impl;
int c = (W{1} - W{2}) 3; // expected-error@* {{expected expression}}

// 3a.5: an operator expression with a dependent operand waits; its macro is
// found through the operand types at the instantiation.
template <class T> constexpr int twice(T a) { return (a + a).v * 2; }
namespace geo {
struct P { int v; };
consteval seq add_p(seq l, seq r) { return ^^{ geo::P{ (\(l)).v + (\(r)).v } }; }
consteval operator+(P, P) = add_p;
}
static_assert(twice(geo::P{3}) == 12);

// Captures: a local only the expansion names is not captured.
consteval seq add_wi(seq l, seq r) { return ^^{ (\(l)).v + (\(r)) }; }
consteval operator+(W, int) = add_wi;
consteval seq mul_q(seq l, seq) { return ^^{ (\(l)).v * q }; }
consteval operator*(W, int) = mul_q;
void f(int p, int q) {
  auto g = [=](auto x) { return x + p; };
  g(W{1});
  auto h = [=](auto x) { return x * p; };
  h(W{1}); // expected-error@-1 {{the expansion of operator macro 'operator*' uses 'q', which this lambda does not capture}}
}

// Every other call is expanded at the definition: the code after it sees
// what it declared.
struct Pt { int v; };
@std::meta::macro
consteval seq decl_from(seq r, seq name) { return ^^{ int \(name) = (\(r)).v; }; }
template <class T> constexpr int g2(T t) {
  t.decl_from!(k);
  return k;
}
static_assert(g2(Pt{4}) == 4);

template <class U> struct Vec { U u; };
consteval seq typ_impl(seq, seq a) { return ^^{ Vec<\(a)> }; }
consteval typ!(...) = typ_impl;
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 0; }; }
consteval field!(...) = field_impl;
template <class T> struct S {
  static typ!(T) x;
  field!(count)
  int f();
};
template <class T> int S<T>::f() { return 1; }
static_assert(sizeof(S<long>{}.count) == sizeof(int));
template <class T> void bad() { later!(1); } // expected-error {{no macro named 'later!'}}

// A written type that meets a dependent argument or receiver.
consteval seq show_int(seq r, seq) { return ^^{ (void)(\(r)) }; }
consteval show!(this int) = show_int;
consteval seq dump_impl(seq r, seq a) { return ^^{ int \(a) = sizeof(\(r)); }; }
consteval dump!(this ..., ...) = dump_impl;
consteval seq pick_int(seq, seq a) { return ^^{ (void)(\(a)) }; }
consteval pick!(int) = pick_int;
consteval seq raw_impl(seq, seq a) { return ^^{ (void)(\(a)) }; }
consteval raw!(...) = raw_impl;
template <class U> consteval mt!(...) = raw_impl;
template <class T> void d(T t, int i) {
  i.show!();
  t.dump!(k);
  raw!(t + 1);
  t.show!();  // expected-error {{call to macro 'show!' cannot be expanded where the choice of the macro depends on a template parameter}}
  pick!(t);   // expected-error {{call to macro 'pick!' cannot be expanded where the choice of the macro depends on a template parameter}}
  mt<T>!(1);  // expected-error {{its template arguments depend on a template parameter}}
}
template <class T> typ!(T) fv(T);
template <class T> using A = typ!(T);
static_assert(std::is_same_v<A<int>, Vec<int>>);

// A macro name that depends on a template parameter.
template <class T> struct Base { };
consteval seq m_impl(seq, seq a) { return ^^{ (void)(\(a)) }; }
template <class T> struct Box : Base<T> {
  consteval m!(...) = m_impl;
  void f(T t) {
    T::name!(t);           // expected-error {{the name of macro 'name!' depends on a template parameter}}
    decltype(t)::name!(t); // expected-error {{the name of macro 'name!' depends on a template parameter}}
    Base<T>::name!(t);     // expected-error {{the name of macro 'name!' depends on a template parameter}}
    Box::m!(t);
  }
};

// Substitution: in an immediate context an expansion that is not a valid
// expression there is a substitution failure; an exception thrown by the
// implementation is an error.
struct SW { int v; };
struct SQ { int v; };
struct ST { int v; };
consteval seq bad_add(seq l, seq) { return ^^{ (\(l)).nope }; }
consteval operator+(SW, SW) = bad_add;
consteval seq ok_add(seq l, seq r) { return ^^{ (\(l)).v + (\(r)).v }; }
consteval operator+(SQ, SQ) = ok_add;
consteval seq throws_add(seq, seq) { throw 1; return ^^{ 0 }; }
consteval operator+(ST, ST) = throws_add;
template <class T> concept Addable = requires(T a) { a + a; };
static_assert(!Addable<SW> && Addable<SQ> && Addable<int>);
bool thrown = Addable<ST>; // expected-error@-2 {{is not a constant expression}}
