// Converted from gcc/testsuite/g++.dg/token-reflections/function-body-try-block.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — function-try-block: body_tokens_of returns `try' through the last handler, without the ctor-initializer

#include <meta>

consteval std::meta::token_sequence body(std::meta::info f) { return body_tokens_of(function_body_of(f)); }

int f(int x) try { return x; } catch (int) { return 1; } catch (...) { return 2; }

static_assert(body(^^f)
	      == ^^{ try { return x; } catch (int) { return 1; } catch (...) { return 2; } });

struct S {
  int a, b;
  S(int v) try : a(v), b{v} { a += 1; } catch (...) { throw; }
  S() try { a = b = 0; } catch (...) { }
  void m() try { a = 1; } catch (...) { }
};

consteval std::meta::info ctor(std::meta::info cls, unsigned arity) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor(m) && is_user_provided(m) && parameters_of(m).size() == arity) return m;
  throw "no constructor";
}

// DECIDED: the ctor-initializer is cut out; the initializers are available
// separately.
static_assert(body(ctor(^^S, 1)) == ^^{ try { a += 1; } catch (...) { throw; } });
static_assert(member_initializers_of(function_body_of(ctor(^^S, 1))).size() == 2);
static_assert(member_initializers_of(function_body_of(ctor(^^S, 1)))[0].first == ^^S::a);
static_assert(member_initializers_of(function_body_of(ctor(^^S, 1)))[0].second == ^^{ (v) });
static_assert(member_initializers_of(function_body_of(ctor(^^S, 1)))[1].first == ^^S::b);
static_assert(member_initializers_of(function_body_of(ctor(^^S, 1)))[1].second == ^^{ {v} });
static_assert(body(ctor(^^S, 0)) == ^^{ try { a = b = 0; } catch (...) { } });
static_assert(member_initializers_of(function_body_of(ctor(^^S, 0))).empty());
static_assert(body(^^S::m) == ^^{ try { a = 1; } catch (...) { } });
