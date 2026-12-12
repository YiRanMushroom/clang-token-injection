// recon/spec/behavior.md 5.2, example 3: a partition is a unit of its own.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -x c++-module %s
// expected-no-diagnostics

module;
#include <meta>
using namespace std::meta;
export module a:p;
static_assert(display_string_of(current_module()) == "a:p");
