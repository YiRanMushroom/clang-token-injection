// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-discard.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -O0 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Symbol names of added members and discarded entities: an added member
// function that its own decorator discards has internal linkage and the
// ABI tag "discardedN" only (it needs no content tag); a function that the
// decorator generated still calls it; an added member next to it keeps its
// content tag.

#include <meta>
using namespace std::meta;

consteval decorator_result dis (info) { return discard (); }
consteval decorator_result caller (info f)
{
  return define_outside (^^{
    int \(id("call_", identifier_of (f))) (const S &s) { return s.\(id(identifier_of (f))) (); }
  });
}

struct S {
  int x = 1;
  consteval {
    queue_injection (^^{
      @dis @caller int f () const { return x + 10; }
      int kept () const { return x + 20; }
    });
  }
};

int use (const S &s) { return call_f (s) + s.kept (); }

// dg2lit: was { dg-final { scan-assembler "_ZNK1S1fB10discarded1Ev:" } }
// dg2lit: was { dg-final { scan-assembler-not "globl\[ \t\]+_ZNK1S1fB10discarded1Ev" } }
// dg2lit: was { dg-final { scan-assembler-not "_ZNK1S1fB\[0-9\]+discarded1B19inj" } }
// dg2lit: was { dg-final { scan-assembler-not "_ZNK1S1fB19inj" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S4keptB19inj\[0-9a-f\]{16}Ev:" } }
