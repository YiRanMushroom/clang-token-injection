// Spec 17.5 with 3a.3, 3a.4 (FIX-MACRO-10-GTL-IF): gtl::IF! and
// gtl::conditional_compile! expand to a (consteval { }) block. By default it
// runs at the template's definition, once: the declarations of the chosen
// block are seen by the code after the call, and a condition that depends on
// a template parameter is ill-formed. With -fexperimental-macro-support it
// runs for each specialization, with the parameters known.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=restrictive %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -DOPT -fsyntax-only -Xclang -verify=permissive %s
// permissive-no-diagnostics
#include <gtl/syntax>
using gtl::IF;

// A condition that does not depend on a template parameter: in both modes.
template <class T> constexpr int f() {
  IF!(sizeof(void*) >= 4) { int x = 1; } ELSE! { int x = 2; }
  return x;
}
static_assert(f<int>() == 1);

template <class T> constexpr int g() {
  gtl::conditional_compile!{ if (sizeof(char) == 2) { int y = 10; } else { int y = 20; } }
  return y;
}
static_assert(g<int>() == 20);

template <class T> struct S {
  IF!(true) { T a = 4; }
  constexpr T get() const { return a; }
};
static_assert(S<long>{}.get() == 4);

// A condition on a template parameter.
template <class T> constexpr int fd() {
  IF!(sizeof(T) == 4) { return 4; } ELSE! { return 8; } // restrictive-error {{'sizeof(T)' is not a constant expression}} restrictive-note {{'T' is a template parameter}}
}
template <class T> struct Sd {
  gtl::conditional_compile!{ if (sizeof(T) == 1) { static constexpr int n = 1; } else { static constexpr int n = 2; } } // restrictive-error {{'sizeof(T)' is not a constant expression}} restrictive-note {{'T' is a template parameter}}
};
#ifdef OPT
static_assert(fd<int>() == 4 && fd<char>() == 8);
static_assert(Sd<char>::n == 1 && Sd<int>::n == 2);
#endif
