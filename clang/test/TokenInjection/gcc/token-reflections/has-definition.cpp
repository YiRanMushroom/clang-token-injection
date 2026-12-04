// Converted from gcc/testsuite/g++.dg/token-reflections/has-definition.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::has_definition: whether a definition of a function is
// visible where it is evaluated; and function_body_of says when the body
// of a member function is not parsed yet (2026-12-02); since set_body its
// tokens are available before then.
#include <meta>
using namespace std::meta;

int f1();
int f2() { return 1; }
int f3() = delete;
static_assert(!has_definition(^^f1) and has_definition(^^f2) and has_definition(^^f3));
int f4();
static_assert(!has_definition(^^f4));
int f4() { return 0; }
static_assert(has_definition(^^f4));

template <class T> T t1(T);
template <class T> T t2(T t) { return t; }
static_assert(!has_definition(^^t1) and has_definition(^^t2));
static_assert(!has_definition(^^t1<int>) and has_definition(^^t2<int>));

struct S {
  S() = default;
  S(int);
  ~S();
  int in() { return 1; }
  int out();
  // A member function defined in the class has a definition from its
  // declaration on; its body is parsed at the end of the class.
  static_assert(has_definition(^^in) and !has_definition(^^out));
  // Its tokens are available before the body is parsed (set_body).
  consteval { if (body_tokens_of(function_body_of(^^in)) != ^^{ { return 1; } }) throw 1; }
};
static_assert(!has_definition(^^S::out));
int S::out() { return 2; }
static_assert(has_definition(^^S::out) and has_definition(^^S::in));
static_assert(!has_definition(^^S::~S));
S::~S() { }
static_assert(has_definition(^^S::~S));

consteval bool ctors() {
  int defined = 0, declared = 0;
  for (info m : members_of(^^S, access_context::unchecked()))
    if (is_constructor(m) && !is_special_member_function(m))
      has_definition(m) ? ++defined : ++declared;
    else if (is_default_constructor(m))
      defined += has_definition(m) ? 10 : 0;
  return defined == 10 && declared == 1;
}
static_assert(ctors());
consteval { (void) function_body_of(^^S::in); }
// Defaulted and deleted functions have a definition but no body.
consteval { (void) function_body_of(^^f3); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'function has no body written in this translation unit'}}

int v;
static_assert(has_definition(^^v));
constexpr bool b = has_definition(^^int);	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'reflection does not represent an entity that has a definition'}}
