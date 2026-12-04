// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// display_string_of(function_body_of(F)) writes F's signature as GCC's %D does
// (ticket FIX-DISPLAY-FNBODY-TEMPLATE; expected strings taken from the GCC fork):
// the uninstantiated declaration (template parameters in the parameters,
// return type and enclosing class templates), its specifiers, a trailing
// requires-clause, and the bindings of a specialization in brackets, the
// function's own first, then the enclosing classes, innermost first.
// Display strings are debugging output: where GCC and Clang spell a type or an
// expression differently (spaces, `short int`), only the shape is checked.

#include <concepts>
#include <meta>
#include <string_view>

using std::meta::display_string_of;
using std::meta::function_body_of;

consteval std::string_view shown(std::meta::info f) {
  return display_string_of(function_body_of(f));
}

// Function templates.
template <class T> T f(T t) { return t; }
template <typename T, int N> int g(T (&a)[N]) { return N; }
template <class T> requires std::integral<T> T h(T t) { return t; }
template <std::integral T> T h2(T t) { return t; }
template <class T> T h3(T t) requires (sizeof(T) > 1) { return t; }
template <template <class> class TT, class U> void k(TT<U>) {}
template <auto V, class T = int> T d(T x = V) { return x; }
template <class T> auto tr(T t) -> decltype(t + 1) { return t + 1; }
namespace ns { template <class T> constexpr T nf(T t) { return t; } }

static_assert(shown(^^f) == "<function-body of T f(T)>");
static_assert(shown(^^g) == "<function-body of int g(T (&)[N])>");
static_assert(shown(^^h) == "<function-body of T h(T)>");   // template-head constraints not shown
static_assert(shown(^^h2) == "<function-body of T h2(T)>");
static_assert(shown(^^h3).starts_with("<function-body of T h3(T) requires "));
static_assert(shown(^^k) == "<function-body of void k(TT<U>)>");
static_assert(shown(^^d) == "<function-body of T d(T)>");
static_assert(shown(^^tr).starts_with("<function-body of decltype"));
static_assert(shown(^^tr).ends_with(" tr(T)>"));
static_assert(shown(^^ns::nf) == "<function-body of constexpr T ns::nf(T)>");

// Specifiers of ordinary functions.
constexpr int ce(int x) { return x; }
consteval int cv() { return 1; }
inline int il() noexcept { return 1; }
struct B { virtual int vf(int) const & { return 0; } };
static_assert(shown(^^ce) == "<function-body of constexpr int ce(int)>");
static_assert(shown(^^cv) == "<function-body of consteval int cv()>");
static_assert(shown(^^il) == "<function-body of int il()>");
static_assert(shown(^^B::vf) == "<function-body of virtual int B::vf(int) const &>");

// Member templates.
struct S {
  template <class T> T m(T t) const { return t; }
  template <class T> static T sm(T t) { return t; }
};
static_assert(shown(^^S::m) == "<function-body of T S::m(T) const>");
static_assert(shown(^^S::sm) == "<function-body of static T S::sm(T)>");

// Members of class template specializations: the pattern, then the bindings.
template <class X> struct C {
  template <class T> T cm(T t, X x) { return t; }
  X plain(X x) { return x; }
  X req(X x) requires (sizeof(X) > 1) { return x; }
  template <class Y> struct D {
    int dm(X, Y) { return 0; }
    template <class T> T dt(T t) { return t; }
  };
};
template <class T> struct E { template <class U> requires std::is_same_v<U, T> void er(U) {} };

// clang: user choice, differs from GCC (T C<X>::cm(T, X) [with X = int]): a
// member template of a specialization is written in the specialization.
static_assert(shown(^^C<int>::cm) == "<function-body of T C<int>::cm(T, int)>");
static_assert(shown(^^C<int>::plain) == "<function-body of X C<X>::plain(X) [with X = int]>");
static_assert(shown(^^C<char>::req).starts_with("<function-body of X C<X>::req(X) requires "));
static_assert(shown(^^C<char>::req).ends_with(" [with X = char]>"));
static_assert(shown(^^C<int>::D<char>::dm)
              == "<function-body of int C<X>::D<Y>::dm(X, Y) [with Y = char; X = int]>");
// clang: user choice, differs from GCC (T C<X>::D<Y>::dt(T) [with ...]).
static_assert(shown(^^C<int>::D<char>::dt)
              == "<function-body of T C<int>::D<char>::dt(T)>");
static_assert(shown(^^C<int>::D<char>::dt<double>)
              == "<function-body of T C<X>::D<Y>::dt(T) [with T = double; Y = char; X = int]>");
// clang: user choice, differs from GCC (void E<T>::er(U) [with T = int]).
static_assert(shown(^^E<int>::er) == "<function-body of void E<int>::er(U)>");

// An explicit specialization: the primary template with the bindings, as GCC.
template <class T> T sp(T t) { return t; }
template <> int sp<int>(int t) { return t; }
static_assert(shown(^^sp<int>) == "<function-body of T sp(T) [with T = int]>");
