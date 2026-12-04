// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -Wno-vexing-parse -fsyntax-only -verify %s
// Hiding marker diagnostics: without `new' redeclaration stays an error; `new' on a function, a type, a parameter, a member, an extern or a namespace-scope variable is an error; a jump that bypasses a marked declaration with initialization is ill-formed as for any declaration
// clang: Clang's wording (a redeclared parameter or condition name is a
// "redefinition"; a jump over an initialization is reported at the goto or at
// the case label, with a note at the bypassed declaration); -Wno-switch-unreachable dropped (no
// such Clang warning).

int new g = 1;			// expected-error {{can only mark a variable}}

struct S
{
  int new m;			// expected-error {{can only mark a variable}}
};

void h (int new p);		// expected-error {{can only mark a variable}}

void
f (int n)			// expected-note {{previous definition is here}}
{
  int v = 1;			// expected-note {{previous definition is here}}
  int v = 2;			// expected-error {{redefinition}}
  int n = 3;			// expected-error {{redefinition}}
  int new fn ();		// expected-error {{can only mark a variable}}
  typedef int new T;		// expected-error {{can only mark a variable}}
  extern int new e;		// expected-error {{can only mark a variable}}
  if (int c = 1)		// expected-note {{previous definition is here}}
    {
      int c = 2;		// expected-error {{redefinition}}
    }
  try {} catch (int new x) {}	// expected-error {{can only mark a variable}}
}

int
jumps (int k)
{
  int v = 0;
  goto skip;			// expected-error {{cannot jump from this goto statement to its label}}
  int new v = 1;		// expected-note {{jump bypasses variable initialization}}
 skip:
  switch (k)
    {
      int new k = 2;		// expected-note {{jump bypasses variable initialization}}
    case 1:			// expected-error {{cannot jump from switch statement to this case label}}
      return k;
    }
  return v;
}
