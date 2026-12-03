// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -fexperimental-new-constant-interpreter %s
// expected-no-diagnostics

// constexpr structured bindings (P2686) in a function body: building the
// bindings names the constexpr decomposed variable; that potential
// non-odr-use is resolved with the declaration (was: assertion "Leftover
// expressions for odr-use checking"). GCC reflect/crash16.C.

struct B { int x, y; };
struct I { decltype(^^int) r, s; };

void members() {
  constexpr B b{1, 2};
  constexpr auto [x, y] = b;
  static_assert(x == 1 && y == 2);
}

void array() {
  constexpr int a[2] = {3, 4};
  constexpr auto [p, q] = a;
  static_assert(p + q == 7);
}

void info() {
  constexpr I i{^^::, ^^int};
  constexpr auto [r, s] = i;
  static_assert(r == ^^:: && s == ^^int);
}

void lambda() {
  constexpr B b{1, 2};
  constexpr auto [x, y] = b;
  (void)[&] { static_assert(x == 1); return y; }();
}

template <class T> void tmpl() {
  constexpr T b{5, 6};
  constexpr auto [x, y] = b;
  static_assert(x == 5 && y == 6);
}
template void tmpl<B>();

constexpr B g{7, 8};
constexpr auto [gx, gy] = g;
static_assert(gx == 7 && gy == 8);
