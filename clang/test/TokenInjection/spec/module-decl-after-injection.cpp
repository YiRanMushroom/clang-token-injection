// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile block.cppm -o geo.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile macro.cppm -o geo2.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only impl.cpp -fmodule-file=geo=geo.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only user.cpp -fmodule-file=geo=geo.pcm -fmodule-file=geo2=geo2.pcm -Xclang -verify

// GAP-MODULE-DECL-AFTER-INJECTION: a module declaration right after a
// declaration that injects tokens (the last declaration of the global module
// fragment) is recognized: the injected tokens are read back together with
// the token after them, and are not tokens of the file between `export` and
// `module`.

//--- block.cppm
// expected-no-diagnostics
module;
#include <meta>
consteval { std::meta::queue_injection(^^{ int z; }); }
export module geo;
export int api();

//--- macro.cppm
// expected-no-diagnostics
module;
#include <meta>
@std::meta::macro
consteval std::meta::token_sequence decl(std::meta::token_sequence, std::meta::token_sequence a) {
  return ^^{ int \(a); };
}
decl!(w)
export module geo2;
export int api2();

//--- impl.cpp
// expected-no-diagnostics
module;
#include <meta>
consteval { std::meta::queue_injection(^^{ int z2; }); }
module geo;
int api() { return 1; }

//--- user.cpp
// expected-no-diagnostics
import geo;
import geo2;
int use = api() + api2();
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile block.cppm -o geo.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile macro.cppm -o geo2.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only impl.cpp -fmodule-file=geo=geo.pcm -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only user.cpp -fmodule-file=geo=geo.pcm -fmodule-file=geo2=geo2.pcm -Xclang -verify
