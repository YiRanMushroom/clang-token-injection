// recon/spec/behavior.md 3.1, example 6: a call may stand anywhere: type, template argument, member, namespace-scope declaration, statement, expression, annotation.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
#include <vector>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: twice of the examples above.
consteval seq twice_impl(seq receiver, seq args) {
  return ^^{ (\(args)) * 2 };
}
consteval twice!(...) = twice_impl;

consteval seq int_type_impl(seq, seq) { return ^^{ int }; }
consteval int_type!(...) = int_type_impl;
consteval seq field_impl(seq, seq name) { return ^^{ int \(name) = 0; }; }
consteval field!(...) = field_impl;

int_type!() v1 = 0;                  // as a type
std::vector<int_type!()> v2;         // as a template argument
struct T { field!(m) };              // as a member declaration
field!(g)                            // as a declaration at namespace scope
void f() { field!(k) k = twice!(k); }   // as a statement, and inside an expression
[[= twice!(1)]] int annotated;       // inside an annotation

static_assert(std::is_same_v<decltype(v1), int>);
static_assert(std::is_same_v<decltype(v2), std::vector<int>>);
static_assert(std::is_same_v<decltype(T::m), int> && T{}.m == 0);
static_assert(std::is_same_v<decltype(g), int>);
static_assert(extract<int>(annotations_of(^^annotated)[0]) == 2);
// Added: the statement and the expression of f, with a value.
constexpr int f2() { field!(k) k = twice!(k + 3); return k; }
static_assert(f2() == 6);
