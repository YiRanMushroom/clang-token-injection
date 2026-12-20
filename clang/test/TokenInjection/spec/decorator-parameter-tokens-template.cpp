// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// A decorator that takes tokens on a parameter of a member function of a
// class template rewrites the parameter for each specialization, when the
// class is instantiated: it receives the parameter-declaration's tokens and
// what it returns is that specialization's parameters. The body written in
// the class is read with them.
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = std::meta::token_sequence;

struct tag_t {};
consteval decorator_result with_tag(seq p) {
  return replace(^^{ \(p), tag_t = {} });
}
consteval decorator_result drop(seq) { return discard(); }
consteval decorator_result same(seq) { return keep(); }

// The spec's example: with_tag runs for each S<T>.
template <class T> struct S {
  void g(@with_tag T v);
  T h(@with_tag T v) { return v; }
};
S<int> s;
static_assert(std::is_same_v<decltype(&S<int>::g), void (S<int>::*)(int, tag_t)>);
static_assert(std::is_same_v<decltype(&S<long>::h), long (S<long>::*)(long, tag_t)>);
int u1 = S<int>().h(1, {});
int u2 = S<int>().h(2);

// It runs once per specialization, not at the definition.
struct Log {};
consteval decorator_result counted(seq) {
  annotate(^^Log, reflect_constant(annotations_of(^^Log).size()));
  return keep();
}
template <class T> struct C { void f(@counted T v); };
static_assert(annotations_of(^^Log).size() == 0);
C<int> c1;
C<char> c2;
C<int> c3;
static_assert(annotations_of(^^Log).size() == 2);

// The decorator may depend on the class's parameters.
template <int N> consteval decorator_result n_ints(seq) {
  if constexpr (N == 0)
    return discard();
  else
    return replace(^^{ int a, int b });
}
template <int N> struct P {
  constexpr int f(int x, @n_ints<N> int y) { return x; }
};
static_assert(std::is_same_v<decltype(&P<0>::f), int (P<0>::*)(int)>);
static_assert(std::is_same_v<decltype(&P<1>::f), int (P<1>::*)(int, int, int)>);
static_assert(P<0>().f(7) == 7);
static_assert(P<1>().f(7, 8, 9) == 7);

// The body reads the parameters the rewrite gave.
consteval decorator_result count_too(seq p) {
  return replace(^^{ \(p), int n });
}
template <class T> struct B {
  constexpr int f(@count_too T v) { return n; }
};
static_assert(B<char>().f('a', 3) == 3);

// Decorators that take a reflection: on the parameter in its place, and on
// those the rewrite wrote.
consteval decorator_result dflt(info p) {
  set_initializer(p, ^^{ = 5 });
  return keep();
}
consteval decorator_result two_dflt(seq) { return replace(^^{ @dflt int a, @dflt int b }); }
template <class T> struct D {
  constexpr int f(@two_dflt T) { return a + b; }
};
static_assert(D<int>().f() == 10);

// Not yet: a member defined outside its class, whose definition has the
// parameters as written.
template <class T> struct O { void f(@with_tag T v); }; // expected-error {{a decorator that takes tokens on a parameter of a function in a template is not supported yet}}
template <class T> void O<T>::f(T v) {}
void use_o() { O<int>().f(1); }
