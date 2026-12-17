// Spec 2.6, 3a.4 (MACRO-13; R): a '(consteval { })' of a template runs at
// the definition; what it reaches that depends on a template parameter, a
// pack included, is reported once, naming it, and nothing more is reported
// about the construct.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;
template <class T> int pk() {
  return (consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^T))) }); }); // expected-error {{'^^T' is not a constant expression}} expected-note {{'T' is a template parameter}}
}
template <class... Ts> int pack() {
  return ((consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^Ts))) }); }) + ...); // expected-error {{'^^Ts' is not a constant expression}} expected-note {{'Ts' is a template parameter}}
}
template <class T> int pk2() {
  return 1 + (consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^T))) }); }) * 2; // expected-error {{'^^T' is not a constant expression}} expected-note {{'T' is a template parameter}}
}
