// An evaluation nested in a running bytecode evaluation (G6-NESTED,
// interp::evaluateNested), driven by the test hook
// __builtin_ti_test_generic2(^^e [, fallback]): the value of the initializer
// of the variable e, or of the call e() of the function e, evaluated as a
// separate constant evaluation from inside the running one; fallback if that
// fails and fallback is given. A nested evaluation has a journal frame of its
// own (G6-NESTED-FRAME).

// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

constexpr int sq(int x) { return x * x; }
constexpr int seven = sq(7);

// From inside a consteval function, between allocations of the parent: the
// parent's heap still belongs to the parent after the nested evaluation.
consteval int heapAround() {
  int *p = new int(1);
  int r = __builtin_ti_test_generic2(^^seven);
  int *q = new int(2);
  int s = *p + *q + r;
  delete p;
  delete q;
  return s;
}
static_assert(heapAround() == 52);

// The parent throws and catches after the nested evaluation (the exception
// object is allocated with the parent's evaluation ID).
consteval int throwAfter() {
  int r = __builtin_ti_test_generic2(^^seven);
  try {
    throw r;
  } catch (int e) {
    return e + 1;
  }
}
static_assert(throwAfter() == 50);

// Nested in a nested evaluation: the initializer itself uses the hook.
constexpr int twice = __builtin_ti_test_generic2(^^seven) * 2;
consteval int nestedTwice() { return __builtin_ti_test_generic2(^^twice); }
static_assert(nestedTwice() == 98);

// A nested evaluation that fails makes the parent fail, with the nested
// evaluation's notes.
int runtime(); // expected-note {{declared here}}
const int notConstant = runtime(); // expected-note {{non-constexpr function 'runtime' cannot be used in a constant expression}}
consteval int usesNotConstant() {
  return __builtin_ti_test_generic2(^^notConstant);
}
static_assert(usesNotConstant() == 0); // expected-error {{static assertion expression is not an integral constant expression}}
// expected-note@-1 0+ {{in call to}}

// The hook's own checks.
int notReflection = __builtin_ti_test_generic2(1); // expected-error {{token injection test hook: generic2 takes a reflection}}

// A failure that the caller handles, from undefined behaviour (null pointer
// dereference, signed overflow): the parent is still a constant expression.
consteval int nullDeref() {
  int *p = nullptr;
  return *p;
}
consteval int overflow() {
  int x = 2147483647;
  return x + 1;
}
static_assert(__builtin_ti_test_generic2(^^nullDeref, -1) == -1);
static_assert(__builtin_ti_test_generic2(^^overflow, -2) == -2);

// A call e() of a function without parameters.
consteval int fortyTwo() { return 42; }
static_assert(__builtin_ti_test_generic2(^^fortyTwo) == 42);

// Journal frames (G6-NESTED-FRAME). The functions request an effect first:
// the check for a potential constant expression stops there without a note.
#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)

// A failure that the caller handles (fallback): the parent goes on without
// the nested evaluation's notes, and the nested evaluation's effects are
// undone at once although the parent succeeds.
struct F1;
consteval int addThenFail() {
  int r = ADD(F1, "int z;");
  int *p = nullptr;
  return *p + r;
}
struct F1 {
  int f;
  static_assert(__builtin_ti_test_generic2(^^addThenFail, -1) == -1);
};
static_assert(sizeof(F1) == sizeof(int)); // z is gone

// A nested evaluation that succeeds joins the parent's frame: its effect
// stays when the parent succeeds...
struct F2;
consteval int addX2() { return ADD(F2, "int x;") ? 1 : 0; }
struct F2 {
  static_assert(__builtin_ti_test_generic2(^^addX2) == 1);
};
static_assert(sizeof(F2) == sizeof(int));
int useF2(F2 f) { return f.x; }

// ...and is undone with the parent when the parent fails afterwards.
struct F3;
consteval int addX3() { return ADD(F3, "int x3;") ? 1 : 0; }
consteval int nestedThenFail() {
  int r = __builtin_ti_test_generic2(^^addX3);
  int *p = nullptr;
  return *p + r; // #fail-nested
}
struct F3 {
  int f;
  static constexpr int v = nestedThenFail();
  // expected-error@-1 {{call to consteval function 'nestedThenFail' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail-nested 1+ {{dereferencing a null pointer}}
  // expected-note@-4 1+ {{in call to}}
};
static_assert(sizeof(F3) == sizeof(int)); // x3 is gone
