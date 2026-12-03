// Converted from gcc/testsuite/g++.dg/token-injection/interp-info.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t | FileCheck %s
// Interpolation of a class type implicitly convertible to std::meta::info (user decision 2026-12-02): \(x) is \(static_cast<std::meta::info>(x)), one entity token, also when the class would be usable as a value (string) token; inherited conversions, non-const conversion functions on lvalues, dependent operands, \^( ) levels

#include <meta>
#include <string_view>
#include <cstdio>

using namespace std::meta;

// A metalib-style typed handle.
struct handle {
  info r;
  consteval operator info() const { return r; }
};
struct derived_handle : handle { };          // conversion inherited

// Structural and convertible to info: info wins.
struct structural_handle {
  info r;
  int n;
  consteval operator info() const { return r; }
};
// Usable as a string token (size() and data()) and convertible to info:
// info wins.
struct string_handle {
  info r;
  consteval std::size_t size() const { return 3; }
  consteval const char* data() const { return "abc"; }
  consteval operator info() const { return r; }
};
// Non-const conversion function: works on a non-const lvalue, as
// static_cast<info>(x) does.
struct mutable_handle {
  info r;
  consteval operator info() { return r; }
};

struct S { int m = 5; };
int f(int x) { return x + 1; }

consteval void gen() {
  handle t{^^long}, m{^^S::m}, fn{^^f};
  derived_handle d{{^^int}};
  structural_handle sh{^^short, 3};
  string_handle st{^^unsigned};
  mutable_handle mh{^^char};
  queue_injection(^^{
    \(t) g_type = sizeof(\(t));
    int g_member = S{}.[:\(m):];
    int g_fn = \(fn)(41);
    \(d) g_derived = 2;
    \(sh) g_structural = 3;
    \(st) g_string = 4;
    \(mh) g_mutable = 'x';
  });
}
consteval { gen(); }

static_assert(^^{ \(handle{^^int}) } == ^^{ \(^^int) });
static_assert(^^{ \(string_handle{^^int}) } == ^^{ \(^^int) });
static_assert(^^{ \(string_handle{^^int}) } != ^^{ "abc" });
// Levels: \^( ) belongs to the outer literal.
static_assert(^^{ ^^{ \^(handle{^^int}) } } == ^^{ ^^{ \^(^^int) } });

// Dependent operand: decided at the instantiation.
template <class H>
consteval void gen_t(H h) { queue_injection(^^{ \(h) g_template = 7; }); }
consteval { gen_t(handle{^^long long}); }

int main() {
  static_assert(std::is_same_v<decltype(g_type), long>);
  static_assert(std::is_same_v<decltype(g_derived), int>);
  static_assert(std::is_same_v<decltype(g_structural), short>);
  static_assert(std::is_same_v<decltype(g_string), unsigned>);
  static_assert(std::is_same_v<decltype(g_mutable), char>);
  static_assert(std::is_same_v<decltype(g_template), long long>);
  std::printf("%ld %d %d %d %d %u %c %lld\n", g_type, g_member, g_fn,
              g_derived, (int) g_structural, g_string, g_mutable, g_template);
  if (g_type != 8 || g_member != 5 || g_fn != 42 || g_template != 7)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 8 5 42 2 3 4 x 7
