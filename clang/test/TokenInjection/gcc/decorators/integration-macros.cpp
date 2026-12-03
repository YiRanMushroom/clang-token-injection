// Converted from gcc/testsuite/g++.dg/decorators/integration-macros.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fproc-macro -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Integration (X2 with the mainline round 2026-12-02 b): macro calls in a decorated class body and in the members a decorator adds; dependent macro calls in member templates (rest-of-block deferral) in the class, non-template and class template; a macro declared after the class is rejected in a deferred region of the class

#include <meta>

using seq = std::meta::token_sequence;

consteval auto int_ty(seq, seq) -> seq { return ^^{ int }; }
consteval auto dbl(seq, seq a) -> seq { return ^^{ ((\(a)) * 2) }; }
// A raw-token macro with the name of an ordinary member function: `!`
// matches macros only.
consteval auto size(seq r, seq) -> seq { return ^^{ (\(r)).size() * 10 }; }
struct Two { constexpr int size() const { return 2; } };

// Adds a member with a macro call to the open class.
consteval std::meta::decorator_result copy(std::meta::info)
{
  return std::meta::add_members(^^{
    public:
      constexpr int added() const { return dbl!(a); }
  });
}

// (1) A macro in type position of the written body, and one in the added
// tokens.
// (2) A member template whose body has a dependent receiver call: the
// rest of its block is deferred.
@copy struct P {
  int_ty!() a;
  template <class U> constexpr int get(U u) const { int x = u.size!(); return x + a; }
  constexpr int nondep() const { Two t; return t.size!() + dbl!(a); }
};
static_assert(std::meta::type_of(^^P::a) == ^^int);
static_assert(P{1}.get(Two{}) == 21);
static_assert(P{1}.nondep() == 22 && P{4}.added() == 8);

// The same in a class template: the decorator runs on each specialization
// while it is open (the added members are parsed into it, M6), the member
// template still defers.
template <class T>
@copy struct Box {
  T a;
  template <class U> constexpr int get(U u) const { int x = u.size!(); return x + a; }
  constexpr int nondep() const { Two t; return t.size!() + dbl!(a); }
};
static_assert(Box<int>{5}.get(Two{}) == 25);
static_assert(Box<long>{3}.nondep() == 26 && Box<short>{7}.added() == 14);

// (3) A raw-token macro declared after the class, used in a deferred
// region: rejected when the class's member template is instantiated, as
// in an ordinary template.
@copy struct Late {
  int a;
  template <class U> constexpr int get(U u) const { return u.later!() + a; } // expected-error {{macro 'later' was not declared at the point of definition of the template}}
};
consteval auto later(seq, seq) -> seq { return ^^{ 1 }; }
constexpr int use_late = Late{1}.get(Two{});
// dg2lit: was { dg-prune-output "in token sequence injected here" }
// dg2lit: was { dg-prune-output "is declared here, after the template" }
// dg2lit: was { dg-prune-output "in expansion of macro" }
