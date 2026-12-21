// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify=expected,def -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Wno-gcpp-hidden-by-added-member -Xclang -verify=off %s

// Spec 3a.3 (WARN-BASE-MEMBER-HIDDEN-LATER): an unqualified name in a member
// body of a class template, bound at the definition to a base's member or a
// namespace-scope entity, is warned about when the specialization has a member
// of that name that a decorator, an on_derived hook or a consteval block
// added; not when the bound member is virtual and the added one overrides it.
// A block of the template runs before the code after it (at the definition,
// or with the option for each specialization): s() is then T2's own s.
// off-no-diagnostics
#include <meta>
using namespace std::meta;
consteval decorator_result addq(info) {
  return add_members(^^{ static const char* q() { return "added"; } int m() { return 2; } int v() override { return 2; } });
}
consteval decorator_result addr(info) { return add_members(^^{ static int r() { return 2; } }); }
consteval decorator_result root(info) { return on_derived(^^addr); }
struct Base { static const char* q() { return "base"; } int m() { return 1; } virtual int v() { return 1; } };
@root struct R { static int r() { return 1; } };
int s() { return 1; }

template <class T> @addq struct T1 : Base {
  const char* f() { return this->q(); }   // "added": looked up in T1<int>, after addq ran
  const char* g() { return q(); }         // expected-warning {{'q' refers to 'Base::q', not to the member 'q' that decorator 'addq' adds to 'T1<int>'}}
  int h() { return m(); }                 // expected-warning {{'m' refers to 'Base::m', not to the member 'm' that decorator 'addq' adds to 'T1<int>'}}
  int w() { return v(); }                 // virtual, overridden: no warning
};
template <class T> struct T2 : R {
  consteval { queue_injection(^^{ static int s() { return 2; } }); }
  int f() { return r() + s(); } // expected-warning {{'r' refers to 'R::r', not to the member 'r' that an on_derived hook adds to 'T2<int>'}}
};
int x = T1<int>{}.f()[0] + T1<int>{}.g()[0] + T1<int>{}.h() + T1<int>{}.w() + T2<int>{}.f();

// An overload set found at the definition, resolved at the instantiation.
consteval decorator_result addo(info) { return add_members(^^{ static int o(long) { return 2; } int p(long) { return 2; } }); }
struct OBase { static int o(int) { return 1; } static int o(char) { return 1; } int p(int) { return 1; } int p(char) { return 1; } };
template <class T> @addo struct T3 : OBase {
  int f(T t) { return o(t) + p(t); } // expected-warning {{'o' refers to 'OBase::o', not to the member 'o'}} expected-warning {{'p' refers to 'OBase::p', not to the member 'p'}}
};
int y = T3<int>{}.f(1);

// A member function of a nested class: the name is looked up in the enclosing
// specialization too (review O9).
template <class T> @addq struct T4 : Base {
  struct N { const char* g() { return q(); } }; // expected-warning {{'q' refers to 'Base::q', not to the member 'q' that decorator 'addq' adds to 'T4<int>'}}
};
int z = T4<int>::N{}.g()[0];

// A using-declaration of the bound member names that member: no warning.
consteval decorator_result addu(info) { return add_members(^^{ using UBase::u; }); }
struct UBase { int u() { return 1; } };
template <class T> @addu struct T5 : UBase {
  int f() { return u(); }
};
int w5 = T5<int>{}.f();
