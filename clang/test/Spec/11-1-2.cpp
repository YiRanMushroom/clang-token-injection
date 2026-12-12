// recon/spec/behavior.md 11.1, example 2: the tokens must begin with an entity of the same name and kind; more may follow.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result r1(info) { return replace(^^{ struct Other { }; }); }
@r1 struct X { };        // expected-error {{the tokens of 'replace' must begin with a declaration of 'X' of the same kind}}

consteval decorator_result r2(info) { return replace(^^{ struct Y { }; int extra; }); }
@r2 struct Y { };        // OK: Y is replaced; `int extra;` is declared after it

static_assert(is_class_type(^^Y) && is_complete_type(^^Y));
static_assert(std::is_same_v<decltype(extra), int>);
static_assert(is_variable(^^extra) && parent_of(^^extra) == ^^::);
// `extra` is declared after Y: Y comes first among the members of the global namespace.
consteval int index_of(info e) {
  int i = 0;
  for (info m : members_of(^^::, access_context::unchecked())) {
    if (m == e)
      return i;
    ++i;
  }
  return -1;
}
static_assert(index_of(^^Y) >= 0 && index_of(^^Y) < index_of(^^extra));
