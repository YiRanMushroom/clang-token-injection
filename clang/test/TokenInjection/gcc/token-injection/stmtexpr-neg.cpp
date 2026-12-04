// Converted from gcc/testsuite/g++.dg/token-injection/stmtexpr-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// Block expressions under -ftoken-injection: the value is a prvalue (not assignable, no address); a jump into a block expression is ill-formed; outside a function body a block expression is still an error
// clang: Clang's wording; -Wno-switch-unreachable dropped (no such Clang
// warning). A jump into a block expression is reported at the jump, with a
// note at the target.

int i = ({ 1; });		// expected-error {{statement expression not allowed at file scope}}

void
f (int k)
{
  int a = 0;
  ({ a; }) = 5;			// expected-error {{expression is not assignable}}
  int *p = &({ a; });		// expected-error {{cannot take the address of an rvalue}}
  (void) p;
  goto in;			// expected-error {{cannot jump from this goto statement to its label}}
  a = ({ in: 1; });		// expected-note {{jump enters a statement expression}}
  switch (k)
    {
      // clang: a block whose last statement is a case label has type void
      // in Clang (GCC: the type of the labelled expression); the program is
      // ill-formed either way.
      a = ({ case 2: 3; });	// expected-error {{cannot jump from switch statement to this case label}} expected-note {{jump enters a statement expression}} expected-error {{assigning to 'int' from incompatible type 'void'}}
    }
}
