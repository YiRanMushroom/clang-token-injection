// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -ferror-limit=0 -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Decorated declarations that are ill-formed (spec 7.3, 7.5, 11.5, 12.5,
// 15.1), and what is still refused around them.
#include <meta>
using namespace std::meta;

consteval decorator_result same(info) { return keep(); }
consteval decorator_result dis(info) { return discard(); }
consteval decorator_result who(info e) {
  return define_outside(^^{ constexpr bool \(id("seen_", identifier_of(e))) = true; });
}

// 7.5: a class or an enumeration defined together with a variable.
@same struct S2 { } s2;             // expected-error {{must declare a single entity}}
@same enum E2 { z2 } e2;            // expected-error {{must declare a single entity}}
@same enum class E3 { z3 } e3;      // expected-error {{must declare a single entity}}
void blk_enum() {
  @same enum { b1 } be;             // expected-error {{must declare a single entity}}
}
struct InClass {
  @same enum EM { m1 } em;          // expected-error {{must declare a single entity}}
};

// 7.3: a braced linkage specification of several declarations.
@who extern "C" { int c1(); int c2(); }   // expected-error {{must declare a single entity}}
@who extern "C" { int c3() { return 1; } }
@who extern "C" int c4();
static_assert(seen_c3 && seen_c4);

// 7.5: deduction guides are not in the list.
template <class T> struct G { G(T); };
@same G(int) -> G<int>;                     // expected-error {{a deduction guide cannot be decorated}}
template <class T> @same G(T*) -> G<T>;     // expected-error {{a deduction guide cannot be decorated}}
@same template <class T> G(T**) -> G<T>;    // expected-error {{a deduction guide cannot be decorated}}

// 7.5: explicit instantiations, of every kind.
template <class T> struct X { };
template <class T> int ft(T) { return 0; }
template <class T> int vt = 0;
template <class T> struct Y { int m() { return 0; } static int s; };
template <class T> int Y<T>::s = 0;
@same template struct X<int>;               // expected-error {{an explicit instantiation cannot be decorated}}
@same extern template struct X<long>;       // expected-error {{an explicit instantiation cannot be decorated}}
@same template int ft<int>(int);            // expected-error {{an explicit instantiation cannot be decorated}}
@same extern template int ft<long>(long);   // expected-error {{an explicit instantiation cannot be decorated}}
@who template int vt<int>;                  // expected-error {{an explicit instantiation cannot be decorated}}
@same template int Y<int>::m();             // expected-error {{an explicit instantiation cannot be decorated}}
@who template int Y<int>::s;                // expected-error {{an explicit instantiation cannot be decorated}}
constexpr bool seen_vt = false, seen_s = false;   // nothing ran: the names are free

// 11.5: an anonymous union cannot be discarded.
struct C {
  @dis union { int a; float b; };   // expected-error {{'discard' cannot take away an anonymous union}}
  int after;
};
static_assert(sizeof(C) == 2 * sizeof(int));
int use(C c) { return c.a; }
@dis static union { int na; };      // expected-error {{'discard' cannot take away an anonymous union}}
void blk_union() {
  @dis union { int ba; };           // expected-error {{'discard' cannot take away an anonymous union}}
  ba = 1;
}

// 12.5: partial specializations of variable templates.
consteval decorator_result d(info) { return keep(); }
template <class T> @d constexpr int var = 0;    // expected-note {{is decorated}}
template <class T> constexpr int var<T*> = 1;   // expected-error {{a template that has decorators cannot be partially specialized}}
@d template <class T> constexpr int var2 = 0;   // expected-note {{is decorated}}
template <class T> constexpr int var2<T*> = 1;  // expected-error {{a template that has decorators cannot be partially specialized}}
template <class T> constexpr int w = 0;
template <class T> @d constexpr int w<T*> = 1;  // expected-error {{a partial specialization cannot be decorated}}
@d template <class T> constexpr int w<T**> = 2; // expected-error {{a partial specialization cannot be decorated}}
struct Out {
  template <class T> @d static constexpr int mv = 0;    // expected-note {{is decorated}}
  template <class T> static constexpr int mv<T*> = 1;   // expected-error {{a template that has decorators cannot be partially specialized}}
};

// 15.1: no assignment operator after completion, not only copy and move.
consteval void asg_fn(info c) { queue_injection(c, ^^{ int operator=(int) { return 0; } }); }  // expected-error {{cannot add an assignment operator to the complete class 'A2'}}
consteval decorator_result asg(info) { return on_finalize(^^asg_fn); }
@asg struct A2 { };
consteval void asgt_fn(info c) { queue_injection(c, ^^{ template <class T> int operator=(T) { return 0; } }); }  // expected-error {{cannot add an assignment operator to the complete class 'A3'}}
consteval decorator_result asgt(info) { return on_finalize(^^asgt_fn); }
@asgt struct A3 { };
consteval void cmp_fn(info c) { queue_injection(c, ^^{ int operator+=(int) { return 0; } }); }
consteval decorator_result cmp(info) { return on_finalize(^^cmp_fn); }
@cmp struct A4 { };                 // compound assignment: allowed for now
