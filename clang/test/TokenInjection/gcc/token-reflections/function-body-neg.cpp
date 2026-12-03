// Converted from gcc/testsuite/g++.dg/token-reflections/function-body-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — function_body_of throws for functions without a written body (declared only, = default, = delete, implicit) and for non-functions; body_tokens_of throws for anything but a body

#include <meta>

int declared_only(int);
int deleted(int) = delete;
int defined_later(int);
int defined(int x) { return x; }

struct S {
  int v;
  S() = default;
  S(const S&) = delete;
  bool operator==(const S&) const = default;
  void pure_like();                     // no definition in this TU
};
struct Implicit { int v; };
struct Abstract { virtual void pv() = 0; };

consteval bool throws(std::meta::info r) {
  try { (void)function_body_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
consteval bool all_functions_throw(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_function(m) && !throws(m)) return false;
  return true;
}

static_assert(throws(^^declared_only));
static_assert(throws(^^deleted));
static_assert(all_functions_throw(^^S));          // defaulted, deleted, undefined
static_assert(all_functions_throw(^^Implicit));   // implicit special members
static_assert(throws(^^Abstract::pv));
static_assert(throws(^^S));
static_assert(throws(^^S::v));
static_assert(throws(^^int));
static_assert(throws(std::meta::info{}));
static_assert(throws(function_body_of(^^defined)));   // the body of a body

// Availability follows the point of the query.
static_assert(throws(^^defined_later));
int defined_later(int x) { return x; }
static_assert(!throws(^^defined_later));

// The body of an in-class member function is recorded when it is cached,
// before it is parsed at the end of the class (set_body, 2026-12-02).
struct Late {
  void f() {}
  static constexpr bool inside = throws(^^f);
};
static_assert(!Late::inside);
static_assert(!throws(^^Late::f));

// body_tokens_of and member_initializers_of take a body reflection only.
consteval bool tokens_throw(std::meta::info r) {
  try { (void)body_tokens_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
consteval bool inits_throw(std::meta::info r) {
  try { (void)member_initializers_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(!tokens_throw(function_body_of(^^defined)));
static_assert(tokens_throw(^^defined));
static_assert(tokens_throw(^^int));
static_assert(tokens_throw(std::meta::info{}));
static_assert(!inits_throw(function_body_of(^^defined)));
static_assert(inits_throw(^^defined));
static_assert(inits_throw(^^S));

// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto t = function_body_of(^^declared_only);   // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}
constexpr auto v = body_tokens_of(^^defined);           // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}

// A body cannot be spliced.
int w = [: function_body_of(^^defined) :];              // expected-error {{cannot splice}}

// A token sequence is not a reflection: a type error, not an exception.
constexpr auto u = function_body_of(^^{ { } });         // expected-error {{}}
