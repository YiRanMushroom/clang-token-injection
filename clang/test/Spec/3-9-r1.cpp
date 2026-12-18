// recon/spec/behavior.md 3.9 (SPEC-FE-REVIEW-1213b): current_preprocessor_context() in a template: at
// the definition for a macro call expanded there and for (consteval { }), at the point of instantiation
// for a plain consteval { } block and a dependent macro call.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
consteval bool defines(info d, std::string_view name) {
  for (auto [n, v] : preprocessor_definitions(d))
    if (n == name || n.starts_with(std::string(name) + "(")) return true;
  return false;
}
// 3.9: current_preprocessor_context() in a template.
template <class T> struct P {
  consteval { queue_injection(^^{ static constexpr bool plain_late = \(reflect_constant(defines(macro_definitions_of(current_preprocessor_context()), "LATE"))); }); }
  (consteval { queue_injection(^^{ static constexpr bool paren_late = \(reflect_constant(defines(macro_definitions_of(current_preprocessor_context()), "LATE"))); }); })
};
consteval token_sequence late_impl(token_sequence, token_sequence) {
  return defines(macro_definitions_of(current_preprocessor_context()), "LATE") ? ^^{ true } : ^^{ false };
}
consteval late!(...) = late_impl;
consteval late_dep!(int) = late_impl;
consteval late_dep!(double) = late_impl;
template <class T> constexpr bool at_def(T) { return late!(); }
template <class T> constexpr bool at_inst(T t) { return late_dep!(t); }  // expected-error {{call to macro 'late_dep!' cannot be expanded where the choice of the macro depends on a template parameter}} (P3294 bb3efe0: a typed call does not wait)
#define LATE 1
static_assert(P<int>::plain_late, "plain block: point of instantiation");
static_assert(!P<int>::paren_late, "(consteval {}): definition");
static_assert(!at_def(1), "macro call expanded at the definition");
