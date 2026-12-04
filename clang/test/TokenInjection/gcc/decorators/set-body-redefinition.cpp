// Converted from gcc/testsuite/g++.dg/decorators/set-body-redefinition.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// A redefinition of a function whose body came from set_body: after the
// usual "previously defined here", a note at the set_body call.

// clang: Clang names the function without its signature and words the note
// "previous definition is here".
#include <meta>

using namespace std::meta;

consteval decorator_result give (info f)
{
  set_body (f, ^^{ { return 1; } });	// expected-note {{body given by 'set_body' here}}
  return keep ();
}

struct C { @give int f (); };		// expected-note {{previous definition is here}}
int C::f () { return 2; }		// expected-error {{redefinition of 'f'}}

@give int g () { return 3; }		// expected-note {{previous definition is here}}
int g () { return 4; }			// expected-error {{redefinition of 'g'}}

// dg2lit: was { dg-prune-output "body set here" }
