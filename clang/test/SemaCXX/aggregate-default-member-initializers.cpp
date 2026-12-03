// RUN: %clang_cc1 -std=c++20 -Wno-unused-value -verify %s
// RUN: %clang_cc1 -std=c++23 -Wno-unused-value -verify %s
// RUN: %clang_cc1 -std=c++20 -Wno-unused-value -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++23 -Wno-unused-value -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

namespace lifetime {

struct A {
  int &x;
  constexpr ~A() { x = 0; }
};

struct AA {
  int &x;
  constexpr ~AA() { x = -1; }
};

struct B {
  int &x;
  const A &a = A{x};
};

struct BB {
  int &x;
  const AA &a = AA{x};
};

constexpr int one() {
  int x = 1;
  B{x};
  return x;
}

constexpr int two() {
  int x = 1;
  B{x}, BB{x};
  return x;
}

constexpr int paren() {
  int x = 1;
  (B(x));
  return x;
}

static_assert(one() == 0);
static_assert(two() == 0);
static_assert(paren() == 0);

} // namespace lifetime

namespace unevaluated {

template <typename T> int noInstantiate() {
  static_assert(false);
  return 0;
}

struct S {
  int x = noInstantiate<int>();
};

int size = sizeof(S{});

} // namespace unevaluated

namespace immediate {

struct Inner {
  int a;
  static consteval int decrement(int &x) {
    return --x;
  }
  // Used only in the initializer of a constexpr variable (manifestly
  // constant-evaluated, so an immediate function context): decrement(a) is
  // evaluated with that initializer, where the aggregate's 'a' exists.
  int b = decrement(a);
};

struct Outer {
  const Inner &inner = Inner{1};
};

constexpr int value = Outer{}.inner.a;
static_assert(value == 0);

consteval unsigned currentLine(unsigned line = __builtin_LINE()) {
  return line;
}

struct SourceAndRuntime {
  unsigned line = currentLine();
  int runtime;
};

void sourceAndRuntime(int n) {
  // The runtime initializer does not make currentLine() non-constant.
  SourceAndRuntime value{.runtime = n};
}

} // namespace immediate
