// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
// expected-no-diagnostics

// Spec 2.9: a macro call at namespace scope that removes what follows it
// (queue_resume_at), up to the end of the file: no declaration is left.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq eat_impl(seq, seq) {
  std::meta::queue_resume_at(std::meta::skip_group(std::meta::current_input()));
  return {};
}
consteval eat!(...) = eat_impl;
consteval seq none_impl(seq, seq) { return {}; }
consteval none!(...) = none_impl;
void f() { eat!() { x } }
none!()
eat!() { not a declaration }
