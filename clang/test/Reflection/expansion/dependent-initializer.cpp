// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

// Expansion statements over a dependent initializer (FIX-P1306-DEP-PARAM).

// An element of an enumerating list that creates a temporary with a
// destructor: the list used to be wrapped in an ExprWithCleanups and was then
// no longer recognised as enumerating (null QualType crash at parse time).
// Each element is the full-expression initializer of its expansion variable.
struct D {
  int v;
  int *dtors;
  constexpr D(int x, int *d) : v(x), dtors(d) {}
  constexpr ~D() { ++*dtors; }
};

template <typename E> constexpr int enum_tmp(E v) {
  int dtors = 0, s = 0;
  template for (auto e : {D(1, &dtors).v, D(2, &dtors).v, int(sizeof(E))})
    s += e * v + 10 * dtors;
  return s * 100 + dtors;
}
// e=1 after 1 dtor, e=2 after 2 dtors, e=4 after 2 dtors.
static_assert(enum_tmp(1) == (1 + 10 + 2 + 20 + 4 + 20) * 100 + 2);

constexpr int non_dependent() {
  int dtors = 0, s = 0;
  template for (auto e : {D(5, &dtors).v, 6}) s += e;
  return s * 10 + dtors;
}
static_assert(non_dependent() == 111);

// A function parameter named in the body of an enumerating or destructuring
// expansion statement over a dependent initializer.
template <typename E> constexpr int param_enum(E v) {
  template for (auto e : {sizeof(E)}) if (v == e) return 1;
  return 0;
}
static_assert(param_enum(int(sizeof(int))) == 1);
static_assert(param_enum(0) == 0);

struct P { int a, b; };
template <typename E> constexpr int param_destr(E v) {
  int s = 0;
  template for (auto e : P{int(sizeof(E)), 2}) s += e * v;
  return s;
}
static_assert(param_destr(1) == int(sizeof(int)) + 2);
