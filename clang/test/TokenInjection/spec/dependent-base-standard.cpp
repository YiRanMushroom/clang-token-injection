// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=pch -Xclang -verify-ignore-unexpected=note -include-pch body.pch use.cpp

// recon/spec/behavior.md 3a.1 (with -fexperimental-macro-support, where a block of a template runs at each instantiation): unqualified names in tokens parsed at an
// instantiation, macro names included, do not find members of a base that
// depends on a template parameter; this-> and a qualified name do. A base
// that add_base adds in a template's block is dependent exactly when its
// argument depends on a template parameter. F<int> and M<int> are
// instantiated in the header and F's members in the file (the mark on the
// base survives a PCH); P and A in the file.

//--- body.h
#pragma once
#include <meta>
using namespace std::meta;
using seq = token_sequence;
template <class T> struct B { int base_v = 1; };
struct Fixed { int fixed_v = 2; };
consteval seq at_ns(seq, seq) { return ^^{ 100 }; }
consteval seq at_base(seq, seq) { return ^^{ 10 }; }
consteval which!(...) = at_ns;
template <class T> struct MB { consteval which!(...) = at_base; };

// A block in a member function.
template <class T> struct F : B<T> {
  int bad() { consteval { queue_injection(^^{ return base_v; }); } }
  int good() { consteval { queue_injection(^^{ return this->base_v + F::base_v; }); } }
};
// A pack expansion of bases.
template <class... Ts> struct P : Ts... {
  consteval { queue_injection(^^{ int bad() { return base_v; } }); }
};
// add_base with a dependent and a fixed argument.
template <class T> struct A {
  consteval { add_base(^^A, ^^B<T>); }
  consteval { add_base(^^A, ^^Fixed); }
  consteval { queue_injection(^^{ int bad() { return base_v; } int good() { return fixed_v + this->base_v; } }); }
};
// A macro name: the member macro of the dependent base is not found.
template <class T> struct M : MB<T> {
  consteval { queue_injection(^^{ static constexpr int inj = which!(1); }); }
};
inline int classes() { return sizeof(F<int>) + M<int>::inj; }

//--- use.cpp
// From the PCH too the tokens of a block are at the block (spec 0.3a).
int f1 = F<int>{}.good();
int f2 = F<int>{}.bad();     // expected-error@body.h:14 {{explicit qualification required to use member 'base_v' from dependent base class}} pch-error@body.h:14 {{explicit qualification required to use member 'base_v' from dependent base class}}
int p1 = P<B<int>>{}.bad();  // expected-error@body.h:19 {{explicit qualification required to use member 'base_v' from dependent base class}} pch-error@body.h:19 {{explicit qualification required to use member 'base_v' from dependent base class}}
int a1 = A<int>{}.good();
int a2 = A<int>{}.bad();     // expected-error@body.h:25 {{explicit qualification required to use member 'base_v' from dependent base class}} pch-error@body.h:25 {{explicit qualification required to use member 'base_v' from dependent base class}}
static_assert(M<int>::inj == 100);
