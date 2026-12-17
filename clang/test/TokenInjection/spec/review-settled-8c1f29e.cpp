// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// Review items settled by main (P3294 8c1f29e) that the fork already does:
// [3.4] token-sequence equality ignores jointness; [3.10] queue_injection(parent_of(m), ...) from a member's decorator goes
// right after the member, with the access there, and an access specifier in
// the injected tokens covers only them.
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;
// [3.4] equality ignores jointness.
static_assert(^^{ a => b } == ^^{ a = > b }, "3.4");
// [3.10] queue_injection(parent_of(m), ...) from a member's decorator goes
// right after the member, with the access there, and an access specifier in
// the injected tokens covers only them.
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;
// [3.4] equality ignores jointness.
static_assert(^^{ a => b } == ^^{ a = > b }, "3.4");
// [3.7] is_well_formed in a decorator is an error now (spec 2.7, review
// [3.7]): wellformed-in-decorator.cpp.
// [3.10] queue_injection(parent_of(m)) from a member's decorator: right after it, its access.
consteval decorator_result add_after(info m) {
  queue_injection(parent_of(m), ^^{ int added = 2; });
  return {};
}
class C10 {
public:
  @add_after int m = 1;
private:
  int z = 0;
};
static_assert(requires (C10 c) { c.added; }, "3.10");
// [3.10] an access specifier in the injected tokens covers only them: the
// members written after the decorated member keep the access there.
consteval decorator_result add_priv(info m) {
  queue_injection(parent_of(m), ^^{ private: int hidden = 2; });
  return {};
}
class C10b {
public:
  @add_priv int m = 1;
  int after = 3;
};
consteval info member_named(info c, std::string_view n) {
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == n)
      return m;
  return {};
}
static_assert(is_private(member_named(^^C10b, "hidden")));
static_assert(is_public(member_named(^^C10b, "after")));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
