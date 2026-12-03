// Diagnosing an unsatisfied constraint evaluates parts of it again, without
// a SemaProxy: an operand that needs an effect does not evaluate there and is
// diagnosed without its value (FIX-CONCEPT-DIAG-EFF; it used to assert).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

consteval int bump(int key) { return __builtin_ti_test_count(key); }

// A comparison: not elaborated with the operands' values.
template <int N>
  requires(bump(N) == 0) // expected-note {{evaluated to false}}
void cmp() {} // expected-note {{candidate template ignored: constraints not satisfied [with N = 7]}}

// A conjunction in a fold expression.
template <int... N>
  requires((bump(N) == 0) && ... && true) // expected-note 1+ {{evaluated to false}}
void fold() {} // expected-note {{candidate template ignored: constraints not satisfied}}

void use() {
  cmp<7>(); // expected-error {{no matching function for call to 'cmp'}}
  fold<8, 9>(); // expected-error {{no matching function for call to 'fold'}}
}
