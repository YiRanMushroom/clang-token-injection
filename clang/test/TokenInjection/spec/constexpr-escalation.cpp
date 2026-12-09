// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: %{cc} -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note main.cpp
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note use.cpp -fmodule-file=m=m.pcm
// RUN: %{cc} -S -emit-llvm -o - -DCODEGEN main.cpp | FileCheck %s

// recon/spec/behavior.md 6a: every constexpr function is
// immediate-escalating, not only lambdas, defaulted special members and
// template specializations (P2564). A constexpr function whose body has a
// consteval call that is not a constant expression, or uses a consteval-only
// value where it is not a constant, is an immediate function.

//--- main.cpp
#include <meta>
#include <cstddef>
using seq = std::meta::token_sequence;

// The 6a examples.
constexpr seq twice(seq s) { return s + s; }
constexpr std::size_t count(seq s) { return s.size(); }
constexpr int sq(int x) { return x * x; }
static_assert(count(twice(^^{ a })) == 2);
int f(int i) { return sq(i); }                 // sq stays ordinary

// A consteval call that is not a constant expression.
consteval int id(int x) { return x; }
constexpr int via_id(int x) { return id(x); }  // escalates
static_assert(via_id(3) == 3);
#ifndef CODEGEN
int g(int i) { return via_id(i); } // expected-error {{call to immediate function 'via_id' is not a constant expression}} \
                                   // expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}}
#endif
int h() { return via_id(4); }      // OK: a constant expression

// Member functions of a non-template class.
struct Builder {
  seq body;
  constexpr seq wrapped() const { return ^^{ \( body ) ; }; }
  constexpr std::size_t length() const { return body.size(); }
  constexpr int plain(int x) const { return x + 1; }
  static constexpr seq named(seq s) { return s + s; }
};
static_assert(Builder{^^{ x }}.length() == 1);
static_assert(Builder::named(^^{ y }).size() == 2);
int member_runtime(Builder b, int i) { return b.plain(i); }   // plain stays ordinary

// Escalation across a call chain: c calls b calls a.
constexpr std::size_t a1(seq s) { return s.size(); }
constexpr std::size_t b1(seq s) { return a1(s) + 1; }
constexpr std::size_t c1(seq s) { return b1(s) + 1; }
static_assert(c1(^^{ p q }) == 4);
constexpr int a2(int x) { return id(x); }
constexpr int b2(int x) { return a2(x) * 2; }
constexpr int c2(int x) { return b2(x) + 1; }
static_assert(c2(1) == 3);
#ifndef CODEGEN
int chain_runtime(int i) { return c2(i); } // expected-error {{call to immediate function 'c2' is not a constant expression}} \
                                           // expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}}
#endif
auto *addr_ok = &sq;
#ifndef CODEGEN
auto *addr_bad = &c2; // expected-error {{'addr_bad' is initialized with a consteval-only value but is not declared constexpr}}
#endif

// Late escalation: used as an ordinary function, then escalates at its
// definition.
constexpr int late(int x);
#ifndef CODEGEN
int use_late(int i) { return late(i); } // expected-error {{immediate function 'late' used before it is defined}}
#endif
#ifndef CODEGEN
constexpr int late(int x) { return id(x); } // expected-note {{defined here}} \
                                            // expected-note {{'late' is an immediate function because its body contains a call to a consteval function 'id' and that call is not a constant expression}}
#endif

constexpr int late_ptr(int x);
#ifndef CODEGEN
int (*p_late)(int) = &late_ptr; // expected-error {{immediate function 'late_ptr' used before it is defined}}
#endif
#ifndef CODEGEN
constexpr int late_ptr(int x) { return id(x); } // expected-note {{defined here}} \
                                                // expected-note {{'late_ptr' is an immediate function because its body contains a call to a consteval function 'id' and that call is not a constant expression}}
#endif

// A forward-declared one that does not escalate is fine.
constexpr int fine(int x);
int use_fine(int i) { return fine(i); }
constexpr int fine(int x) { return x; }

// Ordinary constexpr functions are still emitted; escalated ones are not.
// CHECK-DAG: define {{.*}}@_Z2sqi(
// CHECK-DAG: define {{.*}}@_Z4finei(
// CHECK-NOT: define {{.*}}@_Z6via_idi(
// CHECK-NOT: define {{.*}}@_Z5twice

//--- m.cppm
module;
#include <meta>
#include <cstddef>
export module m;
export using seq = std::meta::token_sequence;
export constexpr seq dup(seq s) { return s + s; }
export constexpr std::size_t len(seq s) { return s.size(); }
export consteval int cid(int x) { return x; }
export constexpr int esc(int x) { return cid(x); }
export constexpr int ord(int x) { return x * 2; }

//--- use.cpp
#include <meta>
import m;
static_assert(len(dup(^^{ a b })) == 4);
static_assert(esc(5) == 5);
int r1(int i) { return ord(i); }
int r2(int i) { return esc(i); } // expected-error {{call to immediate function 'esc' is not a constant expression}} \
                                 // expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}}
