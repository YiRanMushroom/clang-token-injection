// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// A virtual call made while an object is constructed: only a construction of
// the object called on limits its dynamic type ([class.cdtor]p4).

struct B {
  constexpr virtual int f() const { return 1; }
};
struct D : B {
  constexpr int f() const override { return 2; }
};
constexpr D d;
constexpr const B &rb = d;
constexpr const D &rd = d;

// Constructing the base X0 of X1 (a base subobject) and calling on d.
struct X0 {
  int v, w;
  constexpr X0() : v(rd.f()), w(rb.f()) {}
};
struct X1 : X0 {};
constexpr X1 x1;
static_assert(x1.v == 2 && x1.w == 2);

// The object itself: during the construction of its base, the base's
// function.
struct Y0 {
  int v;
  constexpr virtual int g() const { return 10; }
  constexpr Y0() : v(g()) {}
};
struct Y1 : Y0 {
  constexpr int g() const override { return 20; }
};
constexpr Y1 y1;
static_assert(y1.v == 10);

// what() of an exception thrown by a default member initializer.
struct E {
  constexpr virtual ~E() {}
  constexpr virtual const char *what() const { return "e"; }
};
consteval int thr() { throw E(); } // expected-note 2 {{uncaught exception of type 'E': 'e'}}
struct T {
  int t = thr(); // expected-error {{call to consteval function 'thr' is not a constant expression}} \
                 // expected-note {{declared here}}
};
void use() {
  static constexpr auto h = T{}.t; // expected-error {{constexpr variable 'h' must be initialized by a constant expression}} \
                                   // expected-note {{in the default initializer of 't'}}
}
