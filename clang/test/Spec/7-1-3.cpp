// recon/spec/behavior.md 7.1, example 3: a function that does not return decorator_result is not a
// decorator.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval void v(info) { }
@v int k();                    // expected-error {{a decorator must return 'std::meta::decorator_result'}}
