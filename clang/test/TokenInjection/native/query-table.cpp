// recon/spec/behavior.md 4.4: every function of std::meta::native is
// generated from <__meta/native_queries.def>; each one is answered by the
// compiler with the std::meta function of the same name. The table names
// only functions that exist in std::meta.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>

namespace check {
#define __TIN_NATIVE_QUERY(name, kind) using ::std::meta::name;
#include <__meta/native_queries.def>
#undef __TIN_NATIVE_QUERY
} // namespace check

// The native side has a function for each entry too.
namespace check_native {
#define __TIN_NATIVE_QUERY(name, kind) using ::std::meta::native::name;
#include <__meta/native_queries.def>
#undef __TIN_NATIVE_QUERY
} // namespace check_native
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify %s
