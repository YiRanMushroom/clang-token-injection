// recon/spec/behavior.md 11.2 (SPEC-FE-REVIEW-1213b): decorators written in the replacing tokens join
// the queue of 8.1; within a kind the waiting ones run before the new ones: @a @b @c D, b replaces with
// @x D, c and x take info: c, then x.
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 11: decorators in the replacing tokens join the queue: within a kind the waiting ones first.
consteval bool has(info c, std::string_view n) {
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == n) return true;
  return false;
}
consteval decorator_result a(info) { return keep(); }
consteval decorator_result x(info c) { return add_members(^^{ static constexpr bool mx = true; static constexpr bool x_saw_c = \(reflect_constant(has(c, "mc"))); }); }
consteval decorator_result b(info) { return replace(^^{ @x struct D { }; }); }
consteval decorator_result c(info cl) { return add_members(^^{ static constexpr bool mc = true; static constexpr bool c_saw_x = \(reflect_constant(has(cl, "mx"))); }); }
@a @b @c struct D { };
static_assert(D::mc && D::mx);
static_assert(!D::c_saw_x && D::x_saw_c, "order c, x");
