// An evaluation nested in a running bytecode evaluation (G6-NESTED,
// interp::evaluateNested), driven by the test hook
// __builtin_ti_test_generic2(^^v): the value of v's initializer, evaluated
// as a separate constant evaluation from inside the running one.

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
