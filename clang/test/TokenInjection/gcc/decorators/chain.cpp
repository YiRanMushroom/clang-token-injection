// Converted from gcc/testsuite/g++.dg/decorators/chain.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators — @a @b decl: the decorators run in the order written (a, then b); all run on the real class while it is open, and each sees what the previous ones added (open-entity design; the constify cases are in chain-needs-remove.C)

#include <meta>
#include <type_traits>

using namespace std::meta;

// Adds a member `extra`.
consteval decorator_result add_extra(info) {
  return add_members(^^{ int extra {}; });  // expected-error {{redeclaration}}
}
// Records how many data members it saw.
consteval decorator_result count(info cls) {
  auto n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int seen = \(std::meta::reflect_constant(n)); });
}

// Order matters: the decorator written first runs first, the next one sees
// its members.
@add_extra @count struct C { int a; int b; };
@count @add_extra struct D { int a; int b; };
static_assert(C::seen == 3 and std::is_same_v<decltype(C::extra), int>);
static_assert(D::seen == 2);
@add_extra @add_extra struct E { int a; };     // expected-note {{in token sequence injected here}}  the second one declares `extra` again

// The decorators see the real class: a member naming it names the class
// itself.
consteval decorator_result self_ptr(info cls) {
  return add_members(^^{ \(cls)* self {}; });
}
@add_extra @self_ptr @count struct F { int a; };
static_assert(F::seen == 3);
static_assert(std::is_same_v<decltype(F::self), F*>);
static_assert(type_of(^^F::self) == ^^F*);

// identifier_of the class is its name for every decorator.
consteval decorator_result name_is_h(info cls) {
  if (identifier_of(cls) != "H") throw "unexpected name";
  return keep();
}
@name_is_h @name_is_h struct H { int a; };

// A failing decorator stops the chain; the error is reported at the
// decorators; what the decorators before it did stays.
consteval decorator_result refuse(info) { throw "refused"; }
@add_extra @refuse @count struct I { int a; };       // expected-error {{uncaught exception}}
template <class T> concept has_seen = requires { T::seen; };
static_assert(std::is_same_v<decltype(I::extra), int> and not has_seen<I>);

// Added members are parsed at once.
consteval decorator_result broken(info) { return add_members(^^{ int ; ; = }); } // expected-error {{does not declare anything}}
// expected-error@-1 {{expected unqualified-id}}
consteval decorator_result ignore(info) { return keep(); }
@ignore @broken struct J { };                           // expected-note {{in token sequence injected here}}
