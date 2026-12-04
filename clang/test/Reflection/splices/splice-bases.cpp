// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// P3293 base class subobject splices: 'obj.[: b :]' and 'p->[: b :]' where b
// reflects a direct base class relationship (R2B-BASE). Behaviour as the GCC
// fork (g++.dg/reflect/splicing-base*.C); an object of a class derived from
// the base-specifier's class is accepted when that conversion is unambiguous
// (as the GCC fork since 33dd6be13b5, splice-base-derived.C). No access check:
// the splice names the base directly.

using info = decltype(^^int);
using size_t = __SIZE_TYPE__;

// bases_of(r, access_context::unchecked())[i] through the gather builtin.
consteval info base(info r, size_t i) {
  size_t n = __builtin_meta_members_gather(nullptr, 0, r, 1, info{}, info{});
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, 1, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

namespace direct_base_not_indirect {
struct B { int b; };
struct C : B { constexpr int get() const { return b; } };
struct D : B, C {}; // expected-warning {{direct base 'B' is inaccessible due to ambiguity}}
constexpr int f() {
  D d = {1, {}};
  // The direct B, not the B inside C.
  B &b = d.[:base(^^D, 0):];
  b.b += 10;
  return 10 * b.b + d.get();
}
static_assert(f() == 110);
} // namespace direct_base_not_indirect

namespace access {
struct A { int a; };
struct B { int b; };
struct C { int c; };
struct V { int v; };
struct I : public A, protected B, private C { int i; };
constexpr int f() {
  I i{};
  i.[:base(^^I, 0):].a = 1;
  i.[:base(^^I, 1):].b = 2;
  i.[:base(^^I, 2):].c = 3;
  I *p = &i;
  C *cp = &p->[:base(^^I, 2):];
  return i.i + p->[:base(^^I, 0):].a * 100 + p->[:base(^^I, 1):].b * 10 +
         cp->c;
}
static_assert(f() == 123);

struct L : virtual A {};
struct N : L, private virtual A {};
int g(N &n) {
  A *a = &n.[:base(^^N, 1):];
  L &l = n.[:base(^^N, 0):];
  return a->a + l.[:base(^^L, 0):].a;
}
} // namespace access

namespace categories {
struct A { int a; };
struct D : A {};
struct X : D {};
const D cd{};
D *pd = nullptr;
static_assert(same<decltype((cd.[:base(^^D, 0):])), const A &>);
static_assert(same<decltype((D{}.[:base(^^D, 0):])), A &&>);
static_assert(same<decltype((pd->[:base(^^D, 0):])), A &>);
X x;
A &ax = x.[:base(^^D, 0):];

struct Y : D, A {}; // expected-warning {{direct base 'A' is inaccessible due to ambiguity}}
Y y;
A &ay = y.[:base(^^Y, 1):];
} // namespace categories

namespace dependent {
struct B { int b; };
struct D : B {};
template <info R> constexpr int f() {
  D d = {42};
  B &b = d.[:R:];
  B *bp = &d.[:R:];
  return b.b + bp->b;
}
static_assert(f<base(^^D, 0)>() == 84);

template <class T> constexpr int g(T t) { return t.[:base(^^D, 0):].b; }
static_assert(g(D{{5}}) == 5);
} // namespace dependent

namespace errors {
struct A { int a; };
struct B { int b; };
struct C : A, B {};
struct D : A, B {};
struct E : C, D {};
void f() {
  C c;
  B &b = c.[:base(^^C, 0):]; // expected-error {{non-const lvalue reference to type 'B' cannot bind to a value of unrelated type 'A'}}
  A &a = c.[:base(^^D, 0):]; // expected-error {{splice designates a direct base class of 'errors::D', but 'C' is not derived from 'errors::D'}}
  E e;
  A &a2 = e.[:base(^^C, 0):];
  A &a3 = e.[:base(^^A, 0):]; // expected-error {{splice operand is not a constant expression}} \
                              // expected-note {{in call to 'base(^^A, 0)'}} \
                              // expected-note@* {{}}
  int i = 0;
  (void)i.[:base(^^C, 0):]; // expected-error {{member reference base type 'int' is not a structure or union}}
  (void)c.template [:base(^^C, 0):]; // expected-error {{splice preceded by 'template' must designate a function, variable or concept template}}
}
} // namespace errors
