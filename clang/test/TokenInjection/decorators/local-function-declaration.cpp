// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify -DP %s
// expected-no-diagnostics

// Spec 7.5: a block-scope function or extern variable declaration may be
// decorated. The decorator receives the entity it names (as ^^ names it after a
// declaration at namespace scope; ^^ of the block-scope one is ill-formed,
// P2996), and what it injects goes at the block, as for a local variable.
#include <meta>
using namespace std::meta;

consteval decorator_result tf(info c) {
  return define_outside(^^{
    constexpr bool \(id(identifier_of(c), "_takes_int")) =
        \(reflect_constant(type_of(c) == ^^void(int)));
  });
}

int g2(char);
void h() {
  @tf void g(int);
  static_assert(g_takes_int);
  @tf int g2(char); // the function declared at namespace scope above
  static_assert(!g2_takes_int);
}
// In another block: the declarations of the first are not here.
void h2() {
  @tf void g(int);
  static_assert(g_takes_int);
}
// An extern variable declaration.
consteval decorator_result tv(info c) {
  return define_outside(^^{
    constexpr bool \(id(identifier_of(c), "_is_long")) =
        \(reflect_constant(type_of(c) == ^^long));
  });
}
extern long ev2;
void h3() {
  @tv extern long ev;
  static_assert(ev_is_long);
  @tv extern long ev2; // the variable declared at namespace scope above
  static_assert(ev2_is_long);
}
constexpr bool same = [] {
  @tf int g2(char);
  return true;
}();

#ifdef P
// In a function template body read for each specialization: the function
// with the arguments known (GAP-P-DECORATED-LOCAL-KNOWN-ARGS).
template <class T> constexpr bool v() {
  @tf void k(T);
  return k_takes_int;
}
static_assert(v<int>());
static_assert(!v<char>());
#endif
