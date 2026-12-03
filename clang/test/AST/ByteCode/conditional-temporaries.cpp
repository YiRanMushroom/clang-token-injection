// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

// Temporaries of a conditionally evaluated subexpression (the arms of ?: and
// the right operand of && and ||) are destroyed only if they were created.
// The destructor reads a member, so destroying a temporary that was never
// created is a read outside its lifetime.

struct D {
  int *Count = nullptr;
  constexpr D() {}
  constexpr D(int &C) : Count(&C) {}
  constexpr ~D() {
    if (Count)
      ++*Count;
  }
  constexpr bool ok() const { return true; }
};

constexpr int land(bool B) {
  int N = 0;
  if (B && D(N).ok()) {
  }
  return N;
}
static_assert(land(true) == 1);
static_assert(land(false) == 0);

constexpr int lor(bool B) {
  int N = 0;
  bool R = B || D(N).ok();
  return N;
}
static_assert(lor(true) == 0);
static_assert(lor(false) == 1);

constexpr int cond(bool B) {
  int N = 0;
  int R = B ? D(N).ok() : 2;
  return N;
}
static_assert(cond(true) == 1);
static_assert(cond(false) == 0);

constexpr bool ret_or(bool B) { return B || D().ok(); }
static_assert(ret_or(true));
constexpr bool ret_and(bool B) { return B && D().ok(); }
static_assert(!ret_and(false));
constexpr int ret_cond(bool B) { return B ? 1 : D().ok(); }
static_assert(ret_cond(true) == 1);

// The full-expression is inside a loop body.
constexpr int loop(bool B) {
  int N = 0;
  for (int I = 0; I < 3; ++I) {
    if (B && D(N).ok()) {
    }
  }
  return N;
}
static_assert(loop(true) == 3);
static_assert(loop(false) == 0);

constexpr int alternate() {
  int N = 0;
  for (int I = 0; I < 4; ++I) {
    bool R = (I % 2 == 0) && D(N).ok();
  }
  return N;
}
static_assert(alternate() == 2);

constexpr int nested(bool A, bool B) {
  int N = 0;
  bool R = A && (B || D(N).ok());
  return N;
}
static_assert(nested(true, false) == 1);
static_assert(nested(true, true) == 0);
static_assert(nested(false, false) == 0);

constexpr bool take(const D &X) { return X.ok(); }
constexpr int argument(bool B) {
  int N = 0;
  bool R = B && take(D(N));
  return N;
}
static_assert(argument(true) == 1);
static_assert(argument(false) == 0);
