// recon/spec/behavior.md 9.1, example 2: the access of added members follows the class-key;
// access-specifiers inside the tokens apply as written.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

// `am` as defined in the first example of 9.1.
consteval decorator_result am(info) {
  return add_members(^^{ using T = int;  int f() { return 1; }  int data;  virtual void v(); });
}

// Test scaffolding: the member of a class with a given name, whatever its access.
consteval info mem(info c, std::string_view name) {
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return m;
  throw 1;
}

@am struct A { private: int hidden; };     // f, data, v are public
@am class  K { public:  int shown;  };     // f, data, v are private
static_assert(is_public(mem(^^A, "f")) && is_public(mem(^^A, "data")) && is_public(mem(^^A, "v")));
static_assert(is_private(mem(^^K, "f")) && is_private(mem(^^K, "data")) && is_private(mem(^^K, "v")));

consteval decorator_result am2(info) { return add_members(^^{ public: int p; private: int q; }); }
@am2 class K2 { };                         // p is public, q is private
static_assert(is_public(mem(^^K2, "p")) && is_private(mem(^^K2, "q")));
