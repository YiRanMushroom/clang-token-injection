// Converted from gcc/testsuite/g++.dg/token-injection/template-exit-fwd-in-template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.1, project form (raw-token macro) — M6 exit: `fwd!(x)` used inside templates; the expansion happens at the template definition and yields dependent code
// PROJECT DESIGN (milestones-r1.md M4/M6): `fwd` is an ordinary consteval
// function over std::meta::token_sequence (the paper's "untyped" fwd, §3.1).
// Its argument is raw tokens, which never depend on template parameters, so
// the invocation is expanded once, where the template is defined; the
// resulting `static_cast<decltype(u)&&>(u)` is dependent and instantiates
// like hand-written code.  The paper's typed form
// (`template <class T> __macro fwd(T&& t)`, needing instantiation-time
// expansion) is in not-planned/paper-macro-forms.C.  Outside templates:
// m4/exit-fwd.C.

#include <meta>
#include <type_traits>
#include <utility>

consteval auto fwd(std::meta::token_sequence, std::meta::token_sequence t) -> std::meta::token_sequence {
    return ^^{ static_cast<decltype(\(t))&&>(\(t)) };
}

struct Probe {
  constexpr int operator()(int&) const { return 1; }
  constexpr int operator()(int&&) const { return 2; }
  constexpr int operator()(const int&) const { return 3; }
};

// Function template: `u` has a dependent type.
template <class U>
constexpr int relay(U&& u) { return Probe()(fwd!(u)); }

constexpr int probe_lvalue() { int v = 0; return relay(v); }
constexpr int probe_const() { const int v = 0; return relay(v); }
static_assert(probe_lvalue() == 1);
static_assert(relay(0) == 2);
static_assert(probe_const() == 3);

// Generic lambda (an abbreviated function template).
constexpr auto relay_lambda = [](auto&& u) { return Probe()(fwd!(u)); };
constexpr int lambda_lvalue() { int v = 0; return relay_lambda(v); }
static_assert(lambda_lvalue() == 1);
static_assert(relay_lambda(0) == 2);

// Member template of a class template: both levels are dependent.
template <class Tag>
struct Relay {
  template <class U>
  constexpr int operator()(U&& u) const { return Probe()(fwd!(u)); }
};
constexpr int member_lvalue() { int v = 0; return Relay<void>()(v); }
static_assert(member_lvalue() == 1);
static_assert(Relay<void>()(0) == 2);

// Pack expansion over an invocation: the expansion
// `static_cast<decltype(us)&&>(us)` contains the unexpanded pack and the
// `...` that follows the invocation expands it.
constexpr int count_rvalues() { return 0; }
template <class U, class... Us>
constexpr int count_rvalues(U&& u, Us&&... us) {
  return (Probe()(fwd!(u)) == 2) + count_rvalues(fwd!(us)...);
}
constexpr int mixed() { int v = 0; return count_rvalues(v, 1, v, 2); }
static_assert(mixed() == 2);

// Move-only types go through.
struct MoveOnly {
  int v;
  constexpr MoveOnly(int v) : v(v) {}
  constexpr MoveOnly(MoveOnly&& o) : v(o.v) { o.v = -1; }
};
constexpr int take(MoveOnly m) { return m.v; }
template <class U>
constexpr int pass(U&& u) { return take(fwd!(u)); }
static_assert(pass(MoveOnly(7)) == 7);

// The result type, per specialization, from one expansion.
template <class U>
constexpr bool yields_rvalue(U&& u) {
  return std::is_rvalue_reference_v<decltype(fwd!(u))>;
}
constexpr bool lvalue_case() { int v = 0; return yields_rvalue(v); }
static_assert(!lvalue_case());
static_assert(yields_rvalue(0));

// The argument is tokens, so anything may be written, and it is pasted
// twice: an argument with side effects inside decltype is fine (unevaluated)
// but this is the author's care, not a language guarantee
// (m5/raw-args-pitfalls.C).
template <class U>
constexpr int once(U u) { return Probe()(fwd!(++u)) + u; }   // ++u evaluated once: the other copy is in decltype
// clang: -Wunsequenced (on by default) sees ++u and u unsequenced.
// expected-warning@-2 {{unsequenced modification and access to 'u'}}
static_assert(once(0) == 1 + 1);

// §3.1's warning in this form: a macro that writes `T&&` by hand gets
// whatever `T` means where the expansion lands — in a template that is the
// template's own parameter if it happens to be called T, and an error or an
// unrelated type otherwise.
consteval auto wrong_fwd(std::meta::token_sequence, std::meta::token_sequence t) -> std::meta::token_sequence {
    return ^^{ static_cast<T&&>(\(t)) };
}
template <class T>
constexpr int lucky(T&& u) { return Probe()(wrong_fwd!(u)); }
static_assert(lucky(0) == 2);
template <class U>
constexpr int unlucky(U&& u) { return Probe()(wrong_fwd!(u)); }   // round 3: an error only if instantiated
