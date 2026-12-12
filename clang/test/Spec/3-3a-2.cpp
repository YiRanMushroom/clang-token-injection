// recon/spec/behavior.md 3.3a, example 2: type_of and return_type_of give the declared type with its placeholder until it is deduced.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

// Added: ret! and make!. ret! checks, for the function it is expanded in,
// what the comment on that function's line says; make! does so for the
// variable v of the namespace it is expanded in.
consteval token_sequence ret_impl(token_sequence, token_sequence args,
                                  access_context ctx = access_context::current()) {
  info f = ctx.scope();
  std::string_view name = identifier_of(f);
  info rt = return_type_of(f);
  if (name == "f1") {
    // return_type_of(f) == auto&&; type_of(f): auto&&()
    if (!is_rvalue_reference_type(rt) || !is_placeholder(remove_reference(rt)) ||
        is_decltype_auto(remove_reference(rt)))
      throw "f1: return_type_of";
    if (!is_function_type(type_of(f)) || return_type_of(type_of(f)) != rt ||
        !parameters_of(type_of(f)).empty())
      throw "f1: type_of";
  } else if (name == "f2") {
    if (!is_decltype_auto(rt)) throw "f2";
  } else if (name == "f3") {
    if (rt != ^^long) throw "f3";
  } else if (name == "f4") {
    if (rt != ^^long) throw "f4";
  } else
    throw "ret! expanded in an unexpected place";
  return args;
}
consteval ret!(auto... args) = ret_impl;

consteval token_sequence make_impl(token_sequence, token_sequence,
                                   access_context ctx = access_context::current()) {
  for (info m : members_of(ctx.scope(), access_context::unchecked()))
    if (is_variable(m) && has_identifier(m) && identifier_of(m) == "v") {
      info t = type_of(m);
      if (!is_placeholder(t) || is_decltype_auto(t) || is_const(t))
        throw "v: type_of";
      return ^^{ 0 };
    }
  throw "v not found";
}
consteval make!(...) = make_impl;

long x;

auto&& f1() { return ret!(x); }                  // return_type_of(f) == auto&&; type_of(f): auto&&()
decltype(auto) f2() { return ret!(x); }          // is_decltype_auto(return_type_of(f))
auto f3(bool b) { if (b) return 1L; return ret!(x); }   // long: deduced at the first return
auto f4() -> long { return ret!(x); }            // long
auto v = make!();                                // in the initializer: type_of(^^v) == auto

// Added: once deduced, the deduced type.
static_assert(return_type_of(^^f1) == ^^long&);
static_assert(return_type_of(^^f2) == ^^long);
static_assert(type_of(^^v) == ^^int);
