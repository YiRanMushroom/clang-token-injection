// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// A function whose type contains a placeholder type not deduced yet: type_of
// and return_type_of give the declared type, with the placeholder
// (recon/spec/behavior.md 3.3a). After the definition deduces the type, they
// give the deduced type.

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
static_assert(!type_of_throws(^^undeduced));
static_assert(!return_type_of_throws(^^undeduced));
static_assert(std::meta::is_placeholder(std::meta::return_type_of(^^undeduced)));

auto deduced() { return 1; }
static_assert(!type_of_throws(^^deduced));
static_assert(std::meta::return_type_of(^^deduced) == ^^int);

