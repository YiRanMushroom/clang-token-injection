// recon/spec/behavior.md 11.4, example 1: the replacing tokens are parsed like tokens written at that place (static, access).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
#include <type_traits>
using namespace std::meta;

consteval decorator_result rs(info) { return replace(^^{ int f(); }); }
consteval decorator_result rpriv(info) { return replace(^^{ private: int m; }); }

struct M {
  @rs static int f();                // rs replaces it with  `int f();` : f is a non-static member now
};

struct A {
  @rpriv int m;                      // rpriv replaces m with  `private: int m;`
  int after;                         // private too: the `private:` stays in effect
};

consteval info member(info c, std::string_view name) {
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return m;
  throw 1;
}
static_assert(is_function(member(^^M, "f")) && !is_static_member(member(^^M, "f")));
static_assert(std::is_same_v<decltype(&M::f), int (M::*)()>);

static_assert(is_nonstatic_data_member(member(^^A, "m")) && is_private(member(^^A, "m")));
static_assert(is_nonstatic_data_member(member(^^A, "after")) && is_private(member(^^A, "after")));
template <class T> constexpr bool can_read_m = requires(T t) { t.m; };
template <class T> constexpr bool can_read_after = requires(T t) { t.after; };
static_assert(!can_read_m<A> && !can_read_after<A>);
