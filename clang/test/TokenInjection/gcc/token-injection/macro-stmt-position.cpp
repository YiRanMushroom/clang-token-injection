// Converted from gcc/testsuite/g++.dg/token-injection/macro-stmt-position.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// A macro call at the start of a statement, whatever it expands to.  Spec 3.1:
// the returned tokens are inserted exactly in place of the call, so a `;`
// written after the call is an ordinary token after the expansion: after an
// expansion that ends in `;` it is an empty statement, an expansion without
// its final `;` is completed by it.  Under if/else only one statement may
// stand, so there the call is written without a second `;`.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto stmt(seq, seq body) -> seq { return ^^{ \(body); }; } consteval stmt!(...) = stmt;
consteval auto bare(seq, seq body) -> seq { return ^^{ \(body) }; } consteval bare!(...) = bare; consteval bare!(this auto&&, ...) = bare;
consteval auto block(seq, seq body) -> seq { return ^^{ { \(body) } }; } consteval block!(...) = block;
consteval auto repeat3(seq, seq body) -> seq {
  return ^^{ for (int i_ = 0; i_ < 3; ++i_) { \(body) } };
} consteval repeat3!(...) = repeat3;

int main() {
  stmt!(int n = 1);           // a declaration, then an empty statement
  stmt!(n += 1);              // an expression statement, then an empty statement
  block!(n *= 2; n += 1;);    // a compound statement, then an empty statement
  repeat3!(n += 10;);
  if (n != 35) __builtin_abort();

  bare!(n += 1);              // completed by the `;`
  stmt!(n += 1)               // complete without one
  if (n != 37) __builtin_abort();

  // Nested in control flow; the expansion is the controlled statement.
  if (n == 37)
    bare!(n = 0);
  else
    bare!(n = -1);
  if (n != 0) __builtin_abort();

  // Under if/else: the expansion is the whole statement.
  if (n == 0)
    stmt!(n = 3)
  else
    stmt!(n = -1)
  if (n != 3) __builtin_abort();
  n = 0;

  // The other bracket kinds (spec 3.3).
  block!{ n = 7; };
  if (n != 7) __builtin_abort();

  // An expression statement that merely begins with an invocation.
  bare!(n) = 8;
  if (n != 8) __builtin_abort();
  bare!(n) += bare!(1) + 1;
  if (n != 10) __builtin_abort();

  // A label and a jump produced by expansions.
  int loops = 0;
  stmt!(again: ++loops)
  if (loops < 3) stmt!(goto again);
  if (loops != 3) __builtin_abort();
}
