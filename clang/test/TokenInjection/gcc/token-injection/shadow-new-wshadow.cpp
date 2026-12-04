// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-wshadow.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -Wshadow -fsyntax-only -verify %s
// Hiding marker and -Wshadow: unmarked shadowing still warns; a marked declaration says it means to hide and does not
// clang: Clang's -Wshadow wording.

int glob;

void
f (int p)
{
  int x = p;			// expected-note {{previous declaration is here}}
  {
    int x = 1;			// expected-warning {{declaration shadows a local variable}}
    (void) x;
  }
  {
    int new x = x + 1;		// no warning
    int new p = p;		// no warning
    int new glob = 0;		// no warning
    (void) x; (void) p; (void) glob;
  }
}
