// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-parse.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Hiding marker parsing: `new' marks a declarator-id only after decl-specifiers or ptr-operators of a declaration; a statement whose first name is a variable stays an expression (overloaded operator* with a new-expression), and a statement beginning with `new' stays a new-expression; `operator new' declarators are unaffected

#include <new>

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

struct P { int i = 7; };
struct X { int hits = 0; };
int operator* (X &x, P *p) { x.hits += p->i; delete p; return x.hits; }

struct A
{
  static void *operator new (std::size_t n) { return ::operator new (n); }
  static void operator delete (void *p) { ::operator delete (p); }
  int k = 3;
};

using T = int;

template<typename U>
int
in_template (U u)
{
  u * new P;			// U is a type parameter, u a variable: expression
  return u.hits;
}

int
main ()
{
  X t;
  t * new P;			// t is a variable: multiplication by a new-expression
  t *new P;
  CHECK (t.hits == 14);
  CHECK (in_template (t) == 21);

  new P;			// a new-expression statement (leaks one P)
  int *q = new int (4);
  T *new q = q;			// T is a type: declaration hiding q
  CHECK (*q == 4);
  delete q;

  A *a = new A;
  CHECK (a->k == 3);
  delete a;

  int new n = 1, *new m = &n;	// both declarators marked
  CHECK (*m == 1);
  return 0;
}
