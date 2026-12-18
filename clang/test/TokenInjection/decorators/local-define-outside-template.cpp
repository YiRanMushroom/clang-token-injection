// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify %s

// DECO-15, macro mode (the body is read for each specialization): a decorated
// local class in a function template body. The decorator runs where the body
// is read, once per specialization, on the class with the arguments known
// (GAP-P-DECORATED-LOCAL-KNOWN-ARGS), and what it declares with
// define_outside is seen by the rest of the body.

// expected-no-diagnostics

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
        type_of(nonstatic_data_members_of(c, access_context::unchecked())[0]) == ^^int));
  });
}

template <class T> constexpr bool h() {
  @typed struct N { T a; };
  return is_int;
}
static_assert(h<int>());
static_assert(!h<char>());

// The class uses locals read before it: they are instantiated with it.
consteval decorator_result count(info c) {
  return define_outside(^^{ constexpr int n_members = \(reflect_constant(
      (int)nonstatic_data_members_of(c, access_context::unchecked()).size())); });
}

template <class T> constexpr int e() {
  constexpr int n = sizeof(T);
  using U = T;
  @count struct L { int a[n]; U b; };
  L l{};
  return n_members * 100 + sizeof(l.a) / sizeof(int);
}
static_assert(e<int>() == 204);
static_assert(e<char>() == 201);

// A decorated local variable, the same (GAP-P-DECORATED-LOCAL-KNOWN-ARGS): its
// decorators run on it with the arguments known, its initializer uses a local
// before it, and the body uses what they define.
consteval decorator_result tv(info c) {
  return define_outside(^^{
    constexpr bool v_int = \(reflect_constant(type_of(c) == ^^const int));
  });
}

template <class T> constexpr int v() {
  constexpr T base = 2;
  @tv constexpr T x = base + 1;
  return v_int ? x * 10 : x;
}
static_assert(v<int>() == 30);
static_assert(v<long>() == 3);
