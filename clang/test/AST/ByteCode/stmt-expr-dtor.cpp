// RUN: %clang_cc1 -std=c++20 -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++20 -verify %s -fno-experimental-new-constant-interpreter

// expected-no-diagnostics

/// The variables of a statement expression are destroyed after the value of
/// its last expression has been computed.

struct S {
  int *p;
  constexpr ~S() { ++*p; }
};

constexpr int one() {
  int n = 0;
  int v = ({ S s{&n}; 42; });
  return v * 10 + n;
}
static_assert(one() == 421);

/// The result is computed before the destructors run.
constexpr int before() {
  int n = 0;
  int v = ({ S s{&n}; n; });
  return v * 10 + n;
}
static_assert(before() == 1);

constexpr int two() {
  int n = 0;
  int v = ({ S s{&n}; S t{&n}; n + 7; });
  return v * 10 + n;
}
static_assert(two() == 72);

constexpr int nested() {
  int n = 0;
  int v = ({ S s{&n}; ({ S t{&n}; n + 3; }) + n; });
  return v * 10 + n;
}
static_assert(nested() == 42);
