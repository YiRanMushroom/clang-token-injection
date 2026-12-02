// Converted from gcc/testsuite/g++.dg/decorators/remove-function-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// std::meta::remove of a namespace-scope function: only by its own
// decorators, at its first declaration.

#include <meta>

using namespace std::meta;

consteval decorator_result drop (info f)
{
  remove (f);	// expected-error {{cannot remove 'int early(int)': it was declared before this declaration}}
  return keep ();
}

int early (int);	// expected-note {{earlier declaration of 'int early(int)'}}
@drop int early (int x) { return x; }	// expected-note {{in 'constexpr' expansion}}

int other ();

consteval decorator_result drop_other (info)
{
  remove (^^other);	// expected-error {{cannot remove 'int other()' here: a namespace-scope function can only be removed by its own decorators, at its first declaration}}
  return keep ();
}

@drop_other int third ();	// expected-note {{in 'constexpr' expansion}}

consteval {
  remove (^^other);	// expected-error {{cannot remove 'int other()' here}}
}

consteval void later (info f)
{
  remove (f);	// expected-error {{cannot remove 'int fin()' here}}
}

consteval decorator_result drop_later (info)
{
  return on_finalize (^^later);
}

@drop_later int fin ();	// expected-note {{in 'constexpr' expansion}}

consteval decorator_result drop_twice (info f)
{
  remove (f);
  remove (f);	// expected-error {{'int twice()' was already removed}}
  return keep ();
}

@drop_twice int twice ();	// expected-note {{in 'constexpr' expansion}}

// A use of a reflection of the removed function.
consteval decorator_result drop_and_use (info f)
{
  remove (f);
  return define_outside (^^{ int use_it () { return [: \(f) :] (); } });	// expected-error {{'int used()' was removed}}
}

@drop_and_use int used () { return 1; }

// A name lookup after the removal finds nothing.
@drop int gone () { return 1; }
int g1 = gone ();	// expected-error {{'gone' was not declared in this scope}}
namespace ns { @drop int nsg () { return 1; } }
int g2 = ns::nsg ();	// expected-error {{'nsg' is not a member of 'ns'}}

// Variables and aliases: the same rule.
consteval decorator_result drop_var (info v)
{
  remove (v);	// expected-error {{cannot remove 'var': it was declared before this declaration}}
  return keep ();
}
extern int var;	// expected-note {{earlier declaration of 'var'}}
@drop_var int var = 1;	// expected-note {{in 'constexpr' expansion}}
int other_var;
using Alias = int;
consteval { remove (^^other_var); }	// expected-error {{cannot remove 'other_var' here: a namespace-scope variable can only be removed by its own decorators}}
consteval { remove (^^Alias); }	// expected-error {{cannot remove 'using Alias = int' here: a namespace-scope alias can only be removed by its own decorators}}
void block ()
{
  @drop_var int local = 1;	// expected-note {{in 'constexpr' expansion}}
}
// expected-error@-13 {{'local' is not a member of a class and cannot be removed}}

// expected-note@-75 {{'int gone()' was removed here}}
// expected-note@-76 {{'int ns::nsg()' was removed here}}
// expected-note@-42 {{removed here}}
// expected-note@-33 {{removed here}}
// dg2lit: was { dg-prune-output "in token sequence injected here" }
