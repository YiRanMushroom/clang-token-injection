// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify %s

// DECO-15 (a), macro mode (the body is read for each specialization): a
// decorated local class in a function template body. The decorator runs
// where the body is read, once per specialization, and what it
// declares with define_outside is seen by the rest of the body. Its argument
// reflects the class as read: names and members work; a query that needs the
// arguments (type_of of a member whose type depends on T) is not implemented
// yet (GAP-P-DECORATED-LOCAL-KNOWN-ARGS).

#include <meta>
using namespace std::meta;

consteval decorator_result in_block(info c) {
  return define_outside(^^{ using LL = \(c); constexpr int copy = local; });
}

template <class T> constexpr int f() {
  constexpr int local = sizeof(T);
  @in_block struct L { T a; };
  return copy + sizeof(LL);
}
static_assert(f<int>() == 8);
static_assert(f<char>() == 2);

consteval decorator_result named(info c) {
  return define_outside(^^{
    constexpr bool good = \(reflect_constant(
        identifier_of(c) == "M" &&
        nonstatic_data_members_of(c, access_context::unchecked()).size() == 2));
  });
}

template <class T> constexpr bool g() {
  @named struct M { T a; int b; };
  return good;
}
static_assert(g<long>());

consteval decorator_result typed(info c) {
  return define_outside(^^{
    constexpr bool is_int = \(reflect_constant(
        type_of(nonstatic_data_members_of(c, access_context::unchecked())[0]) == ^^int)); // expected-note {{in call to 'type_of(^^h()::N::a)'}}
  });
}

template <class T> constexpr bool h() {
  @typed struct N { T a; }; // expected-error {{the call of the decorator is not a constant expression}} expected-note {{in call to 'typed(^^N)'}}
  return true;
}
static_assert(h<int>()); // expected-note {{in instantiation}}
// expected-note@* {{type_of of a member of a local class in a template body read for a specialization (GAP-P-DECORATED-LOCAL-KNOWN-ARGS) is not implemented yet}}
