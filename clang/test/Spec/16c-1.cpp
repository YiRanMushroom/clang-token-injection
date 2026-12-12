// recon/spec/behavior.md 16c, example 1: operator return void gives the value
// when a function, an if or a switch gives none.

// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s

struct Status {
  int code;
  static constexpr Status operator return void() { return {-1}; }
};
constexpr Status f(bool b) { if (b) return {1}; }        // OK: f(false) is Status{-1}
constexpr Status g() { return; }                          // OK: Status{-1}
static_assert(f(false).code == -1 && g().code == -1);
Status h(int c) {
  Status s = ({ if (c > 0) { Status{c} } });              // OK: no else, Status{-1} when c <= 0
  return ({ switch (c) { case 1: Status{1} case 2: Status{2} } });   // OK: no default
}
int k() { }                                               // expected-warning {{non-void function does not return a value}}
struct Bad { static int operator return void(); };       // expected-error {{'operator return void' must return 'Bad', its class}}
struct Zero { int v = 0; static Zero operator return void() = default; };
Zero z1(bool b) { if (b) return {1}; }                    // OK: falls off as Zero()
struct Must { static Must operator return void() = delete; };
Must m1(bool b) { if (b) return {}; }                     // expected-error {{attempt to use a deleted function}}
class Priv { static Priv operator return void(); friend Priv p1(); };
Priv p1() { return; }                                     // OK: a friend has access
Priv p2() { return; }                                     // expected-error {{'operator return void' is a private member of 'Priv'}}
// expected-note@*:* 0+ {{}}

// The same, evaluated.
constexpr Status h2(int c) {
  Status s = ({ if (c > 0) { Status{c} } });
  if (c > 10) return s;
  return ({ switch (c) { case 1: Status{1} case 2: Status{2} } });
}
static_assert(h2(11).code == 11 && h2(1).code == 1 && h2(2).code == 2 && h2(3).code == -1 && h2(0).code == -1);
// A defaulted operator return void is implicitly constexpr when T() can be
// used in a constant expression, like a defaulted special member.
constexpr Zero z2(bool b) { if (b) return {1}; }
static_assert(z2(true).v == 1 && z2(false).v == 0);
template <class T> struct Wrapped { T v{}; static Wrapped operator return void() = default; };
constexpr Wrapped<int> w(bool b) { if (b) return {1}; }
static_assert(w(true).v == 1 && w(false).v == 0);
struct Runtime { int v; Runtime() : v(0) {} static Runtime operator return void() = default; };
Runtime r1() { return; }                                  // OK at run time: Runtime() is not a constant expression
constexpr int r2 = (r1(), 0);                             // expected-error {{must be initialized by a constant expression}}
