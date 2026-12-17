// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// REQUIRES: cxx-stdlib
// expected-no-diagnostics

// Spec 0.1 (P3294 f9fbac1): a call that an outer call's result holds twice
// (the outer macro interpolated a '...' argument twice) is two calls, each
// run where it is read, with its own current_input.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq peek_impl(seq, seq) {
  return token_at(current_input()).is("+") ? ^^{ 1 } : ^^{ 10 };
}
consteval peek!(...) = peek_impl;
consteval seq tw_impl(seq, seq a) { return ^^{ \(a) + \(a) }; }
consteval tw!(...) = tw_impl;
consteval seq one_impl(seq, seq a) { return a; }
consteval one!(...) = one_impl;
consteval seq id_impl(seq, seq a) { return a; }
consteval id!(int) = id_impl;

// The first copy sees '+', the second ';'.
constexpr int v = tw!(peek!());
static_assert(v == 11);
// A copy one level down: one! puts the copies back unchanged.
constexpr int w = one!(tw!(peek!()));
static_assert(w == 11);
// In a function body and in a template.
constexpr int f() { return tw!(peek!()); }
static_assert(f() == 11);
template <class T> constexpr int g() { return tw!(peek!()); }
static_assert(g<int>() == 11);
// A typed position: id!'s argument runs where it is written and goes back
// expanded, so the copies made of the expansion are plain tokens.
constexpr int x = tw!(id!(peek!()));
static_assert(x == 20);   // peek! ran inside id!'s argument: ')' follows it
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
