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
  void f(@lead! Ts... v);
};
static_assert(std::is_same_v<decltype(&MK<long, char>::f),
                             void (MK<long, char>::*)(int, long, char)>);
static_assert(std::is_same_v<decltype(&MK<>::f), void (MK<>::*)(int)>);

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
// Other tokens for a pack: read in a variadic pattern as template code, and
// instantiated: a pack of two, of one, and an empty pack.
template <class... Ts> struct KR {
  void f(@with_tag Ts... v);
  void g(int a, @with_tag Ts... v);
};
static_assert(std::is_same_v<decltype(&KR<int, long>::f),
                             void (KR<int, long>::*)(int, long, tag_t)>);
static_assert(std::is_same_v<decltype(&KR<char>::f), void (KR<char>::*)(char, tag_t)>);
static_assert(std::is_same_v<decltype(&KR<>::f), void (KR<>::*)(tag_t)>);
static_assert(std::is_same_v<decltype(&KR<>::g), void (KR<>::*)(int, tag_t)>);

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
// A default argument the rewriting writes is the declaration's.
template <class T> struct OT { constexpr int g(@with_tag T v); };
template <class T> constexpr int OT<T>::g(@with_tag T v) { return 5; }
static_assert(OT<int>().g(1) == 5);
// Anything else is an error.
template <class T> struct WP { // expected-note {{defined here}}
  void f(@with_tag T v);
  void g(@with_tag T v); // expected-note {{the declaration rewrites these parameters}}
};
template <class T> void WP<T>::f(T v, tag_t) {} // expected-error {{out-of-line definition of 'f' does not match any declaration in 'WP<T>'}}
template <class T> void WP<T>::g(T v) {} // expected-error {{the definition of 'g' outside its class does not write the rewritten parameters with the tokens of its declaration}}

// In a variadic template: the decorators written on the parameters a rewrite
// gives run on them, a member defined outside its class reads its body with
// them, and the body sees the pack.
consteval decorator_result noop(info) { return keep(); }
consteval decorator_result kept_dflt(seq) { return replace(^^{ @noop int c = 3 }); }
template <class... Ts> struct DV {
  constexpr int f(@two_dflt int) { return a + b + sizeof...(Ts); }
  constexpr int g(@count_too Ts... v);
  constexpr int h(@kept_dflt int) { return c; }
};
template <class... Ts>
constexpr int DV<Ts...>::g(@count_too Ts... v) { return n + (0 + ... + v); }
static_assert(DV<>().f() == 10);
static_assert(DV<int, int>().f() == 12);
static_assert(DV<int, int>().g(1, 2, 5) == 8);
static_assert(DV<>().g(5) == 5);
static_assert(DV<int>().h() == 3);
