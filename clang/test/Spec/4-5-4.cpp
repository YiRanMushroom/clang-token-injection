// recon/spec/behavior.md 4.5, example 4: is_native_module() tells compile-time
// code which version of a module with both versions is being compiled.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify reg.cppm
// RUN: %{cc} %{nat} -fsyntax-only -Xclang -verify reg.cppm

//--- reg.cppm
// expected-no-diagnostics
native target module;
#include <meta>
export native target module reg;
consteval {
  if (!std::meta::is_native_module())
    queue_injection(^^{ /* run-time registration, only in the program */ int registered = 1; });
}
#ifdef __GCPP_NATIVE__
static_assert(std::meta::is_native_module());
static_assert(std::meta::lookup(^^::, "registered") == std::meta::info{});
#else
static_assert(!std::meta::is_native_module());
static_assert(std::meta::lookup(^^::, "registered") != std::meta::info{});
#endif
