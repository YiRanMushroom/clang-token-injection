// recon/spec/behavior.md 11.2, example 1: members added before a replacement are part of what is replaced.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

// constify: replaces the class by a copy of it in which every data member is const
consteval decorator_result constify(info c) {
  seq body;
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    body = body + ^^{ const \(type_of(m)) \(id(identifier_of(m))) {}; };
  return replace(^^{ struct \(id(identifier_of(c))) { \(body) }; });
}

consteval decorator_result am(info)  { return add_members(^^{ int extra {}; }); }
consteval decorator_result rep(info) { return replace(^^{ struct Q1 { }; }); }
// constify: replaces the class by a copy of it in which every data member is const
@am @constify struct A { int v; };   // A { const int v; const int extra; }: constify copied extra
@am @rep      struct Q1 { };         // Q1 { }: rep did not write extra, so it is gone

static_assert(nonstatic_data_members_of(^^A, access_context::unchecked()).size() == 2);
static_assert(identifier_of(nonstatic_data_members_of(^^A, access_context::unchecked())[0]) == "v");
static_assert(identifier_of(nonstatic_data_members_of(^^A, access_context::unchecked())[1]) == "extra");
static_assert(std::is_same_v<decltype(A::v), const int>);
static_assert(std::is_same_v<decltype(A::extra), const int>);
static_assert(sizeof(A) == 2 * sizeof(int));

static_assert(nonstatic_data_members_of(^^Q1, access_context::unchecked()).size() == 0);
template <class T> constexpr bool has_extra = requires { &T::extra; };
static_assert(has_extra<A> && !has_extra<Q1>);
static_assert(__is_empty(Q1));
