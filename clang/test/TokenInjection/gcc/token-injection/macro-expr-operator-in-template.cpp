// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-in-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.4, project form (macro_expr) — an annotated operator used in a template: with dependent operands the selection and the expansion happen at instantiation
// PROJECT DESIGN (milestones-r1.md M8): "dependent calls are deferred to
// instantiation"; the same for the operator form.
// Operand passing (user decision 2026-12-01): like a.f!(b), the left (or only)
// operand's tokens are the receiver and the right operand's tokens are args.

#include <meta>

using seq = std::meta::token_sequence;

struct Lazy { bool b; };
struct Eager { bool b; };

consteval auto or_impl(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver)).b ? ::Lazy{true} : ::Lazy{(\(args)).b}) };
}
[[=std::meta::macro_expr(^^or_impl)]] decltype(auto) operator or(Lazy, Lazy) = default;
constexpr Eager operator or(Eager a, Eager b) { return {a.b or b.b}; }

int calls = 0;
template <class T> T touch(bool v) { ++calls; return T{v}; }

// Dependent operands: which `operator or` is selected, and so whether there
// is an expansion at all, is known per instantiation.
template <class T>
bool either(bool x, bool y) {
  return (touch<T>(x) or touch<T>(y)).b;
}

// Non-dependent operands inside a template: expanded when the template is
// parsed.
template <class T>
bool fixed(T) {
  return (touch<Lazy>(true) or touch<Lazy>(false)).b;
}

// The operands' tokens are parsed again at instantiation, in the template's
// context.
// DECISION NEEDED: names in the pasted operand tokens are looked up at instantiation (same question as dependent.C).
template <class T>
bool with_local(T a) {
  T local{false};
  return (local or a).b;
}

// Other operator forms with dependent operands; the template parameter
// names in the operand tokens mean the instantiation's arguments.
consteval auto count_impl(seq receiver, seq args) -> seq { return ^^{ \(receiver.size() + args.size()) }; }
consteval auto get_impl(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver)).b ? (\(args)) : -1) };
}
struct Ops {
  bool b;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator-(const Ops&) = default;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator++(const Ops&, int) = default;
  [[=std::meta::macro_expr(^^get_impl)]]   friend decltype(auto) operator[](const Ops&, int) = default;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator+=(const Ops&, int) = default;
};
template <class T, int N>
struct User {
  T t{true};
  constexpr int neg() const { return -t; }                // t
  constexpr int post() const { return t++; }              // t
  constexpr int index() const { return t[N + sizeof(T)]; }
  constexpr int assign() const { return t += N; }         // t | N
  template <class U> constexpr int inner(U u) const { return u[N]; }
};
static_assert(User<Ops, 4>{}.neg() == 1);
static_assert(User<Ops, 4>{}.post() == 1);
static_assert(User<Ops, 4>{}.index() == 5);
static_assert(User<Ops, 4>{}.assign() == 2);
static_assert(User<int, 4>{}.inner(Ops{true}) == 4);
static_assert(User<int, 4>{}.neg() == -1);                // built-in for int

int main() {
  if (not either<Lazy>(true, false) or calls != 1) __builtin_abort();   // short-circuit
  calls = 0;
  if (not either<Eager>(true, false) or calls != 2) __builtin_abort();  // ordinary call
  calls = 0;
  if (not fixed(0) or calls != 1) __builtin_abort();
  if (not with_local(Lazy{true})) __builtin_abort();
  if (with_local(Eager{false})) __builtin_abort();
}
