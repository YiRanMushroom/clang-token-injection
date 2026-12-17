// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=expected -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -fno-experimental-new-constant-interpreter -Xclang -verify=expected -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-pc-windows-msvc -emit-llvm -o - %s -DCODEGEN | FileCheck %s --check-prefix=MS

// Spec 16c: operator return void, the value of a function that returns none.

struct Status {
  int code;
  static constexpr Status operator return void() { return {7}; }
};

#ifdef CODEGEN
Status f(bool b) {
  if (b)
    return {1};
}
Status g() { return; }
// CHECK-LABEL: define {{.*}} @_Z1fb(
// CHECK: call {{.*}} @_ZN6Statusv011return_voidEv()
// CHECK-LABEL: define {{.*}} @_Z1gv(
// CHECK: call {{.*}} @_ZN6Statusv011return_voidEv()
// MS: call {{.*}} @"?__return_void@Status@@SA?AU1@XZ"()
#else

#include <meta>
#include <coroutine>

// Falling off the end and 'return;'.
constexpr Status fall(bool b) {
  if (b)
    return {1};
}
constexpr Status ret(int n) {
  if (n > 0)
    return;
  return {n};
}
static_assert(fall(true).code == 1 && fall(false).code == 7);
static_assert(ret(1).code == 7 && ret(-2).code == -2);
constexpr const Status cv() { return; } // cv ignored
static_assert(cv().code == 7);

// Deduced return types: 'return;' does not deduce void when another return
// gives a type with the operator.
constexpr auto ded(bool b) {
  if (b)
    return;
  return Status{2};
}
static_assert(ded(true).code == 7 && ded(false).code == 2);
auto ded_void() { return; }
static_assert(__is_same(decltype(ded_void()), void));
auto ded_int(bool b) {
  if (b)
    return; // expected-error {{'auto' in return type deduced as 'void' here but deduced as 'int' in earlier return statement}}
  return 1;
}

// Lambdas.
constexpr auto l1 = []() -> Status { return; };
static_assert(l1().code == 7);
constexpr auto l2 = [](bool b) {
  if (b)
    return Status{3};
  return;
};
static_assert(l2(true).code == 3 && l2(false).code == 7);
constexpr auto l3 = [](bool b) -> Status {
  if (b)
    return {4};
};
static_assert(l3(false).code == 7);

// A reference return type does not use it.
Status gs;
Status &ref() { return; } // expected-error {{non-void function 'ref' should return a value}}

// = default gives T().
struct D {
  int v = 5;
  static constexpr D operator return void() = default;
};
constexpr D dd() {}
static_assert(dd().v == 5);

struct ND {
  ND(int);
  static ND operator return void() = default; // expected-error {{no matching constructor for initialization of 'ND'}}
};
ND nd() {}

// = delete: every use is an error; an end that cannot be reached is fine.
struct Del {
  static Del operator return void() = delete;
};
Del del1(bool b) {
  if (b)
    return Del{};
} // expected-error {{attempt to use a deleted function}}
Del del2() { return; } // expected-error {{attempt to use a deleted function}}
Del del3() {
  while (true) {
  }
}
Del del4() { throw 1; }
Del del5() { return Del::operator return void(); } // expected-error {{attempt to use a deleted function}}

// Access is checked at the use.
class Priv {
  static Priv operator return void() { return {}; }
  friend Priv fr();
};
Priv priv() { return; } // expected-error {{'operator return void' is a private member of 'Priv'}}
Priv fr() { return; }

// Found by lookup in T; a base's counts only if it returns T.
struct Base {
  static Base operator return void() { return {}; }
};
struct Derived : Base {};
Derived der() { return; } // expected-error {{non-void function 'der' should return a value}}
struct Derived2 : Base {
  using Base::operator return void;
};

// Declaration errors.
struct E1 {
  E1 operator return void(); // expected-error {{'operator return void' must be a static member function}}
  static E1 operator return void(int); // expected-error {{'operator return void' must have no parameters}}
};
struct E2 {
  static int operator return void(); // expected-error {{'operator return void' must return 'E2', its class}}
};
E2 operator return void(); // expected-error {{'operator return void' must be a static member function}}

// Templates.
template <class T> constexpr T tf(bool b) {
  if (b)
    return T{};
}
static_assert(tf<Status>(false).code == 7);
template <class T> struct TS {
  int v;
  static constexpr TS operator return void() { return {sizeof(T)}; }
};
constexpr TS<int> tsf() {}
static_assert(tsf().v == sizeof(int));

// 16a: a missing else or default.
constexpr Status iff(bool b) { return ({ if (b) { Status{1} } }); }
static_assert(iff(true).code == 1 && iff(false).code == 7);
constexpr int nope(bool b) {
  return ({ if (b) { 1 } }); // expected-error {{}}
}
constexpr Status sw(int n) {
  return ({
    switch (n) {
    case 1: { Status{10} }
    case 2: { Status{20} }
    }
  });
}
static_assert(sw(1).code == 10 && sw(2).code == 20 && sw(3).code == 7);
enum class Color { red, green };
constexpr Status swe(Color c) {
  return ({
    switch (c) { // expected-warning {{enumeration value 'green' not handled in switch}}
    case Color::red: { Status{1} }
    }
  });
}
static_assert(swe(Color::green).code == 7);
// if constexpr false without an else keeps no branch: void, operator return
// void is not used (spec 16a).
auto if_cx() {
  return ({ if constexpr (false) { Status{1} } });
}
static_assert(__is_same(decltype(if_cx()), void));
template <class T> constexpr T tif(bool b) { return ({ if (b) { T{3} } }); }
static_assert(tif<Status>(true).code == 3 && tif<Status>(false).code == 7);

// Reflection.
static_assert(std::meta::operator_of(^^Status::operator return void) ==
              std::meta::operators::op_return_void);
static_assert(std::meta::symbol_of(std::meta::operators::op_return_void) ==
              "return void");

// Coroutines.
struct Task {
  struct promise_type {
    Task get_return_object() { return {}; }
    std::suspend_never initial_suspend() { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void unhandled_exception() {}
    void return_value(const Status &) {}
    void return_void() {}
  };
};
Task both(bool b) {
  if (b)
    co_return Status{1};
  co_return;
}
struct Task2 {
  struct promise_type {
    Task2 get_return_object() { return {}; }
    std::suspend_never initial_suspend() { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void unhandled_exception() {}
    void return_value(Status) {}
  };
};
Task2 only_value(bool b) {
  if (b)
    co_return;
  co_await std::suspend_never{};
}
struct Task3 {
  struct promise_type {
    Task3 get_return_object() { return {}; }
    std::suspend_never initial_suspend() { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void unhandled_exception() {}
    void return_value(int) {}
  };
};
Task3 no_op() {
  co_return; // expected-error {{no member named 'return_void' in 'Task3::promise_type'}}
}

// 'operator return_void' (an identifier) keeps its standard meaning: a
// conversion function to a type named return_void.
namespace conv {
struct return_void { int v = 9; };
struct C {
  constexpr operator return_void() const { return {}; }
};
constexpr return_void r = C{};
static_assert(r.v == 9 && C{}.operator return_void().v == 9);
struct S {
  int v;
  static constexpr S operator return void() { return {4}; }
};
constexpr S s() {}
static_assert(s().v == 4 && S::operator return void().v == 4);
} // namespace conv
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=expected -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -fno-experimental-new-constant-interpreter -Xclang -verify=expected -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-pc-windows-msvc -emit-llvm -o - %s -DCODEGEN | FileCheck %s --check-prefix=MS
