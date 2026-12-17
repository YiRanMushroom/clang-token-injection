// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fcxx-exceptions -fexceptions -I %S/../../SemaCXX/Inputs -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fcxx-exceptions -fexceptions -I %S/../../SemaCXX/Inputs -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s

// Spec 16c: falling off the end of a function-try-block (its try block or a
// handler) returns T::operator return void() (GAP-16C-FUNCTION-TRY-BLOCK); a
// coroutine whose promise has only return_value, of a type whose operator
// return void cannot be called (inaccessible, deleted), is in error when its
// end can be reached (GAP-16C-CORO-DELETED-FALLOFF).

#include "std-coroutine.h"

struct Status {
  int code;
  static constexpr Status operator return void() { return {-1}; }
};

constexpr Status ftb(bool b) try {
  if (b)
    return {1};
} catch (...) {
}
static_assert(ftb(false).code == -1 && ftb(true).code == 1);

Status handler(int x) try {
  if (x)
    throw x;
  return {1};
} catch (int) {
}
// CHECK-LABEL: define {{.*}} @_Z7handleri(
// CHECK: call {{.*}} @_ZN6Statusv011return_voidEv()

#ifndef CODEGEN
struct Must {
  static Must operator return void() = delete;
};
Must must(bool b) try {
  if (b)
    return {};
} catch (...) { // expected-error {{attempt to use a deleted function}}
  return {};
}
Must must_ok(bool b) try { // OK: no end can be reached
  return {};
} catch (...) {
  throw;
}

template <class V> struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    std::suspend_never initial_suspend() { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void unhandled_exception() {}
    void return_value(V) {}
  };
};

struct Locked {
  int v;
private:
  static Locked operator return void();
};
Task<Locked> locked(bool b) {
  if (b)
    co_return Locked{1};
} // expected-error {{'operator return void' is a private member of 'Locked'}}

struct Gone {
  int v;
  static Gone operator return void() = delete;
};
Task<Gone> gone(bool b) {
  if (b)
    co_return Gone{1};
} // expected-error {{attempt to use a deleted function}}
Task<Gone> gone_ok() { // OK: the end cannot be reached
  co_return Gone{2};
}
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fcxx-exceptions -fexceptions -I %S/../../SemaCXX/Inputs -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexceptions -I %S/../../SemaCXX/Inputs -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s
