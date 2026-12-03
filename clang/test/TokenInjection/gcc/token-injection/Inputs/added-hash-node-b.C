// Second translation unit of added-hash-node.C (and a test of its own):
// another S::Node, another content tag.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-freflection -ftoken-injection -O0" }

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

// { dg-final { scan-assembler "_Z3useN1S4NodeB19inj9c6e0f2b320e4304E:" } }
// { dg-final { scan-assembler "_ZTVN1S4NodeB19inj9c6e0f2b320e4304E:" } }
