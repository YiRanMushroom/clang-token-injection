// A semantic error in injected tokens parsed in a SFINAE context is trapped,
// not reported: the parse still counts as failed, so the evaluation fails,
// the construct is a substitution failure and nothing is added.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)

template <int> struct Tag {};

// In a requires-expression.
template <class C, class T> consteval int add_failed_assert() {
  return ADD(C, "int ok1; static_assert(false);");
}
template <class C, class T> consteval int add_unknown_type() {
  return ADD(C, "int ok2; undeclared_type w;");
}
template <class C, class T> consteval int add_good() {
  return ADD(C, "int good;");
}
struct D {
  template <class T>
  static constexpr bool adds_bad1 =
      requires { typename Tag<add_failed_assert<D, T>()>; };
  template <class T>
  static constexpr bool adds_bad2 =
      requires { typename Tag<add_unknown_type<D, T>()>; };
  template <class T>
  static constexpr bool adds_good = requires { typename Tag<add_good<D, T>()>; };
  static_assert(!adds_bad1<int>);
  static_assert(!adds_bad2<int>);
  static_assert(adds_good<int>);
};
static_assert(sizeof(D) == sizeof(int));

// In template argument deduction (a default template argument).
template <class C> consteval int add_failed_assert2() {
  return ADD(C, "int ok3; static_assert(false);");
}
template <class C, int = add_failed_assert2<C>()> constexpr int pick(int) {
  return 1;
}
template <class C> constexpr int pick(long) { return 2; }
struct D2 {
  static_assert(pick<D2>(0) == 2);
};
static_assert(sizeof(D2) == 1);

// Outside a SFINAE context the error is reported.
struct H {
  static_assert(ADD(H, "int h; static_assert(false);")); // expected-error {{static assertion failed}} expected-error {{static assertion expression is not an integral constant expression}} expected-note {{token injection test hook: the members were not added}}
};
static_assert(sizeof(H) == 1);
