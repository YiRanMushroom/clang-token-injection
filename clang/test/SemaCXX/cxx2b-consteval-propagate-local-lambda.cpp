// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -fexperimental-new-constant-interpreter %s

// P2564: a generic lambda of a non-template function, called from the
// instantiation of a function template. The call operator specialization is
// instantiated at the call (not deferred to the end of the unrelated enclosing
// instantiation), so its escalation is known when the immediate-escalating
// caller is checked. Was: "immediate function 'operator()<int>' used before it
// is defined"; the GCC fork accepts.

struct S { consteval S(int) {} };
template<class F> constexpr auto call(F f) -> decltype(f(0)) { return f(0); }
template<class F> constexpr auto call_auto(F f) { return f(0); }
template<class F> constexpr S call_n(F f, int n) { return f(n); } // expected-note {{is an immediate function because its body evaluates the address of an immediate function 'operator()<int>'}}

consteval void g() {
  auto l = [](auto e) -> S { return S(e); };
  call(l);
  call_auto(l);
  (void)sizeof(l(0));
  call(l);
}

void h(int n) { // expected-note {{declared here}}
  auto l = [](auto e) -> S { return S(e); };
  (void)call_n(l, n); // expected-error {{call to immediate function 'call_n<(lambda at}} \
                // expected-note {{function parameter 'n' with unknown value cannot be used in a constant expression}}
}

// The enclosing function is itself being instantiated: the member still waits
// for the end of that instantiation (it needs its local declarations).
template<class T> consteval int outer() {
  constexpr T k = 3;
  auto l = [](auto e) { return e + k; };
  return call_auto(l);
}
static_assert(outer<int>() == 3);

// Recursion through a deferred local member (#98526 shape): the deferred
// definition is instantiated after the caller's return type is deduced, and
// its escalation still reaches the caller.
namespace recursive {
template <typename F> struct rec {
  template <typename... A> constexpr auto operator()(A... a) const {
    return fn(*this, a...);
  }
  F fn;
};
template <typename F> rec(F) -> rec<F>;
consteval int k() {
  return rec{[](auto &self, int n) -> S { return n ? self(n - 1) : S(0); }}(3), 1;
}
static_assert(k() == 1);
void nk(int n) {
  rec{[](auto &self, int m) -> int { return m ? self(m - 1) : 0; }}(n);
}
} // namespace recursive
