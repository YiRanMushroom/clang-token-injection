// Converted from gcc/testsuite/g++.dg/token-injection/expansion-context-deferral.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// PROJECT DESIGN (user decision 2026-12-02): macro_expansion_context() is
// the template when the macro is expanded where the template is defined,
// and the specialization when it is expanded at the instantiation.
// Macros in templates, round 3: every macro call in a block of a function
// template waits for the instantiation with the rest of its block, so in
// a function body the context is always the specialization.

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

consteval seq ctx(seq, seq) {
  return ^^{ std::string_view(\(std::meta::str_lit(display_string_of(std::meta::macro_expansion_context())))) };
}
consteval seq is_spec(seq, seq) {
  auto c = std::meta::macro_expansion_context();
  return has_template_arguments(c) ? ^^{ true } : ^^{ false };
}
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; }

template <class T> constexpr std::string_view before(T) { auto s = ctx!(); return s; }
template <class T> constexpr std::string_view after(T t) { auto u = t.same!(); auto s = ctx!(); return s; }
template <class T> constexpr bool spec_before(T) { return is_spec!(); }
template <class T> constexpr bool spec_after(T t) { (void) t.same!(); return is_spec!(); }
// The block that waits is the innermost one; a later call in the outer
// block waits on its own.
template <class T> constexpr bool spec_outer(T t) { { (void) t.same!(); } return is_spec!(); }

static_assert(spec_before(1));
static_assert(spec_after(1));
static_assert(spec_outer(1));

int main()
{
  auto b = before(1), a = after(1);
  if (b.find("T = int") == b.npos || b.find("before") == b.npos)
    __builtin_abort();
  if (a.find("T = int") == a.npos || a.find("after") == a.npos)
    __builtin_abort();
}
