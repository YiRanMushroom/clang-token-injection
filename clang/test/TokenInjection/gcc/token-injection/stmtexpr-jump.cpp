// Converted from gcc/testsuite/g++.dg/token-injection/stmtexpr-jump.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Block expressions under -ftoken-injection: return, break, continue and goto out of a block expression destroy what the block constructed and the temporaries of the enclosing full-expression built before it; constant evaluation follows the same jumps

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

int log_[32];
int nlog;

struct S
{
  int id;
  S (int i) : id (i) { log_[nlog++] = id; }
  ~S () { log_[nlog++] = -id; }
};

int g (int) { return 0; }

int
early (bool b)
{
  int r = g (S (1).id) + ({ S s (2); if (b) return 7; s.id; }) + S (3).id;
  return r;
}

int
loop ()
{
  int sum = 0;
  for (int i = 0; i < 4; ++i)
    sum += S (10).id * 0 + ({ S s (i); if (i == 1) continue; if (i == 3) break; i; });
  return sum;
}

constexpr int
ce (int a)
{
  int s = 0;
  for (int i = 0; i < a; ++i)
    s += ({ if (i == 2) continue; if (i == 5) break; int t = i * 10; t; });
  return ({ if (s > 1000) return -1; s; });
}
static_assert (ce (4) == 40);
static_assert (ce (9) == 80);

void
check (const int *e, int n)
{
  CHECK (nlog == n);
  for (int i = 0; i < n; ++i)
    CHECK (log_[i] == e[i]);
  nlog = 0;
}

int
main ()
{
  nlog = 0;
  CHECK (early (true) == 7);
  { int e[] = { 1, 2, -2, -1 }; check (e, 4); }
  CHECK (early (false) == 5);
  { int e[] = { 1, 2, -2, 3, -3, -1 }; check (e, 6); }
  CHECK (loop () == 2);
  { int e[] = { 10, 0, -0, -10, 10, 1, -1, -10, 10, 2, -2, -10, 10, 3, -3, -10 };
    check (e, 16); }
}
