// The narrowing check of a list-initialization needs the value of its operand
// while the initialization is built: before the pending immediate invocations
// are evaluated, and inside a constant-evaluated context before the enclosing
// evaluation runs. Its plain evaluation has no SemaProxy and cannot apply
// effects. A pending immediate invocation in the operand is evaluated at once,
// exactly once, and keeps its value; otherwise the operand is evaluated with
// its effects undone, and the enclosing evaluation applies them once
// (NARROW-EFFECTS).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)
#define NMEM(C) __builtin_ti_test_member_count((C *)0)
using schar = signed char;

template <class C> consteval int addX() {
  ADD(C, "int x;");
  return NMEM(C);
}

// In a static_assert: no narrowing error, and the member is added once (a
// second addition would redeclare x).
struct A {
  static_assert(schar{addX<A>()} == 1);
};
static_assert(sizeof(A) == sizeof(int));

// Not evaluated by the static_assert (short circuit): no member.
struct E {
  static_assert(true || schar{addX<E>()} == 1);
};
static_assert(sizeof(E) == 1);

// In a consteval block (a consteval function body): applied once, by the
// evaluation of the block.
struct D {
  consteval {
    signed char c{addX<D>()};
    (void)c;
  }
};
static_assert(sizeof(D) == sizeof(int));

// Outside a constant expression: each immediate invocation is evaluated once.
consteval int bump(int key) { return __builtin_ti_test_count(key); }
void use() {
  signed char a{bump(1)};
  signed char b{bump(1)};
  (void)a;
  (void)b;
}
static_assert(bump(1) == 3);

// Nested in another immediate invocation: the inner one keeps its value, the
// outer evaluation does not repeat it.
consteval int id(schar c) { return c; }
void useNested() {
  int n = id(schar{bump(3)});
  (void)n;
}
static_assert(bump(3) == 2);

// A nested invocation under an implicit conversion, not in an initializer
// position (the operand of +): evaluated once, by the outer one.
consteval long idl(long c) { return c; }
void useNestedConv() {
  long n = idl(bump(4) + 1L);
  (void)n;
}
static_assert(bump(4) == 2);

// The value does not fit: the narrowing check sees the stored value.
consteval int big() { return __builtin_ti_test_count(2) + 999; }
void useBig() {
  signed char c{big()}; // expected-error {{constant expression evaluates to 1000 which cannot be narrowed to type 'signed char'}} \
                        // expected-note {{insert an explicit cast to silence this issue}}
  (void)c;
}
static_assert(big() == 1001);
