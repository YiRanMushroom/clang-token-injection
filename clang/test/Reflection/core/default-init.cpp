// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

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

// Members: the implicit default constructor (trivial or not) and a
// constructor without a mem-initializer default-initialize them, which
// initializes the std::meta::info subobjects only (GCC fork 1bee0a5a67f,
// g++.dg/reflect/default_init1.C).
struct M { info r; info a[2]; info m[2][2]; };
struct U { info r; int i; constexpr U() {} };
struct V { info r; M s; M arr[2]; V() = default; constexpr ~V() {} };
struct D : M { info own; };
struct Virt { info r; constexpr virtual int f() const { return 0; } };
struct CM { const info c; const info ca[2]; constexpr CM() {} };
struct Anon { union { info u; int i; }; info s; };
template <class T> struct TH { T v; constexpr TH() {} };

consteval bool members() {
  M s;
  U u;
  V v;
  D d;
  Virt vt;
  CM cm;
  Anon an;
  TH<info> th;
  TH<M> thm;
  return s.r == info{} && s.a[1] == info{} && s.m[1][1] == info{} &&
         u.r == info{} && v.r == info{} && v.s.a[0] == info{} &&
         v.arr[1].m[1][0] == info{} && d.own == info{} && d.r == info{} &&
         d.m[0][1] == info{} && vt.r == info{} && cm.c == info{} &&
         cm.ca[1] == info{} && an.s == info{} && th.v == info{} &&
         thm.v.a[1] == info{};
}
static_assert(members());

consteval bool heap_members() {
  M *p = new M;
  M *q = new M[2];
  int n = 2;
  M *r = new M[n];
  V *w = new V[n];
  info (*m)[2] = new info[n][2];
  bool ok = p->r == info{} && q[1].a[1] == info{} && r[1].m[1][1] == info{} &&
            w[1].arr[0].r == info{} && m[1][1] == info{};
  delete p;
  delete[] q;
  delete[] r;
  delete[] w;
  delete[] m;
  return ok;
}
static_assert(heap_members());

consteval bool const_new() {
  const info *c = new const info;
  const info *a = new const info[2];
  bool ok = *c == info{} && a[1] == info{};
  delete c;
  delete[] a;
  return ok;
}
static_assert(const_new());

// A value-initialized array of arrays in a new-expression with a runtime
// bound (not reflection specific).
consteval int value_init_rows() {
  int n = 2;
  int (*m)[2] = new int[n][2]();
  int r = m[1][1] + m[0][1];
  delete[] m;
  return r;
}
static_assert(value_init_rows() == 0);

// Only the std::meta::info subobjects are initialized.
struct W { info r; int i; };
consteval int partial() {
  W w; // expected-note {{declared here}}
  return w.i; // expected-note {{read of uninitialized object is not allowed in a constant expression}}
}
constexpr int pi = partial(); // expected-error {{constexpr variable 'pi' must be initialized by a constant expression}} \
                              // expected-note {{in call to 'partial()'}}

// A class with an info member and no default member initializer is not
// const-default-constructible, and the implicit default constructor of a
// class with a const info member is deleted.
constexpr M cm; // expected-error {{default initialization of an object of const type 'const M' without a user-provided default constructor}}
struct CK { const info c; }; // expected-note {{default constructor of 'CK' is implicitly deleted because field 'c' of const-qualified type 'const info'}}
CK ck; // expected-error {{call to implicitly-deleted default constructor of 'CK'}}
