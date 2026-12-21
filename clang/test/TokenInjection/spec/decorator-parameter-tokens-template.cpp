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

// A macro: it runs for each specialization, its result in front of the
// parameter-declaration, which is read there with the decorators on it.
consteval seq lead_impl(seq, seq) { return ^^{ int lead, }; }
consteval lead!(...) = lead_impl;
template <class T> struct MP {
  constexpr int f(@lead! T v) { return lead + v; }
  constexpr int g(@lead! @dflt T v) { return lead + v; }
};
static_assert(std::is_same_v<decltype(&MP<long>::f), int (MP<long>::*)(int, long)>);
static_assert(MP<int>().f(1, 2) == 3);
static_assert(MP<int>().g(1) == 6);
template <class... Ts> struct MK {
  void f(@lead! Ts... v); // expected-error {{a macro on a parameter of a function in a template is not supported yet}}
};
MK<int> mk; // expected-note {{in instantiation of template class 'MK<int>' requested here}}

// A block-scope function declaration in a function template: rewritten for
// each instantiation of the code around it, before the code after it.
template <class T> constexpr bool local_rewrite() {
  int local(@count_too T v);
  int local_macro(@lead! T v);
  return std::is_same_v<decltype(local), int(T, int)> &&
         std::is_same_v<decltype(local_macro), int(int, T)>;
}
static_assert(local_rewrite<long>());
static_assert(local_rewrite<char>());

// A pack: the decorator receives the parameter-declaration's tokens once; kept,
// it stands for the parameters of its expansion, discarded, for none.
template <class... Ts> struct K {
  constexpr int g(@same Ts... v, int b) { return b; }
  constexpr int h(@drop Ts... v, int b) { return b; }
};
static_assert(K<int, long>().g(1, 2, 3) == 3);
static_assert(std::is_same_v<decltype(&K<int, long>::h), int (K<int, long>::*)(int)>);
static_assert(K<int, long>().h(4) == 4);
// Not yet: other tokens for a pack, which is not bound where they are read.
template <class... Ts> struct KR {
  void f(@with_tag Ts... v); // expected-error {{a decorator that takes tokens on a parameter of a function in a template is not supported yet}}
};
KR<int> kr; // expected-note {{in instantiation of template class 'KR<int>' requested here}}

// A member defined outside its class writes the rewritten parameter with the
// tokens of the declaration, the decorator included: it is rewritten for each
// specialization as the declaration is, and its body is read with the
// specialization's parameters.
template <class T> struct O {
  constexpr int f(@count_too T v);
  constexpr int g(@count_too T v);
};
template <class T> constexpr int O<T>::f(@count_too T v) { return n + 1; }
static_assert(O<int>().f(1, 2) == 3);
// A specialization declared before the definition is read.
O<long> early;
template <class T> constexpr int O<T>::g(@count_too T v) { return n; }
static_assert(O<long>().g(1, 4) == 4);
// Anything else is an error.
template <class T> struct WP { // expected-note {{defined here}}
  void f(@with_tag T v);
  void g(@with_tag T v); // expected-note {{the declaration rewrites these parameters}}
};
template <class T> void WP<T>::f(T v, tag_t) {} // expected-error {{out-of-line definition of 'f' does not match any declaration in 'WP<T>'}}
template <class T> void WP<T>::g(T v) {} // expected-error {{the definition of 'g' outside its class does not write the rewritten parameters with the tokens of its declaration}}
