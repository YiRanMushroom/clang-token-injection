// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Hiding marker `new' before a declarator-id: a marked variable hides a visible variable of the same name (same block, enclosing block, parameter); in its initializer the name denotes the earlier variable; two distinct objects destroyed in reverse order; `new' with nothing to hide has no effect; only the marked declarator of a declaration is marked; ptr-operators come first; lambdas keep what they captured

int log_[64];
int nlog;

struct R
{
  int v;
  R (int x) : v (x) { log_[nlog++] = v; }
  R (const R &o) : v (o.v + 1000) { log_[nlog++] = v; }
  ~R () { log_[nlog++] = -v; }
};

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

int
same_block ()
{
  int v = 1;
  int *first = &v;
  auto new v = v + 1;		// initializer reads the first v
  CHECK (v == 2 && *first == 1 && first != &v);
  auto new v = v * 10;		// and again
  CHECK (v == 20 && *first == 1);
  return v;
}

int
param (int n)
{
  auto new n = n * 2;		// hides the parameter in the outermost block
  return n;
}

int
enclosing ()
{
  int x = 5;
  {
    int new x = x + 1;		// the outer x
    CHECK (x == 6);
  }
  return x;
}

int
nothing_hidden ()
{
  auto new fresh = 7;		// first declaration: no effect
  int new self = sizeof (self);	// as today: names the variable being declared
  return fresh + self - (int) sizeof (int);
}

int
one_declarator ()
{
  int a = 1, b = 2;
  {
    // Only a is marked: b = b reads the new (inner, uninitialized) b
    // today, so use something else to keep the test defined.
    int new a = a + 10, c = a;
    CHECK (a == 11 && c == 11);
  }
  return a + b;
}

int
ptr_ref ()
{
  int buf[4] = { 1, 2, 3, 4 };
  int *p = buf;
  int *new p = p + 1;		// the earlier p
  CHECK (*p == 2);
  int &r = buf[0];
  int &new r = r;		// binds to the earlier r's object
  r = 9;
  CHECK (buf[0] == 9);
  const int *const new p = p + 1;
  CHECK (*p == 3);
  return *p;
}

void
destruction ()
{
  nlog = 0;
  {
    R x (1);
    R new x (x.v + 1);		// 2, the earlier x is 1
    R new x = x;		// copy of the 2: 1002
  }
  int expect[] = { 1, 2, 1002, -1002, -2, -1 };
  CHECK (nlog == 6);
  for (int i = 0; i < 6; ++i)
    CHECK (log_[i] == expect[i]);
}

void
lambdas ()
{
  int v = 1;
  auto by_ref = [&v] { return v; };
  auto by_copy = [v] { return v; };
  auto implicit = [&] { return v; };
  int new v = 2;
  auto after = [&] { return v; };
  CHECK (by_ref () == 1 && by_copy () == 1 && implicit () == 1);
  CHECK (after () == 2);
  // In the initializer, a capture of the name captures the earlier one.
  auto f = [] { return 10; };
  auto new f = [&f] { return f () + 1; };
  CHECK (f () == 11);
}

int
static_local ()
{
  static int k = 3;
  static int new k = k + 1;
  return k;
}

constexpr int
ce (int n)
{
  int v = n;
  int new v = v * 3;
  {
    int new v = v + 1;
    n = v;
  }
  return n + v;
}
static_assert (ce (2) == 13);

int
main ()
{
  CHECK (same_block () == 20);
  CHECK (param (4) == 8);
  CHECK (enclosing () == 5);
  CHECK (nothing_hidden () == 7);
  CHECK (one_declarator () == 3);
  CHECK (ptr_ref () == 3);
  destruction ();
  lambdas ();
  CHECK (static_local () == 4);
}
