// Converted from gcc/testsuite/g++.dg/token-injection/inject-conditional.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.4 — conditional injection decided by ordinary `if` (the enable_if idea of P3294R2 §4.7, non-template form)

#include <meta>

consteval void maybe_type(bool b, std::meta::info t) {
  if (b) {
    queue_injection(^^{ using type = \(t); });
  }
}

struct Yes { consteval { maybe_type(true, ^^int); } };
struct No  { consteval { maybe_type(false, ^^int); } };

template <class T> concept has_type = requires { typename T::type; };
static_assert(has_type<Yes>);
static_assert(!has_type<No>);
static_assert((^^Yes::type != ^^int) && dealias(^^Yes::type) == ^^int);

// §2.4 style: start from a fixed sequence and append optional pieces with +=.
consteval void members(bool with_extra) {
  auto ts = ^^{ static constexpr int base = 1; };
  if (with_extra) {
    ts += ^^{ static constexpr int extra = base + 1; };
  }
  queue_injection(ts);
}
struct With    { consteval { members(true); } };
struct Without { consteval { members(false); } };
template <class T> concept has_extra = requires { T::extra; };
static_assert(has_extra<With> && With::extra == 2);
static_assert(!has_extra<Without> && Without::base == 1);
