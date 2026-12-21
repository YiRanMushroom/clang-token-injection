// recon/spec/behavior.md 3.7, example 4: a call expanded at the definition stays as it is, also when a macro
// declared later would be more exact.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;
consteval seq note_int(seq, seq) { return ^^{ 20 }; }   // added: the implementation

@std::meta::macro consteval seq note(seq, seq) { return ^^{ 0 }; }   // note!(...), before the template

template <class T>
constexpr int k2(T t) { return note!(t); }           // only raw candidates: note!(...), expanded here (changed for the check: returns it)

consteval note!(int) = note_int;                     // after the template
constexpr int h2() { return k2(1); }                 // still note!(...) (changed for the check: constexpr, returns it)
static_assert(h2() == 0);
int n = note!(1);   // expected-error {{argument 1 of the call of macro 'note!' is '...' in a declaration found for the call and has a written type in another}} (added: both are found now; 3.4, no mixing)
