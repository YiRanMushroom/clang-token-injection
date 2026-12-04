// RUN: %clang_cc1 -fcxx-exceptions -std=c++26 -fexperimental-new-constant-interpreter -verify %s

// expected-no-diagnostics

// A by-value class parameter is constructed in the caller. An exception
// thrown while its initializer runs (in the constructor's arguments, or in a
// function returning the argument by value) must not destroy it; parameters
// constructed before the throw are destroyed.

struct S {
  bool *alive;
  constexpr S(bool *a, int) : alive(a) { *a = true; }
  constexpr S(const S &o) : alive(o.alive) {}
  // Destroying an object that was never constructed reads an uninitialized
  // member, which fails the evaluation.
  constexpr ~S() noexcept(false) { if (!*alive) throw 99; *alive = false; }
};

constexpr int g(int) { throw 2; }
constexpr S make(bool *a, bool t) { if (t) throw 1; return S(a, 0); }
constexpr int take(S, int b) { return b; }
constexpr int take2(S, S) { return 0; }

constexpr bool returnedByValue() {
  bool a = false;
  try { take(make(&a, true), 2); } catch (int i) { return i == 1 && !a; }
  return false;
}
static_assert(returnedByValue());

constexpr bool ctorArgument() {
  bool a = false;
  try { int x = take(S(&a, g(0)), 1); } catch (int i) { return i == 2 && !a; }
  return false;
}
static_assert(ctorArgument());

constexpr bool secondParameter() {
  bool a = false, b = false;
  try { take2(S(&a, 0), make(&b, true)); } catch (int i) { return i == 1 && !a && !b; }
  return false;
}
static_assert(secondParameter());

// A parameter constructed before a later argument throws is destroyed.
constexpr bool laterArgument() {
  bool a = false;
  try { take(S(&a, 0), g(0)); } catch (int i) { return i == 2 && !a; }
  return false;
}
static_assert(laterArgument());

// No exception: parameters are destroyed at the end of the full-expression.
constexpr bool noThrow() {
  bool a = false, b = false;
  take2(S(&a, 0), make(&b, false));
  return !a && !b;
}
static_assert(noThrow());
