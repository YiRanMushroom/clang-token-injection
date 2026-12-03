// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// C++26 [expr.const]: the initializer of a constexpr or constinit variable is
// manifestly constant-evaluated, and its subexpressions are in an immediate
// function context: a consteval call inside it is not an immediate invocation
// of its own (it is evaluated with the variable's constant initialization) and
// does not make the enclosing function immediate. GCC agrees on every case.

struct G {
  int n = 0;
  consteval G &add(int k) { n += k; return *this; }
  consteval int build() const { return n; }
};
consteval int id(int x) { return x; } // expected-note {{declared here}}

// A chain of consteval calls on a temporary: G().add(1) alone would refer to
// a temporary, which is not a constant expression.
constexpr int v = G().add(1).add(2).build();
static_assert(v == 3);
constexpr int w = id(G().add(4).build());
static_assert(w == 4);
constexpr int m = G().add(5).n;
static_assert(m == 5);
constinit int ci = G().add(6).build();

int local() {
  constexpr int x = G().add(1).build();
  static constexpr int y = G().add(2).n;
  return x + y;
}

// Instantiated initializers.
template <class T> constexpr int vt = G().add(sizeof(T)).build();
static_assert(vt<char> == 1);
template <class T> struct S { static constexpr int k = G().add(sizeof(T)).n; };
static_assert(S<short>::k == 2);

// No escalation: f<int> and the lambda stay non-immediate.
template <class T> constexpr int f() {
  constexpr int x = G().add(1).build();
  return x;
}
int (*pf)() = f<int>;
auto lam = [] { constexpr int x = G().add(1).build(); return x; };
int (*pl)() = lam;

// The body of a lambda in such an initializer is not a subexpression of it:
// its call operator escalates as anywhere else.
constexpr auto esc = [](int x) { return id(x); };
static_assert(esc(7) == 7);
int runtime(int a) { // expected-note {{declared here}}
  return esc(a); // expected-error {{call to immediate function '(lambda)::operator()' is not a constant expression}} \
                 // expected-note {{function parameter 'a' with unknown value cannot be used in a constant expression}}
}

// The initializer must still be a constant expression.
int nonconst(int a) { // expected-note {{declared here}}
  constexpr int x = id(a); // expected-error {{constexpr variable 'x' must be initialized by a constant expression}} \
                           // expected-note {{function parameter 'a' with unknown value cannot be used in a constant expression}}
  return x;
}
constexpr auto pid = &id; // expected-error {{constexpr variable 'pid' must be initialized by a constant expression}} \
                          // expected-note {{pointer to a consteval declaration is not a constant expression}}
