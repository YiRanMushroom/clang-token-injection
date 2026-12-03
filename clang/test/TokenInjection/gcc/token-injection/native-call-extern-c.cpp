// Converted from gcc/testsuite/g++.dg/token-injection/native-call-extern-c.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-macro-lib=/nonexistent/libx4-no-such.so -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4: a native function declared extern "C" is looked up by its plain
// name, another one by its mangled name (user decision 2026-12-02).

#include <meta>

extern "C" std::meta::native_result c_fn (const char *);
namespace n { std::meta::native_result cxx_fn (const char *); }

constexpr auto t1 = std::meta::native_call (^^c_fn, ^^{ a b });
// expected-error@-1 {{cannot load native macro library}}
// expected-error@-2 {{(symbol 'c_fn') is not defined in a library}}
constexpr auto t2 = std::meta::native_call (^^n::cxx_fn, ^^{ a b });
// expected-error@-1 {{(symbol '_ZN1n6cxx_fnEPKc') is not defined in a library}}
