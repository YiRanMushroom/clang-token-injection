// Converted from gcc/testsuite/g++.dg/token-injection/phase7-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.3 — preprocessor macros are expanded before tokens are captured, and never afterwards

#include <meta>

// A wrapper from when a token sequence was an info and had no operator+.
struct TS {
  std::meta::token_sequence v;
  consteval TS operator+(TS o) const { return TS{^^{ \tokens(v) \tokens(o.v) }}; }
};

#define PLUS_ONE(x) ((x) + 1)
static_assert(^^{ PLUS_ONE(x) } == ^^{ ((x) + 1) });

// The macro invocation below spans both literals: its argument is
//   x }} + TS{^^{
// so the line becomes  TS{^^{ ((x }} + TS{^^{ ) + 1) }}
static_assert((TS{^^{ PLUS_ONE(x }} + TS{^^{ ) }}).v == ^^{ PLUS_ONE(x) });

// Here the macro name is not followed by `(` in the source, so it is not
// invoked, and joining it to an argument list later does not invoke it either.
constexpr auto name_only = ^^{ PLUS_ONE };
constexpr auto arg_list = ^^{ (x) };
static_assert(^^{ \tokens(name_only) \tokens(arg_list) } != ^^{ PLUS_ONE(x) });
static_assert(^^{ \tokens(name_only) \tokens(arg_list) } != ^^{ ((x) + 1) });

// Object-like macros are replaced too.
#define FORTY_TWO 42
static_assert(^^{ FORTY_TWO } == ^^{ 42 });
