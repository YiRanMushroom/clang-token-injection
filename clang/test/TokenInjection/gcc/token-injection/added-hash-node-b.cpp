// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-node-b.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -O0 -I %S/Inputs -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Second translation unit of added-hash-node.C (and a test of its own):
// another S::Node, another content tag.

#include <meta>

static consteval std::meta::token_sequence
node ()
{
  return ^^{
    struct Node {
      long a;
      virtual int get () const { return int (a) * 10; }
    };
  };
}

#include "added-hash-node.h"

int use (S::Node n) { return n.get (); }

int
b_use ()
{
  S::Node n;
  n.a = 3;
  return use (n);
}

// dg2lit: was { dg-final { scan-assembler "_Z3useN1S4NodeB19inj9c6e0f2b320e4304E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZTVN1S4NodeB19inj9c6e0f2b320e4304E:" } }
