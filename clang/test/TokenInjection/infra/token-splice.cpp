// The token splice of raw-token macro calls (Preprocessor::SpliceTokens and
// the macro-call splice sites of the parser), driven by the identity test
// macro __ti_test_splice!(tokens), which expands to its argument tokens. As
// in GCC, a call is evaluated once, at the first parse that reaches it, and
// its expansion stays in the token stream whatever a tentative parse around
// it decides: a second evaluation of a call is an error of the test macro.
// The second RUN line also replaces every other identifier at a splice site
// by itself (-fti-splice-stress); nothing may change.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fti-splice-stress -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

template <int N> struct S { static constexpr int v = N; using type = int; };
template <class T> constexpr int sz() { return sizeof(T); }
struct A { int x; };
struct Q { static int m; };
template <int N> struct R { static int m; static int n; };
struct T { int a, b; constexpr T(int) : a(0), b(0) {} };

// The sites: cast-expression, statement, declaration, member-declaration,
// decl-specifier, binary operator.
namespace sites {
constexpr int c1() { int a = __ti_test_splice!(1) + 2; return a; }
static_assert(c1() == 3);
constexpr int stmt() { __ti_test_splice!(return) 4; }
static_assert(stmt() == 4);
constexpr int label() { __ti_test_splice!(l:) return 5; }
static_assert(label() == 5);
__ti_test_splice!(static_assert)(true);
__ti_test_splice!(namespace N { constexpr int v = 6; })
static_assert(N::v == 6);
struct M {
  __ti_test_splice!(private:) int a;
  __ti_test_splice!(public:) int b;
  __ti_test_splice!(int) c;
  __ti_test_splice!(static_assert(true);)
};
static_assert(sizeof(M) == 3 * sizeof(int));
static __ti_test_splice!(const) int d = 7;
static_assert(d == 7);
constexpr int binop() { return 1 __ti_test_splice!(+) 2 __ti_test_splice!(* 3); }
static_assert(binop() == 7);
} // namespace sites

// Spliced where no backtracking is active, or in the declaration-specifier
// scanner (isCXXDeclarationSpecifier) that classifies a statement, a for-init,
// a condition, a template argument or a cast.
namespace no_revert {
constexpr int c2() { int x = 0; decltype(__ti_test_splice!(x)) y = 4; return y; }
static_assert(c2() == 4);
constexpr int c3() { __ti_test_splice!(int) x = 1; return x; }
static_assert(c3() == 1);
constexpr int c4() { int s = 0; for (__ti_test_splice!(int) i = 0; i < 3; ++i) s += i; return s; }
static_assert(c4() == 3);
constexpr int c5() { int arr[1] = { [v = __ti_test_splice!(1)]{ return v; }() }; return arr[0]; }
static_assert(c5() == 1);
S<__ti_test_splice!(3)> s7;
static_assert(S<__ti_test_splice!(4)>::v == 4);
static_assert(sz<__ti_test_splice!(int)>() == sizeof(int));
constexpr int c8() { return __ti_test_splice!(__ti_test_splice!(5)); }
static_assert(c8() == 5);
constexpr int c9() { __ti_test_splice!(S<1)> s; return s.v; }
static_assert(c9() == 1);
constexpr int c11() { if (__ti_test_splice!(int) k = 2) return k; return 0; }
static_assert(c11() == 2);
constexpr int c12(A a) { (__ti_test_splice!(a)).x = 1; return a.x; }
static_assert(c12(A{0}) == 1);
constexpr int c13() { int x = 1; return (__ti_test_splice!(int))x; }
static_assert(c13() == 1);
constexpr int c14() { auto l = [k = __ti_test_splice!(2)] { return k; }; return l(); }
static_assert(c14() == 2);
template <class U> constexpr int c15() { decltype(__ti_test_splice!(U{})) y = 6; return y; }
static_assert(c15<int>() == 6);
constexpr int c16() { int x = 2; decltype(__ti_test_splice!(x) + __ti_test_splice!(x)) y = 7; return y; }
static_assert(c16() == 7);
constexpr int c17() { __ti_test_splice!(__ti_test_splice!(int)) x = 8; return x; }
static_assert(c17() == 8);
constexpr int c18() { int s = 0; for (decltype(__ti_test_splice!(s)) i = 0; i < 4; ++i) s += i; return s; }
static_assert(c18() == 6);
constexpr int g1() { __ti_test_splice!() int x = 1; return x; }
static_assert(g1() == 1);
constexpr int d19() { int x = 1; T(__ti_test_splice!(x)); return sizeof(x); }
static_assert(d19() == 2 * sizeof(int));
constexpr int d20() { int x = 1; T(__ti_test_splice!(__ti_test_splice!(x))); return sizeof(x); }
static_assert(d20() == 2 * sizeof(int));
constexpr int d21() { int x = 1; T(__ti_test_splice!(x)), __ti_test_splice!(y); return sizeof(x) + sizeof(y); }
static_assert(d21() == 4 * sizeof(int));
constexpr int d22() { int x = 1; T(__ti_test_splice!((x))); return sizeof(x); }
static_assert(d22() == 2 * sizeof(int));
struct C23 { constexpr int g(int a = 1, __ti_test_splice!(int) b = 2) { return a + b; } };
static_assert(C23{}.g() == 3);
struct C24 { constexpr int g(int a = S<1>::v, __ti_test_splice!(int) b = __ti_test_splice!(2)) { return a + b; } };
static_assert(C24{}.g() == 3);
constexpr int d25() { int x = 1; T(__ti_test_splice!(x)) = 3; return sizeof(x); }
static_assert(d25() == 2 * sizeof(int));
constexpr int d26() { int x = 1; (T)(__ti_test_splice!(x)); return sizeof(x); }
static_assert(d26() == sizeof(int));
constexpr int e1() { S<__ti_test_splice!(1)>::v; return S<__ti_test_splice!(2)>::v; } // expected-warning {{expression result unused}}
static_assert(e1() == 2);
constexpr int e2() { S<__ti_test_splice!(3)>::type y = 3; return y; }
static_assert(e2() == 3);
constexpr int e4() { S<__ti_test_splice!(S<__ti_test_splice!(4)>::v)>::type y = 4; return y; }
static_assert(e4() == 4);
constexpr int g4() { __ti_test_splice!(S<2) >::v; return __ti_test_splice!(S<)3>::v; } // expected-warning {{expression result unused}}
static_assert(g4() == 3);
} // namespace no_revert

// Spliced inside an unannotated tentative parse that is reverted and parsed
// again from the unannotated tokens (the nested-name-specifier of a
// declarator, ParseDirectDeclarator): the expansion is read again, the call
// is not.
namespace revert {
template <> int R<__ti_test_splice!(1)>::m = 5;
template <> int R<__ti_test_splice!(__ti_test_splice!(2))>::m = 6;
template <> int R<2>::n = R<2>::m;
template <> int R<__ti_test_splice!() 3>::m = 7;
template <> int R<__ti_test_splice!(4>::m) = 8;
} // namespace revert

// A tentative parse that starts at the call and is reverted ([[assume]] tries
// a conditional-expression first): exactly the diagnostics of the line
// without a call.
int assume1(int k) {
  [[assume(__ti_test_splice!(k) = 1)]]; // expected-error {{assumption is not a conditional expression}}
  return k;
}
int assume2(int k) {
  [[assume(k = 1)]]; // expected-error {{assumption is not a conditional expression}}
  return k;
}

// A local class with inline member functions inside a tentative parse that
// is reverted: its late-parsed bodies are entered as token streams, which
// must not stay in the token cache (spliced or not).
namespace local_class {
constexpr int f() {
  int arr[1] = { [v = [] { struct L { int g() { return __ti_test_splice!(3); } int h() { return 4; } }; return 3; }()] { return v; }() };
  return arr[0];
}
static_assert(f() == 3);
} // namespace local_class

// Qualified names and member chains, which -fti-splice-stress replaces as
// runs of several tokens (annotated in the token cache once the parser has
// annotated a nested-name-specifier, unannotated in the backtrack copies).
namespace runs {
namespace ns { template <int N> struct R { static int m; }; struct P { int a; P *p; }; }
template <> int ns::R<1>::m = 5;
template <> int ::runs::ns::R<__ti_test_splice!(2)>::m = ns::R<1>::m;
constexpr int f(ns::P p) {
  ns::P q = p;
  q.p->a = 3;
  ns::P *r = q.p;
  r->p->a += q.p->a;
  return q.p->p->a;
}
constexpr int g() { ns::P x{1, nullptr}; x.p = &x; return f(x); }
static_assert(g() == 6);
template <class U> constexpr int h(U u) { typename U::type t = u.v; decltype(u.v) w = typename U::type(t); return w; }
struct V { using type = int; int v; };
static_assert(h(V{7}) == 7);
} // namespace runs

// A call that is not closed.
int unclosed = __ti_test_splice!(1; // expected-error {{expected ')'}} expected-error {{expected ';' after top level declarator}}
