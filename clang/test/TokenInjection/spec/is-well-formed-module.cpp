// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wall --precompile -Xclang -verify m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wall -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wall -fsyntax-only -Xclang -verify plain.cpp

// Spec 2.7: what is_well_formed parsed leaves nothing behind: no module
// initializer, no unused-declaration warning at the end of the file. And a
// module interface can keep a tokenize result in a variable.

//--- m.cppm
module;
#include <meta>
export module m;
consteval {
  if (!std::meta::is_well_formed(^^{ int x; inline int y = 2; static void g(); namespace { int z; } export int ex; export { int ex2; } }))
    throw "ill-formed";
  // Writing the module evaluates this initializer again, which lexes the
  // text into a new source buffer after the writer counted the buffers.
  auto kept = std::meta::tokenize("int k;");
  if (!std::meta::is_well_formed(kept))
    throw "k";
}
export int x = 1;
// expected-no-diagnostics

//--- use.cpp
import m;
int use() { return x; }
// expected-no-diagnostics

//--- plain.cpp
#include <meta>
consteval {
  if (!std::meta::is_well_formed(^^{ static int y; static void g(); static void h() {} namespace { int z; } }))
    throw "ill-formed";
}
int main() {}
// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Wall --precompile -Xclang -verify m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Wall -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Wall -fsyntax-only -Xclang -verify plain.cpp
