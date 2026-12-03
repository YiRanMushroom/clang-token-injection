// An evaluation frame holds the diagnostics reported while it is open. When
// the frame is undone in a SFINAE context, what its undone effects reported
// (here: the parser's errors in the added tokens) is withdrawn with the error
// state it caused; in a hard context it is reported (effects.cpp, struct M).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -verify -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)

template <int> struct Tag {};

// The tokens have a syntax error: the parse fails, the evaluation fails, and
// the requires-expression is false, without a diagnostic.
template <class C, class T> consteval int add_bad() {
  return ADD(C, "int bad bad2;");
}
template <class C, class T> consteval int add_good() {
  return ADD(C, "int good;");
}
struct D {
  template <class T>
  static constexpr bool adds_bad = requires { typename Tag<add_bad<D, T>()>; };
  template <class T>
  static constexpr bool adds_good = requires { typename Tag<add_good<D, T>()>; };
  static_assert(!adds_bad<int>);
  static_assert(adds_good<int>);
};
static_assert(sizeof(D) == sizeof(int));

// No error state is left: code is generated.
int marker() { return sizeof(D); }
// CHECK: define {{.*}}i32 @_Z6markerv()
