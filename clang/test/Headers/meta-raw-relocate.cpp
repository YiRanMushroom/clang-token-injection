// recon/spec/behavior.md 17.6: std::meta::raw::relocate moves objects of
// arrays (storage from std::allocator); another source or destination is
// reported as such.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -verify %s

#include <memory>
#include <meta>
#include <string>

consteval bool from_new() {
  std::allocator<std::string> a;
  std::string *d = a.allocate(1);
  std::string *s = new std::string("hello");
  std::meta::raw::relocate(d, s); // expected-note@*:* {{std::meta::raw::relocate: the source is not an element of an array (storage from std::allocator)}}
  delete s;
  a.deallocate(d, 1);
  return true;
}
static_assert(from_new()); // expected-error {{not an integral constant expression}} expected-note {{in call to}} expected-note@*:* {{in call to}}

consteval bool to_local() {
  std::allocator<std::string> a;
  std::string *s = a.allocate(1);
  std::construct_at(s, "x");
  std::string d;
  std::meta::raw::relocate(&d, s); // expected-note@*:* {{std::meta::raw::relocate: the destination is not an element of an array (storage from std::allocator)}}
  a.deallocate(s, 1);
  return true;
}
static_assert(to_local()); // expected-error {{not an integral constant expression}} expected-note {{in call to}} expected-note@*:* {{in call to}}
