// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-fwd.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.1, project form (raw-token macro) — M4 exit: `fwd`, forwarding without std::forward
// PROJECT DESIGN (milestones-r1.md, M4): a macro is an ordinary consteval
// function from token sequences to a token sequence; `fwd!(x)` expands the
// result of `fwd(^^{ }, ^^{ x })`.  The body is the paper's untyped `fwd` unchanged.
// The paper's `__macro` declarations and its typed form
// (`template <class T> __macro fwd(T&& t)`) are not implemented:
// not-planned/paper-macro-forms.C.  Use inside templates: m6/exit-fwd-in-template.C.

#include <meta>
#include <type_traits>
#include <utility>

consteval auto fwd(std::meta::token_sequence, std::meta::token_sequence toks) -> std::meta::token_sequence {
    return ^^{ static_cast<decltype(\(toks))&&>(\(toks)) };
}

struct Probe {};
constexpr int kind(Probe&) { return 1; }
constexpr int kind(Probe const&) { return 2; }
constexpr int kind(Probe&&) { return 3; }

// Non-template use.
constexpr int by_rvalue(Probe&& p) { return kind(fwd!(p)); }
constexpr int by_lvalue(Probe& p) { return kind(fwd!(p)); }

Probe g;
const Probe cg;
static_assert(by_rvalue(Probe{}) == 3);
static_assert(by_lvalue(g) == 1);

// Inside a generic lambda.  The argument is only tokens, so nothing about the
// invocation is dependent and it expands at the template definition;
// `decltype(x)` in the expansion is dependent as in hand-written code.
auto old_f = [](auto&& x) { return kind(std::forward<decltype(x)>(x)); };
auto new_f = [](auto&& x) { return kind(fwd!(x)); };

static_assert(new_f(g) == 1 && old_f(g) == 1);
static_assert(new_f(cg) == 2 && old_f(cg) == 2);
static_assert(new_f(Probe{}) == 3 && old_f(Probe{}) == 3);

// The value category of the macro invocation itself.
template <class T> constexpr bool is_rvalue_call(T&& t) {
  return std::is_rvalue_reference_v<decltype(fwd!(t))>;
}
static_assert(is_rvalue_call(Probe{}));
static_assert(!is_rvalue_call(g));

// The invocation is sugar: the function can be called directly and its result
// compared as a value.
static_assert(fwd(^^{ }, ^^{ p }) == ^^{ static_cast<decltype(p)&&>(p) });

// The argument's tokens are pasted twice.  Nothing checks for double
// evaluation (arguments are raw tokens in this design); here the operand of
// decltype is unevaluated, so `n++` runs once.
constexpr int once() {
  int n = 0;
  (void)fwd!(n++);
  return n;
}
static_assert(once() == 1);
