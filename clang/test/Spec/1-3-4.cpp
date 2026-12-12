// recon/spec/behavior.md 1.3, example 4: \(e...) and \(e...; sep): a pack expansion inside an interpolation.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class... T> consteval seq list() { return ^^{ f(\(^^T...)) }; }
static_assert(list<int, long>() == ^^{ f(\(^^int), \(^^long)) });      // OK: comma-separated
template <class... T> consteval seq plus() { return ^^{ \(^^T...; ^^{ + }) }; }
static_assert(plus<int, long>() == ^^{ \(^^int) + \(^^long) });        // OK: explicit separator
static_assert(list<>() == ^^{ f() });                                  // OK: empty pack inserts nothing
