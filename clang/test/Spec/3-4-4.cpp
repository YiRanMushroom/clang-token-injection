// recon/spec/behavior.md 3.4, example 4: the last parameter may be ...: after the parameters before it the call ends, or continues with a comma and anything at all.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq log_impl(seq, seq a) { return ^^{ do_log(\(a)) }; }
consteval log!(int level, ...) = log_impl;

// Added: do_log. The inserted tokens are `do_log(1, for x in xs)` for the
// third call, so do_log is a macro called without ! (3.10); its result tells
// which tokens it received. It is declared after the literal in log_impl:
// declared before it, this compiler calls do_log already where the literal is
// written, with the tokens `(\(a))` (reported apart, see 3.10).
consteval seq do_log_impl(seq, seq a) {
  if (a == ^^{ (1) }) return ^^{ 1 };
  if (a == ^^{ (1, "x", y) }) return ^^{ 2 };
  if (a == ^^{ (1, for x in xs) }) return ^^{ 3 };
  return ^^{ 0 };
}
consteval do_log(...) = do_log_impl;

constexpr int use() {   // added: a function around the statements
  int n = 0;
  n +=
log!(1);                     // OK: nothing after the matched part
  n +=
log!(1, "x", y);             // OK
  n +=
log!(1, for x in xs);        // OK: the rest is not looked at
  return n;
}
static_assert(use() == 6);
static_assert(log!(1) == 1);
static_assert(log!(1, "x", y) == 2);
static_assert(log!(1, for x in xs) == 3);
void use2() {
log!("a", 2);                // expected-error {{no macro 'log!' accepts the arguments}}
}
