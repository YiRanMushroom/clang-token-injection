// recon/spec/behavior.md 10.2, example 2: remove takes away annotations only, not members.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result rm(info c) {
  remove(members_of(c, access_context::unchecked())[0]);   // expected-note {{in call to 'remove(^^R::m)'}}
  return keep();                                           //   to take things away use replace or discard
}
// The example does not apply rm; the failing call makes the decorated declaration an error.
@rm struct R { int m; };   // expected-error {{the call of the decorator is not a constant expression}}
// expected-note@*:* {{'remove' needs a reflection of an annotation}}
