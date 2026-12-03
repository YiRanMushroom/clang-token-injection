// Converted from gcc/testsuite/g++.dg/token-injection/complete-class-add-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Additions to a complete class: what cannot be added (it would change the
// layout, the special member functions or the virtual functions); each
// error names the kind, and a note says the class is complete since its
// definition (or instantiation).  The additions come from the on_finalize
// of the class's own decorator; from anywhere else they are refused.

#include <meta>

using std::meta::queue_injection;
using std::meta::info;

// The class's own decorator adds from its on_finalize (only it may still
// add to the complete class).
template <std::meta::info F>
consteval std::meta::decorator_result fin (std::meta::info)
{ return std::meta::on_finalize (F); }

consteval void c0 (info c) { queue_injection (c, ^^{ int x; }); }			// expected-error {{cannot add a non-static data member to the complete class 'C'}}
consteval void c1 (info c) { queue_injection (c, ^^{ union { int u; }; }); }		// expected-error {{cannot add a non-static data member}}
consteval void c2 (info c) { queue_injection (c, ^^{ virtual void v (); }); }		// expected-error {{cannot add a virtual function to the complete class 'C'}}
consteval void c3 (info c) { queue_injection (c, ^^{ int g () const { return 1; } }); }	// expected-error {{cannot add a function that overrides a virtual function}}
consteval void c4 (info c) { queue_injection (c, ^^{ C (int); }); }			// expected-error {{cannot add a constructor to the complete class 'C'}}
consteval void c5 (info c) { queue_injection (c, ^^{ template <class T> C (T, T); }); }	// expected-error {{cannot add a constructor}}
consteval void c6 (info c) { queue_injection (c, ^^{ ~C (); }); }			// expected-error {{cannot add a destructor to the complete class 'C'}}
consteval void c7 (info c) { queue_injection (c, ^^{ C &operator= (const C &); }); }	// expected-error {{cannot add a copy assignment operator}}
consteval void c8 (info c) { queue_injection (c, ^^{ C &operator= (C &&); }); }	// expected-error {{cannot add a move assignment operator}}
consteval void c9 (info c) { queue_injection (c, ^^{ using B::g; }); }			// expected-error {{cannot add a using-declaration}}
consteval void c10 (info c) { queue_injection (c, ^^{ operator int () const; }); }	// allowed since adversarial round 1 (rule 9)

struct B { virtual int g () const { return 0; } };

@fin<^^c0> @fin<^^c1> @fin<^^c2> @fin<^^c3> @fin<^^c4> @fin<^^c5> @fin<^^c6> @fin<^^c7> @fin<^^c8> @fin<^^c9> @fin<^^c10>
struct C : B { int a; };		// expected-note {{'C' is complete since its definition}}
// After the rejected constructor the implicit default constructor can
// still be defined (it was an ICE in adjust_clone_args, KNOWN_ISSUES 447).
C c;


// A declarator after the class.
consteval void e0 (info c) { queue_injection (c, ^^{ int x; }); }	// expected-error {{cannot add a non-static data member to the complete class 'E'}}
@fin<^^e0> struct E { int a; } e;	// expected-note {{complete since its definition}}

// A decorated class.
consteval std::meta::decorator_result keep_it (std::meta::info) { return std::meta::keep (); }
consteval void k0 (info c) { queue_injection (c, ^^{ int x; }); }	// expected-error {{cannot add a non-static data member to the complete class 'K'}}
@fin<^^k0> @keep_it struct K { int k; };	// expected-note {{complete since its definition}}

// A class template specialization: the same rule.
consteval void x0 (info c) { queue_injection (c, ^^{ int y; }); }	// expected-error {{cannot add a non-static data member to the complete class 'X<int>'}}
consteval void x1 (info c) { queue_injection (c, ^^{ int f () const { return t; } }); }
template <class T> @fin<^^x0> @fin<^^x1> struct X { T t; };	// expected-note {{'X<int>' is complete since it was instantiated}}
X<int> xi;
consteval void x2 (info c) { queue_injection (c, ^^{ virtual void v (); }); }	// expected-error {{cannot add a virtual function to the complete class 'X<char>'}}
template <> @fin<^^x2> struct X<char> { int c; };	// expected-note {{'X<char>' is complete since its definition}}
int fi = xi.f ();

// Anyone but the class's own decorators: an error.
struct Z { int z; };			// expected-note {{'Z' defined here}}
consteval { queue_injection (^^Z, ^^{ int f () const { return z; } }); }	// expected-error {{'Z' is complete; only its own decorators can still add to it}}

// dg2lit: was { dg-prune-output "in token sequence injected here" }

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
