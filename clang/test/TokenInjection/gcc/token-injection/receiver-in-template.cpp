// Converted from gcc/testsuite/g++.dg/token-injection/receiver-in-template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10, project form (receiver macro) — t.name!(...) inside a template, with a type-dependent t, is looked up and expanded at instantiation
// PROJECT DESIGN (user decision 2026-12-02): the member macros of the
// receiver's class come first, so with a type-dependent receiver nothing
// is decided at the template definition, as for a hand-written call t.name(...).

#include <meta>

using seq = std::meta::token_sequence;

consteval auto size(seq receiver, seq) -> seq { return ^^{ (\(receiver)).size() }; }
consteval auto plus(seq receiver, seq args) -> seq { return ^^{ ((\(receiver)) + (\(args))) }; }
consteval auto ntok(seq receiver, seq) -> seq { return ^^{ \(std::meta::reflect_constant(receiver.size())) }; }

struct Two { constexpr int size() const { return 2; } };
struct Five { constexpr int size() const { return 5; } };

// The important case: one template, several receiver types.
template <class T>
constexpr int size_of(const T& t) { return t.size!(); }
static_assert(size_of(Two{}) == 2);
static_assert(size_of(Five{}) == 5);

// Pointer, member of a dependent object, generic lambda.
template <class T>
constexpr int through(const T* p) { return (*p).size!() + p->size(); }
constexpr Two two;
static_assert(through(&two) == 4);

template <class T>
struct Holder {
  T held;
  constexpr int n() const { return held.size!(); }
  constexpr int m() const { return this->held.size!(); }
};
static_assert(Holder<Five>{}.n() == 5 and Holder<Five>{}.m() == 5);

constexpr auto lam = [](auto v, auto w) { return v.plus!(w); };
static_assert(lam(1, 2) == 3);
static_assert(lam(1.5, 2) == 3.5);

// The macro runs once per specialization and sees the tokens `t`,
// whatever T is.
template <class T>
constexpr int tokens(T t) { return t.ntok!(); }
static_assert(tokens(0) == 1 and tokens(Two{}) == 1);

// Nothing is reported without an instantiation; an error in the expansion
// comes at instantiation.
template <class T>
int never_instantiated(T t) {
  return t.no_such_macro!();
}
template <class T>
constexpr int needs_size(T t) { return t.size!(); }
constexpr int bad = needs_size(0);

// The raw-token macro in scope is looked up by name at the definition (as
// an unqualified name in hand-written code); ADL does not apply to it.
template <class T>
constexpr int early(T t) { return t.later!(); }
consteval auto later(seq receiver, seq) -> seq { return receiver; }

// clang: a call with a type-dependent receiver is expanded at the definition
// clang: until T3-DEPMAC (GCC: at the instantiation), so a macro that is
// clang: not found at the definition may still be an expression macro found by
// clang: argument-dependent lookup at the instantiation: not implemented yet.
// expected-error@54 {{the call of expression macro 'no_such_macro' depends on a template parameter; such calls are not implemented yet}}
// expected-error@63 {{the call of expression macro 'later' depends on a template parameter; such calls are not implemented yet}}
// clang: Clang's wording; the error in the expansion is reported at the call.
// expected-error@57 {{member reference base type 'int' is not a structure or union}}
// expected-error@58 {{constexpr variable 'bad' must be initialized by a constant expression}}
