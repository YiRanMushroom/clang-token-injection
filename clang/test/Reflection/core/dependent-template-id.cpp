// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -fexperimental-new-constant-interpreter %s
// expected-no-diagnostics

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
// member access through 'this' at instantiation (as GCC).
template <class F> struct T {
  template <int I> constexpr int mem(F) const { return I; }
  static constexpr decltype(^^int) m = ^^mem<1>;
};

static_assert(T<int>::m == ^^T<int>::mem<1>);
