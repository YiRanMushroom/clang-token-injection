// Converted from gcc/testsuite/g++.dg/token-injection/macro-raw-args.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// P4380R1 §3, project form (raw-token macro) — everything between the brackets reaches the function as one sequence of unparsed tokens
// "No attempt at parsing happens at the call site — the tokens are just
// slurped up and passed through."  In the paper that holds for token_sequence
// parameters only; in this project's design (milestones-r1.md, M4) it holds
// for every raw-token macro: `args` is the whole bracket contents, not split
// at commas and with no braces removed (expression macro declarations, m8/, parse
// theirs to select a declaration).  The contents need not be valid C++; only
// the brackets must balance (neg-unbalanced-args.C).

#include <meta>

using seq = std::meta::token_sequence;

// Ignores its argument entirely.
consteval auto ignore(seq, seq) -> seq { return ^^{ 1 }; } consteval ignore!(...) = ignore;

static_assert(ignore!(+ + * / undeclared_name 3 class ->) == 1);
static_assert(ignore!((nested (parens) are) fine ()) == 1);
static_assert(ignore!(f(a, b) [c, d] {e, f}) == 1);        // nested commas are tokens of the argument
static_assert(ignore!("a ) in a string" ')') == 1);        // ) inside literals does not count

// A macro that lets the test observe what it was handed.
consteval auto is_abc(seq, seq arg) -> seq {
  return arg == ^^{ a b c } ? ^^{ true } : ^^{ false };
} consteval is_abc!(...) = is_abc;
static_assert(is_abc!(a b c));
static_assert(is_abc!( a /* comment */ b
                       c ));
static_assert(!is_abc!(a b));
static_assert(!is_abc!((a b c)));       // inner parentheses are tokens of the argument
static_assert(!is_abc!([a b c]));
static_assert(!is_abc!({a b c}));       // braces too: nothing is stripped

// `name!(a b c)` is exactly `name(^^{ }, ^^{ a b c })` followed by expansion.
static_assert(is_abc(^^{ }, ^^{ a b c }) == ^^{ true });

// Preprocessor macros in the argument are expanded before the function sees
// it (token sequences operate after preprocessing, §2).
#define TWO_TOKENS a b
consteval auto count(seq, seq arg) -> seq { return ^^{ \(std::meta::reflect_constant(arg.size())) }; } consteval count!(...) = count;
static_assert(count!(TWO_TOKENS c) == 3);
#define COMMA ,
static_assert(count!(a COMMA b) == 3);  // the comma is a real token by then; the compiler does not split

// Names in the argument are not looked up at the invocation.
static_assert(count!(no_such_name) == 1);

// The argument reaches the function unparsed and can be given meaning there.
consteval auto reversed_minus(seq, seq arg) -> seq {
  // only handles the one shape used below
  return arg == ^^{ 1 from 10 } ? ^^{ 10 - 1 } : ^^{ 0 };
} consteval reversed_minus!(...) = reversed_minus;
static_assert(reversed_minus!(1 from 10) == 9);
