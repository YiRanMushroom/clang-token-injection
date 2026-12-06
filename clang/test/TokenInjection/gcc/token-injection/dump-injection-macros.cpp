// Converted from gcc/testsuite/g++.dg/token-injection/dump-injection-macros.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-lang-dump (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// -fdump-lang-injection (IMPLEMENTATION_NOTES, "Dumps"): one record per
// macro expansion, every kind, with the expansion formatted; an expansion
// inside an expansion is indented one level more; entity and value tokens
// are marked.

#include <meta>

using seq = std::meta::token_sequence;

namespace ns {
  consteval seq make_getter (seq, seq args)
  {
    return ^^{ int get () const { if (true) { return \(args); } return 0; } };
  } consteval make_getter!(...) = make_getter;
}

struct P { int v; };
consteval seq dbl (seq r, seq) { return ^^{ ((\(r)).v * 2) }; } consteval dbl!(this auto&&, ...) = dbl;
consteval seq plus_impl (seq r, seq a) { return ^^{ (\(r)).v + (\(a)).v }; }
consteval operator+(P, P) = plus_impl;
consteval seq twice_impl (seq, seq args) { return ^^{ (\(args)) * 2 }; }
consteval twice!(int) = twice_impl;

// An expansion that is another macro call: nested.
consteval seq answer (seq, seq) { return ^^{ twice!(21) }; } consteval answer!(...) = answer;

// Entity and value tokens.
consteval seq typed (seq, seq) { return ^^{ \(^^P) q = {\(std::meta::reflect_constant(42))}; }; } consteval typed!(...) = typed;

consteval seq three_impl (seq, seq) { return ^^{ 3 }; } consteval three!(...) = three_impl;

struct S {
  int x;
  ns::make_getter!(x)
};

int use ()
{
  P p{4};
  int a = p.dbl!();
  int b = p + p;
  int c = three!;
  int d = answer!();
  typed!();
  return a + b + c + d + p.v;
}

// dg2lit: was { dg-final { scan-lang-dump {^;; -fdump-lang-injection, format 1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:raw ns::make_getter at [^\n]*dump-injection-macros.C:36:7\n  \| int get \(\) const \{\n  \|   if \(true\) \{\n  \|     return x;\n  \|   \}\n  \|   return 0;\n  \| \}\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:receiver dbl at [^\n]*:42:13\n  \| \(\(p\)\.v \* 2\)\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:operator operator\+ at [^\n]*:43:13 impl plus_impl\n  \| \(p\)\.v \+ \(p\)\.v\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:variable three at [^\n]*:44:11\n  \| 3\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:raw answer at [^\n]*:45:11\n  \| twice!\(21\)\n  #[0-9]+ macro:expr twice at [^\n]*:27:46 impl twice_impl\n    \| \(21\) \* 2\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:raw typed at [^\n]*:46:3\n  \| P /\*entity\*/ q = [{]std::meta::reflect_constant\(42\) /\*entity\*/[}];\n} "injection" } }
