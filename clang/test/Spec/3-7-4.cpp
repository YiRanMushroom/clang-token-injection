// recon/spec/behavior.md 3.7, example 4: a macro declared after the template is not a candidate, also when it would be more exact.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Changed: the declaration has its body here, since the call below is expanded where k2 is defined.
@std::meta::macro consteval seq note(seq, seq) { return ^^{ 10 }; }      // note!(...), before the template
consteval seq note_int(seq, seq) { return ^^{ 20 }; }

template <class T>
constexpr int k2(T t) { return note!(t); }           // note!(...), expanded here (changed for the check: returns it)

consteval note!(int) = note_int;                     // after the template
constexpr int h2() { return k2(1); }                 // still note!(...)
static_assert(h2() == 10);
static_assert(note!(1) == 20);                       // outside of the template the more exact one is chosen
