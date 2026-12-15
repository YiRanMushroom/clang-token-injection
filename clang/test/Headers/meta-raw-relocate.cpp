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

// Elements of a local array or of new[] are not storage from std::allocator
// either: their scope or delete[] would destroy them again.
consteval bool from_local_array() {
  std::allocator<int> a;
  int *d = a.allocate(2);
  int s[2] = {1, 2};
  std::meta::raw::relocate_range(d, s, 2); // expected-note@*:* {{std::meta::raw::relocate: the source is not an element of an array (storage from std::allocator)}}
  a.deallocate(d, 2);
  return true;
}
static_assert(from_local_array()); // expected-error {{not an integral constant expression}} expected-note {{in call to}} expected-note@*:* {{in call to}}

consteval bool from_array_new() {
  std::allocator<int> a;
  int *d = a.allocate(2);
  int *s = new int[2]{1, 2};
  std::meta::raw::relocate_range(d, s, 2); // expected-note@*:* {{std::meta::raw::relocate: the source is not an element of an array (storage from std::allocator)}}
  delete[] s;
  a.deallocate(d, 2);
  return true;
}
static_assert(from_array_new()); // expected-error {{not an integral constant expression}} expected-note {{in call to}} expected-note@*:* {{in call to}}
