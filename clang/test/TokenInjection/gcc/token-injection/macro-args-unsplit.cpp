// Converted from gcc/testsuite/g++.dg/token-injection/macro-args-unsplit.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.6, project form (raw-token macro) — the compiler never splits: empty contents, commas and braces all arrive in the one `args` sequence, and `receiver` is empty for name!(...)
// PROJECT DESIGN (milestones-r1.md M4, 不做 "the compiler splitting arguments
// for the macro").  The paper splits by parameter types (§3.6); the project's
// macro signature is fixed, `(token_sequence receiver, token_sequence args)`.

#include <cstddef>
#include <meta>

using seq = std::meta::token_sequence;

consteval auto count(seq, seq args) -> seq { return ^^{ \(std::meta::reflect_constant(args.size())) }; } consteval count!(...) = count;
consteval auto receiver_empty(seq receiver, seq) -> seq { return receiver.empty() ? ^^{ true } : ^^{ false }; } consteval receiver_empty!(...) = receiver_empty;
consteval auto same_as_abc(seq, seq args) -> seq { return args == ^^{ a, b, c } ? ^^{ true } : ^^{ false }; } consteval same_as_abc!(...) = same_as_abc;

// Empty contents: an empty sequence, not "no argument".
static_assert(count!() == 0);
static_assert(count![] == 0);
static_assert(count!{} == 0);
static_assert(count!( /* nothing */ ) == 0);

// Commas are tokens of `args`.
static_assert(count!(a, b, c) == 5);
static_assert(count!(,) == 1);
static_assert(count!(a,) == 2);
static_assert(same_as_abc!(a, b, c));

// Braces are tokens of `args`; nothing is stripped.
static_assert(count!({a, b}) == 5);
static_assert(count!({}) == 2);

// name!(...) has no receiver (the receiver form is M7: m7/receiver-basic.C).
static_assert(receiver_empty!());
static_assert(receiver_empty!(x, y));

// `args` reflects what is between the brackets after preprocessing.
#define PAIR 1, 2
static_assert(count!(PAIR) == 3);

// The macro decides what several arguments are.  Typical: split at top-level
// commas (m4/assert-eq.C, m4/exit-vec.C carry a split_commas of their own;
// the library function is M5, m5/split-commas.C).  Other splits are just as
// possible: here at `=>`.
consteval auto arrow_rhs(seq, seq args) -> seq {
  for (std::size_t i = 0; i + 1 < args.size(); ++i)
    if (seq{args[i]} == ^^{ = } and seq{args[i + 1]} == ^^{ > })
      return args.subseq(i + 2);
  throw "expected =>";
} consteval arrow_rhs!(...) = arrow_rhs;
static_assert(arrow_rhs!(ignored, tokens => 40 + 2) == 42);
constexpr int no_arrow = arrow_rhs!(1, 2);      // expected-error {{}}

