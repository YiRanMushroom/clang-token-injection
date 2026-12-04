// Converted from gcc/testsuite/g++.dg/token-injection/add-base-init-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// add_base with an initializer: only user-provided constructors use it, so a class with an implicit or defaulted default constructor, or with constructors inherited from another base, is an error at completion (deleted ones are fine); errors in the initializer tokens are reported where a constructor uses them

// clang: Clang's wording for undeclared names.
#include <meta>
using namespace std::meta;

struct B { B(int); B(); };
struct Other { Other(int); };

struct Implicit {		// expected-error {{implicit default constructor of 'Implicit' does not use the initializer of the base 'B' added by 'add_base'}}
  consteval { add_base(^^Implicit, ^^B, ^^{ (1) }); }
  int x;
};

struct Defaulted {
  consteval { add_base(^^Defaulted, ^^B, ^^{ (1) }); }
  Defaulted() = default;	// expected-error {{defaulted default constructor of 'Defaulted' does not use the initializer}}
};

struct Deleted {
  consteval { add_base(^^Deleted, ^^B, ^^{ (1) }); }
  Deleted() = delete;
  Deleted(int) { }
};

struct User {
  consteval { add_base(^^User, ^^B, ^^{ (1) }); }
  User(int) { }
};

struct Inheriting {
  consteval {
    add_base(^^Inheriting, ^^Other);
    add_base(^^Inheriting, ^^B, ^^{ (2) });
  }
  using Other::Other;		// expected-error {{constructor of 'Inheriting' inherited from 'Other' does not use the initializer of the base 'B'}}
  Inheriting() : Other(0) { }
};

struct BadTokens {
  consteval { add_base(^^BadTokens, ^^B, ^^{ (undeclared_name) }); }	// expected-error {{use of undeclared identifier 'undeclared_name'}}
  BadTokens() { }
};

struct Trailing {
  consteval { add_base(^^Trailing, ^^B, ^^{ (1) 2 }); }	// expected-error {{}}
  Trailing() { }
};

// The default initializer names a parameter: fine for a constructor that
// has one, an error for one that has not.
struct Param {
  consteval { add_base(^^Param, ^^B, ^^{ (n) }); }	// expected-error {{use of undeclared identifier 'n'}}
  Param(int n) { }
  Param(long) { }
};

// dg2lit: was { dg-prune-output "declare a user-provided default constructor" }
// dg2lit: was { dg-prune-output "only user-provided constructors use it" }
// dg2lit: was { dg-prune-output "in token sequence injected here" }
