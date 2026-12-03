// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -fexperimental-new-constant-interpreter %s

// A template-id naming a member template of a class template is resolved
// after instantiation (was: assertion "Template argument kind mismatch" while
// parsing the class template). GCC reflect/dep13.C.

template <class F> struct S {
  template <int I> static constexpr int visit(F &&) { return 42 + I; }
  static constexpr decltype(^^int) r = ^^visit<0>;
  static constexpr decltype(^^int) q = ^^S::visit<2>;
};

static_assert(S<int>::r == ^^S<int>::visit<0>);
static_assert(S<int>::q == ^^S<int>::visit<2>);
static_assert(S<int>::r != S<long>::r);

// A non-static member template: '^^' names it (as '&' would), no implicit
// member access through 'this' at instantiation. Unqualified, it is diagnosed
// as in a non-template (FIXME: FIX-REFLECT-UNQUAL-MEMBER, GCC accepts both).
template <class F> struct T {
  template <int I> constexpr int mem(F) const { return I; }
  static constexpr decltype(^^int) m = ^^T::mem<1>;
  static constexpr decltype(^^int) u = ^^mem<1>; // expected-error {{cannot take the reflection of non-static member function 'mem<1>' named by an unqualified name}}
};

static_assert(T<int>::m == ^^T<int>::mem<1>);
constexpr auto tu = T<int>::u; // expected-note {{in instantiation of static data member 'T<int>::u' requested here}}
