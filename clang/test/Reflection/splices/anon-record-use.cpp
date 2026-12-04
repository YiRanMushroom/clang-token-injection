// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// CWG3130 ([class.union.anon]p1): each object of an anonymous union or struct
// type is the unnamed object declared with it. A splice can name the type; any
// other object of it is ill-formed (GCC g++.dg/reflect/anon6.C, anon7.C).

struct A { union { int a; long b; }; }; // #anonU
using U = typename [: __builtin_meta_parent_of(^^A::a) :];
static union { int d; long e; };        // #anonV
using V = typename [: __builtin_meta_parent_of(^^e) :];
struct S { struct { int a; long b; }; }; // #anonS
using T = typename [: __builtin_meta_parent_of(^^S::a) :];

// expected-note@#anonU 1+ {{anonymous union declared here}}
// expected-note@#anonV 1+ {{anonymous union declared here}}
// expected-note@#anonS 1+ {{anonymous struct declared here}}

U b;              // expected-error {{declaration of variable 'b' with anonymous union type 'U'}}
V g;              // expected-error {{declaration of variable 'g' with anonymous union type 'V'}}
T t;              // expected-error {{declaration of variable 't' with anonymous struct type 'T'}}
extern U eb;      // expected-error {{declaration of variable 'eb' with anonymous union type 'U'}}
struct B { U b; }; // expected-error {{declaration of member 'b' with anonymous union type 'U'}}
struct D { V d; }; // expected-error {{declaration of member 'd' with anonymous union type 'V'}}
struct E { U e[2]; }; // expected-error {{declaration of member 'e' with array of anonymous union type 'U[2]'}}
struct G { static U g; }; // expected-error {{declaration of member 'g' with anonymous union type 'U'}}
struct I { static T i[1][2]; }; // expected-error {{declaration of member 'i' with array of anonymous struct type 'T[1][2]'}}
using UA = U[2];  // forming the type is fine
using VP = V *;

U &plugh();
auto c = plugh(); // expected-error {{declaration of variable 'c' with anonymous union type}}

void foo(U x) {}  // expected-error {{declaration of parameter 'x' with anonymous union type 'U'}}
void baz(T) {}    // expected-error {{declaration of a parameter with anonymous struct type 'T'}}
void qux(U);      // a declaration is fine
void fred(T x);
void waldo(int, ...);

void bar(U &x, T &y) {
  U v;            // expected-error {{declaration of variable 'v' with anonymous union type 'U'}}
  U r[4];         // expected-error {{declaration of variable 'r' with array of anonymous union type 'U[4]'}}
  union W { T u; } w; // expected-error {{declaration of member 'u' with anonymous struct type 'T'}}
  throw x;        // expected-error {{'throw' operand with anonymous union type 'U'}}
  try {
  } catch (U z) { // expected-error {{'catch' parameter with anonymous union type 'U'}}
  }
  try {
  } catch (T) {   // expected-error {{'catch' parameter with anonymous struct type 'T'}}
  }
  try {
  } catch (U &) { // a reference is fine
  }
  qux(x);         // expected-error {{temporary object with anonymous union type 'U'}}
  fred(y);        // expected-error {{temporary object with anonymous struct type 'T'}}
  waldo(1, x);    // expected-error {{temporary object with anonymous union type 'U'}}
  (void)T{.a = 1}; // expected-error {{temporary object with anonymous struct type 'T'}}
  (void)new V{.e = 42}; // expected-error {{object allocated by 'new' with anonymous union type 'V'}}
}

long garply(const T &x) { return x.b; }
long corge() {
  return garply(T{.b = 42}); // expected-error {{temporary object with anonymous struct type 'T'}}
}

struct Derived : T {}; // expected-error {{base type 'T' is an anonymous struct}}

// The anonymous objects themselves and references to them stay valid, also in
// a template.
template <class X> struct Tpl { union { X m; }; };
Tpl<int> tpl;
int use(U &u, T *p) { return u.a + p->a; }
long member = A{}.b + S{}.b;
