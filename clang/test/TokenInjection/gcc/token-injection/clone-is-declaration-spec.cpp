// Converted from gcc/testsuite/g++.dg/token-injection/clone-is-declaration-spec.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — is_declaration_spec(r): true exactly for reflections produced by declaration_of and its transformations
// Listed in §4.1 only; no example uses it.

#include <meta>

void f(int);
struct S { virtual void g(); int data; };
template <class T> struct Tmpl { };
template <class T> void ft(T);
namespace ns { }

using namespace std::meta;

// Results of declaration_of and of the transformations.
static_assert(is_declaration_spec(declaration_of(^^f)));
static_assert(is_declaration_spec(declaration_of(^^S::g)));
static_assert(is_declaration_spec(declaration_of(^^ft)));
static_assert(is_declaration_spec(declaration_of(^^Tmpl)));            // class template head (§2.9)
static_assert(is_declaration_spec(make_override(declaration_of(^^S::g))));
static_assert(is_declaration_spec(make_noexcept(declaration_of(^^f))));
static_assert(is_declaration_spec(declaration_of(^^f, {.name = ^^{ h }})));

// Everything else.
static_assert(!is_declaration_spec(^^f));
static_assert(!is_declaration_spec(^^S::g));
static_assert(!is_declaration_spec(^^S));
static_assert(!is_declaration_spec(^^Tmpl));
static_assert(!is_declaration_spec(^^int));
static_assert(!is_declaration_spec(^^ns));
static_assert(!is_declaration_spec(^^S::data));
static_assert(!is_declaration_spec(std::meta::info()));

// DECIDED: what other <meta> queries answer for a declaration description.
// The paper introduces a new kind of info value and defines no query on it
// except is_declaration_spec and the fragment functions.  Assumed: it is not
// a function, type, template or variable; it has no identifier, no parent.
// Two descriptions are equal when they describe the same clone: same source,
// same naming, same transformations (a description is a value; nothing is
// cloned until it is interpolated).
constexpr info d1 = declaration_of(^^f);
constexpr info d2 = declaration_of(^^f);
static_assert(d1 == d1);
static_assert(d1 == d2);
static_assert(d1 != make_noexcept(d2));
static_assert(d1 != declaration_of(^^f, {.parameter_prefix = "a"}));
static_assert(d1 != ^^f);
static_assert(!is_function(d1));
static_assert(!is_type(d1));
static_assert(!is_template(declaration_of(^^ft)));
static_assert(!has_identifier(d1));
static_assert(!has_parent(d1));

// A description is a value that can be stored, passed around and returned
// like any reflection before it is interpolated.
consteval info pick(bool nothrow) {
  info d = declaration_of(^^f, {.name = ^^{ picked }});
  return nothrow ? make_noexcept(d) : d;
}
consteval { queue_injection(^^{ \(pick(true)) { } }); }
static_assert(noexcept(picked(0)));

// It cannot be spliced: it denotes no entity.
// TODO(diag): assumed to be rejected like splicing any non-entity reflection.
void use() {
  [:d1:](0);   // expected-error {{}}
}
