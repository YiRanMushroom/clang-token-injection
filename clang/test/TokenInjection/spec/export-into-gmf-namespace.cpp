// Tokens injected into a namespace become members of the module unit the
// injection is in, as if the namespace were reopened there: they can export
// names of a namespace first declared in the global module fragment
// (FIX-INJECT-EXPORT-GMF-NAMESPACE; recon/spec/behavior.md 2.2, 5).

// REQUIRES: cxx-stdlib-run
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} %{cxx-stdlib-run} -fmodule-file=m=m.pcm use.cpp m.pcm -o use
// RUN: ./use
// RUN: %{cc} -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify bad.cpp

//--- n.h
namespace N {
int f();
struct S { int v; };
S operator+(S, S);
namespace in { int g(); }
} // namespace N

//--- m.cppm
module;
#include <meta>
#include "n.h"
export module m;
consteval {
  std::meta::queue_injection(^^N, ^^{
    export using N::f;
    export using N::S;
    export using N::operator+;
    export int added() { return 7; }
    int hidden();
  });
  std::meta::queue_injection(^^N::in, ^^{ export using N::in::g; });
}

//--- use.cpp
import m;
int N::f() { return 1; }
int N::in::g() { return 2; }
N::S N::operator+(N::S a, N::S b) { return {a.v + b.v}; }
int main() {
  N::S a{1}, b{2};
  return N::f() + N::in::g() + N::added() + (a + b).v - 13;   // operator+ by argument-dependent lookup
}

//--- bad.cpp
import m;
int x = N::hidden();   // expected-error {{declaration of 'hidden' must be imported from module 'm' before it is required}}
// expected-note@*:* 1+ {{}}
