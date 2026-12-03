// Converted from gcc/testsuite/g++.dg/token-injection/add-base-polymorphic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// add_base: polymorphic bases.  A class without virtual functions becomes polymorphic; member functions declared before or after the addition override virtual functions of the added base (overriding is decided at completion, also for "override"); pure virtual functions make the class abstract until overridden; virtual calls, dynamic_cast, typeid and virtual destructors at run time

#include <meta>
#include <typeinfo>
using namespace std::meta;

int destroyed;

struct Shape {
  virtual ~Shape() { ++destroyed; }
  virtual int area() const = 0;
  virtual int sides() const { return 0; }
};
struct Named {
  virtual const char *name() const { return "named"; }
};

struct Square {
  int s = 3;
  int area() const override { return s * s; }	// declared before the base
  consteval { add_base(^^Square, ^^Shape); }
  int sides() const override { return 4; }	// declared after
  ~Square() { ++destroyed; }
};
static_assert(std::is_polymorphic_v<Square>);
static_assert(!std::is_abstract_v<Square>);
static_assert(std::has_virtual_destructor_v<Square>);

struct Half {
  consteval { add_base(^^Half, ^^Shape); }
};
static_assert(std::is_abstract_v<Half>);

// A second polymorphic base: a secondary vtable.
struct Both {
  int k = 7;
  consteval {
    add_base(^^Both, ^^Named);
    add_base(^^Both, ^^Shape);
  }
  const char *name() const override { return "both"; }
  int area() const override { return k; }
};

int main() {
  Shape *p = new Square;
  if (p->area() != 9 || p->sides() != 4)
    __builtin_abort();
  if (dynamic_cast<Square *>(p) == nullptr || typeid(*p) != typeid(Square))
    __builtin_abort();
  delete p;
  if (destroyed != 2)
    __builtin_abort();

  Both b;
  Named &n = b;
  Shape &s = b;
  if (n.name()[0] != 'b' || s.area() != 7 || s.sides() != 0)
    __builtin_abort();
  if (dynamic_cast<Named *>(&s) != &n)
    __builtin_abort();
}
