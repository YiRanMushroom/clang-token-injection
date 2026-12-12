// recon/spec/behavior.md 10.2, example 1: remove takes an annotation away; only a decorator of
// the annotated entity may do this.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result untag(info e) {
  remove(annotations_of(e)[0]);              // OK: e is the decorated entity
  return keep();
}
// The example does not apply untag.
@untag [[=1]] int u();
static_assert(annotations_of(^^u).size() == 0);

struct Other { };
// Other gets an annotation first, so that there is one to remove.
consteval { annotate(^^Other, reflect_constant(1)); }
consteval { remove(annotations_of(^^Other)[0]); }    // expected-error {{could not evaluate consteval block}}
// expected-note@*:* {{only a decorator of 'Other' may remove its annotations}}
static_assert(annotations_of(^^Other).size() == 1);
