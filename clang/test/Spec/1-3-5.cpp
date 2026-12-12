// recon/spec/behavior.md 1.3, example 5: when the operand of an interpolation is looked up and evaluated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq mk(int i) { return ^^{ x \(id("_", i)) }; }   // `id` and `i` are looked up here, like any expression
static_assert(mk(3) == ^^{ x _3 });       // OK: evaluated at each call; two tokens (nothing is pasted to x)
static_assert(mk(4) == ^^{ x _4 });       // OK
consteval seq mk2(int i) { return ^^{ \(id("x_", i)) }; }
static_assert(mk2(3) == ^^{ x_3 });       // OK: one identifier is built with id

template <class T> consteval seq tt() { return ^^{ T \(^^T) }; }
static_assert(tt<int>() == ^^{ T \(^^int) });   // OK: only operands are substituted; the plain token T stays T

static_assert(mk(3).size() == 2 && mk2(3).size() == 1);
