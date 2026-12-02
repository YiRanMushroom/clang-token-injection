// Converted from gcc/testsuite/g++.dg/decorators/basic-remove.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Decorators on the open class with std::meta::remove (ported from the
// prototype model, where the decorator re-emitted the class): with_count
// keeps the data members, removes every other member and adds a member
// function; empty removes every member.

#include <meta>
#include <type_traits>

using namespace std::meta;

consteval decorator_result with_count(info cls) {
  int n = 0;
  for (info m : members_of(cls, access_context::unchecked()))
    if (is_nonstatic_data_member(m))
      ++n;
    else if (!is_special_member_function(m) && has_identifier(m))
      remove(m);
  return add_members(^^{ static constexpr int member_count() { return \(n); } });
}

consteval decorator_result empty(info cls) {
  for (info m : members_of(cls, access_context::unchecked()))
    if (has_identifier(m))
      remove(m);
  return keep();
}

@with_count struct Pair {
  int first;
  double second;
  void not_copied() {}
};
@empty struct Nothing { int ignored; void f(); using T = int; };

static_assert(std::is_same_v<decltype(Pair::first), int>);
static_assert(std::is_same_v<decltype(Pair::second), double>);
static_assert(Pair::member_count() == 2);
template <class T> concept has_not_copied = requires (T t) { t.not_copied(); };
static_assert(not has_not_copied<Pair>);
static_assert(std::is_empty_v<Nothing>);
static_assert(members_of(^^Nothing, access_context::unchecked()).size() == 6);	// the implicit special members
