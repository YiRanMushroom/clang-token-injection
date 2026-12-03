// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// Default-initialization of std::meta::info zero-initializes it to the null
// reflection, and a const std::meta::info may be default-initialized
// ([dcl.init.general], C++26).

using info = decltype(^^int);

constexpr info a;
static_assert(a == info{});
const info c; // accepted; not usable in constant expressions (not integral)
constexpr info arr[2];
static_assert(arr[1] == info{});

struct S {
  info m;
  info n[2];
};
constexpr S s{};
static_assert(s.m == info{} && s.n[1] == info{});

consteval bool local() {
  info l;
  const info k;
  return l == info{} && k == info{};
}
static_assert(local());

template <class T> struct Holder { T v; };
constexpr Holder<info> h{};
static_assert(h.v == info{});

// A new-expression without an initializer default-initializes too (also in a
// template, where the implicit initializer is computed again).
consteval bool heap() {
  info *p = new info;
  info *q = new info[3];
  bool ok = *p == info{} && q[0] == info{} && q[2] == info{};
  delete p;
  delete[] q;
  return ok;
}
static_assert(heap());

template <class T> consteval bool heap_dependent() {
  T *p = new T;
  T *q = new T[2];
  info *r = new info;
  bool ok = *p == T{} && q[1] == T{} && *r == info{};
  delete p;
  delete[] q;
  delete r;
  return ok;
}
static_assert(heap_dependent<info>());

template <class T> struct WithDefault { T v = T(); };
template <class T> consteval bool heap_class() {
  WithDefault<T> *p = new WithDefault<T>;
  bool ok = p->v == T{};
  delete p;
  return ok;
}
static_assert(heap_class<info>());
