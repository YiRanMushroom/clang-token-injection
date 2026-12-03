// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -O0 -I %S/Inputs %s %S/Inputs/added-hash-tu-b.cc -o %t
// RUN: %t
// Symbol names of added members across translation units: both add same,
// counter and bump with the same tokens (at other lines, in another
// order), so they are one entity: one address, one static data member, one
// static local variable.  Both add differs with different bodies: two
// entities, each translation unit calls its own, also through a pointer to
// member as a template argument.  Only this one adds only_in_a.
// call_differs, an inline function of the shared header, has the same
// tokens in both whose name differs denotes different functions: an ODR
// violation as for handwritten code (no diagnostic required), and the
// linker keeps one copy.

#include <meta>

static consteval std::meta::token_sequence
added ()
{
  return ^^{
    int same () const { return x + 1; }
    static inline int counter = 0;
    static int bump () { static int n = 0; return ++n; }
    int differs () const { return x + 1000; }
    int only_in_a () const { return 7; }
  };
}

#include "added-hash-tu.h"

using pmf = int (Shared::*) () const;
pmf b_same ();
int *b_counter ();
int b_bump ();
int b_differs (const Shared &);
int b_call_differs (const Shared &);
int b_template (const Shared &);
int b_template_same (const Shared &);

int
main ()
{
  Shared s;
  // The same tokens: one entity.
  if (&Shared::same != b_same () || &Shared::counter != b_counter ())
    __builtin_abort ();
  if (Shared::bump () != 1 || b_bump () != 2 || Shared::bump () != 3)
    __builtin_abort ();
  Shared::counter = 5;
  if (*b_counter () != 5)
    __builtin_abort ();
  // Different tokens: each its own, directly and through the template.
  if (s.differs () != 1010 || b_differs (s) != 2010)
    __builtin_abort ();
  if (call_member<&Shared::differs> (s) != 1010 || b_template (s) != 2010)
    __builtin_abort ();
  if (call_member<&Shared::same> (s) != 11 || b_template_same (s) != 11)
    __builtin_abort ();
  // Added here only.
  if (s.only_in_a () != 7)
    __builtin_abort ();
  // The inline function: one copy of the two.
  int t = call_differs (s), u = b_call_differs (s);
  if (t != u || (t != 1010 && t != 2010))
    __builtin_abort ();
}
