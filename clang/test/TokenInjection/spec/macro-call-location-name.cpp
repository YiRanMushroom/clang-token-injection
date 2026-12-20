// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// The tokens that replace a macro call are at the call's name:
// std::source_location::current(), __builtin_LINE and __builtin_COLUMN in
// them give the name's line and column, also when the call ends on another
// line. A preprocessor macro's tokens are where its use ends.
#include <meta>
#include <source_location>
using seq = std::meta::token_sequence;
consteval seq where_impl(seq, seq) { return ^^{ std::source_location::current() }; }
consteval where!(...) = where_impl;
consteval seq line_impl(seq, seq) { return ^^{ __builtin_LINE() * 100 + __builtin_COLUMN() }; }
consteval linecol!(...) = line_impl;
constexpr auto a =
    where!(
     );
static_assert(a.line() == 17);
static_assert(a.column() == 5);
constexpr int b =
    linecol!(
     );
static_assert(b == 2205);

// The call is itself in the tokens of a call: at the outer call's name.
consteval seq outer_impl(seq, seq) {
  return ^^{ linecol!(
  ) };
}
consteval outer!(...) = outer_impl;
constexpr int c =
      outer!(
  );
static_assert(c == 3307);

#define LINECOL(x) __builtin_LINE() * 100 + __builtin_COLUMN()
constexpr int d =
    LINECOL(
      1);
static_assert(d == 4008);
// A call whose name is in the arguments of a preprocessor macro: the name is
// where that use ends, as every token of the use is.
#define ID(x) x
constexpr int e = ID(
    linecol!(
    ));
static_assert(e == 4706);
