// A definition instantiated while a constant expression is evaluated (here
// by std::meta::substitute; also when a native query is answered) checks the
// diagnose_if and enable_if conditions of the calls in it, which the constant
// interpreter evaluates nested in the running evaluation. libc++'s string
// and string_view constructors have such conditions (clangd on Windows
// asserted on the example).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>

constexpr int g(const char *p)
    __attribute__((diagnose_if(p == nullptr, "null pointer", "warning"))) {
  return p ? 1 : 0;
}
constexpr int h(int v) __attribute__((enable_if(v >= 0, ""))) { return v; }
template <class T> constexpr int f(T) { return g("x") + h(1); }
template <class T> constexpr int warns(T) {
  return g(nullptr); // expected-warning 2 {{null pointer}}
}

struct S {
  consteval {
    constexpr auto r = std::meta::substitute(^^f, {^^int});
    int v = 1 + std::meta::extract<int (*)(int)>(r)(0);
    if (v != 3)
      throw 0;
    constexpr auto w = std::meta::substitute(^^warns, {^^long});
    if (std::meta::extract<int (*)(long)>(w)(0) + v != 3)
      throw 0;
  }
};
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
