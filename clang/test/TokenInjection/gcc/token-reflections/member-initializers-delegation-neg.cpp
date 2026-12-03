// Converted from gcc/testsuite/g++.dg/token-reflections/member-initializers-delegation-neg.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — member_initializers_of instantiates a delegating constructor of a specialization to find the target; an error in that instantiation is a hard error at the query

#include <meta>

template <class T>
struct Bad {
  Bad(T*) {}
  Bad() : Bad(T()) {}      // expected-error {{}}
};

consteval std::meta::info default_ctor(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor(m) && is_user_provided(m) && parameters_of(m).size() == 0) return m;
  throw "no constructor";
}

// Asking for the body alone instantiates nothing.
static_assert(body_tokens_of(function_body_of(default_ctor(^^Bad<int>))) == ^^{ {} });
// Asking for the mem-initializers does: Bad<S>(S) does not exist.
struct S {};
constexpr auto n = member_initializers_of(function_body_of(default_ctor(^^Bad<S>))).size();   // expected-error {{}}
