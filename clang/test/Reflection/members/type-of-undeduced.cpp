// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// has-type(r) ([meta.reflection.queries]) is false for a function whose type
// contains an undeduced placeholder type: type_of and return_type_of throw
// (one predicate, meta::declarationHasType). After the definition deduces
// the type, both answer. (FIX-R4-TYPEOF-UNDEDUCED; the GCC fork agrees.)

#include <meta>

auto undeduced();
consteval bool type_of_throws(std::meta::info r) {
  try {
    (void)std::meta::type_of(r);
    return false;
  } catch (std::meta::exception &) {
    return true;
  }
}
consteval bool return_type_of_throws(std::meta::info r) {
  try {
    (void)std::meta::return_type_of(r);
    return false;
  } catch (std::meta::exception &) {
    return true;
  }
}
static_assert(type_of_throws(^^undeduced));
static_assert(return_type_of_throws(^^undeduced));

auto deduced() { return 1; }
static_assert(!type_of_throws(^^deduced));
static_assert(std::meta::return_type_of(^^deduced) == ^^int);

