// Converted from gcc/testsuite/g++.dg/token-injection/meta-error-at.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::error_at, warning_at, note_at (user decision 2026-12-02): a
// diagnostic at the source location of the first token of a sequence;
// error_at does not stop the evaluation, so several errors can be
// reported; warning_at is -Wmeta-diagnostics.

#include <meta>
#include <gtl/tokens>

using seq = std::meta::token_sequence;
using gtl::split_commas;

// A raw-token macro that rejects its second and third arguments, where
// they are written in the call, and returns the first.
consteval auto pick_first (seq, seq args) -> seq
{
  auto parts = split_commas (args);
  std::meta::error_at (parts[1], "second argument rejected");
  std::meta::error_at (parts[2], "third argument rejected too");
  return parts[0];
} consteval pick_first!(...) = pick_first;

constexpr int a = pick_first!(1, bad, worse);
// expected-error@-1 {{second argument rejected}}
// expected-error@-2 {{third argument rejected too}}
static_assert (a == 1);  // evaluation went on

// warning_at and note_at; the overloads for one token.
consteval auto warn_first (seq, seq args) -> seq
{
  std::meta::warning_at (args[0], "first token warned");
  std::meta::note_at (args, "argument noted");
  return args;
} consteval warn_first!(...) = warn_first;

constexpr int w = warn_first!(42);
// expected-warning@-1 {{first token warned}}
// expected-note@-2 {{argument noted}}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmeta-diagnostics"
constexpr int w2 = warn_first!(43);  // expected-note {{argument noted}}
#pragma GCC diagnostic pop

// A sequence made by the program has no source location of its own
// (tokenize): the location of the evaluation.
consteval int made ()
{
  std::meta::error_at (std::meta::tokenize ("x"), "made-up token");  // expected-error {{made-up token}}
  return 1;
}
constexpr int m = made ();

// An immediate invocation in an ordinary function is folded speculatively
// before it is evaluated; the error is emitted by the real evaluation only
// (checked by hand: one error in the output).
consteval int once ()
{
  std::meta::error_at (^^{ once_here }, "reported once");  // expected-error {{reported once}}
  return 2;
}
int
f ()
{
  return once ();
}
