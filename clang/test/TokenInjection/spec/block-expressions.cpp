// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify=expected,bc %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -fno-experimental-new-constant-interpreter -verify=expected,classic %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s

// Spec 16a: block expressions, tail expressions, values of if and switch;
// return, break and continue as void expressions.

#ifndef CODEGEN
// At namespace scope and in constant evaluation (no warning).
constexpr int a = ({ int x = 2; x * 21 });
static_assert(a == 42);
int dyn = ({ int t = a; t + 1 });

// The previous GNU form keeps its meaning.
constexpr int gnu = ({ int x = 5; x; });
static_assert(gnu == 5);

constexpr int sign(int c) {
  return ({
    if (c > 0) { 1 } else if (c < 0) { -1 } else { 0 }
  });
}
static_assert(sign(7) == 1 && sign(-3) == -1 && sign(0) == 0);

constexpr double pick(int c) {
  return ({
    switch (c) {
      case 1: 1.5
      case 2: case 3: { int t = c * c; t }
      default: 0
    }
  });
}
static_assert(pick(1) == 1.5 && pick(3) == 9.0 && pick(8) == 0.0);
// int and double: the type is double.
static_assert(__is_same(decltype(({ switch (1) { case 1: 1.5 default: 0 } })),
                        double));

// A group without a tail falls through; a tail ends the switch.
constexpr double fall(int c) {
  return ({
    switch (c) {
      case 1: 1.5
      case 2: { int t = c * c; t }
      case 3: c += 10;                 // no tail: falls through to case 4
      case 4: c * 1.0
      default: 0
    }
  });
}
static_assert(fall(1) == 1.5 && fall(2) == 4.0 && fall(3) == 13.0 &&
              fall(4) == 4.0 && fall(9) == 0.0);
// default in the middle, falling through.
constexpr int mid(int c) {
  return ({ switch (c) { default: c = 100; case 1: c + 1 case 2: 0 } });
}
static_assert(mid(5) == 101 && mid(1) == 2 && mid(2) == 0);
// A declaration is seen by the groups it falls through to.
constexpr int decl(int c) {
  return ({
    switch (c) { case 1: int k; k = 5; case 2: k = c == 2 ? 7 : k + 1; k default: -1 }
  });
}
static_assert(decl(1) == 6 && decl(2) == 7 && decl(5) == -1);
// The last group may end with return (or continue, throw); a break in a
// nested loop is fine.
constexpr int lastret(int c) {
  int r = ({ switch (c) { case 1: for (;;) break; 5 default: return -1; } });
  return r;
}
static_assert(lastret(1) == 5 && lastret(2) == -1);

// On an enumeration, labels for every enumerator replace the default; a
// value no label matches is not a constant.
enum class Color { red, green = 5, blue };
constexpr int code(Color c) {
  return ({ switch (c) { case Color::red: 1 case Color::green: case Color::blue: 2 } });
}
static_assert(code(Color::red) == 1 && code(Color::blue) == 2);
constexpr int bad = code(Color(9)); // expected-error {{constexpr variable 'bad' must be initialized by a constant expression}} expected-note {{in call to}}
// bc-note@-4 {{subexpression not valid in a constant expression}}
// classic-note@-5 {{non-constexpr function '__builtin_unreachable' cannot be used in a constant expression}}
// classic-note@* {{declared here}}
enum Plain { P0, P1, P2 };
constexpr int plain(Plain p) { return ({ switch (p) { case P0 ... P1: 0 case P2: 2 } }); }
static_assert(plain(P1) == 0 && plain(P2) == 2);

// Nested blocks and if-init.
constexpr int nested(int c) {
  return ({ { int u = c; if (int v = u * 2; v > 4) { v } else { { -v } } } });
}
static_assert(nested(3) == 6 && nested(1) == -2);

// return, break, continue as void expressions.
constexpr int early(int c) {
  int r = ({ if (c > 9) { c } else { return -1 } });
  return r;
}
static_assert(early(10) == 10 && early(1) == -1);
constexpr int orret(int c) {
  int q = c ? c : return 0;
  return q + 1;
}
static_assert(orret(4) == 5 && orret(0) == 0);
constexpr int loop(int n) {
  int sum = 0;
  for (int i = 0; i != n; ++i) {
    int v = i % 2 ? i : continue;
    sum += v > 5 ? break : v;
  }
  return sum;
}
static_assert(loop(10) == 9); // 1 + 3 + 5

// if constexpr: the branch taken.
constexpr int kind() {
  return ({ if constexpr (sizeof(int) == 4) { 1 } else { 2.0 } });
}
static_assert(kind() == 1);
static_assert(__is_same(decltype(kind()), int));

// Errors.
int f(int c) {
  int w = ({ if (c) { 1 } }); // expected-error {{an 'if' with a value needs an 'else'}}
  int u = ({ if (c) { 1; } else { 2; } }); // expected-error {{cannot initialize a variable of type 'int' with an rvalue of type 'void'}} expected-warning 2{{expression result unused}}
  int s = ({ switch (c) { case 1: 2 } }); // expected-error {{a 'switch' with a value needs a 'default' label}}
  int e = ({ switch (Color(c)) { case Color::green: 1 } }); // expected-error {{a 'switch' with a value on 'Color' needs a 'default' label or labels for every enumerator; missing: 'red', 'blue'}} expected-warning {{enumeration values 'red' and 'blue' not handled in switch}}
  int m = ({ switch (c) { case 1: 2 default: f(1); } }); // expected-error {{the last case group of a 'switch' with a value gives no value}}
  int b = ({ switch (c) { case 1: if (c) break; 2 default: 3 } }); // expected-error {{a 'switch' with a value cannot be left with 'break'}}
  int j = ({ switch (c) { case 1: int k = 1; case 2: k default: 0 } }); // expected-error {{cannot jump from switch statement to this case label}} expected-note {{jump bypasses variable initialization}}
  int l = ({ switch (c) { case 1: int k; k = 1; k case 2: k default: 0 } }); // OK: the declaration is in the scope of the whole switch
  ({ if (c) { 1 } else { 2 } ; 0 }); // expected-error 2{{expected ';' after expression}} expected-warning {{expression result unused}}
  { c + 1 } // expected-error {{expected ';' after expression}} expected-warning {{expression result unused}}
  auto bad = return 1; // expected-error {{variable has incomplete type 'void'}}
  return w + u + s + m + b + j + l + e;
}
int g = ({ return 3 }); // expected-error {{'return' in a block expression outside a function}}
int h = ({ auto l = [](int x) { return x + 1; }; l(1) }); // a lambda's return is its own
#else
int f(int c) {
  int r = ({ if (c > 9) { c } else { return -1 } });
  int &ref = r;
  int q = c ? ref : return 7;
  return ({ switch (q) { case 1: 10 default: q } });
}
// CHECK-LABEL: define {{.*}}@_Z1fi(
// CHECK: ret i32
int loop(int n) {
  int sum = 0;
  for (int i = 0; i != n; ++i) {
    int &v = i % 2 ? i : continue;
    sum += v > 5 ? break : v;
  }
  return sum;
}
// CHECK-LABEL: define {{.*}}@_Z4loopi(
double fall(int c) {
  return ({ switch (c) { case 1: 1.5 case 3: c += 10; case 4: c * 1.0 default: 0 } });
}
// CHECK-LABEL: define {{.*}}@_Z4falli(
// CHECK: ret double
enum class Color { red, green };
int code(Color c) {
  return ({ switch (c) { case Color::red: 1 case Color::green: 2 } });
}
// CHECK-LABEL: define {{.*}}@_Z4code5Color(
// CHECK: unreachable
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify=expected,bc %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -fno-experimental-new-constant-interpreter -verify=expected,classic %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - %s -DCODEGEN | FileCheck %s
