// Converted from gcc/testsuite/g++.dg/decorators/set-initializer-static.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_initializer on static data members initialized in their
// class: their decorators run before the initializer is parsed (as for a
// namespace-scope variable), which may be replaced (`= e', `{ }'), wrapped
// or removed; constexpr, inline, const and auto static data members;
// initializer_tokens_of on them, also when they are not decorated.  An
// inline static data member (or static data member template) declared
// without an initializer gets one; a decorated out-of-class definition of
// a static data member is decorated like a namespace-scope variable.

// clang: decorators after a template-head or in a templated entity (w2, C)
// are T4-SPEC; until then they are refused, so those parts are left out.

#include <meta>
#include <string>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval bool same(token_sequence a, token_sequence b) { return a == b; }

// The wrap idiom: the old initializer inside the new one.
consteval decorator_result doubled(info v) {
  if (!is_open(v)) throw "closed";
  auto old = initializer_tokens_of(v);
  if (old.size() < 2 || old[0] != ^^{ = }[0]) throw "not = e";
  token_sequence e;
  for (std::size_t i = 1; i < old.size(); ++i)
    e += token_sequence{old[i]};
  set_initializer(v, ^^{ = 2 * (\tokens(e)) });
  return keep();
}

consteval decorator_result braced(info v) {
  set_initializer(v, ^^{ { 41 + 1 } });
  return keep();
}

consteval decorator_result as_long(info v) {
  bool threw = false;
  try { (void) type_of(v); } catch (std::meta::exception &) { threw = true; }
  if (!threw) throw "auto deduced too early";
  if (!same(initializer_tokens_of(v), ^^{ = 1 })) throw "tokens";
  set_initializer(v, ^^{ = 5L });
  return keep();
}

consteval decorator_result greeting(info v) {
  if (!same(initializer_tokens_of(v), ^^{ = "x" })) throw "string tokens";
  set_initializer(v, ^^{ = std::string("hello, ") + "world" });
  return keep();
}

consteval decorator_result none(info v) {
  set_initializer(v, ^^{ });
  return keep();
}

consteval decorator_result five(info v) {
  if (!is_open(v)) throw "closed";
  if (!same(initializer_tokens_of(v), ^^{ })) throw "not empty";
  set_initializer(v, ^^{ = 5 });
  if (!same(initializer_tokens_of(v), ^^{ = 5 })) throw "not new";
  return keep();
}

consteval decorator_result paren(info v) {
  set_initializer(v, ^^{ (6) });
  return keep();
}

consteval decorator_result keep_it(info) { return keep(); }

int counter = 7;

struct S {
  @doubled static constexpr int n = 42;
  @doubled static const int k = 1;
  @braced static inline int i = 0;
  @braced static constexpr long b{3};
  @as_long static constexpr auto a = 1;
  @greeting static inline std::string s = "x";
  @doubled static inline int dyn = counter + 1;
  @none static const int declared_only = 5;
  static constexpr int plain = 3 + 4;
  // No initializer written: set_initializer adds one.
  @five static inline int x;
  @five static constexpr int c;
  @keep_it static inline int z;
  @five template <class U> static inline U w;
  // clang: T4-SPEC: template <class U> @five static inline U w2;
  // Defined outside the class.
  static int d;
  static int e;
  // A constexpr static data member is usable later in the class.
  int arr[n];
  consteval {
    if (!same(initializer_tokens_of(^^n), ^^{ = 2 * (42) })) throw "n";
    if (!same(initializer_tokens_of(^^plain), ^^{ = 3 + 4 })) throw "plain";
    if (!same(initializer_tokens_of(^^declared_only), ^^{ })) throw "gone";
    if (is_open(^^n) || is_open(^^plain)) throw "open";
    if (!same(initializer_tokens_of(^^x), ^^{ = 5 })) throw "x";
  }
};
const int S::declared_only = 6;
@five int S::d;
@paren int S::e;
static_assert(S::c == 5);

// clang: T4-SPEC: template <class T> struct C { @five static inline T y; };

static_assert(S::n == 84);
static_assert(S::k == 2);
static_assert(S::b == 42);
static_assert(std::is_same_v<decltype(S::a), const long>);
static_assert(S::a == 5);
static_assert(sizeof(S::arr) == 84 * sizeof(int));

// A class template specialized explicitly is an ordinary class.
template <class T> struct X { };
template <> struct X<int> {
  @braced static constexpr int v = 0;
};
static_assert(X<int>::v == 42);

int main() {
  if (S::i != 42 || S::s != "hello, world" || S::dyn != 16)
    __builtin_abort();
  if (S::declared_only != 6)
    __builtin_abort();
  if (S::x != 5 || S::z != 0 || S::d != 5 || S::e != 6)
    __builtin_abort();
  if (S::w<int> != 5) // clang: T4-SPEC: S::w2<long>, C<int>::y
    __builtin_abort();
}
