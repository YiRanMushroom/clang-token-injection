// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-node.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -O0 -I %S/Inputs %s %S/Inputs/added-hash-node-b.C -o %t
// RUN: %t
// Symbol names of added members: two translation units add different
// nested classes S::Node.  Each Node carries its own content tag, so do
// its members, its virtual table and type information, and use (S::Node),
// which both define (without the tags it would be defined twice).

#include <meta>

static consteval std::meta::token_sequence
node ()
{
  return ^^{
    struct Node {
      int a;
      virtual int get () const { return a + 1; }
    };
  };
}

#include "added-hash-node.h"

int use (S::Node n) { return n.get (); }

int b_use ();

int
main ()
{
  S::Node n;
  n.a = 1;
  if (use (n) != 2 || b_use () != 30)
    __builtin_abort ();
}

// dg2lit: was { dg-final { scan-assembler "_Z3useN1S4NodeB19inja25f043d2220f0aeE:" } }
// dg2lit: was { dg-final { scan-assembler "_ZTVN1S4NodeB19inja25f043d2220f0aeE:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S4NodeB19inja25f043d2220f0ae3getEv:" } }
