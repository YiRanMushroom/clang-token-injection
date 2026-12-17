// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// Constant evaluation of an exception that leaves a catch handler (a throw,
// `throw;`, or a call that throws, from the handler or from a handler nested
// in it): the locals of the scopes it leaves are destroyed, the handler's
// own locals included, and each exception being handled is destroyed once,
// when the last handler holding it is left. (Upstream stopped the cleanup at
// the first catch handler, so the function's locals outside the handler
// leaked: "allocation performed here was not deallocated".)
#include <string>

struct E { std::string m; };

// The defect as reported: a throw from a handler leaves the function.
consteval void inner2() {
  std::string s(40, 'x');
  try { throw 1; } catch (int) { throw E{"y"}; }
}
consteval int b() { try { inner2(); } catch (const E &) { return 1; } return 0; }
static_assert(b() == 1);

// The handler's exception holds memory too, and the new one is built from it.
consteval void from_caught() {
  std::string s(40, 'a');
  try { throw E{std::string(40, 'b')}; }
  catch (const E &e) { std::string t(40, 'c'); throw E{e.m + "!"}; }
}
consteval std::size_t c() {
  try { from_caught(); } catch (const E &e) { return e.m.size(); }
  return 0;
}
static_assert(c() == 41);

// Rethrow from a handler: the same object goes on, once.
consteval void rethrow_it() {
  std::string s(40, 'x');
  try { throw E{std::string(40, 'r')}; } catch (E &e) { e.m += "?"; throw; }
}
consteval std::size_t d() {
  try { rethrow_it(); } catch (const E &e) { return e.m.size(); }
  return 0;
}
static_assert(d() == 41);

// Rethrow from a call made in the handler.
consteval void do_rethrow() { std::string s(40, 'q'); throw; }
consteval void rethrow_via_call() {
  std::string s(40, 'x');
  try { throw E{"p"}; } catch (const E &) { std::string t(40, 'y'); do_rethrow(); }
}
consteval int e() { try { rethrow_via_call(); } catch (const E &x) { return x.m == "p"; } return 0; }
static_assert(e() == 1);

// A call that throws, made in a handler.
consteval void thrower() { std::string s(40, 'z'); throw E{"t"}; }
consteval void call_in_handler() {
  std::string s(40, 'x');
  try { throw 1; } catch (int) { std::string t(40, 'w'); thrower(); }
}
consteval int f() { try { call_in_handler(); } catch (const E &x) { return x.m == "t"; } return 0; }
static_assert(f() == 1);

// A throw from a handler nested in a handler: both are left.
consteval void nested() {
  std::string s(40, 'x');
  try { throw E{std::string(40, 'o')}; }
  catch (const E &outer) {
    std::string t(40, 'y');
    try { throw 2; }
    catch (int) { std::string u(40, 'z'); throw E{outer.m.substr(0, 3)}; }
  }
}
consteval int g() { try { nested(); } catch (const E &x) { return x.m == "ooo"; } return 0; }
static_assert(g() == 1);

// An exception thrown and handled inside a handler: the outer exception is
// still the one being handled afterwards, alive, and `throw;` rethrows it.
consteval void inner_handled_then_rethrow() {
  std::string s(40, 'x');
  try { throw E{"outer"}; }
  catch (const E &o) {
    try { throw E{std::string(40, 'i')}; } catch (const E &) { }
    if (o.m != "outer") throw 0;
    throw;
  }
}
consteval int h() {
  try { inner_handled_then_rethrow(); } catch (const E &x) { return x.m == "outer"; }
  return 0;
}
static_assert(h() == 1);

// A rethrow caught again inside the same handler: destroyed only when the
// outer handler ends.
consteval int rethrow_caught_inside() {
  std::string s(40, 'x');
  try { throw E{std::string(40, 'k')}; }
  catch (const E &o) {
    try { throw; } catch (const E &again) { if (&again != &o) return -1; }
    return o.m.size();
  }
}
static_assert(rethrow_caught_inside() == 40);

// A nested rethrow leaving both handlers.
consteval void nested_rethrow() {
  std::string s(40, 'x');
  try { throw E{"n"}; }
  catch (const E &) {
    try { throw; } catch (const E &) { std::string t(40, 'y'); throw; }
  }
}
consteval int i() { try { nested_rethrow(); } catch (const E &x) { return x.m == "n"; } return 0; }
static_assert(i() == 1);

// Handled normally afterwards, no exception being handled: `throw;` is an
// error.
consteval int no_active() {
  try { throw E{"a"}; } catch (const E &) { }
  throw; // expected-note {{}}
}
static_assert(no_active() == 0); // expected-error {{not an integral constant expression}} \
                                 // expected-note {{in call to}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
