// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// access_context::current() in the requires-clause of a function: the scope
// is where the function is declared, not the function (P2996
// [meta.reflection.access.context] example; GCC g++.dg/reflect/p2996-18.C).

#include <meta>

using namespace std::meta;

template <auto R> struct TCls {
  consteval bool fn()
    requires(is_type(access_context::current().scope()))
  {
    return true;
  }
  consteval bool scope_is_class()
    requires(access_context::current().scope() == ^^TCls)
  {
    return true;
  }
};
static_assert(TCls<0>{}.fn());
static_assert(TCls<1>{}.scope_is_class());

namespace N {
template <class T>
consteval bool g()
  requires(access_context::current().scope() == ^^N)
{
  return true;
}
} // namespace N
static_assert(N::g<int>());

// In the body, the scope is the function.
template <auto R> consteval info body() {
  return access_context::current().scope();
}
static_assert(body<0>() == ^^body<0>);
