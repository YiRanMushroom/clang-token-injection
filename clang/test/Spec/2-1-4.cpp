// recon/spec/behavior.md 2.1, example 4: injected tokens need not be complete; what follows the block continues them.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -DERRORS -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

#ifdef ERRORS
consteval { queue_injection(^^{ int oops }); }     // expected-error {{expected ';'}}
#else
// expected-no-diagnostics
#endif
consteval { queue_injection(^^{ int fine }); };    // OK: the same as `int fine ;`

#ifndef ERRORS
int *use_fine = &fine;   // (after the error above, recovery skips to this ';' and fine is not declared)
#endif
