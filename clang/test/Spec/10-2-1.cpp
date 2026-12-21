// recon/spec/archive/behavior-restrictive.md 10.2: remove takes an annotation
// away; any code may do this, as any code may annotate. With
// -fexperimental-macro-support only a decorator of the annotated entity may.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -DPERMISSIVE -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result untag(info e) {
  remove(annotations_of(e)[0]);              // OK
  return keep();
}
// The example does not apply untag.
@untag [[=1]] int u();
static_assert(annotations_of(^^u).size() == 0);

#ifndef PERMISSIVE
// expected-no-diagnostics
struct [[=1]] Other { };
consteval { remove(annotations_of(^^Other)[0]); }    // OK: annotations_of(^^Other) is empty after this
static_assert(annotations_of(^^Other).size() == 0);

// A decorator of another entity too.
struct [[=2]] Third { };
consteval decorator_result untag_third(info) {
  remove(annotations_of(^^Third)[0]);
  return keep();
}
@untag_third int t;
static_assert(annotations_of(^^Third).size() == 0);
#else
struct [[=1]] Other { };
consteval { remove(annotations_of(^^Other)[0]); }    // expected-error {{could not evaluate consteval block}}
// expected-note@*:* {{only a decorator of 'Other' may remove its annotations}}
static_assert(annotations_of(^^Other).size() == 1);
#endif
