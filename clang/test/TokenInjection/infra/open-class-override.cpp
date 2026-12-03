// The override and final specifiers of the member functions of an open class
// are checked at the class's completion, not at their declaration: a member
// declared before add_base gave the class the base it overrides is accepted,
// as in GCC (check_for_override at finish_struct). Members that override
// nothing are still diagnosed, at completion.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))

struct Shape {
  constexpr virtual ~Shape() {}
  constexpr virtual int area() const { return 0; }
  constexpr virtual int sides() const { return 0; }
  virtual void f(int); // #shape-f
};

// override and final before the base exists, override after it.
struct Square {
  int s = 3;
  constexpr int area() const override { return s * s; }
  constexpr ~Square() override {}
  ADD_BASE(Shape);
  constexpr int sides() const final { return 4; }
};
static_assert(__is_polymorphic(Square));
constexpr int area(const Shape &S) { return S.area(); }
constexpr int sides(const Shape &S) { return S.sides(); }
static_assert(area(Square{}) == 9 && sides(Square{}) == 4);

// final before the base exists, and the final function is final.
struct Final {
  constexpr int area() const final { return 1; } // #final-area
  ADD_BASE(Shape);
};
struct Further : Final {
  constexpr int area() const { return 2; } // expected-error {{declaration of 'area' overrides a 'final' function}}
                                           // expected-note@#final-area {{overridden virtual function is here}}
};

// No base was added: diagnosed at completion.
struct NoBase {
  int area() const override; // expected-error {{'area' marked 'override' but does not override any member functions}}
  int sides() const final;   // expected-error {{only virtual member functions can be marked 'final'}}
};

// A non-virtual member marked override that hides a virtual function of the
// added base.
struct Hides {
  void f(long) override; // expected-error {{non-virtual member function marked 'override' hides virtual member function}}
  ADD_BASE(Shape);
}; // expected-note@#shape-f {{hidden overloaded virtual function 'Shape::f' declared here: type mismatch at 1st parameter ('int' vs 'long')}}

// A data member is no function: diagnosed at its declaration, as before.
struct Data {
  int x override; // expected-error {{only virtual member functions can be marked 'override'}}
};
