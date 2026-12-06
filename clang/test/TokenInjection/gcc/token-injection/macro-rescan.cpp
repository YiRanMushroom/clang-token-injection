// Converted from gcc/testsuite/g++.dg/token-injection/macro-rescan.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.2, project form (raw-token macro) — an expansion that itself contains macro invocations is processed for them
// Not stated as a rule; shown by example (`fwd!(lhs)` inside check's result,
// §3.2; `fwd!(l)` inside define_op's result, §3.6).  In this project's design
// (milestones-r1.md, M4) it follows from "the returned tokens are
// parsed in place": an invocation among them is parsed like any other.

#include <meta>

consteval auto inner(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 20 }; } consteval inner!(...) = inner;
consteval auto outer(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 1 + inner!() * 2 + 1 }; } consteval outer!(...) = outer;

static_assert(outer!() == 42);
static_assert(outer(^^{ }, ^^{ }) == ^^{ 1 + inner!() * 2 + 1 });   // the function itself returns the invocation unexpanded

// Declaration position, two levels.
consteval auto leaf(std::meta::token_sequence, std::meta::token_sequence name) -> std::meta::token_sequence { return ^^{ constexpr int \(name) = 1; }; } consteval leaf!(...) = leaf;
consteval auto wrap(std::meta::token_sequence, std::meta::token_sequence name) -> std::meta::token_sequence { return ^^{ leaf!(\(name)); }; } consteval wrap!(...) = wrap;
wrap!(deep);
static_assert(deep == 1);

// An invocation in the ARGUMENT is just tokens of the argument; it expands
// when the outer expansion is parsed.
consteval auto identity(std::meta::token_sequence, std::meta::token_sequence arg) -> std::meta::token_sequence { return arg; } consteval identity!(...) = identity;
static_assert(identity!(identity!(40) + 2) == 42);

consteval auto arg_size(std::meta::token_sequence, std::meta::token_sequence arg) -> std::meta::token_sequence { return ^^{ \(std::meta::reflect_constant(arg.size())) }; } consteval arg_size!(...) = arg_size;
static_assert(arg_size!(identity!(40)) == 5);   // identity ! ( 40 )

// A macro may produce an invocation of itself with a different argument.
consteval auto countdown(std::meta::token_sequence, std::meta::token_sequence n) -> std::meta::token_sequence {
  if (n == ^^{ 0 }) return ^^{ 0 };
  return ^^{ 1 + countdown!(0) };
} consteval countdown!(...) = countdown;
static_assert(countdown!(1) == 1);
