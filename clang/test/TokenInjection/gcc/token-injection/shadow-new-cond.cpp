// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-cond.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Hiding marker in and against conditions and init-statements: a marked variable in the outermost block of an if/switch/for/while may redeclare a name of its init-statement or condition; marked conditions and for-range declarations read the earlier variable in their initializer; structured bindings mark each name on its own

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

struct P { int a, b; };

int
main ()
{
  int v = 3;
  if (int new v = v + 1)	// condition: the outer v
    {
      CHECK (v == 4);
      int new v = v * 2;	// outermost block of the controlled statement
      CHECK (v == 8);
    }
  CHECK (v == 3);

  if (int w = v; w > 0)
    {
      int new w = w + 100;
      CHECK (w == 103);
    }

  switch (int s = v)
    {
    case 3:
      {
	int new s = s + 1;
	CHECK (s == 4);
      }
      break;
    default:
      __builtin_abort ();
    }

  int total = 0;
  for (int i = 0; i < 3; ++i)
    {
      int new i = i * 10;	// redeclares the for-init name
      total += i;
    }
  CHECK (total == 30);

  int n = 2;
  while (int new n = n - 1)	// the outer n, every iteration
    {
      CHECK (n == 1);
      int new n = 0;
      total += 1 + n;
      if (total > 31)
	break;
    }
  CHECK (total == 32);

  int arr[] = { 1, 2, 3 };
  int sum = 0;
  for (int new arr : arr)	// the range is the array
    sum += arr;
  CHECK (sum == 6);

  for (int k = 0; int new k : arr)	// hides the init-statement name
    sum += k;
  CHECK (sum == 12);

  P p { 1, 2 };
  int a = 10, b = 20;
  {
    auto [new a, b] = P { a, p.b };	// a is the outer a (10)
    CHECK (a == 10 && b == 2);
  }
  auto [new a, c] = P { a + 1, b };	// same block: the earlier a
  CHECK (a == 11 && c == 20);
  auto [new a, new b] = P { b, a };	// swap through the earlier names
  CHECK (a == 20 && b == 11);
  return 0;
}
