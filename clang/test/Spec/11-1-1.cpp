// recon/spec/behavior.md 11.1, example 1: replace throws the written declaration away; unparsed parts are never parsed.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result empty(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { }; });
}

@empty struct N {
  int ignored;
  void f() { this is never parsed }
};
// N is:  struct N { };

consteval int written_members(info c) {
  int n = 0;
  for (info m : members_of(c, access_context::unchecked()))
    n += !is_special_member_function(m);
  return n;
}
static_assert(is_class_type(^^N) && is_complete_type(^^N));
static_assert(written_members(^^N) == 0);
static_assert(nonstatic_data_members_of(^^N, access_context::unchecked()).size() == 0);
static_assert(__is_empty(N));
