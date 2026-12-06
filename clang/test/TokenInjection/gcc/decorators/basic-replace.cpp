// Converted from gcc/testsuite/g++.dg/decorators/basic-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// A class decorator that rewrites the class returns std::meta::replace with
// the new definition: with_count keeps the data members and drops every
// other member, adding a member function; empty gives an empty class of the
// same name.  (The written member function bodies are not parsed.)

#include <meta>
#include <type_traits>

using namespace std::meta;

consteval decorator_result with_count(info cls) {
  token_sequence body;
  int n = 0;
  for (info m : nonstatic_data_members_of(cls, access_context::unchecked())) {
    body += ^^{ \(type_of(m)) \(id(identifier_of(m))) {}; };
    ++n;
  }
  return replace(^^{ struct \(id(identifier_of(cls))) {
      \(body)
      static constexpr int member_count() { return \(std::meta::reflect_constant(n)); }
    }; });
}

consteval decorator_result empty(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { }; });
}

@with_count struct Pair {
  int first;
  double second;
  void not_copied() { this would not compile; }
};
@empty struct Nothing { int ignored; void f(); using T = int; };

static_assert(std::is_same_v<decltype(Pair::first), int>);
static_assert(std::is_same_v<decltype(Pair::second), double>);
static_assert(Pair::member_count() == 2);
template <class T> concept has_not_copied = requires (T t) { t.not_copied(); };
static_assert(not has_not_copied<Pair>);
static_assert(std::is_empty_v<Nothing>);
static_assert(members_of(^^Nothing, access_context::unchecked()).size() == 6);	// the implicit special members
