// Converted from gcc/testsuite/g++.dg/token-injection/bracket-rule-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// The bracket rule (user decision 2026-12-02, correction of 续二十五): in any
// bracketed scope, expanding or not expanding the macros inside must not
// change where the bracket that closes it is.  One expansion need not be
// balanced: a macro that opens a brace and one that closes it, used as a
// pair in the same scope, are fine.  Here: such pairs in deferred regions of
// function templates (round 3: every macro call there waits).

#include <meta>
using seq = std::meta::token_sequence;

consteval seq obr(seq, seq) { return std::meta::tokenize("{"); }
consteval seq cbr(seq, seq) { return std::meta::tokenize("}"); }
consteval seq oparen(seq, seq) { return std::meta::tokenize("("); }
consteval seq cparen(seq, seq) { return std::meta::tokenize(")"); }
struct S { int v; };
consteval seq mobr(seq, seq) { return std::meta::tokenize("{"); }

// Not a template.
int f0() { int r = 0; obr!() int s = 2; r = s; cbr!() return r; }

// In a function template: the pair is in one deferred region.
template <class T> int f1() { int r = 0; obr!() int s = 3; r = s; cbr!() return r; }

// In a nested block, and with a dependent receiver.
template <class T> int f2(T t) {
  int r = 0;
  if (t.v) { t.mobr!() int s = t.v; r = s; cbr!() }
  return r;
}

// Parentheses.
template <class T> int f3() { return oparen!() 2 + 3 cparen!() * 2; }

// Nested pairs.
template <class T> int f4() {
  int r = 0;
  obr!() obr!() r = 5; cbr!() r += 1; cbr!()
  return r;
}

int main() {
  if (f0() != 2) return 1;
  if (f1<int>() != 3) return 2;
  if (f2(S{4}) != 4) return 3;
  if (f3<int>() != 10) return 4;
  if (f4<int>() != 6) return 5;
  return 0;
}
