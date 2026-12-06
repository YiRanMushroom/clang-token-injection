// Converted from gcc/testsuite/g++.dg/token-injection/macro-stmt-position.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.11, project form (raw-token macro) — a macro invocation at the start of a statement, whatever it expands to
// Every statement and declaration example in the paper writes `;` after the
// invocation although the expansion already ends in `;` or `}` (§3.6
// `define_op!(...);`, §3.11 `defer!{ ... };`, §3.12 `using_!(...);`), and does
// not say what that `;` is.  PROJECT DESIGN (milestones-r1.md, M4): the
// returned tokens are parsed in place, so the `;` is an ordinary token after
// the expansion.  DECIDED (M4): a `;` right after the invocation belongs to
// the expansion: (a) after an expansion that ends in `;` it is dropped,
// (b) an expansion without its final `;` is completed by it (the milestone
// example `assert_eq!(x + 1, y);` relies on this), (c) an invocation with no
// `;` after a complete expansion is also fine.  So `m!(x);` is one statement
// under if/else whether or not the expansion has its own `;`.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto stmt(seq, seq body) -> seq { return ^^{ \(body); }; } consteval stmt!(...) = stmt;
consteval auto bare(seq, seq body) -> seq { return ^^{ \(body) }; } consteval bare!(...) = bare; consteval bare!(this auto&&, ...) = bare;
consteval auto block(seq, seq body) -> seq { return ^^{ { \(body) } }; } consteval block!(...) = block;
consteval auto repeat3(seq, seq body) -> seq {
  return ^^{ for (int i_ = 0; i_ < 3; ++i_) { \(body) } };
} consteval repeat3!(...) = repeat3;

int main() {
  stmt!(int n = 1);           // expands to a declaration; (a)
  stmt!(n += 1);              // expands to an expression statement; (a)
  block!(n *= 2; n += 1;);    // expands to a compound statement; (a)
  repeat3!(n += 10;);
  if (n != 35) __builtin_abort();

  bare!(n += 1);              // (b)
  stmt!(n += 1)               // (c)
  if (n != 37) __builtin_abort();

  // Nested in control flow; the expansion is the controlled statement.
  if (n == 37)
    bare!(n = 0);
  else
    bare!(n = -1);
  if (n != 0) __builtin_abort();

  // (a) under if/else: the `;` is dropped, one statement.
  if (n == 0)
    stmt!(n = 3);
  else
    stmt!(n = -1);
  if (n != 3) __builtin_abort();
  n = 0;

  // The other bracket kinds (§3.9), as in the paper's defer!{ ... };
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
