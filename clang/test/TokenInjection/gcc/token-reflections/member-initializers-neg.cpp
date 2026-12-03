// Converted from gcc/testsuite/g++.dg/token-reflections/member-initializers-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — member_initializers_of takes a function-body reflection: anything else throws, and constructors without a written definition have no body to pass

#include <meta>

struct D {
  int v = 0;
  D() = default;
  D(const D&) = delete;
  D(int);                   // never defined in this TU
  ~D() {}
  void f() {}
};
struct Implicit { int v; };

consteval bool throws(std::meta::info r) {
  try { (void)member_initializers_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
consteval bool no_body(std::meta::info r) {
  try { (void)function_body_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}

consteval bool all_ctors_throw(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor(m) && !(throws(m) && no_body(m))) return false;
  return true;
}

static_assert(all_ctors_throw(^^D));          // defaulted, deleted, declared-only
static_assert(all_ctors_throw(^^Implicit));   // implicitly declared
static_assert(throws(^^D::f));                // a function, not its body
static_assert(throws(^^D::~D));
static_assert(throws(^^D));
static_assert(throws(^^D::v));
static_assert(throws(^^int));
static_assert(throws(std::meta::info{}));

// Bodies of non-constructors: no exception, no entries.
static_assert(member_initializers_of(function_body_of(^^D::f)).empty());
static_assert(member_initializers_of(function_body_of(^^D::~D)).empty());

struct One { int v; One() : v(1) {} };
consteval std::meta::info the_ctor() {
  for (auto m : members_of(^^One, std::meta::access_context::unchecked()))
    if (is_constructor(m) && is_user_provided(m)) return m;
  throw "no constructor";
}
static_assert(throws(the_ctor()));
static_assert(!throws(function_body_of(the_ctor())));

// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto t = member_initializers_of(^^D::f);   // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}
