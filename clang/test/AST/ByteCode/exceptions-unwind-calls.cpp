// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Destructors run while a frame unwinds are calls of their own: the exception
// in flight is not theirs, and they may throw and catch exceptions inside.

constexpr void g() {}
struct T {
  constexpr ~T() { g(); }
};
consteval void thr() { throw 1; } // expected-note {{currently active exception thrown here}}

consteval int same_frame() {
  try {
    T t;
    throw 1;
  } catch (int) {
    return 1;
  }
  return 0;
}
static_assert(same_frame() == 1);

consteval int callee() {
  try {
    T t;
    thr();
  } catch (int) {
    return 1;
  }
  return 0;
}
static_assert(callee() == 1);

consteval int middle() {
  T t;
  thr();
  return 0;
}
consteval int deep() {
  try {
    T t;
    middle();
  } catch (int) {
    return 2;
  }
  return 0;
}
static_assert(deep() == 2);

// A string-like local: its destructor frees memory.
struct S {
  char *P;
  constexpr S() : P(new char[4]) {}
  constexpr ~S() { delete[] P; }
};
consteval int string_like() {
  try {
    S s;
    thr();
  } catch (int) {
    return 3;
  }
  return 0;
}
static_assert(string_like() == 3);

// A destructor that throws and catches inside while the frame unwinds; the
// exception in flight is caught afterwards.
struct C {
  int *N;
  constexpr ~C() {
    try {
      throw 2;
    } catch (int I) {
      *N += I;
    }
  }
};
consteval int inner_catch() {
  int N = 0;
  try {
    C c{&N};
    thr();
  } catch (int I) {
    N += 10 * I;
  }
  return N;
}
static_assert(inner_catch() == 12);

// An exception leaving a destructor while the frame unwinds.
struct E {
  constexpr ~E() noexcept(false) { throw 2; }
};
consteval int escape() {
  try {
    E e; // expected-note {{throw while another exception is already active}}
    thr();
  } catch (int) {
    return 1;
  }
  return 0;
}
static_assert(escape() == 1); // expected-error {{not an integral constant expression}} \
                              // expected-note {{in call to}}
