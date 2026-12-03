// Converted from gcc/testsuite/g++.dg/token-injection/seq-value-semantics.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — token_sequence is a value type: every copy is independent

#include <meta>
#include <vector>

using std::meta::token_sequence;

consteval bool copy_then_modify() {
  auto a = ^^{ x };
  auto b = a;            // copy
  b += ^^{ y };
  return a == ^^{ x } && b == ^^{ x y };
}
static_assert(copy_then_modify());

consteval bool assign_then_modify() {
  token_sequence a = ^^{ x };
  token_sequence b;
  b = a;
  a += ^^{ z };
  return a == ^^{ x z } && b == ^^{ x };
}
static_assert(assign_then_modify());

consteval token_sequence append_semicolon(token_sequence ts) {   // by value
  ts += ^^{ ; };
  return ts;
}
consteval bool by_value_parameter() {
  auto a = ^^{ f() };
  auto b = append_semicolon(a);
  return a == ^^{ f() } && b == ^^{ f(); };
}
static_assert(by_value_parameter());

// §3.12 passes `token_sequence& out` and appends to it.
consteval void append_by_ref(token_sequence& out) { out += ^^{ ! }; }
consteval bool by_reference_parameter() {
  auto a = ^^{ ok };
  append_by_ref(a);
  return a == ^^{ ok ! };
}
static_assert(by_reference_parameter());

// A constexpr object is not affected by what is built from it.
constexpr auto base = ^^{ int };
consteval bool from_constexpr() {
  auto local = base;
  local += ^^{ x; };
  return base == ^^{ int } && local == ^^{ int x; };
}
static_assert(from_constexpr());

// Self-append reads the old value.
consteval bool self_append() {
  auto a = ^^{ a b };
  a += a;
  return a == ^^{ a b a b } && a.size() == 4;
}
static_assert(self_append());

// Elements copied out stay valid after the source changes or dies.
consteval bool token_outlives_sequence() {
  std::meta::token t = (^^{ kept dropped })[0];
  std::vector<token_sequence> v;
  {
    auto tmp = ^^{ a };
    v.push_back(tmp);
    tmp += ^^{ b };
  }
  return t == ^^{ kept } && v[0] == ^^{ a };
}
static_assert(token_outlives_sequence());
