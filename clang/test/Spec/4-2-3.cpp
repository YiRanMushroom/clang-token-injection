// recon/spec/behavior.md 4.2, example 3: a wire_data holds allocated memory,
// so it lives only inside one evaluation.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;
constexpr wire_data d = wire<int>::to(1);   // expected-error {{must be initialized by a constant expression}} expected-note {{allocation performed here was not deallocated}}
