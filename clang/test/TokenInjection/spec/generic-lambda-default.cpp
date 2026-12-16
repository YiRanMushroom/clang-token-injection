// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support), generic lambdas with a
// capture-default whose body has a macro call that needs the lambda's own
// parameters: the body is read when the call operator is instantiated, and
// what the default captures is decided at the lambda by scanning the body's
// tokens. A use of an uncaptured variable that an expansion introduces is an
// error when the body is read.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq inc_int(seq, seq a) { return ^^{ (\(a) + 1) }; }
consteval seq inc_long(seq, seq a) { return ^^{ (\(a) + 2) }; }
consteval inc!(int) = inc_int;
consteval inc!(long) = inc_long;
consteval seq uses_z_impl(seq, seq a) { return ^^{ \(a) + z }; }
consteval uses_z!(int) = uses_z_impl;

// The spec's example.
constexpr int example() {
  int y = 1;
  auto f = [y](auto x) { return inc!(x) * 3 + y; };
  auto g = [&](auto x) { return inc!(x) * 3 + y; }; // y is captured by reference
  auto h = [&](auto x) { return x + y; };
  return f(1) + g(1L) + h(1);
}
static_assert(example() == 7 + 10 + 2);

// By copy: the closure holds y as it was.
constexpr int by_copy() {
  int y = 1;
  auto g = [=](auto x) { return inc!(x) + y; };
  y = 100;
  return g(1);
}
static_assert(by_copy() == 3);

// By reference: the closure sees y change.
constexpr int by_ref() {
  int y = 1;
  auto g = [&](auto x) { return inc!(x) + y; };
  y = 100;
  return g(1);
}
static_assert(by_ref() == 102);

// A name right after '.' is not looked up: p, which cannot be copied, is
// not captured by [=] (q is).
struct NoCopy { NoCopy() = default; NoCopy(const NoCopy &) = delete; int v = 4; }; // expected-note 3 {{'NoCopy' has been explicitly marked deleted here}}
struct Q { int p = 6; };
int over_capture() {
  NoCopy p;
  Q q;
  auto g = [=](auto x) { return inc!(x) + q.p; };
  return g(1) + p.v;
}

// A captured variable that [=] cannot copy is the usual error, with a note
// saying why it is captured: named alone in the body, or redeclared there
// (over-capture).
int named_alone() {
  NoCopy p;
  auto g = [=](auto x) { return inc!(x) + p.v; }; // expected-error {{call to deleted constructor of 'NoCopy'}} \
                                                  // expected-note {{'p' is captured because the body of this lambda names it}}
  return g(1);
}
// Names the body declares, where they are in scope, are not captured: an
// outer p that cannot be copied is not, in a block, a for-init, a range-for,
// a condition, a catch parameter or a nested lambda's parameter.
int redeclared() {
  NoCopy p;
  auto g = [=](auto x) { NoCopy p; return inc!(x) + p.v; };
  auto f = [=](auto x) {
    int s = 0;
    for (NoCopy p; s < 1; ++s) s += p.v;
    for (auto &p : {1, 2}) s += p;
    if (NoCopy p; true) s += p.v;
    try { throw 1; } catch (NoCopy &p) { s += p.v; } catch (...) {}
    auto l = [](NoCopy &p) { return p.v; };
    { NoCopy p; s += p.v; }
    return inc!(x) + s + l(*new NoCopy);
  };
  return g(1) + f(1);
}
// Out of its scope, the name is the outer one again.
int scope_ends() {
  NoCopy p;
  auto g = [=](auto x) { { NoCopy p; } return inc!(x) + p.v; }; // expected-error {{call to deleted constructor of 'NoCopy'}} \
                                                                // expected-note {{'p' is captured because the body of this lambda names it}}
  return g(1);
}
// A statement that starts with a macro call cannot be told: its names are
// captured.
consteval seq decl_type_impl(seq, seq) { return ^^{ NoCopy }; }
consteval decl_type!(...) = decl_type_impl;
int macro_first() {
  NoCopy p;
  auto g = [=](auto x) { decl_type!(x) p; return inc!(x) + p.v; }; // expected-error {{call to deleted constructor of 'NoCopy'}} \
                                                                   // expected-note {{'p' is captured because the body of this lambda names it}}
  return g(1);
}

// 'this' in [&], named in the body or by a member's name.
struct S {
  int m = 5;
  constexpr int run() {
    auto g = [&](auto x) { return inc!(x) + m + this->m; };
    return g(1);
  }
};
static_assert(S{}.run() == 12);

// The expansion uses z, which the body does not name.
int uncaptured() {
  int y = 1, z = 2;
  auto k = [=](auto x) { return uses_z!(x) + y; }; // expected-error {{the expansion of macro 'uses_z!' uses 'z', which this lambda does not capture}} \
                                                   // expected-note {{pass it to the macro, or list it in the captures}} \
                                                   // expected-note {{in expansion of macro 'uses_z'}}
  return k(1); // expected-note {{in instantiation of function template specialization}}
}
// A qualified call (R2 K6): the macro is named, not the first identifier of
// the call.
namespace mz { consteval uses_w!(int) = uses_z_impl; }
int uncaptured_qualified() {
  int y = 1, z = 2;
  auto k = [=](auto x) { return mz::uses_w!(x) + y; }; // expected-error {{the expansion of macro 'uses_w!' uses 'z', which this lambda does not capture}} \
                                                       // expected-note {{pass it to the macro, or list it in the captures}} \
                                                       // expected-note {{in expansion of macro 'uses_w'}}
  return k(1); // expected-note {{in instantiation of function template specialization}}
}
