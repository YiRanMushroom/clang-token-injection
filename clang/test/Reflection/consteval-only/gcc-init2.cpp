// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init2.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// Clang also rejects the call of the invalid consteval function f.



// Test various forms of initialization with reflections.  Invalid.

consteval void
f ()
{
  constexpr static auto srefl = ^^int;
  constexpr auto *p = &srefl;
  constexpr auto **q = &p; // expected-error {{variable 'q' with type 'auto **const' has incompatible initializer of type 'const std::meta::info *const *'}}

}

void
g ()
{
  f (); // expected-error {{call to consteval function 'f' is not a constant expression}}
}
