// Effects requested by a constant evaluation take place at once (later
// queries of the same evaluation see them) and are undone when the
// language-mandated evaluation that requested them fails
// (clang/AST/TokenInjectionSema.h). Adapted from the phase-0 spike of this
// project (spike/effects, clang/test/SemaCXX/ti-spike/effects.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)
#define NMEM(C) __builtin_ti_test_member_count((C *)0)

template <class C> consteval int add_x() {
  int before = NMEM(C);
  ADD(C, "int x;"); // #add_x
  return NMEM(C) - before; // a later query in the same evaluation
}
template <class C> consteval int add_then_fail() {
  ADD(C, "int z;");
  int *p = nullptr;
  return *p; // #fail1
}

// Visible at once, from a static_assert in the class body. The evaluations
// of the condition for warnings have no SemaProxy and do nothing.
struct A {
  static_assert(add_x<A>() == 1);
};
static_assert(sizeof(A) == sizeof(int));
int useA(A a) { return a.x; }

// From the initializer of a static constexpr data member; later members see
// the added one.
struct A2 {
  static constexpr int v = add_x<A2>();
  int after = x;
};
static_assert(A2::v == 1 && sizeof(A2) == 2 * sizeof(int));

// Undone when the evaluation fails afterwards. The failing initializer is
// evaluated twice (constant initialization, then the immediate invocation on
// its own to diagnose it); each run adds the member and undoes it.
struct B {
  int b;
  static constexpr int v = add_then_fail<B>();
  // expected-error@-1 {{call to consteval function 'add_then_fail<B>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail1 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
};
static_assert(sizeof(B) == sizeof(int)); // z is gone and B is valid

// Undone in a requires-expression (a substitution failure); the later,
// successful addition does not clash with the undone one.
template <int> struct Tag {};
template <class C, class T> consteval int add_w_or_fail() {
  ADD(C, "int w;");
  if (sizeof(T) == 4) {
    int *p = nullptr;
    return *p;
  }
  return 1;
}
struct D {
  template <class T>
  static constexpr bool ok = requires { typename Tag<add_w_or_fail<D, T>()>; };
  static_assert(!ok<int>);
  static_assert(ok<char>);
};
static_assert(sizeof(D) == sizeof(int));

// Not applied twice when Clang evaluates the condition of a failed
// static_assert again for its notes: that evaluation has no SemaProxy.
struct E {
  static_assert(add_x<E>() == 2); // expected-error {{static assertion failed due to requirement 'add_x<E>() == 2'}}
};
static_assert(sizeof(E) == sizeof(int)); // exactly one x

// Nested immediate invocations are one evaluation: both effects stay, or
// both are undone when the outer invocation fails.
template <class C> consteval int add_y(int k) { ADD(C, "int y;"); return k + 1; }
template <class C> consteval int add_y3(int k) { ADD(C, "int y3;"); return k + 1; }
template <class C> consteval int fail_outer(int k) {
  ADD(C, "int y2;");
  if (k > 0) {
    int *p = nullptr;
    return *p; // #fail2
  }
  return 0;
}
struct G {
  static constexpr int n = add_y<G>(add_x<G>());
  static constexpr int m = fail_outer<G>(add_y3<G>(0));
  // expected-error@-1 {{call to consteval function 'fail_outer<G>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'm' must be initialized by a constant expression}}
  // expected-note@#fail2 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
};
static_assert(sizeof(G) == 2 * sizeof(int)); // x and y; y3 and y2 are undone

// Re-entrancy: the added tokens need constant evaluation themselves. The
// nested evaluation sees the declaration being parsed (k), and its effects
// join the frame of the outer evaluation.
struct H {
  int h;
  static_assert(ADD(H, "static constexpr int k = __builtin_ti_test_member_count((H *)0);"));
  static_assert(ADD(H, R"(static_assert(__builtin_ti_test_add_member((H *)0, "int q;"));)"));
};
static_assert(H::k == 2 && sizeof(H) == 2 * sizeof(int));

// The outer evaluation fails after the nested one succeeded: both are undone.
template <class C> consteval int nested_then_fail() {
  ADD(C, R"(static_assert(__builtin_ti_test_add_member((H2 *)0, "int q2;"));)");
  int *p = nullptr;
  return *p; // #fail3
}
struct H2 {
  static constexpr int v = nested_then_fail<H2>();
  // expected-error@-1 {{call to consteval function 'nested_then_fail<H2>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail3 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
};
static_assert(sizeof(H2) == 1);

// Members with late-parsed parts (a member function body, a default member
// initializer), undone before the end of the class.
template <class C> consteval int add_fn_then_fail() {
  ADD(C, "int f() { return 1; } int m = 2;");
  int *p = nullptr;
  return *p; // #fail4
}
struct L {
  int l;
  static constexpr int v = add_fn_then_fail<L>();
  // expected-error@-1 {{call to consteval function 'add_fn_then_fail<L>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail4 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
  static_assert(ADD(L, "constexpr int g() { return l + 3; } int n = 4;"));
};
static_assert(sizeof(L) == 2 * sizeof(int));
constexpr int useL() { L x{}; return x.g() + x.n; }
static_assert(useL() == 7);

// Errors in the added tokens make the evaluation fail; what was parsed is
// undone. (An error in a default member initializer is found at the end of
// the class, after the evaluation.)
struct M {
  static_assert(ADD(M, "int ok; int bad bad2;")); // expected-error {{expected ';' at end of declaration list}} expected-error {{static assertion expression is not an integral constant expression}} expected-note {{token injection test hook: the members were not added}}
};
static_assert(sizeof(M) == 1);

// Not into a class that is complete.
struct I { int i; };
constexpr int not_open = add_x<I>();
// expected-error@-1 {{constexpr variable 'not_open' must be initialized by a constant expression}}
// expected-error@-2 {{call to consteval function 'add_x<I>' is not a constant expression}}
// expected-note@#add_x 2 {{token injection test hook: members can only be added to a class that is being defined}}
// expected-note@-4 2 {{in call to}}

// A consteval or constexpr function with an effect is not "never a constant
// expression": the check for a potential constant expression refuses the
// effect without a note.
struct K;
consteval int k_add() { return ADD(K, "int kk;"); }
constexpr int k_add2() { return ADD(K, "int kk2;"); }
struct K {
  static_assert(k_add());
  static_assert(k_add2());
};
static_assert(sizeof(K) == 2 * sizeof(int));

// Speculative sub-evaluations refuse the effect.
struct Spec {
  static_assert(!__builtin_constant_p(ADD(Spec, "int s;")));
};
static_assert(sizeof(Spec) == 1);
